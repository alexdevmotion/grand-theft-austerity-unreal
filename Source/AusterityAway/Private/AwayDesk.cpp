#include "AwayDesk.h"

#include "AusterityInterfaces.h"
#include "AusterityState.h"
#include "AwayKit.h"
#include "Engine/World.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString Text(const TSharedRef<FJsonObject>& From)
	{
		FString Out;
		FJsonSerializer::Serialize(From, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out));
		return Out;
	}
}

FAwayPanel::~FAwayPanel() { Forget(); }

bool FAwayPanel::IsOpen() const
{
	const UAusterityState* State = Owner.IsValid() ? UAusterityState::Get(Owner.Get()) : nullptr;
	return Ticket && State && State->Panel() == Panel;
}

void FAwayPanel::Forget()
{
	Ticket.Reset();
	if (UAusterityState* State = Owner.IsValid() ? UAusterityState::Get(Owner.Get()) : nullptr) State->OnPanelAction.Remove(Heard);
	Heard.Reset();
}

void FAwayPanel::Open(FName Name, const TSharedRef<FJsonObject>& Model, TFunction<void(const FJsonObject&)> OnAct, TFunction<void()> OnClosed)
{
	UAusterityState* State = Owner.IsValid() ? UAusterityState::Get(Owner.Get()) : nullptr;
	if (!State) return;
	Forget();
	Panel = Name;
	Rev = 1;
	Act = MoveTemp(OnAct);
	Closed = MoveTemp(OnClosed);
	Ticket = MakeShared<int32>(0);
	Model->SetStringField(TEXT("panel"), Name.ToString());
	Model->SetNumberField(TEXT("rev"), Rev);
	State->OpenPanel(Name, Text(Model), FAusterityPanelResult::CreateWeakLambda(Owner.Get(), [this, Mine = TWeakPtr<int32>(Ticket)](const FString&) {
		if (!Mine.IsValid()) return;
		const TFunction<void()> Then = MoveTemp(Closed);
		Forget();
		if (Then) Then();
	}));
	Heard = State->OnPanelAction.AddWeakLambda(Owner.Get(), [this, Mine = TWeakPtr<int32>(Ticket)](FName Which, const FString& Json) {
		if (!Mine.IsValid() || Which != Panel) return;
		TSharedPtr<FJsonObject> Done;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Done) || !Done) return;
		// The handler may open the next panel, which replaces this one.
		const TFunction<void(const FJsonObject&)> Then = Act;
		if (Done->GetStringField(TEXT("act")) == TEXT("cancel")) Close();
		else if (Then) Then(*Done);
	});
}

void FAwayPanel::Update(const TSharedRef<FJsonObject>& Model)
{
	if (!IsOpen()) return;
	Model->SetStringField(TEXT("panel"), Panel.ToString());
	Model->SetNumberField(TEXT("rev"), ++Rev);
	UAusterityState::Get(Owner.Get())->UpdatePanel(Text(Model));
}

void FAwayPanel::Close()
{
	if (IsOpen()) UAusterityState::Get(Owner.Get())->ClosePanel(TEXT("{\"result\":\"cancel\"}"));
}

void FAwayPanel::Dial(float Value) const
{
	if (IsOpen()) UAusterityState::Get(Owner.Get())->PanelDial = Value;
}

TSharedRef<FJsonObject> FAwayDesk::Model() const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	const auto Put = [&Out](const TCHAR* Name, const FString& Value) { Out->SetStringField(Name, Value); };
	Put(TEXT("page"), Form.Page);
	Put(TEXT("issuer"), Form.Issuer);
	Put(TEXT("title"), Form.Title);
	Put(TEXT("titleEnglish"), FString());
	Put(TEXT("speaker"), Form.Speaker);
	Put(TEXT("text"), Form.Text);
	Put(TEXT("english"), Form.English);
	Put(TEXT("stamp"), Form.Stamp);
	Put(TEXT("message"), Message);
	Put(TEXT("messageEnglish"), FString());
	Put(TEXT("messageTone"), Message.IsEmpty() ? TEXT("") : bGood ? TEXT("good") : TEXT("bad"));
	Out->SetBoolField(TEXT("cancel"), true);
	Out->SetBoolField(TEXT("arm"), false);
	TArray<TSharedPtr<FJsonValue>> Rows, Slips;
	for (int32 I = 0; I < Form.Choices.Num(); I++)
	{
		const FAwayChoice& Choice = Form.Choices[I];
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("id"), FString::FromInt(I));
		Row->SetStringField(TEXT("title"), Choice.Title);
		Row->SetStringField(TEXT("titleEnglish"), FString());
		Row->SetStringField(TEXT("detail"), Choice.Detail);
		Row->SetStringField(TEXT("badge"), Choice.Badge);
		Row->SetBoolField(TEXT("enabled"), Choice.bEnabled);
		Rows.Add(MakeShared<FJsonValueObject>(Row));
	}
	Out->SetArrayField(TEXT("choices"), Rows);
	for (const TPair<FString, FString>& Slip : Form.Slips)
	{
		const TSharedRef<FJsonObject> Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("label"), Slip.Key);
		Row->SetStringField(TEXT("value"), Slip.Value);
		Slips.Add(MakeShared<FJsonValueObject>(Row));
	}
	const TSharedRef<FJsonObject> Print = MakeShared<FJsonObject>();
	if (Slips.Num()) Print->SetArrayField(TEXT("slips"), Slips);
	Out->SetObjectField(TEXT("print"), Print);
	return Out;
}

void FAwayDesk::Show(FAwayForm Next)
{
	Form = MoveTemp(Next);
	Message.Reset();
	const auto Choose = [this](const FJsonObject& Done) {
		if (Done.GetStringField(TEXT("act")) != TEXT("choose")) return;
		const int32 At = FCString::Atoi(*Done.GetStringField(TEXT("id")));
		if (!Form.Choices.IsValidIndex(At) || !Form.Choices[At].bEnabled) return;
		const TFunction<void()> Do = Form.Choices[At].Do;
		if (Do) Do();
	};
	Paper.Open(TEXT("form"), Model(), Choose);
}

void FAwayDesk::Refresh(FAwayForm Next)
{
	if (!IsOpen()) return Show(MoveTemp(Next));
	Form = MoveTemp(Next);
	Paper.Update(Model());
}

void FAwayDesk::Reply(const FString& Next, bool bIsGood)
{
	Message = Next;
	bGood = bIsGood;
	Paper.Update(Model());
}

namespace
{
	struct FShelf
	{
		TWeakObjectPtr<const UWorld> World;
		TSharedPtr<FAwayBook> Book;
	};
	FShelf Shelf;
	const TCHAR* const Section = TEXT("away.trip");

	/** Everything that lasts, by name. The arrays follow. */
	struct FMark { const TCHAR* Name; uint32 AusTripState::* At; };
	const FMark Marks[] = { { TEXT("pass"), &AusTripState::pass }, { TEXT("forum"), &AusTripState::forum }, { TEXT("key"), &AusTripState::key },
		{ TEXT("mates"), &AusTripState::mates }, { TEXT("volley"), &AusTripState::volley_wins }, { TEXT("dance"), &AusTripState::dance },
		{ TEXT("summer"), &AusTripState::summer }, { TEXT("dedications"), &AusTripState::dedications }, { TEXT("stamps"), &AusTripState::stamps },
		{ TEXT("roadBook"), &AusTripState::road_book }, { TEXT("rescue"), &AusTripState::rescue }, { TEXT("freeReturn"), &AusTripState::free_return },
		{ TEXT("cheese"), &AusTripState::cheese }, { TEXT("deliveries"), &AusTripState::deliveries }, { TEXT("crossings"), &AusTripState::crossings },
		{ TEXT("desks"), &AusTripState::desks }, { TEXT("letter"), &AusTripState::letter }, { TEXT("answered"), &AusTripState::answered } };
}

TSharedRef<FAwayBook> FAwayBook::Of(const UObject* Context)
{
	const UWorld* World = Context->GetWorld();
	if (Shelf.World.Get() != World || !Shelf.Book)
	{
		Shelf.World = World;
		Shelf.Book = MakeShared<FAwayBook>();
		Shelf.Book->Load(Context);
	}
	return Shelf.Book.ToSharedRef();
}

void FAwayBook::Load(const UObject* Context)
{
	const TSharedRef<FJsonObject> Saved = AwayKit::Book(Context, Section);
	const auto Whole = [](double Value) { return uint32(FMath::Clamp(FMath::IsFinite(Value) ? Value : 0.0, 0.0, 4e8)); };
	double Value = 0;
	for (const FMark& Field : Marks)
		if (Saved->TryGetNumberField(Field.Name, Value)) Book.State.*Field.At = Whole(Value);
	const TArray<TSharedPtr<FJsonValue>>* Row = nullptr;
	if (Saved->TryGetArrayField(TEXT("trials"), Row))
		for (int32 I = 0; I < FMath::Min(Row->Num(), 4); I++) Book.State.trials[I] = Whole((*Row)[I]->AsNumber());
	if (Saved->TryGetArrayField(TEXT("tapes"), Row))
		for (int32 I = 0; I < FMath::Min(Row->Num(), int32(AUS_COURSE_COUNT * AUS_MAX_SECTORS)); I++) Tapes[I / AUS_MAX_SECTORS][I % AUS_MAX_SECTORS] = Whole((*Row)[I]->AsNumber());
	Book.Restore();
}

void FAwayBook::Keep(const UObject* Context) const
{
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	for (const FMark& Field : Marks) Out->SetNumberField(Field.Name, Book.State.*Field.At);
	TArray<TSharedPtr<FJsonValue>> Trials, Splits;
	for (const uint32 Best : Book.State.trials) Trials.Add(MakeShared<FJsonValueNumber>(Best));
	for (const auto& Tape : Tapes)
		for (const uint32 Split : Tape) Splits.Add(MakeShared<FJsonValueNumber>(Split));
	Out->SetArrayField(TEXT("trials"), Trials);
	Out->SetArrayField(TEXT("tapes"), Splits);
	AwayKit::Keep(Context, Section, Out);
}

int32 FAwayBook::Shifts(const UObject* Context)
{
	double Shifts = 0;
	const TSharedRef<FJsonObject> Home = AwayKit::Book(Context, TEXT("life"));
	const TSharedPtr<FJsonObject>* Pocket = nullptr;
	if (!Home->TryGetNumberField(TEXT("shifts"), Shifts) && Home->TryGetObjectField(TEXT("book"), Pocket)) (*Pocket)->TryGetNumberField(TEXT("shifts"), Shifts);
	return int32(FMath::Clamp(Shifts, 0.0, 999.0));
}

bool FAwayBook::Act(const UObject* Context, uint32 Action, int32 Arg, double Value, const TCHAR* Label)
{
	UAusterityState* State = UAusterityState::Get(Context);
	if (!State) return false;
	FAusteritySimPocket Pocket;
	Pocket.State.lei = State->Money();
	Pocket.State.shifts = Shifts(Context);
	const FAusteritySimEvents Out = Book.Act(Pocket, Action, Arg, Value);
	if (!Out.Find(AUS_EV_TRIP)) return false;
	LastPay = Pocket.State.lei - State->Money();
	if (LastPay) State->AddMoney(LastPay, Label);
	Keep(Context);
	return true;
}

FString AwayDesk::Clock(uint32 Hundredths) { return FString::Printf(TEXT("%u:%02u.%02u"), Hundredths / 6000, Hundredths / 100 % 60, Hundredths % 100); }

AActor* AwayDesk::Car(UWorld* World, int32 Style, const FVector& Ground, float Yaw)
{
	UClass* Class = FindObject<UClass>(nullptr, TEXT("/Script/AusterityVehicles.AusterityCar"));
	if (!Class) return nullptr;
	const FTransform At(FRotator(0, Yaw, 0), Ground);
	AActor* Made = World->SpawnActorDeferred<AActor>(Class, At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Made) return nullptr;
	const auto Fill = [Made](const TCHAR* Name, const FString& Value) {
		if (const FProperty* Property = Made->GetClass()->FindPropertyByName(Name)) Property->ImportText_InContainer(*Value, Made, Made, PPF_None);
	};
	Fill(TEXT("Style"), FString::FromInt(Style));
	// Traffic must not tidy it away.
	Fill(TEXT("bKeep"), TEXT("True"));
	Made->FinishSpawning(At);
	return Made;
}
