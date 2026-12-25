#include "AusterityCarMeshes.h"

#include "AusterityAxes.h"
#include "AusterityData.h"

namespace
{
	using FObject = TSharedPtr<FJsonObject>;

	FVector Vector(const FObject& From, const TCHAR* Field, const FVector& Default = FVector::ZeroVector)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!From || !From->TryGetArrayField(Field, List) || List->Num() != 3) return Default;
		return FVector((*List)[0]->AsNumber(), (*List)[1]->AsNumber(), (*List)[2]->AsNumber());
	}
	FVector Place(const FObject& From, const TCHAR* Field) { return AusterityAxes::FromRef(Vector(From, Field)); }
	FVector Way(const FObject& From, const TCHAR* Field, const FVector& Default)
	{
		return AusterityAxes::FromRef(Vector(From, Field, Default)).GetSafeNormal();
	}
	double Number(const FObject& From, const TCHAR* Field, double Default = 0)
	{
		double Value = Default;
		if (From) From->TryGetNumberField(Field, Value);
		return Value;
	}
	FString Text(const FObject& From, const TCHAR* Field)
	{
		FString Value;
		if (From) From->TryGetStringField(Field, Value);
		return Value;
	}
	FObject Child(const FObject& From, const TCHAR* Field)
	{
		const FObject* Found = nullptr;
		return From && From->TryGetObjectField(Field, Found) ? *Found : nullptr;
	}
	template <typename F>
	void Each(const FObject& From, const TCHAR* Field, F&& Use)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!From || !From->TryGetArrayField(Field, List)) return;
		for (const TSharedPtr<FJsonValue>& Value : *List)
			if (const FObject* Item = nullptr; Value->TryGetObject(Item)) Use(*Item);
	}
	FBox Bounds(const FObject& From)
	{
		FBox Box(ForceInit);
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!From->TryGetArrayField(TEXT("bounds"), List)) return Box;
		for (const TSharedPtr<FJsonValue>& Corner : *List)
		{
			const TArray<TSharedPtr<FJsonValue>>& P = Corner->AsArray();
			if (P.Num() == 3) Box += AusterityAxes::FromRef(P[0]->AsNumber(), P[1]->AsNumber(), P[2]->AsNumber());
		}
		return Box;
	}
	FAusterityCarMeshes::FTurn Turn(const FObject& From, const TCHAR* Angle)
	{
		FAusterityCarMeshes::FTurn Out;
		if (!From) return Out;
		Out.Part = FName(Text(From, TEXT("part")));
		Out.Axis = Way(From, TEXT("axis"), FVector(0, 0, 1));
		// Right-handed in the file, left-handed here.
		Out.Sweep = -Number(From, Angle);
		Out.Max = Number(From, TEXT("max"), 1);
		return Out;
	}

	TArray<FAusterityCarMeshes> LoadAll()
	{
		TArray<FAusterityCarMeshes> Cars;
		if (!FPaths::FileExists(AusterityData::Path(TEXT("vehicles/meshes.json")))) return Cars;
		const FObject Root = AusterityData::Load(TEXT("vehicles/meshes.json"));
		const FObject List = Child(Root, TEXT("cars"));
		if (!List) return Cars;
		for (const auto& Pair : List->Values)
		{
			const FObject* Found = nullptr;
			if (!Pair.Value->TryGetObject(Found)) continue;
			const FObject& Car = *Found;
			FAusterityCarMeshes& Out = Cars.AddDefaulted_GetRef();
			Out.Slug = FString(Pair.Key);
			Out.Folder = Text(Car, TEXT("folder"));
			Out.Edition = Text(Car, TEXT("edition"));
			Out.Style = int32(Number(Car, TEXT("style")));
			if (const FObject Size = Child(Car, TEXT("size")))
				Out.Size = FVector(Number(Size, TEXT("d"), 4.34), Number(Size, TEXT("w"), 1.64), Number(Size, TEXT("height"), 1.43)) * 100;
			Each(Car, TEXT("parts"), [&Out](const FObject& Item)
			{
				FAusterityCarMeshes::FPart& Part = Out.Parts.AddDefaulted_GetRef();
				Part.Name = FName(Text(Item, TEXT("name")));
				Part.Mesh = Text(Item, TEXT("mesh"));
				Part.Group = FName(Text(Item, TEXT("group")));
				const FString Parent = Text(Item, TEXT("parent"));
				if (!Parent.IsEmpty()) Part.Parent = FName(Parent);
				Part.Pivot = Place(Item, TEXT("pivot"));
				Part.Axis = Way(Item, TEXT("axis"), FVector(0, 1, 0));
				Part.Open = -Number(Item, TEXT("open"));
				Item->TryGetBoolField(TEXT("breakable"), Part.bBreakable);
				Item->TryGetBoolField(TEXT("detach"), Part.bDetach);
				Item->TryGetBoolField(TEXT("swing"), Part.bSwing);
				Part.Bounds = Bounds(Item);
			});
			Each(Car, TEXT("wheels"), [&Out](const FObject& Item)
			{
				FAusterityCarMeshes::FWheel& Wheel = Out.Wheels.AddDefaulted_GetRef();
				Wheel.Part = FName(Text(Item, TEXT("part")));
				Wheel.Centre = Place(Item, TEXT("centre"));
				Wheel.Radius = Number(Item, TEXT("radius"), 0.3) * 100;
				Wheel.Width = Number(Item, TEXT("width"), 0.18) * 100;
			});
			for (const TPair<const TCHAR*, TArray<FAusterityCarMeshes::FDoor>*>& Row : {MakeTuple(TEXT("doors"), &Out.Doors), MakeTuple(TEXT("rearDoors"), &Out.RearDoors)})
				Each(Car, Row.Key, [&Row](const FObject& Item)
				{
					FAusterityCarMeshes::FDoor& Door = Row.Value->AddDefaulted_GetRef();
					Door.Part = FName(Text(Item, TEXT("part")));
					Door.Side = int32(Number(Item, TEXT("side"), -1));
					Door.Pivot = Place(Item, TEXT("pivot"));
					Door.Stand = Place(Item, TEXT("stand"));
					Door.Axis = Way(Item, TEXT("axis"), FVector(0, 1, 0));
					Door.Open = -Number(Item, TEXT("open"));
					Door.Slide = Place(Item, TEXT("slide"));
				});
			Each(Car, TEXT("lamps"), [&Out](const FObject& Item)
			{
				FAusterityCarMeshes::FLamp& Lamp = Out.Lamps.AddDefaulted_GetRef();
				Lamp.Part = FName(Text(Item, TEXT("part")));
				Lamp.Position = Place(Item, TEXT("position"));
				Lamp.Direction = Way(Item, TEXT("direction"), FVector(0, 0, -1));
				Lamp.Parameter = FName(Text(Item, TEXT("parameter")));
			});
			Each(Car, TEXT("mirrors"), [&Out](const FObject& Item)
			{
				FAusterityCarMeshes::FMirror& Mirror = Out.Mirrors.AddDefaulted_GetRef();
				Mirror.Name = FName(Text(Item, TEXT("name")));
				Mirror.Part = FName(Text(Item, TEXT("part")));
				Mirror.Centre = Place(Item, TEXT("centre"));
				Mirror.Normal = Way(Item, TEXT("normal"), FVector(0, 0, 1));
				Mirror.Width = Number(Item, TEXT("width"), 0.2) * 100;
				Mirror.Height = Number(Item, TEXT("height"), 0.06) * 100;
			});
			Each(Car, TEXT("wipers"), [&Out](const FObject& Item) { Out.Wipers.Add(Turn(Item, TEXT("sweep"))); });
			if (const FObject Needles = Child(Car, TEXT("needles")))
			{
				Out.Speed = Turn(Child(Needles, TEXT("speed")), TEXT("sweep"));
				Out.Tach = Turn(Child(Needles, TEXT("tach")), TEXT("sweep"));
			}
			if (const FObject Pedals = Child(Car, TEXT("pedals")))
			{
				Out.Clutch = Turn(Child(Pedals, TEXT("clutch")), TEXT("travel"));
				Out.Brake = Turn(Child(Pedals, TEXT("brake")), TEXT("travel"));
				Out.Throttle = Turn(Child(Pedals, TEXT("throttle")), TEXT("travel"));
			}
			Out.Handbrake = Turn(Child(Car, TEXT("handbrake")), TEXT("pull"));
			if (const FObject Stick = Child(Car, TEXT("gearLever")))
			{
				Out.Lever = FName(Text(Stick, TEXT("part")));
				Out.LeverGears = FMath::Max(1, int32(Number(Stick, TEXT("gears"), 4)));
				const FObject Throw = Child(Stick, TEXT("throw"));
				Out.LeverAlong = Number(Throw, TEXT("along"), 0.17);
				Out.LeverAcross = Number(Throw, TEXT("across"), 0.15);
			}
			Out.Steering = Turn(Child(Car, TEXT("steeringWheel")), TEXT("sweep"));
			if (const FObject Eye = Child(Car, TEXT("eye")))
			{
				Out.Eye = Place(Eye, TEXT("position"));
				Out.EyeDown = FMath::RadiansToDegrees(Number(Eye, TEXT("pitchDown"), 0.14));
			}
			if (const FObject Seats = Child(Car, TEXT("seats")))
				Out.Hip = Place(Seats, TEXT("driver")) + FVector(0, 0, 52);
			if (const FObject Shape = Child(Car, TEXT("collision")))
			{
				const TArray<TSharedPtr<FJsonValue>>* Hulls = nullptr;
				if (Shape->TryGetArrayField(TEXT("hulls"), Hulls))
					for (const TSharedPtr<FJsonValue>& Hull : *Hulls)
					{
						TArray<FVector>& Points = Out.Hulls.AddDefaulted_GetRef();
						for (const TSharedPtr<FJsonValue>& Corner : Hull->AsArray())
						{
							const TArray<TSharedPtr<FJsonValue>>& P = Corner->AsArray();
							if (P.Num() == 3) Points.Add(AusterityAxes::FromRef(P[0]->AsNumber(), P[1]->AsNumber(), P[2]->AsNumber()));
						}
					}
			}
		}
		return Cars;
	}
}

const TArray<FAusterityCarMeshes>& FAusterityCarMeshes::All()
{
	static const TArray<FAusterityCarMeshes> Cars = LoadAll();
	return Cars;
}

const FAusterityCarMeshes* FAusterityCarMeshes::Find(int32 Style, const FString& Edition)
{
	const FAusterityCarMeshes* Best = nullptr;
	for (const FAusterityCarMeshes& Car : All())
	{
		if (Car.Style != Style) continue;
		if (Car.Edition == Edition) return &Car;
		if (!Best || Car.Edition.IsEmpty()) Best = &Car;
	}
	return Best;
}
