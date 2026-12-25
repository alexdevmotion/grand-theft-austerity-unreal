#include "AusterityCrowd.h"

#include "AusterityAxes.h"
#include "AusterityBody.h"
#include "AusterityData.h"
#include "AusterityEvents.h"
#include "AusterityLog.h"
#include "AusterityPerson.h"
#include "AusterityPlayer.h"
#include "AusterityState.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AusterityCrowd)

static TAutoConsoleVariable<int32> CVarCrowd(TEXT("austerity.Crowd"), 72, TEXT("Passers-by kept round the camera."));

TArray<UAusterityCrowd::FStrip> UAusterityCrowd::Strips;
TArray<UAusterityCrowd::FSpot> UAusterityCrowd::Spots;
TArray<FBox> UAusterityCrowd::Overhangs;
bool UAusterityCrowd::bLoaded = false;

namespace
{
	FVector World3(double X, double Y, double Z) { return FVector(-Z, X, Y) * 100; }
	double Read(const TSharedPtr<FJsonObject>& O, const TCHAR* Name, double Else = 0)
	{
		double V = Else;
		if (O) O->TryGetNumberField(Name, V);
		return V;
	}
}

void UAusterityCrowd::Load()
{
	if (!bLoaded)
	{
		bLoaded = true;
		const TSharedPtr<FJsonObject> Roads = AusterityData::Load(TEXT("world/roads.json"));
		if (!Roads) return;
		TMap<FString, double> Walk;
		for (const auto& Class : Roads->GetObjectField(TEXT("classes"))->Values) Walk.Add(FString(*Class.Key), Read(Class.Value->AsObject(), TEXT("walk")));
		// Out of town there is a verge, but nobody strolls along it.
		for (const TCHAR* Empty : {TEXT("pass"), TEXT("track"), TEXT("causeway"), TEXT("ring")}) Walk.Add(Empty, 0);
		struct FNode { bool bBend; double Wide = 0; TArray<TPair<int32, bool>> Ends; };
		TMap<FString, FNode> Nodes;
		for (const TSharedPtr<FJsonValue>& V : Roads->GetArrayField(TEXT("nodes")))
			Nodes.Add(V->AsObject()->GetStringField(TEXT("id")), {V->AsObject()->GetStringField(TEXT("kind")) == TEXT("bend")});
		const TArray<TSharedPtr<FJsonValue>>& Edges = Roads->GetArrayField(TEXT("edges"));
		for (const TSharedPtr<FJsonValue>& V : Edges)
			for (const TCHAR* End : {TEXT("a"), TEXT("b")})
				if (FNode* Node = Nodes.Find(V->AsObject()->GetStringField(End)))
					Node->Wide = FMath::Max(Node->Wide, Walk.FindRef(V->AsObject()->GetStringField(TEXT("class"))));
		for (const TSharedPtr<FJsonValue>& V : Edges)
		{
			const TSharedPtr<FJsonObject> E = V->AsObject();
			const double Off = Walk.FindRef(E->GetStringField(TEXT("class")));
			if (Off <= 0) continue;
			TArray<FVector> Middle;
			for (const TSharedPtr<FJsonValue>& P : E->GetArrayField(TEXT("pts")))
			{
				const TArray<TSharedPtr<FJsonValue>>& Xyz = P->AsArray();
				Middle.Add(World3(Xyz[0]->AsNumber(), Xyz[1]->AsNumber() + 0.12, Xyz[2]->AsNumber()));
			}
			FNode* Ends[2] = {Nodes.Find(E->GetStringField(TEXT("a"))), Nodes.Find(E->GetStringField(TEXT("b")))};
			for (const double Side : {-1.0, 1.0})
			{
				FStrip Strip;
				double Total = 0;
				for (int32 I = 1; I < Middle.Num(); ++I) Total += FVector::Dist2D(Middle[I - 1], Middle[I]);
				const double Cut[2] = {Ends[0] && !Ends[0]->bBend ? Ends[0]->Wide * 100 : 0, Ends[1] && !Ends[1]->bBend ? Ends[1]->Wide * 100 : 0};
				double Run = 0;
				const auto Offset = [&](int32 I, const FVector& At) {
					const FVector Way = (Middle[FMath::Min(I + 1, Middle.Num() - 1)] - Middle[FMath::Max(I - 1, 0)]).GetSafeNormal2D();
					return At + FVector(-Way.Y, Way.X, 0) * Side * Off * 100;
				};
				for (int32 I = 1; I < Middle.Num(); ++I)
				{
					const double Length = FVector::Dist2D(Middle[I - 1], Middle[I]);
					// Points about every five metres, and both ends exactly at the corner.
					const int32 Parts = FMath::Max(1, FMath::RoundToInt(Length / 500));
					for (int32 K = I == 1 ? 0 : 1; K <= Parts; ++K)
					{
						const double At = Run + Length * K / Parts;
						if (At >= Cut[0] - 1 && At <= Total - Cut[1] + 1) Strip.Points.Add(Offset(I - 1, FMath::Lerp(Middle[I - 1], Middle[I], double(K) / Parts)));
					}
					Run += Length;
				}
				if (Strip.Points.Num() < 2) continue;
				const int32 Id = Strips.Add(MoveTemp(Strip));
				for (int32 End = 0; End < 2; ++End)
					if (Ends[End]) Ends[End]->Ends.Add({Id, End == 1});
			}
		}
		for (const auto& Entry : Nodes)
		{
			const FNode& Node = Entry.Value;
			for (const auto& A : Node.Ends)
				for (const auto& B : Node.Ends)
				{
					if (A.Key == B.Key) continue;
					const FVector From = A.Value ? Strips[A.Key].Points.Last() : Strips[A.Key].Points[0];
					const FVector To = B.Value ? Strips[B.Key].Points.Last() : Strips[B.Key].Points[0];
					const double Gap = FVector::Dist2D(From, To) / 100;
					if (Gap < 5.5) Strips[A.Key].Links[A.Value].Add({B.Key, B.Value, false});
					else if (Gap < Node.Wide * 2 + 2.5) Strips[A.Key].Links[A.Value].Add({B.Key, B.Value, true});
				}
		}
		for (int32 S = 0; S < Strips.Num(); ++S)
			for (int32 I = 0; I < Strips[S].Points.Num(); I += 2) Spots.Add({Strips[S].Points[I], S, I});

		if (const TSharedPtr<FJsonObject> Scene = AusterityData::Load(TEXT("world/scene.json")))
			for (const TSharedPtr<FJsonValue>& V : Scene->GetArrayField(TEXT("overhangs")))
			{
				const TArray<TSharedPtr<FJsonValue>>& B = V->AsArray();
				FBox Box(ForceInit);
				Box += World3(B[0]->AsNumber(), B[1]->AsNumber(), B[2]->AsNumber());
				Box += World3(B[3]->AsNumber(), B[4]->AsNumber(), B[5]->AsNumber());
				const FVector Size = Box.GetSize();
				if (Size.X > 90 && Size.Y > 90 && Size.X * Size.Y > 2.2e4 && Box.Min.Z > 205 && Box.Min.Z < 460) Overhangs.Add(Box);
			}
		UE_LOG(LogAusterity, Log, TEXT("Crowd: %d pavements, %d overhangs"), Strips.Num(), Overhangs.Num());
	}

	const auto Nearest = [](const FVector& At) {
		double Best = BIG_NUMBER;
		FVector Out = At;
		for (const FSpot& S : Spots)
			if (const double D = FVector::DistSquared2D(S.At, At); D < Best)
			{
				Best = D;
				Out = S.At;
			}
		return Out;
	};
	if (const TSharedPtr<FJsonObject> Transit = AusterityData::Load(TEXT("world/transit.json")))
		for (const TSharedPtr<FJsonValue>& V : Transit->GetArrayField(TEXT("buses")))
		{
			const TSharedPtr<FJsonObject> Board = V->AsObject()->GetObjectField(TEXT("boarding"));
			const FVector At = World3(Read(Board, TEXT("x")), Read(Board, TEXT("y")), Read(Board, TEXT("z")));
			const TSharedPtr<FJsonObject> Bay = V->AsObject()->GetObjectField(TEXT("bay"));
			Places.Add({EPlace::Stop, At, float((World3(Read(Bay, TEXT("x")), 0, Read(Bay, TEXT("z"))) - At).Rotation().Yaw), 5});
		}
	if (const TSharedPtr<FJsonObject> Anchors = AusterityData::Load(TEXT("world/anchors.json")))
		for (const TSharedPtr<FJsonValue>& V : Anchors->GetArrayField(TEXT("kiosks")))
		{
			const FVector At = World3(Read(V->AsObject(), TEXT("x")), Read(V->AsObject(), TEXT("y")), Read(V->AsObject(), TEXT("z")));
			const FVector Pavement = Nearest(At);
			Places.Add({EPlace::Queue, At + (Pavement - At).GetSafeNormal2D() * 175, float((At - Pavement).Rotation().Yaw), 4});
		}
	if (const TSharedPtr<FJsonObject> Props = AusterityData::Load(TEXT("world/props.json")))
		for (const TSharedPtr<FJsonValue>& V : Props->GetArrayField(TEXT("props")))
		{
			const TSharedPtr<FJsonObject> P = V->AsObject();
			if (P->GetStringField(TEXT("kind")) != TEXT("bench")) continue;
			const TArray<TSharedPtr<FJsonValue>>& Boxes = P->GetArrayField(TEXT("boxes"));
			if (Boxes.IsEmpty()) continue;
			const TArray<TSharedPtr<FJsonValue>>& B = Boxes[0]->AsArray();
			if (B.Num() < 7 || FMath::Abs(B[6]->AsNumber()) > 0.02) continue;
			const FVector At = World3(B[0]->AsNumber(), B[1]->AsNumber(), B[2]->AsNumber());
			const bool bAlongX = B[3]->AsNumber() > B[5]->AsNumber();
			// Sit facing the pavement.
			const FVector To = Nearest(At) - At;
			const FVector Way = bAlongX ? FVector(To.X >= 0 ? 1 : -1, 0, 0) : FVector(0, To.Y >= 0 ? 1 : -1, 0);
			Places.Add({EPlace::Bench, At + Way * 50, float(Way.Rotation().Yaw), 2});
		}
	if (const TSharedPtr<FJsonObject> Flats = AusterityData::Load(TEXT("people/balconies.json")))
		for (const TSharedPtr<FJsonValue>& V : Flats->GetArrayField(TEXT("balconies")))
		{
			const TArray<TSharedPtr<FJsonValue>>& B = V->AsArray();
			const FRotator Way(0, FMath::RadiansToDegrees(-B[3]->AsNumber()), 0);
			// Everybody has a corner of their own.
			const double Free = FMath::Max(0.0, B[4]->AsNumber() * 50 - 70);
			const double Aside = Free * (double(GetTypeHash(Places.Num() * 7919) % 200) / 100 - 1);
			Places.Add({EPlace::Balcony, World3(B[0]->AsNumber(), B[1]->AsNumber(), B[2]->AsNumber()) + Way.RotateVector(FVector(0, Aside, 0)), float(Way.Yaw), 1});
		}
	// Here and there two neighbours stop for a chat, and somebody sweeps the pavement.
	for (int32 I = 0; I < Spots.Num(); ++I)
		if (GetTypeHash(I * 6007) % 45 == 0) Places.Add({EPlace::Sweep, Spots[I].At, float(GetTypeHash(I * 31) % 360), 1});
		else if (GetTypeHash(I * 7919) % 9 == 0)
		{
			const FVector Way = (Strips[Spots[I].Strip].Points[FMath::Min(Spots[I].Index + 1, Strips[Spots[I].Strip].Points.Num() - 1)] - Spots[I].At).GetSafeNormal2D();
			Places.Add({EPlace::Chat, Spots[I].At + FVector(-Way.Y, Way.X, 0) * 110 * (GetTypeHash(I) & 1 ? 1 : -1), float(GetTypeHash(I * 31) % 360), 2});
		}
}

void UAusterityCrowd::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	Load();
	if (UAusterityEvents* Events = UAusterityEvents::Get(&World))
		for (const TCHAR* Name : {TEXT("action"), TEXT("impact"), TEXT("break"), TEXT("vehicle.siren")}) Events->On(Name).AddUObject(this, &UAusterityCrowd::Heard);
}

void UAusterityCrowd::Deinitialize()
{
	if (UAusterityEvents* Events = UAusterityEvents::Get(GetWorld()))
		for (const TCHAR* Name : {TEXT("action"), TEXT("impact"), TEXT("break"), TEXT("vehicle.siren")}) Events->On(Name).RemoveAll(this);
	Super::Deinitialize();
}

void UAusterityCrowd::Join(AAusterityPerson* Person) { People.AddUnique(Person); }

void UAusterityCrowd::Heard(const FAusterityEvent& Event)
{
	FVector At = Event.Location;
	if (At.IsZero() && Event.Source) At = Event.Source->GetActorLocation();
	if (Event.Name == TEXT("vehicle.siren"))
	{
		if (Event.Value > 0)
		{
			Siren = At;
			SirenLeft = 6;
		}
		return;
	}
	// People came to the ring to watch.
	if (const AActor* Rival = Event.Target.Get(); Rival && Rival->ActorHasTag(TEXT("Sparring"))) return;
	float Loud = 0;
	if (Event.Name == TEXT("action"))
	{
		static const TMap<FName, float> Noise = {{TEXT("punch"), 12}, {TEXT("heavy"), 15}, {TEXT("ironHit"), 16}, {TEXT("pulse"), 24}, {TEXT("scatter"), 32}, {TEXT("arc"), 26},
			{TEXT("flareFire"), 14}, {TEXT("patrolFire"), 42}, {TEXT("scuffle"), 9}};
		Loud = Noise.FindRef(Event.Id);
	}
	else if (Event.Name == TEXT("impact")) Loud = Event.Id == TEXT("person") ? 26 : Event.Value > 5 ? FMath::Min(32.0, Event.Value * 2.2) : 0;
	else Loud = Event.Value > 6 ? 18 : 0;
	if (Loud <= 0) return;
	for (const TWeakObjectPtr<AAusterityPerson>& P : People)
		if (P.IsValid() && P.Get() != Event.Source)
		{
			const float Range = FVector::Dist(P->GetActorLocation(), At) / 100;
			if (Range < Loud) P->Alarm(At, Range < Loud * 0.62f ? 1 : 0.3f);
		}
}

// ---- Where everybody is ----

FVector UAusterityCrowd::Along(const FWalker& W) const
{
	const FStrip& S = Strips[W.Strip];
	const int32 I = FMath::Clamp(W.Index, 0, S.Points.Num() - 1);
	const FVector Way = (S.Points[FMath::Min(I + 1, S.Points.Num() - 1)] - S.Points[FMath::Max(I - 1, 0)]).GetSafeNormal2D();
	return S.Points[I] + FVector(-Way.Y, Way.X, 0) * W.Aside;
}

void UAusterityCrowd::Leave(FWalker& W)
{
	if (W.Place == INDEX_NONE) return;
	--Places[W.Place].Taken;
	if (Places[W.Place].Kind == EPlace::Balcony) --Watching;
	W.Place = INDEX_NONE;
}

bool UAusterityCrowd::Put(FWalker& W, const FVector& Eye, const FVector& View, bool bAnywhere)
{
	AAusterityPerson* Who = W.Who.Get();
	if (!Who || Spots.IsEmpty()) return false;
	const auto Suits = [&](const FVector& At) {
		const FVector To = At - Eye;
		const double Range = To.Size2D();
		if (Range > 10500 || Range < 700) return false;
		if (bAnywhere) return true;
		return Range > 5200 || (Range > 1600 && (To.GetSafeNormal() | View) < 0.35);
	};
	Leave(W);
	W.bCrossing = W.bWaiting = W.bSheltering = false;
	W.Wait = 0;
	W.Aside = FMath::FRandRange(-95.f, 95.f);

	const auto Stand = [&](const FVector& At, float Yaw) {
		Who->SetActorLocationAndRotation(At + FVector(0, 0, 91), FRotator(0, Yaw, 0), false, nullptr, ETeleportType::TeleportPhysics);
		Who->Path.Reset();
	};
	if (FMath::FRand() < 0.42f)
	{
		// Somewhere to be instead of somewhere to go.
		const UAusterityState* State = UAusterityState::Get(GetWorld());
		const bool bAbove = Watching < 9 && FMath::FRand() < 0.35f && !(State && State->Rain > 0.3f);
		TArray<int32, TInlineAllocator<32>> Free;
		for (int32 I = 0; I < Places.Num(); ++I)
			if (Places[I].Taken < Places[I].Slots && (Places[I].Kind == EPlace::Balcony) == bAbove && Suits(Places[I].At)) Free.Add(I);
		if (Free.Num())
		{
			// A half-taken place first, so chats have two sides.
			const int32* Half = Free.FindByPredicate([&](int32 I) { return Places[I].Taken > 0; });
			W.Place = Half ? *Half : Free[FMath::RandRange(0, Free.Num() - 1)];
			FPlace& P = Places[W.Place];
			const int32 Slot = P.Taken++;
			const FVector Ahead = FRotator(0, P.Yaw, 0).Vector(), Right(-Ahead.Y, Ahead.X, 0);
			const float Long = FMath::FRandRange(25.f, 90.f);
			switch (P.Kind)
			{
			case EPlace::Stop:
				Stand(P.At + Right * (Slot - 2) * 92 - Ahead * FMath::FRandRange(10.f, 70.f), P.Yaw + FMath::FRandRange(-35.f, 35.f));
				Who->SetDuty(EAusterityDuty::Wait, P.Yaw + FMath::FRandRange(-35.f, 35.f), Long);
				break;
			case EPlace::Queue:
				Stand(P.At - Ahead * Slot * 78 + Right * FMath::FRandRange(-9.f, 9.f), P.Yaw);
				Who->SetDuty(Slot ? EAusterityDuty::Wait : EAusterityDuty::Shop, P.Yaw, Long);
				break;
			case EPlace::Bench:
				Stand(P.At + Right * (Slot ? 44 : -44), P.Yaw);
				Who->SetDuty(EAusterityDuty::Sit, P.Yaw, Long * 2);
				break;
			case EPlace::Sweep:
				Stand(P.At, P.Yaw);
				Who->SetDuty(EAusterityDuty::Sweep, P.Yaw, Long * 2);
				break;
			case EPlace::Balcony:
				++Watching;
				Who->SetDuty(EAusterityDuty::Watch, P.Yaw);
				Stand(P.At, P.Yaw);
				break;
			case EPlace::Chat:
			{
				const float Yaw = P.Yaw + (Slot ? 180 : 0);
				Stand(P.At - FRotator(0, Yaw, 0).Vector() * 52, Yaw);
				Who->SetDuty(EAusterityDuty::Wait, Yaw, Long);
				Who->Body()->SetBase(Slot ? TEXT("talk_calm") : TEXT("talk"), 0.3f);
				Who->Body()->Speak(Slot ? 0 : Long);
				break;
			}
			}
			W.Strip = INDEX_NONE;
			return true;
		}
	}
	for (int32 Try = 0; Try < 260; ++Try)
	{
		const FSpot& S = Spots[FMath::RandRange(0, Spots.Num() - 1)];
		if (!Suits(S.At)) continue;
		W.Strip = S.Strip;
		W.Index = S.Index;
		W.bForward = FMath::RandBool();
		const FVector At = Along(W);
		Stand(At, 0);
		Who->SetDuty(EAusterityDuty::Stroll, 0);
		Arrive(W);
		if (Who->Path) Who->SetActorRotation(FRotator(0, (*Who->Path - At).Rotation().Yaw, 0));
		return true;
	}
	return false;
}

void UAusterityCrowd::Spread(const FVector& Eye, const FVector& View, bool bAnywhere)
{
	const UAusterityState* State = UAusterityState::Get(GetWorld());
	const float Hour = State ? State->Clock : 12;
	const float Awake = Hour < 5 ? 0.22f : Hour < 7 ? 0.6f : Hour > 22.5f ? 0.4f : 1;
	const int32 Goal = FMath::Max(0, int32(CVarCrowd.GetValueOnGameThread() * Awake));
	// Test yards and galleries have no pavements, even where Romania would have one.
	if (Spots.IsEmpty() || !GetWorld()->GetMapName().Contains(TEXT("Romania"))) return;
	// Out in the country there is no pavement within reach and nobody on it.
	const bool bTown = Spots.ContainsByPredicate([&](const FSpot& S) { return FVector::DistSquared2D(S.At, Eye) < FMath::Square(9000.0); });
	TArray<FName> Faces;
	for (const FAusterityCastMember& M : FAusterityCastMember::All())
		if (M.bCrowd) Faces.Add(M.Id);
	if (Faces.IsEmpty()) return;
	for (int32 New = 0; Pool.Num() < Goal && bTown && New < (bAnywhere ? 400 : 3); ++New)
	{
		const FTransform At(FVector(Eye.X, Eye.Y, Eye.Z + 20000));
		AAusterityPerson* Who = GetWorld()->SpawnActorDeferred<AAusterityPerson>(AAusterityPerson::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Who) return;
		Who->Person = Faces[Pool.Num() % Faces.Num()];
		Who->bPasserBy = true;
		Who->FinishSpawning(At);
		// Always a string bag along, in case something turns up in the shops.
		if (Pool.Num() % 4 == 1) Who->Hold(TEXT("Bag"));
		FWalker& W = Pool.AddDefaulted_GetRef();
		W.Who = Who;
		if (!Put(W, Eye, View, bAnywhere))
		{
			Who->Destroy();
			Pool.Pop();
			break;
		}
	}
	int32 Moves = 0;
	for (int32 I = Pool.Num() - 1; I >= 0; --I)
	{
		AAusterityPerson* Who = Pool[I].Who.Get();
		if (!Who)
		{
			Leave(Pool[I]);
			Pool.RemoveAtSwap(I);
			continue;
		}
		const FVector To = Who->GetActorLocation() - Eye;
		const double Range = To.Size2D();
		const bool bUnseen = Range > 6000 || (Range > 2500 && (To.GetSafeNormal() | View) < 0.2);
		if (!bUnseen) continue;
		if (Pool.Num() > Goal || !bTown)
		{
			Who->Destroy();
			continue;
		}
		if ((Range > 12000 || (Who->IsDown() && Range > 6000)) && Moves < (bAnywhere ? 400 : 6))
		{
			++Moves;
			if (Who->IsDown())
			{
				// Somebody fetched them. Send a fresh passer-by instead.
				Who->Destroy();
				continue;
			}
			Put(Pool[I], Eye, View, bAnywhere);
		}
	}
}

// ---- Walking about ----

bool UAusterityCrowd::IsRoadClear(const FVector& From, const FVector& To) const
{
	const FVector Middle = (From + To) / 2;
	for (const FCar& Car : Cars)
	{
		if (!Car.Actor.IsValid()) continue;
		const FVector Off = Middle - Car.Last;
		const double Range = Off.Size2D() / 100, Speed = Car.Velocity.Size2D();
		if (Range > 60) continue;
		if (Speed < 0.6)
		{
			if (Range < 4) return false;
			continue;
		}
		// Coming this way and here before we are across.
		const double Closing = (Car.Velocity | Off.GetSafeNormal2D());
		if (Closing > 0.6 && Range / Closing < 6.5) return false;
		if (Range < 9) return false;
	}
	return true;
}

void UAusterityCrowd::Arrive(FWalker& W)
{
	AAusterityPerson* Who = W.Who.Get();
	if (W.Strip == INDEX_NONE || !Who) return;
	const FStrip& S = Strips[W.Strip];
	const int32 Next = W.Index + (W.bForward ? 1 : -1);
	if (S.Points.IsValidIndex(Next))
	{
		W.Index = Next;
		Who->Path = Along(W);
		return;
	}
	// The corner. Mostly carry on, sometimes cross, seldom turn back.
	const TArray<FLink>& Links = S.Links[W.bForward ? 1 : 0];
	if (Links.IsEmpty())
	{
		W.bForward = !W.bForward;
		Who->Path = Along(W);
		return;
	}
	TArray<int32, TInlineAllocator<8>> Corners, Crossings;
	for (int32 I = 0; I < Links.Num(); ++I) (Links[I].bCrossing ? Crossings : Corners).Add(I);
	const bool bCross = Crossings.Num() && (Corners.IsEmpty() || FMath::FRand() < 0.42f);
	const FLink& Link = Links[bCross ? Crossings[FMath::RandRange(0, Crossings.Num() - 1)] : Corners[FMath::RandRange(0, Corners.Num() - 1)]];
	const FStrip& To = Strips[Link.Strip];
	const FVector Point = Link.bAtEnd ? To.Points.Last() : To.Points[0];
	if (bCross)
	{
		W.bWaiting = true;
		W.Wait = FMath::FRandRange(0.4f, 1.6f);
		W.CrossTo = Point;
		W.Next = Link;
		Who->Path.Reset();
		return;
	}
	W.Strip = Link.Strip;
	W.bForward = !Link.bAtEnd;
	W.Index = Link.bAtEnd ? To.Points.Num() - 1 : 0;
	Who->Path = Along(W);
}

void UAusterityCrowd::Turn(AAusterityPerson* Person)
{
	FWalker* W = Pool.FindByPredicate([Person](const FWalker& X) { return X.Who == Person; });
	if (!W || W->Strip == INDEX_NONE || W->bCrossing) return;
	W->bForward = !W->bForward;
	W->Aside = FMath::FRandRange(-95.f, 95.f);
	Arrive(*W);
}

void UAusterityCrowd::Guide(FWalker& W, float Dt)
{
	AAusterityPerson* Who = W.Who.Get();
	if (!Who || Who->IsDown()) return;
	if (W.Place != INDEX_NONE && Places[W.Place].Kind == EPlace::Balcony)
	{
		// Back indoors. The pool sends somebody else.
		if (Who->Duty != EAusterityDuty::Watch) Who->Destroy();
		return;
	}
	const FVector Here = Who->GetActorLocation();
	const UAusterityState* State = UAusterityState::Get(GetWorld());
	const float Rain = State ? State->Rain : 0;
	Who->bHurry = Rain > 0.25f || W.bCrossing;

	if (Who->Duty != EAusterityDuty::Stroll)
	{
		if (W.bSheltering && Rain < 0.15f && FMath::FRand() < Dt * 0.2f)
		{
			W.bSheltering = false;
			Who->SetDuty(EAusterityDuty::Stroll, 0);
		}
		return;
	}
	Leave(W);
	if (W.Strip == INDEX_NONE)
	{
		// Done sitting or waiting. Join the nearest pavement.
		double Best = BIG_NUMBER;
		for (const FSpot& S : Spots)
			if (const double D = FVector::DistSquared2D(S.At, Here); D < Best)
			{
				Best = D;
				W.Strip = S.Strip;
				W.Index = S.Index;
			}
		W.bForward = FMath::RandBool();
		if (W.Strip != INDEX_NONE) Who->Path = Along(W);
		return;
	}
	if (W.bWaiting)
	{
		W.Wait -= Dt;
		// Sirens go first.
		const bool bSiren = SirenLeft > 0 && FVector::DistSquared2D(Siren, Here) < FMath::Square(8000.0);
		if (Who->IsAfraid() || (W.Wait <= 0 && !bSiren && IsRoadClear(Here, W.CrossTo)))
		{
			W.bWaiting = false;
			W.bCrossing = true;
			Who->Path = W.CrossTo;
		}
		return;
	}
	if (W.bSheltering)
	{
		// On the way to a roof.
		if (!Who->Path || FVector::DistSquared2D(*Who->Path, Here) < 45 * 45)
		{
			Who->SetDuty(EAusterityDuty::Shelter, (Along(W) - Here).Rotation().Yaw);
			Who->Path.Reset();
		}
		return;
	}
	if (Rain > 0.35f && !W.bCrossing && FMath::FRand() < Dt * 0.12f)
	{
		double Best = FMath::Square(2600.0);
		const FBox* Roof = nullptr;
		for (const FBox& Box : Overhangs)
			if (const double D = Box.ComputeSquaredDistanceToPoint(FVector(Here.X, Here.Y, Box.Min.Z)); D < Best && FMath::Abs(Box.Min.Z - Here.Z) < 460)
			{
				Best = D;
				Roof = &Box;
			}
		if (Roof)
		{
			W.bSheltering = true;
			const FVector In = Roof->GetClosestPointTo(FVector(Here.X, Here.Y, Roof->Min.Z));
			const FVector Deeper = In + (Roof->GetCenter() - In).GetClampedToMaxSize2D(70) + FVector(FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(-60.f, 60.f), 0);
			Who->Path = FVector(Deeper.X, Deeper.Y, Here.Z);
			return;
		}
	}
	if (!Who->Path)
	{
		Who->Path = Along(W);
		return;
	}
	if (FVector::DistSquared2D(*Who->Path, Here) > FMath::Square(W.bCrossing ? 60.0 : 85.0)) return;
	if (W.bCrossing)
	{
		W.bCrossing = false;
		W.Strip = W.Next.Strip;
		W.bForward = !W.Next.bAtEnd;
		W.Index = W.Next.bAtEnd ? Strips[W.Strip].Points.Num() - 1 : 0;
		Who->Path = Along(W);
		return;
	}
	Arrive(W);
}

// ---- Cars and elbows ----

void UAusterityCrowd::Watch(float Dt)
{
	if ((NextCars -= Dt) <= 0)
	{
		NextCars = 0.35f;
		for (TActorIterator<APawn> It(GetWorld()); It; ++It)
		{
			if (!Cast<IAusterityVehicle>(*It) || Cars.ContainsByPredicate([&](const FCar& C) { return C.Actor == *It; })) continue;
			FCar& Car = Cars.AddDefaulted_GetRef();
			Car.Actor = *It;
			Car.Last = It->GetActorLocation();
			const FVector Size = It->CalculateComponentsBoundingBoxInLocalSpace(false).GetExtent() / 100;
			if (Size.X > 0.8 && Size.X < 12) Car.Half = FVector2D(Size.X, FMath::Clamp(Size.Y, 0.6, 1.4));
		}
		Cars.RemoveAllSwap([](const FCar& C) { return !C.Actor.IsValid(); });
	}
	const APlayerController* Control = GetWorld()->GetFirstPlayerController();
	AAusterityPlayer* Player = Control ? Cast<AAusterityPlayer>(Control->GetPawn()) : nullptr;
	for (FCar& Car : Cars)
	{
		AActor* Actor = Car.Actor.Get();
		if (!Actor) continue;
		const FVector At = Actor->GetActorLocation();
		const FVector Moved = (At - Car.Last) / FMath::Max(Dt, 0.001f) / 100;
		Car.Last = At;
		// A respawn is not a speed.
		Car.Velocity = Moved.SizeSquared() > 90 * 90 ? FVector::ZeroVector : FMath::Lerp(Car.Velocity, Moved, 0.6);
		const double Speed = Car.Velocity.Size2D();
		if (Speed < 1.8) continue;
		const FVector Way = Car.Velocity.GetSafeNormal2D(), Ahead = Actor->GetActorForwardVector(), Right = Actor->GetActorRightVector();
		const auto Inside = [&](const FVector& Who) {
			const FVector Off = (Who - At) / 100;
			return FMath::Abs(Off | Ahead) < Car.Half.X + 0.22 && FMath::Abs(Off | Right) < Car.Half.Y + 0.2 && FMath::Abs(Off.Z) < 2.2 && (Off | Way) > -0.3;
		};
		for (const TWeakObjectPtr<AAusterityPerson>& P : People)
		{
			AAusterityPerson* Who = P.Get();
			if (!Who || Who->IsDown() || Who->IsRiding()) continue;
			const FVector Off = (Who->GetActorLocation() - At) / 100;
			if (Off.SizeSquared2D() > FMath::Square(Speed * 1.1 + 6)) continue;
			if (Inside(Who->GetActorLocation()))
			{
				if (Speed > 2.6) Who->Bowled(Car.Velocity, Actor);
				continue;
			}
			const double Along = Off | Way, Aside = Off | FVector(-Way.Y, Way.X, 0);
			// Six in ten see it in time. A slow car gives everybody time.
			if (Along > 0 && Along < Car.Half.X + Speed * 0.75 && FMath::Abs(Aside) < Car.Half.Y + 0.45 && FMath::FRand() < (Speed < 7 ? 0.5f : 0.09f))
				Who->Sidestep(FVector(-Way.Y, Way.X, 0) * (Aside >= 0 ? 5.2 : -5.2));
		}
		if (Player && !Player->IsBoarding() && Speed > 3.4 && Inside(Player->GetActorLocation())) Player->Bowled(Car.Velocity, Actor);
	}
}

void UAusterityCrowd::Drivers(const FVector& Eye)
{
	constexpr double Near = 5500, Far = 8000;
	constexpr int32 Most = 14;
	int32 Seated = 0;
	TArray<TPair<double, FCar*>> Empty;
	for (FCar& Car : Cars)
	{
		AActor* Actor = Car.Actor.Get();
		const IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Actor);
		if (!Vehicle) continue;
		const EAusterityDriver Who = Vehicle->VehicleStatus().Driver;
		const bool bDriven = Who == EAusterityDriver::Civilian || Who == EAusterityDriver::Militia;
		const double Range = FVector::DistSquared(Actor->GetActorLocation(), Eye);
		if (AAusterityPerson* Driver = Car.Driver.Get())
		{
			FAusterityBoardingPose Pose;
			if (!Driver->IsRiding())
			{
				// Pulled out. From now on a pedestrian with a grievance.
				FWalker& W = Pool.AddDefaulted_GetRef();
				W.Who = Driver;
				Car.Driver.Reset();
			}
			else if (Range > Far * Far || (!bDriven && !Vehicle->BoardingPose(Driver, Pose)))
			{
				Driver->Destroy();
				Car.Driver.Reset();
			}
			else ++Seated;
		}
		else if (bDriven && Range < Near * Near) Empty.Add({Range, &Car});
	}
	Empty.Sort([](const TPair<double, FCar*>& A, const TPair<double, FCar*>& B) { return A.Key < B.Key; });
	TArray<FName> Faces;
	for (const FAusterityCastMember& M : FAusterityCastMember::All())
		if (M.bCrowd) Faces.Add(M.Id);
	if (Faces.IsEmpty()) return;
	for (const TPair<double, FCar*>& Next : Empty)
	{
		if (Seated++ >= Most) return;
		AActor* Actor = Next.Value->Actor.Get();
		IAusterityVehicle* Vehicle = Cast<IAusterityVehicle>(Actor);
		const EAusterityDriver Kind = Vehicle->VehicleStatus().Driver;
		const FTransform Hips = Vehicle->Seat(-1);
		const FTransform Where(Hips.GetRotation(), Hips.GetLocation() - Hips.GetRotation().GetUpVector() * 52);
		AAusterityPerson* Who = GetWorld()->SpawnActorDeferred<AAusterityPerson>(AAusterityPerson::StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Who) return;
		Who->Person = Kind == EAusterityDriver::Militia ? FName(TEXT("militia")) : Faces[Actor->GetUniqueID() % Faces.Num()];
		Who->bPasserBy = true;
		Who->FinishSpawning(Where);
		Vehicle->SetDriver(Kind, Who);
		Who->BoardingEnded(Actor, EAusterityBoardingEnd::Seated, Where);
		Next.Value->Driver = Who;
	}
}

void UAusterityCrowd::Part()
{
	People.RemoveAllSwap([](const TWeakObjectPtr<AAusterityPerson>& P) { return !P.IsValid(); });
	const APlayerController* Control = GetWorld()->GetFirstPlayerController();
	const APawn* Player = Control ? Control->GetPawn() : nullptr;
	const AAusterityPlayer* OnFoot = Cast<AAusterityPlayer>(Player);
	for (const TWeakObjectPtr<AAusterityPerson>& P : People) P->Avoid = FVector::ZeroVector;
	const auto Settled = [](const AAusterityPerson* P) { return P->Duty == EAusterityDuty::Sit || P->Duty == EAusterityDuty::Watch; };
	for (int32 I = 0; I < People.Num(); ++I)
	{
		AAusterityPerson* A = People[I].Get();
		if (A->IsDown() || A->IsRiding()) continue;
		const FVector Here = A->GetActorLocation();
		for (int32 J = I + 1; J < People.Num(); ++J)
		{
			AAusterityPerson* B = People[J].Get();
			const FVector Off = B->GetActorLocation() - Here;
			const double Range = Off.SizeSquared2D();
			if (Range > 170 * 170 || B->IsDown() || B->IsRiding() || FMath::Abs(Off.Z) > 120) continue;
			const double Gap = FMath::Max(1.0, FMath::Sqrt(Range));
			const FVector Way = Off.GetSafeNormal2D();
			const double Press = Gap < 82 ? (82 - Gap) / 82 * 2.4 : 0;
			// Two people walking at each other both keep right.
			const FVector Speed = (A->GetVelocity() - B->GetVelocity()) / 100;
			const double Meet = Speed | Way;
			const FVector Keep = Meet > 0.8 ? FVector(-Way.Y, Way.X, 0) * 0.75 * (1 - Gap / 170) : FVector::ZeroVector;
			if (!Settled(A)) A->Avoid += -Way * Press + Keep;
			if (!Settled(B)) B->Avoid += Way * Press - Keep;
		}
		if (OnFoot && !OnFoot->IsBoarding())
		{
			const FVector Off = Player->GetActorLocation() - Here;
			const double Gap = FMath::Max(1.0, Off.Size2D());
			if (Gap < 95 && FMath::Abs(Off.Z) < 120 && !Settled(A) && !A->IsOfficer()) A->Avoid += -Off.GetSafeNormal2D() * (95 - Gap) / 95 * 2.6;
		}
	}
}

void UAusterityCrowd::Tick(float Dt)
{
	Super::Tick(Dt);
	UWorld* World = GetWorld();
	const APlayerController* Control = World ? World->GetFirstPlayerController() : nullptr;
	if (!Control || !Control->PlayerCameraManager || World->IsPaused()) return;
	Clock += Dt;
	SirenLeft -= Dt;
	const FVector Eye = Control->PlayerCameraManager->GetCameraLocation(), View = Control->PlayerCameraManager->GetCameraRotation().Vector();
	// After a load or a lift ride the street fills up at once instead of one by one.
	const bool bJump = bFirst || FVector::DistSquared2D(Eye, LastEye) > FMath::Square(9000.0);
	if (Clock > 0.6f && ((NextSpread -= Dt) <= 0 || bJump))
	{
		NextSpread = 0.3f;
		Spread(Eye, View, bJump);
		bFirst = false;
		LastEye = Eye;
	}
	for (FWalker& W : Pool) Guide(W, Dt);
	Watch(Dt);
	if ((NextDrivers -= Dt) <= 0)
	{
		NextDrivers = 0.25f;
		Drivers(Eye);
	}
	Part();
	for (const FWalker& W : Pool)
		if (AAusterityPerson* Who = W.Who.Get())
		{
			const double Range = FVector::Dist(Who->GetActorLocation(), Eye);
			const float Interval = Range > 7000 ? 0.1f : Range > 3500 ? 0.045f : 0;
			if (Who->GetActorTickInterval() != Interval)
			{
				Who->SetActorTickInterval(Interval);
				Who->Body()->SetComponentTickInterval(Interval);
			}
		}
}
