#include "LifeData.h"

#include "AusterityData.h"
#include "AusterityLog.h"
#include "StoryJson.h"

namespace
{
	FLifeBasket ReadBasket(const FJsonObject& Json)
	{
		FLifeBasket Out;
		for (const auto& Field : Json.Values) Out[FLifeData::ItemOf(FString(Field.Key))] = FMath::RoundToInt32(Field.Value->AsNumber());
		return Out;
	}

	FLifeQueueLayout ReadLine(const FJsonObject& Json)
	{
		FLifeQueueLayout Out;
		for (const TSharedPtr<FJsonObject>& Place : StoryJson::Children(Json, TEXT("places"))) Out.Places.Add(FStoryPlaces::Pose(*Place));
		for (const TSharedPtr<FJsonObject>& Place : StoryJson::Children(Json, TEXT("exit"))) Out.Exit.Add(FStoryPlaces::Pose(*Place));
		Out.Serve = StoryJson::Number(Json, TEXT("serve"), 2.4);
		return Out;
	}

	FString Words(const FString& Line)
	{
		int32 Cut;
		return Line.FindChar('|', Cut) ? Line.Mid(Cut + 1) : Line;
	}
}

const FLifeData& FLifeData::Get()
{
	static const FLifeData Data;
	return Data;
}

ELifeItem FLifeData::ItemOf(const FString& Id)
{
	static const TCHAR* const Ids[] = { TEXT("bread"), TEXT("milk"), TEXT("orange"), TEXT("oil"), TEXT("tinned"), TEXT("cake"), TEXT("fizz"), TEXT("coffee"), TEXT("pork"), TEXT("kit") };
	for (int32 I = 0; I < LifeItems; I++)
		if (Id == Ids[I]) return ELifeItem(I);
	UE_LOG(LogAusterity, Error, TEXT("life.json names an unknown thing: %s"), *Id);
	return ELifeItem::Bread;
}

FLifeData::FLifeData()
{
	using namespace StoryJson;
	Root = AusterityData::Load(TEXT("story/life.json"));
	if (!Root) Root = MakeShared<FJsonObject>();
	Goods.SetNum(LifeItems);
	for (const TSharedPtr<FJsonObject>& Json : Children(*Root, TEXT("goods")))
	{
		const FString Id = String(*Json, TEXT("id"));
		Goods[int32(ItemOf(Id))] = { FName(Id), String(*Json, TEXT("name")), String(*Json, TEXT("unit")), int32(Number(*Json, TEXT("price"))), int32(Number(*Json, TEXT("hp"))) };
	}
	if (const TSharedPtr<FJsonObject> Orders = Child(*Root, TEXT("orders")))
	{
		for (const TSharedPtr<FJsonObject>& Json : Children(*Orders, TEXT("ration"))) Ration.Add(ReadBasket(*Json));
		for (const TSharedPtr<FJsonObject>& Json : Children(*Orders, TEXT("fruit"))) Fruit.Add(ReadBasket(*Json));
	}
	for (const TSharedPtr<FJsonObject>& Json : Children(*Root, TEXT("rack")))
		Rack.Add({ FName(String(*Json, TEXT("id"))), String(*Json, TEXT("name")), String(*Json, TEXT("detail")), int32(Number(*Json, TEXT("price"))), Flag(*Json, TEXT("owned")) });

	const TSharedPtr<FJsonObject> Lots = Child(*Root, TEXT("lots"));
	const TSharedPtr<FJsonObject> Texts = Child(*Root, TEXT("routes"));
	for (const TSharedPtr<FJsonObject>& Place : Children(*FStoryPlaces::Get().Root, TEXT("outings")))
	{
		FLifeRoute Route;
		const FString Id = String(*Place, TEXT("id"));
		Route.Id = FName(Id);
		const auto Read = [&Place](const TCHAR* Name) {
			const TSharedPtr<FJsonObject> Json = Child(*Place, Name);
			return Json ? FStoryPlaces::Pose(*Json) : FStoryPose();
		};
		Route.Hero = Read(TEXT("hero"));
		Route.Car = Read(TEXT("car"));
		Route.Goal = Read(TEXT("goal"));
		if (const TSharedPtr<FJsonObject> Text = Texts ? Child(*Texts, *Id) : nullptr)
		{
			Route.Title = String(*Text, TEXT("title"));
			Route.Label = String(*Text, TEXT("label"));
			Route.Hint = String(*Text, TEXT("hint"));
			Route.Guide = String(*Text, TEXT("guide"));
			Route.Style = Number(*Text, TEXT("style"));
			Route.Clock = Number(*Text, TEXT("clock"), 12);
			if (const TSharedPtr<FJsonObject> Lot = Lots ? Child(*Lots, *String(*Text, TEXT("lot"))) : nullptr) Route.Lot = FStoryPlaces::Pose(*Lot);
		}
		Routes.Add(Route);
	}
	for (const TSharedPtr<FJsonObject>& Json : Children(*Root, TEXT("stops")))
		Stops.Add({ FName(String(*Json, TEXT("key"))), String(*Json, TEXT("name")), String(*Json, TEXT("label")), FStoryPlaces::Pose(*Json) });
	// The pass is the one stop that is not at street level.
	for (FLifeStop& Stop : Stops)
		if (const FLifeRoute* Same = Route(Stop.Key)) Stop.Landing = Same->Hero;
	for (const TSharedPtr<FJsonObject>& Json : Children(*Root, TEXT("sights")))
		Sights.Add({ FName(String(*Json, TEXT("id"))), String(*Json, TEXT("name")), String(*Json, TEXT("mark")), String(*Json, TEXT("caption")), String(*Json, TEXT("note")), FStoryPlaces::Pose(*Json) });
	for (const TSharedPtr<FJsonObject>& Json : Children(*Root, TEXT("bottles")))
	{
		BottleNames.Emplace(String(*Json, TEXT("title")), int32(Number(*Json, TEXT("count"))));
		BottlePlaces.Add(FStoryPlaces::Pose(*Json));
	}
	if (const TSharedPtr<FJsonObject> Queues = Child(*Root, TEXT("queues")))
	{
		if (const TSharedPtr<FJsonObject> Json = Child(*Queues, TEXT("ration"))) RationLine = ReadLine(*Json);
		if (const TSharedPtr<FJsonObject> Json = Child(*Queues, TEXT("fruit"))) FruitLine = ReadLine(*Json);
	}

	if (const TSharedPtr<FJsonObject> Words = AusterityData::Load(TEXT("story/english.json")))
	{
		if (const TSharedPtr<FJsonObject> Lines = Child(*Words, TEXT("lines")))
			for (const auto& Field : Lines->Values) Subtitles.Add(FString(Field.Key), Field.Value->AsString());
		if (const TSharedPtr<FJsonObject> Speakers = Child(*Words, TEXT("speakers")))
			for (const auto& Field : Speakers->Values) Credits.Add(FString(Field.Key), Field.Value->AsString());
	}
	if (const TSharedPtr<FJsonObject> File = AusterityData::Load(TEXT("audio/cues.json")))
		if (const TSharedPtr<FJsonObject> All = Child(*File, TEXT("cues")))
			for (const auto& Field : All->Values)
				if (const TSharedPtr<FJsonObject>* Cue = nullptr; Field.Value->TryGetObject(Cue))
					if (const FString Text = String(**Cue, TEXT("text")); !Text.IsEmpty() && !Cues.Contains(Text)) Cues.Add(Text, { FName(FString(Field.Key)), String(**Cue, TEXT("english")) });
}

FString FLifeData::English(const FString& Text) const
{
	const FString Spoken = Words(Text);
	if (const FString* Found = Subtitles.Find(Spoken)) return *Found;
	if (const FCue* Cue = Cues.Find(Spoken)) return Cue->English;
	return {};
}

FString FLifeData::Credit(const FString& Speaker) const
{
	const FString* Name = Credits.Find(Speaker);
	return Name ? *Name : Speaker;
}

FAusterityLine FLifeData::Line(const FString& SpeakerAndText, int32 Priority) const
{
	FAusterityLine Out;
	int32 Cut;
	if (SpeakerAndText.FindChar('|', Cut)) Out.Speaker = Credit(SpeakerAndText.Left(Cut));
	Out.Text = Words(SpeakerAndText);
	Out.English = English(Out.Text);
	if (const FCue* Cue = Cues.Find(Out.Text)) Out.CueId = Cue->Id;
	Out.Priority = Priority;
	return Out;
}

int32 FLifeData::Cost(const FLifeBasket& Basket) const
{
	int32 Lei = 0;
	for (int32 I = 0; I < LifeItems; I++) Lei += Basket.N[I] * Goods[I].Price;
	return Lei;
}

FString FLifeData::Names(const FLifeBasket& Basket) const
{
	TArray<FString> Out;
	for (int32 I = 0; I < LifeItems; I++)
		if (Basket.N[I] > 0) Out.Add(Basket.N[I] > 1 ? FString::Printf(TEXT("%d× %s"), Basket.N[I], *Goods[I].Name) : Goods[I].Name);
	return FString::Join(Out, TEXT(" · "));
}

int32 FLifeData::Price(const TCHAR* Name) const
{
	const TSharedPtr<FJsonObject> Prices = StoryJson::Child(*Root, TEXT("prices"));
	return Prices ? int32(StoryJson::Number(*Prices, Name)) : 0;
}

int32 FLifeData::OutfitIndex(FName Id) const
{
	return Rack.IndexOfByPredicate([Id](const FLifeOutfit& Outfit) { return Outfit.Id == Id; });
}

const FLifeRoute* FLifeData::Route(FName Id) const
{
	return Routes.FindByPredicate([Id](const FLifeRoute& Route) { return Route.Id == Id; });
}

const FLifeStop* FLifeData::Stop(FName Key) const
{
	return Stops.FindByPredicate([Key](const FLifeStop& Stop) { return Stop.Key == Key; });
}
