#include "AwayBear.h"

#include "AusterityAxes.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AwayKit.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"

namespace
{
	constexpr float Radius = 52, HalfHeight = 60;
	/** The original's bears shrug off a little more than half of what a man would feel. */
	constexpr float Hardy = 0.55f;
}

AAusterityBear::AAusterityBear()
{
	PrimaryActorTick.bCanEverTick = false;
	Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
	RootComponent = Body;
	Body->InitCapsuleSize(Radius, HalfHeight);
	Body->SetCollisionProfileName(TEXT("Pawn"));
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	Hide = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Hide"));
	Hide->SetupAttachment(Body);
	Hide->SetRelativeLocation(FVector(0, 0, -HalfHeight));
	Hide->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hide->bCastDynamicShadow = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
}

void AAusterityBear::BeginPlay()
{
	Super::BeginPlay();
	USkeletalMesh* Fur = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Away/Bear/bear.bear"));
	if (!Fur) UE_LOG(LogAusterity, Warning, TEXT("The bear is not built. Run Tools/build-content.sh away"));
	Hide->SetSkinnedAssetAndUpdate(Fur);
	Rig();
	Rest();
}

/** From the original's axes to the mesh's, in centimetres. */
FVector AAusterityBear::Turn(double X, double Y, double Z) const
{
	FVector At(-Z, X, Y);
	for (int32 I = 0; I < Quarter; I++) At = FVector(-At.Y, At.X, At.Z);
	return At * 100;
}

void AAusterityBear::Rig()
{
	const USkinnedAsset* Fur = Hide->GetSkinnedAsset();
	if (!Fur) return;
	const FReferenceSkeleton& Bones = Fur->GetRefSkeleton();
	Bind.SetNum(Bones.GetNum());
	for (int32 I = 0; I < Bones.GetNum(); I++)
	{
		const int32 Parent = Bones.GetParentIndex(I);
		Bind[I] = Parent >= 0 ? Bones.GetRefBonePose()[I] * Bind[Parent] : Bones.GetRefBonePose()[I];
	}
	const Away::Json Sheet = Away::Json::parse(AwayKit::Read(TEXT("away/bear.json")));
	if (Sheet["bones"].size() != size_t(Away::Skeleton::Count)) return;
	FVector Places[Away::Skeleton::Count];
	int32 Found = 0;
	for (int32 I = 0; I < Away::Skeleton::Count; I++)
	{
		const Away::Json& Row = Sheet["bones"].at(size_t(I));
		const FString Name = AwayKit::Text(Row["name"].text);
		FName Bone(*Name);
		if (Bones.FindBoneIndex(Bone) < 0) Bone = FName(*Name.Replace(TEXT("-"), TEXT("_")));
		Joints[I].Bone = Bones.FindBoneIndex(Bone);
		const int32 Parent = Joints[I].Parent = Row["parent"].integer(-1);
		Places[I] = FVector(Row["at"].at(0).num(), Row["at"].at(1).num(), Row["at"].at(2).num()) + (Parent >= 0 ? Places[Parent] : FVector::ZeroVector);
		Joints[I].Rest = Places[I];
		if (Joints[I].Bone == INDEX_NONE) continue;
		Joints[I].Bind = Bind[Joints[I].Bone].ToMatrixWithScale();
		Found++;
	}
	double Best = UE_BIG_NUMBER;
	int32 Chosen = 0;
	for (Quarter = 0; Quarter < 4; Quarter++)
	{
		double Off = 0;
		for (const FJoint& Joint : Joints)
			if (Joint.Bone != INDEX_NONE) Off += FVector::Dist(Turn(Joint.Rest.X, Joint.Rest.Y, Joint.Rest.Z), Bind[Joint.Bone].GetTranslation());
		if (Off < Best) Best = Off, Chosen = Quarter;
	}
	Quarter = Chosen;
	bReady = Found == Away::Skeleton::Count && Best < 40;
	if (!bReady) UE_LOG(LogAusterity, Warning, TEXT("The bear's skeleton does not match bear.json: %d joints, %.0f cm off"), Found, Best);
	Hide->SetRelativeRotation(FRotator(0, -90.f * Quarter, 0));
}

FVector AAusterityBear::Feet() const { return GetActorLocation() - FVector(0, 0, HalfHeight); }

void AAusterityBear::Wake(const FVector& Ground, float Yaw, int32 InSeed)
{
	Seed = InSeed;
	bAwake = true;
	Life = 100;
	Stunned = Voice = Ache = Fallen = 0;
	bProvoked = false;
	Velocity = Slide = FVector::ZeroVector;
	Stance = Away::Stance();
	SetActorLocationAndRotation(Ground + FVector(0, 0, HalfHeight), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::ResetPhysics);
	SetActorHiddenInGame(false);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Hide->SetComponentTickEnabled(true);
}

void AAusterityBear::Rest()
{
	bAwake = false;
	SetActorHiddenInGame(true);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Hide->SetComponentTickEnabled(false);
}

void AAusterityBear::Hurt(float Damage, const FVector& Direction, AActor* From)
{
	if (IsDown() || Damage <= 0) return;
	Life = FMath::Max(0.f, Life - Damage * Hardy);
	Ache = 1;
	Slide += Direction.GetSafeNormal2D() * FMath::Min(260.f, Damage * 4);
	if (Damage > 20) Stun(0.35f);
	bProvoked = true;
	AwayKit::Action(this, TEXT("bearHurt"), FMath::Clamp(Damage / 90, 0.4f, 1.f), GetActorLocation(), this);
	if (Life <= 0)
	{
		// It lies there, and nobody trips over the air above it.
		Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		UAusterityEvents::Send(this, TEXT("impact"), TEXT("body"), 5, Feet(), this, From);
	}
	else Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void AAusterityBear::Follow(const FOrder& Order, const Away::Mountain& Land, bool bNear, float Dt)
{
	Clock += Dt;
	Stunned = FMath::Max(0.f, Stunned - Dt);
	const bool bDown = Life <= 0;
	const FVector Wish = bDown || Stunned > 0 ? FVector::ZeroVector : Order.Velocity;
	Velocity = FMath::VInterpConstantTo(Velocity, Wish, Dt, bDown ? 1400 : FMath::Max(120.f, Order.Accel));
	Slide *= FMath::Exp(-5 * Dt);
	FVector Step = (Velocity + Slide) * Dt;
	Step.Z = 0;
	FHitResult Hit;
	const FVector Before = GetActorLocation();
	// Over the rocks in small lifts, round the trunks along them.
	if (Step.SizeSquared() > 0.0001)
	{
		AddActorWorldOffset(FVector(0, 0, 45));
		AddActorWorldOffset(Step, bNear, bNear ? &Hit : nullptr);
		if (bNear && Hit.bBlockingHit && !Hit.bStartPenetrating)
		{
			const FVector Rest = Step * (1 - Hit.Time), Wall = Hit.Normal.GetSafeNormal2D();
			AddActorWorldOffset(Rest - Wall * (Rest | Wall), true);
		}
	}
	const FVector Here = GetActorLocation();
	const Away::Point At{ Here.Y / 100, -Here.X / 100 };
	double Floor = Land.Height(At.x, At.z) * 100;
	if (bNear)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(BearGround), false, this);
		FHitResult Under;
		const FVector From(Here.X, Here.Y, FMath::Max(Before.Z, Floor) + 160);
		if (GetWorld()->LineTraceSingleByObjectType(Under, From, From - FVector(0, 0, 900), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
		{
			Floor = Under.ImpactPoint.Z;
			const FVector Up = Under.ImpactNormal, Nose = GetActorForwardVector(), Side = GetActorRightVector();
			const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(-(Up | Nose), Up.Z)), Roll = FMath::RadiansToDegrees(FMath::Atan2(Up | Side, Up.Z));
			Lean = FMath::RInterpTo(Lean, FRotator(FMath::Clamp(Pitch, -32.f, 32.f), 0, FMath::Clamp(Roll, -20.f, 20.f)), Dt, 7);
		}
	}
	SetActorLocation(FVector(Here.X, Here.Y, Floor + HalfHeight));
	if (!bDown && Stunned <= 0) SetActorRotation(FRotator(0, FMath::FixedTurn(float(GetActorRotation().Yaw), Order.Yaw, Dt * (Order.bHunting ? 260.f : 130.f)), 0));

	const auto Ease = [Dt](double& Value, double Goal, double Rate) { Value += (Goal - Value) * (1 - FMath::Exp(-Rate * Dt)); };
	Ease(Stance.speed, Velocity.Size2D() / 100, 9);
	Ease(Stance.rear, Order.bRear && !bDown && Stunned <= 0 ? 1 : 0, 6);
	Voice = FMath::Max(0.f, Voice - Dt / 1.5f);
	Stance.roar = FMath::Sin(PI * FMath::Min(1.f, Voice * 1.1f));
	Ache = FMath::Max(0.f, Ache - Dt * 2.4f);
	Stance.hurt = Ache;
	Ease(Stance.daze, Stunned > 0 && !bDown ? 1 : 0, 8);
	Ease(Stance.browse, Order.bHunting || Velocity.Size2D() > 60 ? 0 : 1, 2.4);
	if (Order.Swipe > 0 && !bSwiping) Paw = -Paw;
	bSwiping = Order.Swipe > 0;
	Stance.punch = Order.Swipe;
	Stance.paw = Paw;
	Fallen = bDown ? FMath::Min(1.f, Fallen + Dt * 1.35f) : 0;
	Stance.fall = Fallen;
	if (bNear) Draw(Dt);
}

void AAusterityBear::Draw(float Dt)
{
	if (!bReady || !Hide->GetSkinnedAsset()) return;
	Frame.Pose(Clock, Dt, Stance, Seed);
	Hide->SetRelativeRotation((FRotator(Lean.Pitch, 0, Lean.Roll).Quaternion() * FRotator(0, -90.f * Quarter, 0).Quaternion()).Rotator());

	// Every joint in the original's axes: x right, y up, z back, rows of a row-vector matrix.
	const FReferenceSkeleton& Bones = Hide->GetSkinnedAsset()->GetRefSkeleton();
	FMatrix Pose[Away::Skeleton::Count];
	Now = Bind;
	for (int32 I = 0; I < Away::Skeleton::Count; I++)
	{
		const Away::Bone& B = Frame.bones[size_t(I)];
		const double A = FMath::Cos(B.rx), b = FMath::Sin(B.rx), C = FMath::Cos(B.ry), D = FMath::Sin(B.ry), E = FMath::Cos(B.rz), F = FMath::Sin(B.rz);
		// three.js, order XYZ, written as rows.
		FMatrix Local = FMatrix::Identity;
		Local.M[0][0] = C * E * B.sx, Local.M[0][1] = (A * F + b * E * D) * B.sx, Local.M[0][2] = (b * F - A * E * D) * B.sx;
		Local.M[1][0] = -C * F * B.sy, Local.M[1][1] = (A * E - b * F * D) * B.sy, Local.M[1][2] = (b * E + A * F * D) * B.sy;
		Local.M[2][0] = D * B.sz, Local.M[2][1] = -b * C * B.sz, Local.M[2][2] = A * C * B.sz;
		Local.M[3][0] = B.x, Local.M[3][1] = B.y, Local.M[3][2] = B.z;
		const int32 Parent = Joints[I].Parent;
		Pose[I] = Parent >= 0 ? Local * Pose[Parent] : Local;
		if (Joints[I].Bone == INDEX_NONE) continue;
		// How far it has turned from rest, said in the mesh's axes.
		const FVector X = Turn(1, 0, 0) / 100, Y = Turn(0, 1, 0) / 100, Z = Turn(0, 0, 1) / 100;
		const FVector Axes[3] = { X, Y, Z };
		FMatrix Delta = FMatrix::Identity;
		for (int32 R = 0; R < 3; R++)
			for (int32 K = 0; K < 3; K++)
			{
				double Sum = 0;
				for (int32 U = 0; U < 3; U++)
					for (int32 V = 0; V < 3; V++) Sum += Axes[U][R] * Pose[I].M[U][V] * Axes[V][K];
				Delta.M[R][K] = Sum;
			}
		FMatrix Joint = Joints[I].Bind;
		Joint.SetOrigin(FVector::ZeroVector);
		Joint = Joint * Delta;
		Joint.SetOrigin(Turn(Pose[I].M[3][0], Pose[I].M[3][1], Pose[I].M[3][2]));
		Now[Joints[I].Bone] = FTransform(Joint);
	}
	if (Hide->BoneSpaceTransforms.Num() != Now.Num()) return;
	for (int32 I = 0; I < Now.Num(); I++)
	{
		const int32 Parent = Bones.GetParentIndex(I);
		Hide->BoneSpaceTransforms[I] = Parent >= 0 ? Now[I].GetRelativeTransform(Now[Parent]) : Now[I];
	}
	Hide->MarkRefreshTransformDirty();
}
