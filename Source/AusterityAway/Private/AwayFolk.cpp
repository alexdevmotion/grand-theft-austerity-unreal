#include "AwayFolk.h"

#include "AusterityEvents.h"
#include "AwayKit.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"

void FAwayFolk::Tick(const FVector& Eye, double Clock)
{
	AActor* Home = Owner.Get();
	if (!Home) return;
	if (Clock >= Look)
	{
		Look = Clock + 0.15;
		int32 Here = 0, Nearest = INDEX_NONE, Farthest = INDEX_NONE;
		double Near = FMath::Square(Reach), Far = 0;
		for (int32 I = 0; I < Everybody.Num(); I++)
		{
			FOne& One = Everybody[I];
			const double Off = FVector::DistSquared2D(One.At, Eye);
			const bool bWanted = !One.When || One.When();
			if (AActor* Somebody = One.Body.Get())
			{
				if (!bWanted || Off > FMath::Square(Reach * 1.25)) Somebody->Destroy();
				else
				{
					Here++;
					if (Off > Far) { Far = Off; Farthest = I; }
				}
			}
			else if (bWanted && Off < Near) { Near = Off; Nearest = I; }
		}
		// With the beach full, the one farthest off makes room for somebody clearly nearer.
		if (Nearest != INDEX_NONE && Here >= Most && Far > Near * 1.7)
		{
			if (AActor* Somebody = Everybody[Farthest].Body.Get()) Somebody->Destroy();
			Here--;
		}
		if (Nearest != INDEX_NONE && Here < Most)
		{
			FOne& One = Everybody[Nearest];
			One.Body = AwayKit::Person(Home->GetWorld(), One.Who, One.Duty, One.At, One.Yaw, One.bLying);
			One.Next = Clock + FMath::FRandRange(0.5f, 1.f) * One.Every;
			// Nobody walks into a man who is lying down as if he stood there.
			if (UCapsuleComponent* Shape = One.Body.IsValid() && One.bLying ? Cast<UCapsuleComponent>(One.Body->GetRootComponent()) : nullptr) Shape->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		}
	}
	for (FOne& One : Everybody)
	{
		AActor* Somebody = One.Body.Get();
		if (!Somebody) continue;
		IAusterityPerson* Person = Cast<IAusterityPerson>(Somebody);
		if (Person && Person->IsDown()) continue;
		if (One.bLying)
		{
			// The middle of a person is 90 cm up. His back is on the towel and his feet are where he looks.
			if (USkeletalMeshComponent* Figure = AwayKit::Seen(*Somebody)) Figure->SetRelativeLocationAndRotation(FVector(84, 0, -78), FRotator(90, 0, 0));
		}
		else if (Person && !One.Gestures.IsEmpty() && Clock >= One.Next)
		{
			const float Long = FMath::Min(One.Every, 3.2f);
			One.Next = Clock + One.Every * FMath::FRandRange(0.8f, 1.35f);
			Person->PlayGesture(One.Gestures[FMath::RandRange(0, One.Gestures.Num() - 1)], Long);
		}
	}
}

void FAwayFolk::Clear()
{
	for (FOne& One : Everybody)
		if (AActor* Somebody = One.Body.Get()) Somebody->Destroy();
}
