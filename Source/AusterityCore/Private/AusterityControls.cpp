#include "AusterityControls.h"

#include "AusterityData.h"
#include "AusterityLog.h"
#include "AusteritySave.h"
#include "AusteritySettings.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputTriggers.h"

namespace
{
	const FName PadShift = TEXT("pad_shift");

	FKey KeyFrom(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		FString Name;
		return Object->TryGetStringField(Field, Name) && !Name.IsEmpty() ? FKey(*Name) : EKeys::Invalid;
	}

	void Turn(UInputMappingContext* Context, FEnhancedActionKeyMapping& Mapping, const FVector2D& Direction)
	{
		// A key reports X = 1. Swizzle moves it to Y, and Negate flips it.
		if (Direction.Y != 0)
		{
			UInputModifierSwizzleAxis* Swizzle = NewObject<UInputModifierSwizzleAxis>(Context);
			Swizzle->Order = EInputAxisSwizzle::YXZ;
			Mapping.Modifiers.Add(Swizzle);
		}
		if (Direction.X < 0 || Direction.Y < 0) Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
	}
}

UAusterityControls* UAusterityControls::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UAusterityControls>() : nullptr;
}

void UAusterityControls::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UAusteritySave>();
	UAusteritySettings* Settings = Collection.InitializeDependency<UAusteritySettings>();
	Context = NewObject<UInputMappingContext>(this, TEXT("Controls"));
	Load();
	Rebuild();
	// Dead zones live in the mapping.
	Settings->OnChanged.AddWeakLambda(this, [this](const FAusterityPreferences&) { Rebuild(); });
}

UInputAction* UAusterityControls::Make(FName Id, bool bAxis2D, bool bAxis1D)
{
	UInputAction* Made = NewObject<UInputAction>(this, Id);
	Made->ValueType = bAxis2D ? EInputActionValueType::Axis2D : bAxis1D ? EInputActionValueType::Axis1D : EInputActionValueType::Boolean;
	Made->bConsumeInput = false;
	Made->bTriggerWhenPaused = true;
	Actions.Add(Id, Made);
	return Made;
}

UInputAction* UAusterityControls::Action(FName Id)
{
	if (const TObjectPtr<UInputAction>* Found = Actions.Find(Id)) return *Found;
	UE_LOG(LogAusterity, Error, TEXT("No control is called %s. See Data/ui/controls.json."), *Id.ToString());
	return Make(Id, false, false);
}

void UAusterityControls::Load()
{
	All.Reset();
	const TSharedPtr<FJsonObject> Defaults = AusterityData::Load(TEXT("ui/controls.json"));
	if (!Defaults) return;
	for (const TSharedPtr<FJsonValue>& Value : Defaults->GetArrayField(TEXT("axes")))
	{
		const TSharedPtr<FJsonObject> Axis = Value->AsObject();
		const FString Type = Axis->GetStringField(TEXT("type"));
		const FName Id(Axis->GetStringField(TEXT("id")));
		if (!Actions.Contains(Id)) Make(Id, Type == TEXT("2d"), Type == TEXT("1d"));
	}
	if (!Actions.Contains(PadShift)) Make(PadShift, false, false);
	const TSharedPtr<FJsonObject> Saved = GetGameInstance()->GetSubsystem<UAusteritySave>()->Section(EAusteritySlot::Profile, TEXT("controls"));
	for (const TSharedPtr<FJsonValue>& Value : Defaults->GetArrayField(TEXT("bindings")))
	{
		const TSharedPtr<FJsonObject> Entry = Value->AsObject();
		FAusterityBinding& Binding = All.AddDefaulted_GetRef();
		Binding.Id = FName(Entry->GetStringField(TEXT("id")));
		Binding.Label = Entry->GetStringField(TEXT("label"));
		Binding.Group = Entry->GetStringField(TEXT("group"));
		Binding.Key = KeyFrom(Entry, TEXT("key"));
		Binding.Spare = KeyFrom(Entry, TEXT("spare"));
		Binding.Pad = KeyFrom(Entry, TEXT("pad"));
		Entry->TryGetBoolField(TEXT("shift"), Binding.bPadShift);
		FString Axis;
		if (Entry->TryGetStringField(TEXT("axis"), Axis)) Binding.Axis = FName(Axis);
		const TArray<TSharedPtr<FJsonValue>>* Direction = nullptr;
		if (Entry->TryGetArrayField(TEXT("dir"), Direction))
			Binding.Direction = FVector2D((*Direction)[0]->AsNumber(), (*Direction)[1]->AsNumber());
		if (Binding.Axis.IsNone() && !Actions.Contains(Binding.Id)) Make(Binding.Id, false, false);

		const TSharedPtr<FJsonObject>* Choice = nullptr;
		if (!Saved || !Saved->TryGetObjectField(Binding.Id.ToString(), Choice)) continue;
		if (const FKey Key = KeyFrom(*Choice, TEXT("key")); Key.IsValid()) Binding.Key = Key;
		if (const FKey Pad = KeyFrom(*Choice, TEXT("pad")); Pad.IsValid())
		{
			Binding.Pad = Pad;
			(*Choice)->TryGetBoolField(TEXT("shift"), Binding.bPadShift);
		}
	}
}

void UAusterityControls::Rebuild()
{
	const FAusterityPreferences& Preferences = GetGameInstance()->GetSubsystem<UAusteritySettings>()->Current();
	Context->UnmapAll();
	Context->MapKey(Action(PadShift), EKeys::Gamepad_Special_Left);

	if (const TSharedPtr<FJsonObject> Defaults = AusterityData::Load(TEXT("ui/controls.json")))
		for (const TSharedPtr<FJsonValue>& Value : Defaults->GetArrayField(TEXT("axes")))
		{
			const TSharedPtr<FJsonObject> Axis = Value->AsObject();
			UInputAction* Target = Action(FName(Axis->GetStringField(TEXT("id"))));
			if (const FKey Mouse = KeyFrom(Axis, TEXT("key")); Mouse.IsValid()) Context->MapKey(Target, Mouse);
			const FKey Stick = KeyFrom(Axis, TEXT("pad"));
			if (!Stick.IsValid()) continue;
			FEnhancedActionKeyMapping& Mapping = Context->MapKey(Target, Stick);
			const FString Zone = Axis->GetStringField(TEXT("zone"));
			UInputModifierDeadZone* DeadZone = NewObject<UInputModifierDeadZone>(Context);
			DeadZone->LowerThreshold = Zone == TEXT("left") ? Preferences.LeftDeadZone
				: Zone == TEXT("right") ? Preferences.RightDeadZone : Preferences.TriggerDeadZone;
			DeadZone->UpperThreshold = 0.98f;
			DeadZone->Type = Axis->GetStringField(TEXT("type")) == TEXT("2d") ? EDeadZoneType::Radial : EDeadZoneType::Axial;
			Mapping.Modifiers.Add(DeadZone);
		}

	for (const FAusterityBinding& Binding : All)
	{
		UInputAction* Target = Action(Binding.Axis.IsNone() ? Binding.Id : Binding.Axis);
		for (const FKey& Key : { Binding.Key, Binding.Spare })
			if (Key.IsValid()) Turn(Context, Context->MapKey(Target, Key), Binding.Direction);
		if (!Binding.Pad.IsValid()) continue;
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Target, Binding.Pad);
		Turn(Context, Mapping, Binding.Direction);
		if (!Binding.bPadShift) continue;
		UInputTriggerChordAction* Chord = NewObject<UInputTriggerChordAction>(Context);
		Chord->ChordAction = Action(PadShift);
		Mapping.Triggers.Add(Chord);
	}
	if (Attached.IsValid()) Attach(Attached.Get());
	OnChanged.Broadcast();
}

void UAusterityControls::Attach(APlayerController* Player)
{
	const ULocalPlayer* Local = Player ? Player->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* Input = Local ? Local->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (!Input) return;
	Attached = Player;
	if (!Input->HasMappingContext(Context)) Input->AddMappingContext(Context, 0);
	else Input->RequestRebuildControlMappings();
}

void UAusterityControls::NoteDevice(bool bNextPad)
{
	if (bPad == bNextPad) return;
	bPad = bNextPad;
	OnChanged.Broadcast();
}

const FAusterityBinding* UAusterityControls::Find(FName Id) const
{
	return All.FindByPredicate([Id](const FAusterityBinding& Binding) { return Binding.Id == Id; });
}

FString UAusterityControls::KeyName(const FKey& Key)
{
	static const TMap<FKey, FString> Names = {
		{ EKeys::Gamepad_FaceButton_Bottom, TEXT("A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("B") },
		{ EKeys::Gamepad_FaceButton_Left, TEXT("X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Y") },
		{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") },
		{ EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") },
		{ EKeys::Gamepad_LeftThumbstick, TEXT("LS") }, { EKeys::Gamepad_RightThumbstick, TEXT("RS") },
		{ EKeys::Gamepad_Special_Left, TEXT("View") }, { EKeys::Gamepad_Special_Right, TEXT("Menu") },
		{ EKeys::Gamepad_DPad_Up, TEXT("\u2191") }, { EKeys::Gamepad_DPad_Down, TEXT("\u2193") },
		{ EKeys::Gamepad_DPad_Left, TEXT("\u2190") }, { EKeys::Gamepad_DPad_Right, TEXT("\u2192") },
		{ EKeys::Up, TEXT("\u2191") }, { EKeys::Down, TEXT("\u2193") }, { EKeys::Left, TEXT("\u2190") }, { EKeys::Right, TEXT("\u2192") },
		{ EKeys::LeftMouseButton, TEXT("LMB") }, { EKeys::RightMouseButton, TEXT("RMB") }, { EKeys::MiddleMouseButton, TEXT("MMB") },
		{ EKeys::MouseScrollUp, TEXT("Wheel \u2191") }, { EKeys::MouseScrollDown, TEXT("Wheel \u2193") },
		{ EKeys::Escape, TEXT("Esc") }, { EKeys::SpaceBar, TEXT("Space") }, { EKeys::Enter, TEXT("\u21B5") },
		{ EKeys::LeftShift, TEXT("Shift") }, { EKeys::RightShift, TEXT("R Shift") },
		{ EKeys::LeftControl, TEXT("Ctrl") }, { EKeys::RightControl, TEXT("R Ctrl") },
		{ EKeys::LeftAlt, TEXT("\u2325") }, { EKeys::RightAlt, TEXT("R \u2325") }, { EKeys::LeftCommand, TEXT("\u2318") },
		{ EKeys::BackSpace, TEXT("\u232B") }, { EKeys::Tab, TEXT("Tab") },
	};
	if (const FString* Name = Names.Find(Key)) return *Name;
	return Key.IsValid() ? Key.GetDisplayName(false).ToString() : FString();
}

FString UAusterityControls::Glyph(FName Id) const
{
	if (bPad)
	{
		if (Id == TEXT("move") || Id == TEXT("steer")) return TEXT("LS");
		if (Id == TEXT("look") || Id == TEXT("look_stick")) return TEXT("RS");
		if (Id == TEXT("throttle")) return TEXT("RT");
		if (Id == TEXT("brake")) return TEXT("LT");
	}
	else if (Id == TEXT("look")) return TEXT("Mouse");
	else if (Id == TEXT("move") || Id == TEXT("steer"))
	{
		// WASD, or whatever the player chose instead.
		FString Keys;
		for (const FAusterityBinding& Binding : All)
			if (Binding.Axis == Id) Keys += KeyName(Binding.Key) + (Id == TEXT("steer") ? TEXT(" ") : TEXT(""));
		return Keys == TEXT("WSAD") ? TEXT("WASD") : Keys.TrimEnd();
	}
	const FAusterityBinding* Binding = Find(Id);
	if (!Binding) return FString();
	if (!bPad) return KeyName(Binding->Key);
	if (!Binding->Pad.IsValid()) return FString();
	return (Binding->bPadShift ? TEXT("View + ") : TEXT("")) + KeyName(Binding->Pad);
}

void UAusterityControls::Rebind(FName Id, const FKey& Key, bool bForPad)
{
	FAusterityBinding* Chosen = All.FindByPredicate([Id](const FAusterityBinding& Binding) { return Binding.Id == Id; });
	if (!Chosen || !Key.IsValid()) return;
	const FString Anywhere = TEXT("Anywhere");
	for (FAusterityBinding& Other : All)
	{
		if (&Other == Chosen || (Other.Group != Chosen->Group && Other.Group != Anywhere && Chosen->Group != Anywhere)) continue;
		if (bForPad && Other.Pad == Key && Other.bPadShift == Chosen->bPadShift) Other.Pad = Chosen->Pad;
		if (!bForPad && Other.Key == Key) Other.Key = Chosen->Key;
		// A spare key gives way for good, or one press would do two things.
		if (!bForPad && Other.Spare == Key) Other.Spare = EKeys::Invalid;
	}
	(bForPad ? Chosen->Pad : Chosen->Key) = Key;
	SaveChoices();
	Rebuild();
}

void UAusterityControls::ResetBindings()
{
	UAusteritySave* Save = GetGameInstance()->GetSubsystem<UAusteritySave>();
	Save->SetSection(EAusteritySlot::Profile, TEXT("controls"), MakeShared<FJsonObject>());
	Save->Flush(EAusteritySlot::Profile);
	Load();
	Rebuild();
}

void UAusterityControls::SaveChoices() const
{
	const TSharedRef<FJsonObject> Saved = MakeShared<FJsonObject>();
	for (const FAusterityBinding& Binding : All)
	{
		const TSharedRef<FJsonObject> Choice = MakeShared<FJsonObject>();
		Choice->SetStringField(TEXT("key"), Binding.Key.ToString());
		Choice->SetStringField(TEXT("pad"), Binding.Pad.ToString());
		Choice->SetBoolField(TEXT("shift"), Binding.bPadShift);
		Saved->SetObjectField(Binding.Id.ToString(), Choice);
	}
	UAusteritySave* Save = GetGameInstance()->GetSubsystem<UAusteritySave>();
	Save->SetSection(EAusteritySlot::Profile, TEXT("controls"), Saved);
	Save->Flush(EAusteritySlot::Profile);
}
