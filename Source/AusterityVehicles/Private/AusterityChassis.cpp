#include "AusterityChassis.h"

#include "AusterityVehicleWorld.h"
#include "Chaos/Convex.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Physics/PhysicsInterfaceCore.h"
#include "PhysicsEngine/BodySetup.h"
#include "austerity_sim.h"

UAusterityChassis::UAusterityChassis()
{
	SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SetCollisionObjectType(ECC_Vehicle);
	SetCollisionResponseToAllChannels(ECR_Block);
	SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	SetGenerateOverlapEvents(true);
	SetNotifyRigidBodyCollision(true);
	CanCharacterStepUpOn = ECB_No;
	SetCanEverAffectNavigation(false);
	BodyInstance.bSimulatePhysics = true;
	BodyInstance.bUseCCD = true;
	BodyInstance.LinearDamping = 0;
	BodyInstance.AngularDamping = 0;
}

void UAusterityChassis::Shape(const FAusterityCarModel& Model, TConstArrayView<TArray<FVector>> Hulls)
{
	if (!Setup)
	{
		Setup = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
		Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		Setup->bNeverNeedsCookedCollisionData = true;
		UPhysicalMaterial* Metal = NewObject<UPhysicalMaterial>(Setup, TEXT("PM_CarBody"), RF_Transient);
		// Painted steel slides along a wall. It does not grab it or bounce off.
		Metal->Friction = 0.22f;
		Metal->StaticFriction = 0.22f;
		Metal->Restitution = 0.06f;
		Metal->FrictionCombineMode = EFrictionCombineMode::Min;
		Metal->bOverrideFrictionCombineMode = true;
		Metal->RestitutionCombineMode = EFrictionCombineMode::Min;
		Metal->bOverrideRestitutionCombineMode = true;
		Setup->PhysMaterial = Metal;
	}
	Setup->InvalidatePhysicsData();
	Setup->AggGeom.EmptyElements();
	const FVector Size = Model.Size * 100;
	for (const TArray<FVector>& Hull : Hulls)
	{
		if (Hull.Num() < 4) continue;
		FKConvexElem& Elem = Setup->AggGeom.ConvexElems.AddDefaulted_GetRef();
		for (FVector Point : Hull)
		{
			// The bumpers sit higher than the sills, so the nose clears a kerb that the wheels will climb.
			if (Point.Z < 32 && FMath::Abs(Point.X) > 150)
			{
				Elem.VertexData.Add(FVector(FMath::Sign(Point.X) * 150, Point.Y, Point.Z));
				Point.Z = 32;
			}
			Elem.VertexData.Add(Point);
		}
		TArray<Chaos::FConvex::FVec3Type> Corners;
		for (const FVector& Point : Elem.VertexData) Corners.Emplace(Point);
		Elem.UpdateElemBox();
		Elem.SetConvexMeshObject(Chaos::FConvexPtr(new Chaos::FConvex(Corners, 0.f)));
	}
	if (Setup->AggGeom.ConvexElems.IsEmpty())
	{
		const double Clear = Model.bHeavy ? 42 : 21;
		const double Waist = Size.Z * (Model.bHeavy ? 0.42 : 0.62);
		auto Block = [this](double Length, double Width, double Bottom, double Top, double X)
		{
			FKBoxElem Elem(Length, Width, Top - Bottom);
			Elem.Center = FVector(X, 0, (Top + Bottom) / 2);
			Setup->AggGeom.BoxElems.Add(Elem);
		};
		Block(Size.X * 0.56, Size.Y * 0.96, Clear, Waist, 0);
		Block(Size.X * 0.985, Size.Y * 0.97, Clear + (Model.bHeavy ? 14 : 11), Waist * 0.97, 0);
		Block(Size.X * (Model.bHeavy ? 0.9 : 0.5), Size.Y * 0.8, Waist - 4, Size.Z, Model.bHeavy ? 0 : -Size.X * 0.03);
	}
	Setup->CreatePhysicsMeshes();
	Box = FBox(FVector(-Size.X / 2, -Size.Y / 2, 0), FVector(Size.X / 2, Size.Y / 2, Size.Z));

	const AusVehicleParams& P = *Model.Params;
	Mass = P.mass;
	Inertia = FVector(P.inertia_roll, P.inertia_pitch, P.inertia_yaw);
	Centre = FVector(P.com_x, P.com_y, P.com_z);
	UpdateBounds();
	if (IsPhysicsStateCreated()) RecreatePhysicsState();
}

UBodySetup* UAusterityChassis::GetBodySetup() { return Setup; }

FBoxSphereBounds UAusterityChassis::CalcBounds(const FTransform& LocalToWorld) const
{
	return FBoxSphereBounds(Box.TransformBy(LocalToWorld));
}

void UAusterityChassis::OnCreatePhysicsState()
{
	Super::OnCreatePhysicsState();
	if (!BodyInstance.IsValidBodyInstance()) return;
	BodyInstance.SetMassOverride(Mass, true);
	BodyInstance.UpdateMassProperties();
	// The boxes know nothing about engines and roof racks. Use the car's own numbers.
	FPhysicsCommand::ExecuteWrite(BodyInstance.GetPhysicsActor(), [this](const FPhysicsActorHandle& Actor)
	{
		FPhysicsInterface::SetMass_AssumesLocked(Actor, Mass);
		FPhysicsInterface::SetComLocalPose_AssumesLocked(Actor, FTransform(Centre * 100));
		FPhysicsInterface::SetMassSpaceInertiaTensor_AssumesLocked(Actor, Inertia * 10000);
	});
	BodyInstance.SetMaxAngularVelocityInRadians(30, false);
}
