#include "AusterityBody.h"

#include "AusterityData.h"
#include "AusterityLog.h"
#include "AusterityState.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AusterityBody)

const TArray<FAusterityCastMember>& FAusterityCastMember::All()
{
	static const TArray<FAusterityCastMember> Cast = [] {
		TArray<FAusterityCastMember> Out;
		const TSharedPtr<FJsonObject> File = AusterityData::Load(TEXT("people/cast.json"));
		const TArray<TSharedPtr<FJsonValue>>* People;
		if (!File || !File->TryGetArrayField(TEXT("people"), People)) return Out;
		for (const TSharedPtr<FJsonValue>& Value : *People)
		{
			const TSharedPtr<FJsonObject> P = Value->AsObject();
			FAusterityCastMember M;
			M.Id = FName(*P->GetStringField(TEXT("id")));
			P->TryGetStringField(TEXT("name"), M.Name);
			double Height = 1.8;
			P->TryGetNumberField(TEXT("height"), Height);
			M.Height = Height;
			P->TryGetBoolField(TEXT("woman"), M.bWoman);
			P->TryGetBoolField(TEXT("elder"), M.bElder);
			P->TryGetBoolField(TEXT("crowd"), M.bCrowd);
			P->TryGetStringField(TEXT("walk"), M.Walk);
			P->TryGetStringArrayField(TEXT("speakers"), M.Speakers);
			Out.Add(MoveTemp(M));
		}
		return Out;
	}();
	return Cast;
}

const FAusterityCastMember* FAusterityCastMember::Find(FName Id)
{
	return All().FindByPredicate([Id](const FAusterityCastMember& M) { return M.Id == Id; });
}

UAusterityBody::UAusterityBody()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	SetAnimInstanceClass(UAusterityBodyAnim::StaticClass());
	VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
	bEnableUpdateRateOptimizations = true;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	bReceivesDecals = false;
}

void UAusterityBody::OnRegister()
{
	Super::OnRegister();
	Clock = FMath::FRand() * 10;
	NextBlink = FMath::FRandRange(0.4f, 3.f);
	if (!bListening && GetWorld() && GetWorld()->IsGameWorld())
		if (UAusterityState* State = UAusterityState::Get(this))
		{
			State->OnLine.AddUObject(this, &UAusterityBody::Heard);
			bListening = true;
		}
}

bool UAusterityBody::Become(FName Id)
{
	const FAusterityCastMember* Next = FAusterityCastMember::Find(Id);
	const FString Name = Id.ToString() + (bCrowdDetail ? TEXT("_crowd") : TEXT(""));
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/People/Meshes/SK_%s.SK_%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh && bCrowdDetail)
		Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/People/Meshes/SK_%s.SK_%s"), *Id.ToString(), *Id.ToString()), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Next || !Mesh)
	{
		UE_LOG(LogAusterity, Warning, TEXT("Nobody called %s to dress as"), *Id.ToString());
		return false;
	}
	Member = Next;
	PersonId = Id;
	BodyScale = Next->Height / 1.8f;
	Shades.Reset();
	EmptyOverrideMaterials();
	SetSkeletalMeshAsset(Mesh);
	SetAnimInstanceClass(UAusterityBodyAnim::StaticClass());
	LastWet = LastSnow = -1;
	return true;
}

void UAusterityBody::Wear(FName Outfit)
{
	const FString Usual = PersonId.ToString(), Name = Outfit.IsNone() ? Usual : Usual + TEXT("_") + Outfit.ToString();
	USkeletalMesh* Mesh = nullptr;
	for (const FString& Each : {Name, Usual})
		if (!Mesh) Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/People/Meshes/SK_%s.SK_%s"), *Each, *Each), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh || Mesh == GetSkeletalMeshAsset()) return;
	const bool bEyes = bFirstPerson;
	if (bEyes) SetFirstPerson(false);
	Shades.Reset();
	EmptyOverrideMaterials();
	// Not a new animation instance: whatever he is doing goes on.
	SetSkeletalMesh(Mesh, false);
	LastWet = LastSnow = -1;
	if (bEyes) SetFirstPerson(true);
}

bool UAusterityBody::Play(FName Name, const FAusterityPlay& How)
{
	const FAusterityMove* Move = Find(Name);
	if (!Move)
	{
		UE_LOG(LogAusterity, Warning, TEXT("No move called %s"), *Name.ToString());
		return false;
	}
	if (Action.Move && Action.Weight > 0.05f) Before = Action;
	Before.bLeaving = true;
	Before.How.Out = FMath::Max(0.08f, How.In * 1.4f);
	Action = FPlaying();
	Action.Move = Move;
	Action.How = How;
	Action.Time = How.Start;
	Action.Left = How.Seconds;
	Action.Weight = How.In <= 0 ? 1 : 0;
	return true;
}

void UAusterityBody::StopPlaying(float Out)
{
	Action.bLeaving = true;
	Action.How.Out = Out;
}

bool UAusterityBody::IsPlaying(FName Name) const
{
	return Action.Move && !Action.bLeaving && (Name.IsNone() || Action.Move->Name == Name);
}

void UAusterityBody::SetBase(FName Name, float Blend)
{
	const FAusterityMove* Move = Name.IsNone() ? nullptr : Find(Name);
	if (Move == Held.Move) return;
	HeldBefore = Held;
	HeldBefore.Weight = HeldWeight;
	Held = FPlaying();
	Held.Move = Move;
	Held.How.In = FMath::Max(0.01f, Blend);
	HeldWeight = 0;
}

void UAusterityBody::SetLook(const FVector& WorldPoint, float Weight)
{
	LookAt = WorldPoint;
	LookWeight = Weight;
}

void UAusterityBody::Hold(int32 Side, const FTransform& Wrist, float Weight, bool bTurn)
{
	FAusterityPoseInput::FReach& Hand = Hands[Side ? 1 : 0];
	const FTransform Local = Wrist.GetRelativeTransform(GetComponentTransform());
	Hand.At = FVector3f(Local.GetLocation());
	Hand.Turn = FQuat4f(Local.GetRotation());
	Hand.Weight = Weight;
	Hand.bTurn = bTurn;
}

void UAusterityBody::Speak(float Seconds)
{
	SpeakLeft = FMath::Max(SpeakLeft, Seconds);
}

void UAusterityBody::SetFace(FName Next, float Seconds)
{
	Mood = Next;
	MoodLeft = Seconds > 0 ? Seconds : BIG_NUMBER;
}

void UAusterityBody::Heard(const FAusterityLine& Line)
{
	// "Ilie Bolojănescu · în direct" and "Nicu, antenistul" are still Ilie and Nicu.
	FString Name = Line.Speaker;
	for (const TCHAR* Mark : {TEXT(" ·"), TEXT(",")})
		if (const int32 At = Name.Find(Mark); At != INDEX_NONE) Name.LeftInline(At);
	const bool bMine = Line.SpeakerActor ? Line.SpeakerActor == GetOwner()
		: Member && Member->Speakers.ContainsByPredicate([&](const FString& S) { return S.Equals(Name, ESearchCase::IgnoreCase); });
	if (bMine) Speak(Line.Duration > 0 ? Line.Duration : 0.7f + Line.Text.Len() * 0.062f);
}

void UAusterityBody::SetFirstPerson(bool bOn)
{
	bFirstPerson = bOn;
	const USkeletalMesh* Mesh = GetSkeletalMeshAsset();
	if (!Mesh) return;
	// Hands keep their own slot, so only the head goes. The shadow keeps it.
	static const TSet<FName> Hidden = {TEXT("Skin"), TEXT("Eyes"), TEXT("Fuzz"), TEXT("Teeth"), TEXT("Hair"), TEXT("Cornea"), TEXT("Headgear"),
		// What he wears round his neck stands right in front of the eyes in a car. The scarf of his own jacket is part of the trim.
		TEXT("NeckScarfSilk"), TEXT("Trim")};
	const TArray<FSkeletalMaterial>& Materials = Mesh->GetMaterials();
	for (int32 M = 0; M < Materials.Num(); ++M)
	{
		// The imported slot name exists only in the editor. The material carries it too: MI_<person>_<slot>.
		FString Slot;
		if (Materials[M].MaterialInterface && Materials[M].MaterialInterface->GetName().Split(TEXT("_"), nullptr, &Slot, ESearchCase::CaseSensitive, ESearchDir::FromEnd)
			&& Hidden.Contains(*Slot))
			// No section number: with one, the engine takes it through the detail level's own material order.
			for (int32 Detail = 0; Detail < GetNumLODs(); ++Detail) ShowMaterialSection(M, INDEX_NONE, !bOn, Detail);
	}
}

void UAusterityBody::Advance(FPlaying& P, float Dt)
{
	if (!P.Move) return;
	P.Time += Dt * P.How.Rate;
	const float End = P.How.End > 0 ? P.How.End : P.Move->Duration;
	if (P.Move->bLoop)
	{
		if (P.Left > 0 && (P.Left -= Dt) <= 0) P.bLeaving = true;
	}
	else if (P.Time >= End)
	{
		P.Time = End;
		if (!P.How.bHold) P.bLeaving = true;
	}
	else if (!P.How.bHold && P.Time > End - P.How.Out * 0.6f * P.How.Rate) P.bLeaving = true;
	P.Weight = FMath::Clamp(P.Weight + Dt * (P.bLeaving ? -1.f / FMath::Max(0.01f, P.How.Out) : 1.f / FMath::Max(0.01f, P.How.In)), 0.f, 1.f);
	if (P.bLeaving && P.Weight <= 0) P = FPlaying();
}

void UAusterityBody::Locomotion(float Dt, FAusterityPoseInput& Out)
{
	const FQuat Frame = GetComponentQuat();
	const FVector Local = Frame.UnrotateVector(Motion.Velocity) / FMath::Max(0.5f, BodyScale);
	const float Now = Local.Size2D();
	Speed = FMath::FInterpTo(Speed, Now, Dt, Now > Speed ? 12.f : 9.f);
	if (Now > 12)
	{
		const FVector2f Next = FMath::Lerp(Heading, FVector2f(Local.X, Local.Y) / Now, 1 - FMath::Exp(-14 * Dt)).GetSafeNormal();
		if (!Next.IsZero()) Heading = Next;
	}

	const auto Add = [&Out](const FAusterityMove* Move, float Time, float Weight, EAusterityPart Part = EAusterityPart::Whole) {
		if (Move && Weight > 0.002f) Out.Layers.Add({Move, Time, Weight, Part});
	};
	const auto Cycle = [this, &Add](const FAusterityMove* Move, float Weight, bool bReverse = false) {
		if (Move) Add(Move, (bReverse ? 1 - FMath::Frac(Phase) : FMath::Frac(Phase)) * Move->Duration, Weight);
	};

	const FAusterityMove* Walk = Find(Member ? FName(*Member->Walk) : TEXT("walk"));
	const FAusterityMove* Run = Find(TEXT("run"));
	const FAusterityMove* Sprint = Find(TEXT("sprint"));
	const FAusterityMove* Idle = Find(TEXT("idle"));
	if (!Walk || !Run || !Sprint || !Idle) return;
	const bool bElder = Member && Member->bElder;
	const float WalkSpeed = Walk->Travel.X, RunSpeed = Run->Travel.X, SprintSpeed = Sprint->Travel.X;
	const float Moving = FMath::SmoothStep(8.f, 70.f, Speed);
	Duck = FMath::FInterpTo(Duck, Motion.bCrouch ? 1.f : 0.f, Dt, 9.f);
	const float ToRun = (1 - Duck) * FMath::SmoothStep(WalkSpeed * 1.3f, WalkSpeed * 2.15f, Speed);
	const float ToSprint = FMath::SmoothStep(RunSpeed * 1.25f, RunSpeed * 1.85f, Speed);
	const float WalkStride = WalkSpeed * Walk->Duration, RunStride = RunSpeed * Run->Duration, SprintStride = SprintSpeed * Sprint->Duration * 1.12f;
	float Stride = FMath::Lerp(FMath::Lerp(WalkStride, RunStride, ToRun), SprintStride, ToSprint);
	Stride = FMath::Lerp(Stride, 144.f, Duck);
	// A slow walk takes shorter steps, not slower ones.
	Stride *= FMath::Lerp(0.72f, 1.f, FMath::SmoothStep(40.f, WalkSpeed, Speed)) * (bElder ? 0.86f : 1.f);
	Phase += FMath::Min(Speed / FMath::Max(20.f, Stride), 2.45f) * Dt;

	// Standing still first, so everything else blends over it.
	Add(Idle, Clock, 1);
	Add(Find(TEXT("crouch")), Clock, Duck);
	const float Back = FMath::Clamp(-Heading.X * 1.6f - 0.2f, 0.f, 1.f);
	const float Side = FMath::Clamp((FMath::Abs(Heading.Y) - 0.55f) * 3.f, 0.f, 1.f) * (1 - ToRun);
	if (Moving > 0.002f)
	{
		if (Duck < 0.99f)
		{
			Cycle(Walk, Moving, Back > 0.5f);
			if (Side > 0.01f) Cycle(Find(Heading.Y < 0 ? TEXT("strafe_left") : TEXT("strafe_right")), Side * Moving);
			if (Motion.bStairs) Cycle(Find(Motion.Slope > 0 ? TEXT("stairs_up") : TEXT("stairs_down")), Moving * (1 - ToRun * 0.6f));
			Cycle(Run, ToRun, Back > 0.5f);
			Cycle(Sprint, ToSprint);
		}
		Cycle(Find(TEXT("crouch_walk")), Moving * Duck);
		if (Motion.Wade > 0.25f) Cycle(Find(TEXT("wade")), FMath::SmoothStep(0.25f, 0.6f, Motion.Wade) * Moving);
	}
	if (Motion.bCarry) Add(Find(TEXT("carry_idle")), Clock, 1, EAusterityPart::Arms);
	if (Motion.bAirborne) Add(Find(TEXT("jump_air")), Clock, 1);

	if (Held.Move || HeldBefore.Move)
	{
		HeldWeight = FMath::Min(1.f, HeldWeight + Dt / Held.How.In);
		Held.Time += Dt;
		HeldBefore.Time += Dt;
		if (HeldBefore.Move) Add(HeldBefore.Move, HeldBefore.Time, Held.Move ? HeldBefore.Weight : HeldBefore.Weight * (1 - FMath::SmoothStep(0.f, 1.f, HeldWeight)));
		if (Held.Move) Add(Held.Move, Held.Time, FMath::SmoothStep(0.f, 1.f, HeldWeight));
		if (HeldWeight >= 1) HeldBefore = FPlaying();
	}
	if (Motion.Fight > 0.01f)
	{
		// Fists stay up while the feet step.
		const FAusterityMove* Stance = Find(Motion.bIron ? TEXT("iron_idle") : TEXT("fight_idle"));
		Add(Stance, Clock, Motion.Fight * (1 - Moving));
		Add(Stance, Clock, Motion.Fight * Moving * (1 - ToSprint), EAusterityPart::Upper);
	}
	if (Motion.Guard > 0.01f)
	{
		Add(Find(TEXT("guard")), Clock, Motion.Guard * (1 - Moving));
		Add(Find(TEXT("guard")), Clock, Motion.Guard, EAusterityPart::Upper);
	}
	if (Motion.Aim > 0.01f) Add(Find(TEXT("aim")), Clock, Motion.Aim, EAusterityPart::Upper);

	// Lean into speed changes and corners.
	const FVector Push = Dt > 0 ? Frame.UnrotateVector((Motion.Velocity - LastVelocity) / Dt) : FVector::ZeroVector;
	LastVelocity = Motion.Velocity;
	const float Yaw = GetComponentRotation().Yaw;
	TurnRate = FMath::FInterpTo(TurnRate, Dt > 0 ? FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / Dt : 0.f, Dt, 8.f);
	LastYaw = Yaw;
	const float Weight = Held.Move ? 0.f : 1.f;
	const FVector2f Want(FMath::Clamp(-float(Push.X) * 0.0065f, -9.f, 9.f) * Weight,
		FMath::Clamp(TurnRate * Speed * 0.000105f, -13.f, 13.f) * Weight);
	Tilt.X = FMath::FInterpTo(Tilt.X, Want.X, Dt, 7.f);
	Tilt.Y = FMath::FInterpTo(Tilt.Y, Want.Y, Dt, 7.f);
	// FRotator pitch is up, which is backwards for a person.
	Out.Lean = FRotator3f(Tilt.X, 0, Tilt.Y);

	const FVector2f Pull(FMath::Clamp(Speed * 0.05f, 0.f, 30.f), FMath::Clamp(TurnRate * 0.06f, -14.f, 14.f));
	HemSpeed += ((Pull - Hem) * 62.f - HemSpeed * 9.f) * FMath::Min(Dt, 0.033f);
	Hem += HemSpeed * FMath::Min(Dt, 0.033f);
	Out.Hem = Hem + FVector2f(FMath::Sin(Clock * 7.1f), FMath::Sin(Clock * 5.3f)) * FMath::Min(3.f, Speed * 0.01f);
}

void UAusterityBody::Actions(float Dt, FAusterityPoseInput& Out)
{
	Advance(Before, Dt);
	Advance(Action, Dt);
	for (const FPlaying* P : {&Before, &Action})
		if (P->Move && P->Weight > 0.002f) Out.Layers.Add({P->Move, P->Time, FMath::SmoothStep(0.f, 1.f, P->Weight), P->How.Part});
}

void UAusterityBody::Attention(float Dt, FAusterityPoseInput& Out)
{
	FVector2f Want = FVector2f::ZeroVector;
	if (LookWeight > 0)
	{
		const FVector Head = GetComponentLocation() + FVector(0, 0, 162 * BodyScale);
		const FRotator Off = (GetComponentQuat().UnrotateVector(LookAt - Head)).Rotation();
		// Nobody looks over their own back.
		const float Reach = FMath::GetMappedRangeValueClamped(FVector2f(95, 140), FVector2f(1, 0), FMath::Abs(float(Off.Yaw)));
		Want = FVector2f(FMath::Clamp(float(Off.Yaw), -72.f, 72.f), FMath::Clamp(float(Off.Pitch), -38.f, 34.f)) * Reach * LookWeight;
	}
	Look.X = FMath::FInterpTo(Look.X, Want.X, Dt, 5.f);
	Look.Y = FMath::FInterpTo(Look.Y, Want.Y, Dt, 5.f);
	if ((NextGlance -= Dt) <= 0)
	{
		NextGlance = FMath::FRandRange(0.5f, 2.6f);
		Glance = LookWeight > 0.5f ? FVector2f(FMath::FRandRange(-2.5f, 2.5f), FMath::FRandRange(-2.f, 1.5f)) : FVector2f(FMath::FRandRange(-13.f, 13.f), FMath::FRandRange(-6.f, 4.f));
	}
	// The eyes arrive before the head does.
	const FVector2f Lead = (Want - Look).ClampAxes(-24.f, 24.f);
	Eyes.X = FMath::FInterpTo(Eyes.X, FMath::Clamp(Lead.X + Glance.X, -26.f, 26.f), Dt, 26.f);
	Eyes.Y = FMath::FInterpTo(Eyes.Y, FMath::Clamp(Lead.Y + Glance.Y, -14.f, 12.f), Dt, 26.f);
	Out.Look = Look;
	Out.Eyes = Eyes;
	Out.Twist = Twist;
}

void UAusterityBody::Expression(float Dt)
{
	const auto Morph = [this, Dt](const TCHAR* Name, float Goal, float Rate) {
		float& Value = Face.FindOrAdd(Name);
		Value = Rate > 0 ? FMath::FInterpTo(Value, Goal, Dt, Rate) : Goal;
		SetMorphTarget(Name, Value, false);
	};
	if (Blink >= 0)
	{
		if ((Blink += Dt) > 0.26f) Blink = -1;
	}
	else if ((NextBlink -= Dt) <= 0)
	{
		Blink = 0;
		NextBlink = FMath::FRandRange(1.6f, 5.2f);
	}
	const float Shut = Blink < 0 ? 0 : Blink < 0.07f ? Blink / 0.07f : Blink < 0.11f ? 1 : 1 - (Blink - 0.11f) / 0.15f;
	if ((MoodLeft -= Dt) <= 0) Mood = NAME_None;
	const bool bSmile = Mood == TEXT("smile"), bAngry = Mood == TEXT("angry"), bWorried = Mood == TEXT("worried"), bEffort = Mood == TEXT("effort"), bHurt = Mood == TEXT("hurt");
	const float Squint = bSmile ? 0.25f : bAngry ? 0.35f : bEffort ? 0.5f : bHurt ? 0.7f : 0;
	Morph(TEXT("eyeBlinkLeft"), FMath::Max(Shut, bHurt ? 0.5f : 0.f), 0);
	Morph(TEXT("eyeBlinkRight"), FMath::Max(Shut, bHurt ? 0.5f : 0.f), 0);
	Morph(TEXT("eyeSquintLeft"), Squint, 8);
	Morph(TEXT("eyeSquintRight"), Squint, 8);
	Morph(TEXT("browDownLeft"), bAngry ? 0.7f : bEffort || bHurt ? 0.5f : 0, 8);
	Morph(TEXT("browDownRight"), bAngry ? 0.7f : bEffort || bHurt ? 0.5f : 0, 8);
	Morph(TEXT("browInnerUp"), bWorried ? 0.7f : bHurt ? 0.4f : 0, 8);
	Morph(TEXT("mouthSmile"), bSmile ? 0.5f : 0, 7);
	Morph(TEXT("mouthFrown"), bWorried ? 0.35f : bAngry ? 0.3f : 0, 7);

	// Syllables at about five a second with pauses, shaped by vowels that change as they go.
	float Open = 0, Round = 0, Wide = 0;
	if (SpeakLeft > 0)
	{
		SpeakLeft -= Dt;
		SpeakTime += Dt;
		const float Phrase = FMath::SmoothStep(-0.75f, -0.35f, FMath::Sin(SpeakTime * 1.9f) + 0.35f * FMath::Sin(SpeakTime * 3.7f + 1));
		const float Beat = FMath::Pow(FMath::Abs(FMath::Sin(SpeakTime * 14.6f + 1.4f * FMath::Sin(SpeakTime * 4.1f))), 0.8f);
		Open = Phrase * Beat * (0.32f + 0.2f * FMath::Sin(SpeakTime * 6.3f)) * FMath::Clamp(SpeakLeft * 6, 0.f, 1.f);
		Round = Phrase * FMath::Max(0.f, FMath::Sin(SpeakTime * 5.7f)) * 0.42f;
		Wide = Phrase * FMath::Max(0.f, FMath::Sin(SpeakTime * 5.7f + 3)) * 0.3f;
	}
	if (bEffort) Open = FMath::Max(Open, 0.18f);
	Morph(TEXT("jawOpen"), Open, 26);
	Morph(TEXT("mouthPucker"), Round, 18);
	Morph(TEXT("mouthStretch"), Wide, 18);
	Morph(TEXT("mouthUpperUp"), Open * 0.35f, 22);
}

void UAusterityBody::Weather(float Dt)
{
	const UAusterityState* State = UAusterityState::Get(this);
	const float Rain = State && !bSheltered ? State->Rain : 0;
	// Two minutes to soak through, five to dry.
	Wet = FMath::Clamp(Wet + Dt * (Rain > Wet ? Rain / 90.f : -1.f / 300.f), 0.f, 1.f);
	const float Waded = FMath::Clamp(Motion.Wade / 1.2f, 0.f, 1.f);
	Wet = FMath::Max(Wet, Waded);
	Snow = FMath::Clamp(Snow - Dt * (Speed > 200 ? 0.02f : 0.002f), 0.f, 1.f);
	if (FMath::Abs(Wet - LastWet) < 0.02f && FMath::Abs(Snow - LastSnow) < 0.02f) return;
	LastWet = Wet;
	LastSnow = Snow;
	if (Wet < 0.02f && Snow < 0.02f && Shades.IsEmpty()) return;
	if (Shades.IsEmpty())
		for (int32 M = 0; M < GetNumMaterials(); ++M)
			if (UMaterialInstanceDynamic* Shade = CreateDynamicMaterialInstance(M)) Shades.Add(Shade);
	for (UMaterialInstanceDynamic* Shade : Shades)
	{
		Shade->SetScalarParameterValue(TEXT("Wet"), Wet);
		Shade->SetScalarParameterValue(TEXT("Snow"), Snow);
	}
}

void UAusterityBody::Feet(float Dt, FAusterityPoseInput& Out)
{
	const bool bPlant = bFeet && !Motion.bAirborne && !Held.Move && Motion.Wade < 0.6f && (!Action.Move || !Action.How.bHold);
	FeetWeight = FMath::FInterpTo(FeetWeight, bPlant ? 1.f : 0.f, Dt, 10.f);
	if (FeetWeight > 0.01f)
	{
		static const FName Names[2] = {TEXT("LeftFoot"), TEXT("RightFoot")};
		const float Floor = GetComponentLocation().Z;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(AusterityFeet), false, GetOwner());
		for (int32 S = 0; S < 2; ++S)
		{
			const FVector Foot = GetBoneLocation(Names[S]);
			FHitResult Hit;
			float Goal = 0;
			FVector3f Up = FVector3f::UpVector;
			if (GetWorld()->LineTraceSingleByChannel(Hit, FVector(Foot.X, Foot.Y, Floor + 48), FVector(Foot.X, Foot.Y, Floor - 46), ECC_GameTraceChannel1, Query) && Hit.ImpactNormal.Z > 0.6f)
			{
				Goal = FMath::Clamp(float(Hit.ImpactPoint.Z) - Floor, -34.f, 36.f);
				Up = FVector3f(GetComponentQuat().UnrotateVector(Hit.ImpactNormal));
			}
			Ground[S] = FMath::FInterpTo(Ground[S], Goal, Dt, 14.f);
			Slope[S] = FMath::Lerp(Slope[S], Up, 1 - FMath::Exp(-12 * Dt)).GetSafeNormal();
		}
	}
	// A run flies over small bumps. The legs only reach for them at a walk.
	Out.Feet = FeetWeight * FMath::GetMappedRangeValueClamped(FVector2f(330, 620), FVector2f(1, 0.35f), Speed);
	for (int32 S = 0; S < 2; ++S)
	{
		Out.Ground[S] = Ground[S];
		Out.Slope[S] = Slope[S];
	}
}

void UAusterityBody::Breathe(float Dt, FAusterityPoseInput& Out)
{
	const float Effort = FMath::Clamp(Speed / 700.f, 0.f, 1.f);
	Drift = FMath::FInterpTo(Drift, Effort, Dt, Effort > Drift ? 0.25f : 0.08f);
	const float Was = FMath::Frac(BreathPhase);
	BreathPhase += Dt * FMath::Lerp(0.26f, 0.75f, Drift);
	const float Now = FMath::Frac(BreathPhase);
	Out.Breath = FMath::Sin(Now * UE_TWO_PI) * FMath::Lerp(0.6f, 1.6f, Drift);

	// January. Every breath shows, close enough to see it.
	if (bCrowdDetail || bSheltered) return;
	if (Puffs.IsEmpty())
	{
		UStaticMesh* Quad = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInterface* Mist = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/People/Materials/M_Person_Breath.M_Person_Breath"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Quad || !Mist) return;
		for (int32 I = 0; I < 3; ++I)
		{
			UStaticMeshComponent* Puff = NewObject<UStaticMeshComponent>(GetOwner());
			Puff->SetStaticMesh(Quad);
			Puff->SetMaterial(0, Mist);
			Puff->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Puff->SetCastShadow(false);
			Puff->SetUsingAbsoluteLocation(true);
			Puff->SetUsingAbsoluteRotation(true);
			Puff->SetUsingAbsoluteScale(true);
			Puff->SetVisibility(false);
			Puff->RegisterComponent();
			Puff->CreateDynamicMaterialInstance(0);
			Puffs.Add(Puff);
		}
	}
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
	if (!Camera) return;
	const FVector Eye = Camera->GetCameraLocation();
	if (Was < 0.5f && Now >= 0.5f && FVector::DistSquared(Eye, GetComponentLocation()) < FMath::Square(1400.0) && WasRecentlyRendered(0.3f))
	{
		PuffAge[NextPuff] = 0;
		Puffs[NextPuff]->SetWorldLocation(GetBoneLocation(TEXT("Head")) + GetComponentQuat().RotateVector(FVector(14, 0, 3)));
		NextPuff = (NextPuff + 1) % 3;
	}
	for (int32 I = 0; I < 3; ++I)
	{
		UStaticMeshComponent* Puff = Puffs[I];
		PuffAge[I] += Dt;
		const float Age = PuffAge[I] / 1.5f;
		Puff->SetVisibility(Age < 1);
		if (Age >= 1) continue;
		const FVector Ahead = GetComponentQuat().GetForwardVector();
		Puff->AddWorldOffset((Ahead * FMath::Lerp(34.f, 6.f, Age) + Motion.Velocity * 0.35f * (1 - Age) + FVector(0, 0, 9)) * Dt);
		Puff->SetWorldRotation(FRotationMatrix::MakeFromZX(Eye - Puff->GetComponentLocation(), FVector::UpVector).Rotator());
		Puff->SetWorldScale3D(FVector(FMath::Lerp(0.07f, 0.34f, FMath::Sqrt(Age))));
		if (UMaterialInstanceDynamic* Mist = Cast<UMaterialInstanceDynamic>(Puff->GetMaterial(0)))
			Mist->SetScalarParameterValue(TEXT("Fade"), FMath::Min(1.f, Age * 7) * FMath::Square(1 - Age) * (bFirstPerson ? 0.35f : 1.f));
	}
}

void UAusterityBody::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	if (UAusterityBodyAnim* Anim = Cast<UAusterityBodyAnim>(GetAnimInstance()); Anim && TickType != LEVELTICK_ViewportsOnly)
	{
		Clock += Dt;
		FAusterityPoseInput In;
		In.Scale = BodyScale;
		In.bSimple = bCrowdDetail;
		In.Shift = FVector3f(Offset);
		Locomotion(Dt, In);
		Actions(Dt, In);
		Attention(Dt, In);
		Feet(Dt, In);
		Breathe(Dt, In);
		In.Hands[0] = Hands[0];
		In.Hands[1] = Hands[1];
		Anim->Next = MoveTemp(In);
		if (!bCrowdDetail && WasRecentlyRendered(0.2f)) Expression(Dt);
		Weather(Dt);
	}
	Super::TickComponent(Dt, TickType, ThisTickFunction);
}
