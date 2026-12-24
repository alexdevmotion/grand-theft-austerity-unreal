#include "AusterityBodyAnim.h"

#include "Animation/AnimNodeBase.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"

namespace
{
	/** Weight of every baked bone in each part. */
	const TArray<float>& PartMask(EAusterityPart Part)
	{
		static TArray<TArray<float>> Masks;
		if (Masks.IsEmpty())
		{
			Masks.SetNum(int32(EAusterityPart::Num));
			for (const FName Bone : FAusterityMoves::Get().Bones())
			{
				const FString Name = Bone.ToString();
				const bool bLeft = Name.StartsWith(TEXT("Left")), bRight = Name.StartsWith(TEXT("Right"));
				const bool bArm = (bLeft || bRight) && (Name.Contains(TEXT("Arm")) || Name.Contains(TEXT("Hand")) || Name.Contains(TEXT("Shoulder")));
				float Upper = bArm ? 1 : 0;
				if (Name == TEXT("Spine")) Upper = 0.35f;
				else if (Name == TEXT("Spine1")) Upper = 0.7f;
				else if (Name == TEXT("Spine2") || Name == TEXT("Neck") || Name == TEXT("Head") || Name == TEXT("Jaw")) Upper = 1;
				Masks[int32(EAusterityPart::Whole)].Add(1);
				Masks[int32(EAusterityPart::Upper)].Add(Upper);
				Masks[int32(EAusterityPart::Arms)].Add(bArm ? 1 : 0);
				Masks[int32(EAusterityPart::LeftArm)].Add(bArm && bLeft ? 1 : 0);
				Masks[int32(EAusterityPart::RightArm)].Add(bArm && bRight ? 1 : 0);
			}
		}
		return Masks[int32(Part)];
	}

	FQuat4f About(const FVector3f& Axis, float Degrees) { return FQuat4f(Axis, FMath::DegreesToRadians(Degrees)); }
	/** Yaw to the right, then pitch up, in the body's space (ahead +X, right +Y, up +Z). */
	FQuat4f Aim(float Right, float Up) { return About(FVector3f::UpVector, Right) * About(FVector3f::RightVector, -Up); }

	/** The working pose: turns away from the bind pose and joint positions, both in the body's space. */
	struct FFigure
	{
		const FAusterityRig& Rig;
		TArray<FQuat4f, TInlineAllocator<128>> Turn;
		TArray<FVector3f, TInlineAllocator<128>> At;

		explicit FFigure(const FAusterityRig& InRig) : Rig(InRig)
		{
			Turn.SetNumUninitialized(Rig.Bones.Num());
			At.SetNumUninitialized(Rig.Bones.Num());
		}
		/** Joint positions from the turns. The hips keep theirs. */
		void Stand()
		{
			for (int32 I = 0; I < Rig.Bones.Num(); ++I)
			{
				const FAusterityRig::FBone& B = Rig.Bones[I];
				if (I == Rig.Hips) continue;
				At[I] = B.Parent == INDEX_NONE ? B.At : At[B.Parent] + Turn[B.Parent].RotateVector(B.At - Rig.Bones[B.Parent].At);
			}
		}
		void Spin(int32 Bone, const FQuat4f& Q)
		{
			if (Bone == INDEX_NONE) return;
			Turn[Bone] = Q * Turn[Bone];
			for (const int32 I : Rig.Below[Bone]) Turn[I] = Q * Turn[I];
		}
		/** Two bones to a target. The middle joint keeps to the side it is already on. The end keeps its own turn. */
		void Reach(int32 Upper, int32 Lower, int32 End, FVector3f Target)
		{
			const FVector3f A = At[Upper], B = At[Lower], C = At[End];
			const float L1 = (B - A).Size(), L2 = (C - B).Size();
			FVector3f Dir = Target - A;
			const float Far = FMath::Clamp(Dir.Size(), FMath::Abs(L1 - L2) + 0.1f, (L1 + L2) * 0.9985f);
			Dir = Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::DownVector);
			Target = A + Dir * Far;
			const FVector3f Axis = (C - A).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::DownVector);
			const FQuat4f Swing = FQuat4f::FindBetweenNormals(Axis, Dir);
			FVector3f Side = Swing.RotateVector((B - A) - Axis * FVector3f::DotProduct(B - A, Axis));
			if (Side.SizeSquared() < 0.01f) Side = Turn[Upper].RotateVector(FVector3f::ForwardVector);
			Side = (Side - Dir * FVector3f::DotProduct(Side, Dir)).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::ForwardVector);
			const float Along = (L1 * L1 - L2 * L2 + Far * Far) / (2 * Far);
			const FVector3f Knee = A + Dir * Along + Side * FMath::Sqrt(FMath::Max(0.f, L1 * L1 - Along * Along));
			const FQuat4f First = FQuat4f::FindBetweenVectors(B - A, Knee - A);
			const FVector3f Shin = First.RotateVector(C - B);
			const FQuat4f Second = FQuat4f::FindBetweenVectors(Shin, Target - Knee);
			// Bones hanging off the limb follow it. The hand or foot is put back afterwards.
			const FQuat4f Keep = Turn[End];
			Spin(Upper, First);
			Spin(Lower, Second);
			Spin(End, Keep * Turn[End].Inverse());
			Stand();
		}
	};
}

TSharedPtr<const FAusterityRig> FAusterityRig::For(const USkeletalMesh* Mesh)
{
	static TMap<TWeakObjectPtr<const USkeletalMesh>, TSharedPtr<const FAusterityRig>> Known;
	if (!Mesh) return nullptr;
	if (const TSharedPtr<const FAusterityRig>* Found = Known.Find(Mesh)) return *Found;
	const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
	const TArray<FName>& Moves = FAusterityMoves::Get().Bones();
	TSharedRef<FAusterityRig> Rig = MakeShared<FAusterityRig>();
	const int32 Num = Skeleton.GetRawBoneNum();
	Rig->Bones.SetNum(Num);
	Rig->Below.SetNum(Num);
	TArray<FTransform> Whole;
	Whole.SetNum(Num);
	for (int32 I = 0; I < Num; ++I)
	{
		const FTransform& Local = Skeleton.GetRawRefBonePose()[I];
		FBone& B = Rig->Bones[I];
		B.Parent = Skeleton.GetRawParentIndex(I);
		Whole[I] = B.Parent == INDEX_NONE ? Local : Local * Whole[B.Parent];
		B.Turn = FQuat4f(Whole[I].GetRotation());
		B.At = FVector3f(Whole[I].GetLocation());
		B.Local = FVector3f(Local.GetLocation());
		B.LocalTurn = FQuat4f(Local.GetRotation());
		B.LocalScale = FVector3f(Local.GetScale3D());
		const FName Name = Skeleton.GetBoneName(I);
		B.Move = Moves.IndexOfByKey(Name);
		Rig->Index.Add(Name, I);
		for (int32 Up = B.Parent; Up != INDEX_NONE; Up = Rig->Bones[Up].Parent) Rig->Below[Up].Add(I);
	}
	const auto Bone = [&Rig](const TCHAR* Name) { return Rig->Find(Name); };
	Rig->Hips = Bone(TEXT("Hips"));
	Rig->Spine[0] = Bone(TEXT("Spine"));
	Rig->Spine[1] = Bone(TEXT("Spine1"));
	Rig->Spine[2] = Bone(TEXT("Spine2"));
	Rig->Neck = Bone(TEXT("Neck"));
	Rig->Head = Bone(TEXT("Head"));
	for (int32 S = 0; S < 2; ++S)
	{
		const FString Side = S ? TEXT("Right") : TEXT("Left");
		const auto Of = [&](const TCHAR* Name) { return Rig->Find(FName(*(Side + Name))); };
		Rig->Eye[S] = Of(TEXT("Eye"));
		Rig->Arm[S] = Of(TEXT("Arm"));
		Rig->ForeArm[S] = Of(TEXT("ForeArm"));
		Rig->Hand[S] = Of(TEXT("Hand"));
		Rig->UpLeg[S] = Of(TEXT("UpLeg"));
		Rig->Leg[S] = Of(TEXT("Leg"));
		Rig->Foot[S] = Of(TEXT("Foot"));
		Rig->Toe[S] = Of(TEXT("ToeBase"));
	}
	const TCHAR* Hems[6] = {TEXT("HemFL"), TEXT("HemL"), TEXT("HemBL"), TEXT("HemBR"), TEXT("HemR"), TEXT("HemFR")};
	for (int32 H = 0; H < 6; ++H)
		for (int32 L = 0; L < 2; ++L) Rig->Hem[H][L] = Rig->Find(FName(*FString::Printf(TEXT("%s%d"), Hems[H], L + 1)));
	if (Rig->Foot[0] != INDEX_NONE) Rig->AnkleHeight = Rig->Bones[Rig->Foot[0]].At.Z;
	Known.Add(Mesh, Rig);
	return Rig;
}

void FAusterityBodyProxy::PreUpdate(UAnimInstance* Instance, float DeltaSeconds)
{
	FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
	In = CastChecked<UAusterityBodyAnim>(Instance)->Next;
	const USkeletalMeshComponent* Component = Instance->GetSkelMeshComponent();
	Rig = FAusterityRig::For(Component ? Component->GetSkeletalMeshAsset() : nullptr);
}

bool FAusterityBodyProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	if (!Rig || Rig->Hips == INDEX_NONE || In.Layers.IsEmpty()) return true;
	const FAusterityMoves& Moves = FAusterityMoves::Get();
	FAusterityPose Pose, Layer;
	for (const FAusterityPoseInput::FLayer& L : In.Layers)
	{
		if (!L.Move || L.Weight <= 0.001f) continue;
		if (Pose.Turns.IsEmpty()) { Moves.Sample(*L.Move, L.Time, Pose); continue; }
		Moves.Sample(*L.Move, L.Time, Layer);
		FAusterityMoves::Blend(Pose, Layer, L.Weight, L.Part == EAusterityPart::Whole ? nullptr : PartMask(L.Part).GetData());
	}
	if (Pose.Turns.IsEmpty()) return true;

	const FAusterityRig& R = *Rig;
	FFigure F(R);
	for (int32 I = 0; I < R.Bones.Num(); ++I)
	{
		const FAusterityRig::FBone& B = R.Bones[I];
		F.Turn[I] = B.Move != INDEX_NONE ? Pose.Turns[B.Move] : B.Parent != INDEX_NONE ? F.Turn[B.Parent] : FQuat4f::Identity;
	}
	F.At[R.Hips] = R.Bones[R.Hips].At + Pose.Hips * In.Scale + In.Shift;

	// Trunk and head first. The hands are placed afterwards, so they can stay on a wheel.
	if (!In.bSimple)
	{
		const float Swell = In.Breath * 0.9f;
		F.Spin(R.Spine[1], Aim(In.Twist.X * 0.3f, In.Twist.Y * 0.3f + Swell));
		F.Spin(R.Spine[2], Aim(In.Twist.X * 0.4f, In.Twist.Y * 0.4f));
		F.Spin(R.Spine[0], Aim(In.Twist.X * 0.3f, In.Twist.Y * 0.3f));
	}
	F.Spin(R.Neck, Aim(In.Look.X * 0.4f, In.Look.Y * 0.35f));
	F.Spin(R.Head, Aim(In.Look.X * 0.6f, In.Look.Y * 0.65f));
	for (const int32 Eye : R.Eye) F.Spin(Eye, Aim(In.Eyes.X, In.Eyes.Y));
	if (!In.Lean.IsNearlyZero())
	{
		const FQuat4f Tilt = About(FVector3f::ForwardVector, In.Lean.Roll) * About(FVector3f::RightVector, In.Lean.Pitch);
		for (FQuat4f& T : F.Turn) T = Tilt * T;
		F.At[R.Hips] = Tilt.RotateVector(F.At[R.Hips]);
	}
	// Coat hems follow the thighs that push them and trail behind a run.
	if (R.Hem[0][0] != INDEX_NONE && !In.bSimple)
	{
		const FQuat4f Hip = F.Turn[R.Hips], Drag = About(FVector3f::RightVector, In.Hem.X) * About(FVector3f::ForwardVector, In.Hem.Y);
		const float Hold[6][2] = {{0.8f, 0.06f}, {0.45f, 0}, {0.62f, 0.06f}, {0.06f, 0.62f}, {0, 0.45f}, {0.06f, 0.8f}};
		for (int32 H = 0; H < 6; ++H)
			for (int32 L = 0; L < 2; ++L)
			{
				FQuat4f T = Hip;
				for (int32 S = 0; S < 2; ++S) T = FQuat4f::Slerp(T, F.Turn[R.UpLeg[S]], Hold[H][S] * (L ? 0.85f : 1.f));
				if (R.Hem[H][L] != INDEX_NONE) F.Turn[R.Hem[H][L]] = FQuat4f::Slerp(FQuat4f::Identity, Drag, L ? 1.f : 0.45f) * T;
			}
	}
	F.Stand();

	// Feet on uneven ground: the hips drop to the lower foot and the legs take up the rest.
	if (In.Feet > 0.01f)
	{
		const float Low = FMath::Min(In.Ground[0], In.Ground[1]) * In.Feet;
		FVector3f Ankles[2] = {F.At[R.Foot[0]], F.At[R.Foot[1]]};
		F.At[R.Hips].Z += Low;
		F.Stand();
		for (int32 S = 0; S < 2; ++S)
		{
			FVector3f To = Ankles[S];
			To.Z += In.Ground[S] * In.Feet;
			F.Reach(R.UpLeg[S], R.Leg[S], R.Foot[S], To);
			// Only a planted sole follows the slope.
			const float Planted = In.Feet * FMath::Clamp(1.f - (Ankles[S].Z - R.AnkleHeight * 1.15f) / 8.f, 0.f, 1.f);
			F.Spin(R.Foot[S], FQuat4f::Slerp(FQuat4f::Identity, FQuat4f::FindBetweenNormals(FVector3f::UpVector, In.Slope[S]), Planted));
		}
		F.Stand();
	}
	for (int32 S = 0; S < 2; ++S)
	{
		const FAusterityPoseInput::FReach& Hand = In.Hands[S];
		if (Hand.Weight < 0.01f || R.Arm[S] == INDEX_NONE) continue;
		const FVector3f To = FMath::Lerp(F.At[R.Hand[S]], Hand.At, Hand.Weight);
		F.Reach(R.Arm[S], R.ForeArm[S], R.Hand[S], To);
		if (Hand.bTurn)
		{
			const FQuat4f Now = F.Turn[R.Hand[S]];
			F.Spin(R.Hand[S], FQuat4f::Slerp(Now, Hand.Turn, Hand.Weight) * Now.Inverse());
			F.Stand();
		}
	}

	const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
	for (const FCompactPoseBoneIndex Compact : Output.Pose.ForEachBoneIndex())
	{
		const int32 I = Bones.MakeMeshPoseIndex(Compact).GetInt();
		if (!R.Bones.IsValidIndex(I)) continue;
		const FAusterityRig::FBone& B = R.Bones[I];
		const FQuat4f Own = F.Turn[I] * B.Turn;
		FTransform& Local = Output.Pose[Compact];
		if (B.Parent == INDEX_NONE)
		{
			Local.SetRotation(FQuat(Own.GetNormalized()));
			continue;
		}
		const FQuat4f Up = F.Turn[B.Parent] * R.Bones[B.Parent].Turn;
		Local.SetRotation(FQuat((Up.Inverse() * Own).GetNormalized()));
		Local.SetLocation(I == R.Hips ? FVector(Up.UnrotateVector(F.At[I] - F.At[B.Parent])) : FVector(B.Local));
	}
	return true;
}
