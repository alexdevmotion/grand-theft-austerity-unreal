#include "StoryPanels.h"

#include "StoryNetwork.h"
#include "StoryScript.h"

using namespace StoryJson;

namespace
{
	const FJsonObject& Paper(const TCHAR* Name)
	{
		static const TSharedRef<FJsonObject> Blank = MakeShared<FJsonObject>();
		const TSharedPtr<FJsonObject> Found = Child(*FStoryScript::Get().Root, Name);
		// The script outlives every caller.
		return Found ? *Found : *Blank;
	}

	/** Start from an exported paper and give its rows ids. */
	FObject Form(FName Panel, const FJsonObject& Source, const TArray<FName>& Ids, int32 Revision, const FStoryPanelReply* Reply)
	{
		FList Choices;
		const TArray<TSharedPtr<FJsonObject>> Rows = Children(Source, TEXT("choices"));
		for (int32 I = 0; I < Rows.Num(); I++)
			Choices.Add(Make({
				{ TEXT("id"), Ids.IsValidIndex(I) ? Ids[I] : FName(TEXT("row"), I + 1) },
				{ TEXT("title"), String(*Rows[I], TEXT("title")) },
				{ TEXT("detail"), String(*Rows[I], TEXT("detail")) },
				{ TEXT("badge"), String(*Rows[I], TEXT("badge")) },
				{ TEXT("enabled"), true },
			}));
		return Make({
			{ TEXT("panel"), Panel },
			{ TEXT("rev"), Revision },
			{ TEXT("issuer"), String(Source, TEXT("issuer")) },
			{ TEXT("title"), String(Source, TEXT("title")) },
			{ TEXT("speaker"), String(Source, TEXT("speaker")) },
			{ TEXT("text"), String(Source, TEXT("text")) },
			{ TEXT("english"), String(Source, TEXT("english")) },
			{ TEXT("stamp"), String(Source, TEXT("stamp")) },
			{ TEXT("message"), Reply ? Reply->Message : FString() },
			{ TEXT("messageEnglish"), Reply ? Reply->English : FString() },
			{ TEXT("messageTone"), Reply && !Reply->Message.IsEmpty() ? (Reply->bBad ? TEXT("bad") : TEXT("good")) : TEXT("") },
			{ TEXT("cancel"), true },
			{ TEXT("arm"), false },
			{ TEXT("choices"), Choices },
		});
	}

	FObject Pair(const TCHAR* Label, const TCHAR* Value, const TCHAR* Unit = TEXT(""))
	{
		return Make({ { TEXT("label"), Label }, { TEXT("value"), Value }, { TEXT("unit"), Unit } });
	}

	FObject Tenant(const TCHAR* Ap, const TCHAR* Name, int32 Persons, const TCHAR* Water, const TCHAR* Due, bool bMarked = false)
	{
		return Make({ { TEXT("ap"), Ap }, { TEXT("name"), Name }, { TEXT("persons"), Persons }, { TEXT("water"), Water },
			{ TEXT("due"), Due }, { TEXT("marked"), bMarked } });
	}

	FObject Bill(int32 Revision)
	{
		const FObject Out = Form(TEXT("bill"), Paper(TEXT("bill")), { TEXT("take") }, Revision, nullptr);
		Out->SetStringField(TEXT("titleEnglish"), TEXT("Maintenance list"));
		Out->SetStringField(TEXT("balance"), TEXT("De plată 14 580 lei"));
		Out->SetObjectField(TEXT("print"), Make({
			{ TEXT("consumption"), FList{ Pair(TEXT("Apă caldă"), TEXT("972"), TEXT("m³")), Pair(TEXT("Persoane"), TEXT("1")),
				Pair(TEXT("Serie"), TEXT("2436")) } },
			{ TEXT("notes"), FList{ Pair(TEXT("Sesizare nr. 16"), TEXT("Apa e rece.")),
				Pair(TEXT("Răspuns"), TEXT("Actualizați aplicația.")),
				Pair(TEXT("Penalități"), TEXT("De la naștere. Aprobat: Indescifrabil.")) } },
			{ TEXT("notesEnglish"), TEXT("Complaint: the water is cold. Reply: please update the app. Late fees: from birth. Approved: Illegible.") },
			{ TEXT("pencil"), TEXT("Ne trebuie apometrul, nu poza lui. Seria e și în registrul lor.") },
			{ TEXT("pencilEnglish"), TEXT("We need the meter, not a photo of it. The number is in their register too.") },
			{ TEXT("pencilSigned"), TEXT("Mara") },
			{ TEXT("rows"), FList{
				Tenant(TEXT("13"), TEXT("Ionescu V."), 3, TEXT("5"), TEXT("231")),
				Tenant(TEXT("14"), TEXT("Gheorghe N. (nea Gică)"), 1, TEXT("0"), TEXT("198")),
				Tenant(TEXT("15"), TEXT("Popescu R."), 2, TEXT("3"), TEXT("214")),
				Tenant(TEXT("16"), TEXT("Bolojănescu I."), 1, TEXT("972"), TEXT("14 580"), true),
				Tenant(TEXT("17"), TEXT("Toderescu A."), 1, TEXT("2"), TEXT("187")) } },
		}));
		return Out;
	}

	FObject Register(const FStoryPanelReply& Reply, int32 Revision)
	{
		static const FName Ids[] = { TEXT("kitchen"), TEXT("pool"), TEXT("laundry") };
		static const TCHAR* const Consumers[] = { TEXT("Cantina Ministerului"), TEXT("Bazinul de protocol"), TEXT("Spălătoria Miliției") };
		static const TCHAR* const Volumes[] = { TEXT("12 m³"), TEXT("972 m³"), TEXT("31 m³") };
		static const TCHAR* const Serials[] = { TEXT("2463"), TEXT("2436"), TEXT("2346") };
		const FObject Out = Form(TEXT("meter_register"), Paper(TEXT("register")), { Ids[0], Ids[1], Ids[2] }, Revision, &Reply);
		FList Entries;
		for (int32 I = 0; I < 3; I++)
			Entries.Add(Make({ { TEXT("id"), Ids[I] }, { TEXT("consumer"), Consumers[I] }, { TEXT("volume"), Volumes[I] },
				{ TEXT("serial"), Serials[I] }, { TEXT("struck"), Reply.Struck[I] } }));
		Out->SetObjectField(TEXT("print"), Make({
			{ TEXT("counterfoil"), Make({ { TEXT("label"), TEXT("Apometru  /  Scara B") }, { TEXT("serial"), TEXT("2436") } }) },
			{ TEXT("entries"), Entries },
		}));
		return Out;
	}

	FObject Pipes(const FStoryRules& Rules, const FStoryPanelReply& Reply, int32 Revision)
	{
		static const TCHAR* const Characters[] = { TEXT("cast iron, bright"), TEXT("painted steel, damped"), TEXT("long riser, hollow") };
		static const double Hertz[][2] = { { 293.66, 440 }, { 261.63, 392 }, { 220, 329.63 } };
		const FJsonObject& Risers = Paper(TEXT("risers"));
		const TArray<TSharedPtr<FJsonObject>> Asks = Children(Risers, TEXT("floors"));
		const TArray<TSharedPtr<FJsonValue>>* Codes = nullptr;
		Risers.TryGetArrayField(TEXT("codes"), Codes);
		const int32 Now = FMath::Min<int32>(Rules.State.floor, AUS_FLOOR_COUNT - 1);

		FList Floors;
		for (int32 I = 0; I < int32(AUS_FLOOR_COUNT); I++)
			Floors.Add(Make({
				{ TEXT("label"), FString::Printf(TEXT("Etajul %d"), I + 1) },
				{ TEXT("state"), I < Now ? TEXT("signed") : I == Now ? TEXT("asking") : TEXT("waiting") },
				{ TEXT("code"), Codes && Codes->IsValidIndex(I) ? FValue((*Codes)[I]) : FValue(FList()) },
				{ TEXT("character"), Characters[I] },
				{ TEXT("hz"), FList{ Hertz[I][0], Hertz[I][1] } },
			}));
		const TSharedPtr<FJsonObject> Consent = Child(Risers, TEXT("consent"));
		const FObject Out = Make({
			{ TEXT("panel"), TEXT("pipes") },
			{ TEXT("rev"), Revision },
			{ TEXT("issuer"), FString::Printf(TEXT("Scara B   /   Proces-verbal   /   Etajul %d"), Now + 1) },
			{ TEXT("title"), TEXT("Semnătura electronică") },
			{ TEXT("titleEnglish"), TEXT("Electronic signature") },
			{ TEXT("speaker"), TEXT("Anica Toderescu · Ap. 17") },
			{ TEXT("text"), Asks.IsValidIndex(Now) ? String(*Asks[Now], TEXT("text")) : FString() },
			{ TEXT("english"), Asks.IsValidIndex(Now) ? String(*Asks[Now], TEXT("english")) : FString() },
			{ TEXT("message"), Reply.Message },
			{ TEXT("messageEnglish"), Reply.English },
			{ TEXT("messageTone"), Reply.Message.IsEmpty() ? TEXT("") : Reply.bBad ? TEXT("bad") : TEXT("good") },
			{ TEXT("cancel"), true },
			{ TEXT("arm"), false },
			{ TEXT("choices"), FList() },
			{ TEXT("print"), Make({
				{ TEXT("floor"), Now },
				{ TEXT("note"), Rules.State.note },
				{ TEXT("floors"), Floors },
				{ TEXT("pipes"), FList{
					Make({ { TEXT("side"), 0 }, { TEXT("title"), TEXT("Tur") }, { TEXT("detail"), TEXT("Left pipe") } }),
					Make({ { TEXT("side"), 1 }, { TEXT("title"), TEXT("Retur") }, { TEXT("detail"), TEXT("Right pipe") } }) } },
				{ TEXT("consent"), Consent ? String(*Consent, TEXT("text")) : FString() },
				{ TEXT("consentEnglish"), Consent ? String(*Consent, TEXT("english")) : FString() },
				{ TEXT("last"), Make({ { TEXT("side"), Reply.Side }, { TEXT("ok"), Reply.bKnockOk }, { TEXT("seq"), Reply.Sequence } }) },
			}) },
		});
		return Out;
	}

	FObject Tuner(const FStoryRules& Rules, const FStoryPanelReply& Reply, int32 Revision)
	{
		static const TCHAR* const Titles[] = { TEXT("Ședința de partid"), TEXT("Vestiarul"), TEXT("Bazinul de protocol") };
		static const TCHAR* const Pictures[] = { TEXT("meeting"), TEXT("changing"), TEXT("pool") };
		static const double Bands[] = { 0.22, 0.72, 0.44 };
		FList Channels;
		for (int32 I = 0; I < int32(AUS_FEED_COUNT); I++)
			Channels.Add(Make({ { TEXT("name"), Titles[I] }, { TEXT("caption"), FString::Printf(TEXT("CANAL %d"), I + 1) },
				{ TEXT("band"), Bands[I] }, { TEXT("locked"), I < int32(Rules.State.feed) }, { TEXT("picture"), Pictures[I] } }));
		return Make({
			{ TEXT("panel"), TEXT("tuner") },
			{ TEXT("rev"), Revision },
			{ TEXT("issuer"), TEXT("Televiziunea de Stat  /  Regia de emisie") },
			{ TEXT("title"), TEXT("Întreruperea Telejurnalului") },
			{ TEXT("titleEnglish"), TEXT("Interrupting the evening news") },
			{ TEXT("speaker"), TEXT("Nicușor Dănescu, antenistul") },
			{ TEXT("text"), FStoryScript::Get().Beat(AUS_STAGE_TOWER, 0).Line.Text },
			{ TEXT("english"), FStoryScript::Get().Beat(AUS_STAGE_TOWER, 0).Line.English },
			{ TEXT("message"), Reply.Message },
			{ TEXT("messageEnglish"), Reply.English },
			{ TEXT("messageTone"), Reply.Message.IsEmpty() ? TEXT("") : Reply.bBad ? TEXT("bad") : TEXT("good") },
			{ TEXT("cancel"), true },
			{ TEXT("arm"), false },
			{ TEXT("choices"), FList() },
			{ TEXT("print"), Make({ { TEXT("channel"), FMath::Min(Rules.State.feed, AUS_FEED_COUNT - 1) },
				{ TEXT("channels"), Channels }, { TEXT("halfWidth"), Rules.View().band_half } }) },
		});
	}

	FObject Valves(int32 Revision)
	{
		const FObject Out = Form(TEXT("valves"), Paper(TEXT("valves")), { TEXT("city"), TEXT("block") }, Revision, nullptr);
		Out->SetBoolField(TEXT("arm"), true);
		Out->SetObjectField(TEXT("print"), Make({
			{ TEXT("source"), Make({ { TEXT("label"), TEXT("Bazin") }, { TEXT("state"), TEXT("închis") } }) },
			{ TEXT("prompt"), TEXT("Deschide circuitul") },
			{ TEXT("circuits"), FList{
				Make({ { TEXT("id"), TEXT("city") }, { TEXT("label"), TEXT("București") }, { TEXT("celsius"), 38 }, { TEXT("wheel"), 0 } }),
				Make({ { TEXT("id"), TEXT("block") }, { TEXT("label"), TEXT("Scara B") }, { TEXT("celsius"), 60 }, { TEXT("wheel"), 1 } }) } },
		}));
		return Out;
	}
}

FName StoryPanels::Name(int32 Panel)
{
	static const FName Names[] = { TEXT("bill"), TEXT("meter_register"), TEXT("pipes"), TEXT("tuner"), TEXT("valves") };
	return Panel >= 0 && Panel < UE_ARRAY_COUNT(Names) ? Names[Panel] : FName();
}

FObject StoryPanels::Campaign(const FStoryRules& Rules, const FStoryPanelReply& Reply, int32 Revision)
{
	switch (Rules.State.panel)
	{
	case AUS_PANEL_BILL: return Bill(Revision);
	case AUS_PANEL_REGISTER: return Register(Reply, Revision);
	case AUS_PANEL_PIPES: return Pipes(Rules, Reply, Revision);
	case AUS_PANEL_TUNER: return Tuner(Rules, Reply, Revision);
	default: return Valves(Revision);
	}
}

FObject StoryPanels::Accounting(const FStoryRules& Rules, int32 Minutes, int32 Fines, int32 JobsDone, int32 TapesFound, int32 Revision)
{
	const bool bBlock = Rules.State.supply == AUS_SUPPLY_BLOCK;
	const TSharedPtr<FJsonObject> Source = Child(Paper(TEXT("aviz")), bBlock ? TEXT("block") : TEXT("city"));
	const FObject Out = Form(TEXT("accounting"), Source ? *Source : *MakeShared<FJsonObject>(), {}, Revision, nullptr);

	FList Choices;
	const auto Lead = [&Choices](const TCHAR* Id, const TCHAR* Title, const TCHAR* Detail, const FString& Badge) {
		// Three leads and the way out, as on the original's board.
		if (Choices.Num() < 3 || FCString::Strcmp(Id, TEXT("walk")) == 0)
			Choices.Add(Make({ { TEXT("id"), Id }, { TEXT("title"), Title }, { TEXT("detail"), Detail }, { TEXT("badge"), Badge },
				{ TEXT("enabled"), true } }));
	};
	if (bBlock && Rules.RelayCount() < 3)
		Lead(TEXT("share"), TEXT("Dă și la vecini"), TEXT("Pirate three radio relays, then share the hot water from home."),
			FString::Printf(TEXT("%d / 3"), Rules.RelayCount()));
	Lead(TEXT("home"), TEXT("Du-te acasă"), TEXT("Take a hot bath. Dad’s savings book is by the phone."), TEXT("Ap. 16"));
	if (JobsDone < 5)
		Lead(TEXT("jobs"), TEXT("Planul cincinal"), TEXT("Five street jobs, five stolen pages. They pay 55 to 175 lei."),
			FString::Printf(TEXT("%d / 5"), JobsDone));
	if (TapesFound < 8)
		Lead(TEXT("tapes"), TEXT("Casete sub tejghea"), TEXT("Eight hidden VHS tapes tune in Radio 89,9."),
			FString::Printf(TEXT("%d / 8"), TapesFound));
	Lead(TEXT("walk"), TEXT("Ieși la plimbare"), TEXT("M opens the map with everything else."), FString());
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (const FValue& Choice : Choices) Rows.Add(Choice.Json);
	Out->SetArrayField(TEXT("choices"), Rows);
	Out->SetBoolField(TEXT("arm"), true);
	Out->SetBoolField(TEXT("cancel"), false);

	FList Figures{ Pair(TEXT("Apă caldă"), bBlock ? TEXT("60") : TEXT("38"), TEXT("°C")) };
	if (Minutes > 0) Figures.Add(Pair(TEXT("Rezolvat în"), *FString::FromInt(Minutes), TEXT("min")));
	Figures.Add(Pair(TEXT("Amenzi"), *FString::FromInt(Fines)));
	Out->SetObjectField(TEXT("print"), Make({
		{ TEXT("supply"), bBlock ? TEXT("block") : TEXT("city") },
		{ TEXT("figures"), Figures },
		{ TEXT("approved"), TEXT("Aprobat: I. Bolojănescu, ap. 16") },
		{ TEXT("signature"), bBlock ? TEXT("Indescifrabil") : TEXT("Citeț") },
		{ TEXT("signatureEnglish"), bBlock ? TEXT("Signed: illegible") : TEXT("Signed: legibly") },
	}));
	return Out;
}

FObject StoryPanels::Dispatch(const FStoryRules& Rules, int32 Revision, const FStoryNetworkNews& News)
{
	const uint32 Supply = Rules.State.supply;
	const bool bCity = Supply == AUS_SUPPLY_CITY, bBlock = Supply == AUS_SUPPLY_BLOCK, bOpen = bCity || bBlock;
	const auto Node = [](const TCHAR* Id, const TCHAR* Label, double X, double Y, int32 Celsius, double Flow, const TCHAR* Kind, const TCHAR* Note) {
		return Make({ { TEXT("id"), Id }, { TEXT("label"), Label }, { TEXT("x"), X }, { TEXT("y"), Y }, { TEXT("celsius"), Celsius },
			{ TEXT("flow"), Flow }, { TEXT("kind"), Kind }, { TEXT("note"), Note } });
	};
	const auto Pipe = [](const TCHAR* From, const TCHAR* To, bool bRunning, double Warm) {
		return Make({ { TEXT("from"), From }, { TEXT("to"), To }, { TEXT("open"), bRunning }, { TEXT("warm"), Warm } });
	};
	const auto Entry = [](const TCHAR* Time, const TCHAR* Text, const TCHAR* English) {
		return Make({ { TEXT("time"), Time }, { TEXT("text"), Text }, { TEXT("english"), English } });
	};
	const int32 Block = bBlock ? 60 : bCity ? 38 : News.Block, City = bCity ? 38 : 9;
	FList Log{ Entry(TEXT("03:10"), TEXT("Presiune scăzută la scara B. Cauză: apometru."), TEXT("Low pressure at entrance B. Cause: water meter.")),
		Entry(TEXT("06:00"), TEXT("Bazin de protocol: 34 de grade. Consum normal."), TEXT("Protocol pool: 34 degrees. Normal consumption.")) };
	Log.Append(News.Log);
	if (bBlock) Log.Add(Entry(TEXT("19:42"), TEXT("Circuit manual: scara B. Restul orașului: în lucru."), TEXT("Manual circuit: entrance B. Rest of the city: in progress.")));
	if (bCity) Log.Add(Entry(TEXT("19:42"), TEXT("Selectat tot. Semnat citeț."), TEXT("Everything selected. Signed legibly.")));
	return Make({
		{ TEXT("panel"), TEXT("dispatch") },
		{ TEXT("rev"), Revision },
		{ TEXT("issuer"), TEXT("Dispecerat central  /  Sector 6  /  Etaj 01") },
		{ TEXT("title"), TEXT("Rețeaua de termoficare") },
		{ TEXT("titleEnglish"), TEXT("The district heating network") },
		{ TEXT("speaker"), TEXT("e-Căldură") },
		{ TEXT("text"), bOpen ? TEXT("Apa curge unde a fost repartizată.") : TEXT("Apa curge. Numai că nu la dumneavoastră.") },
		{ TEXT("english"), bOpen ? TEXT("The water runs where it was allocated.") : TEXT("The water is running. Just not to you.") },
		{ TEXT("cancel"), true },
		{ TEXT("arm"), false },
		{ TEXT("choices"), FList() },
		{ TEXT("print"), Make({
			{ TEXT("supply"), bCity ? TEXT("city") : bBlock ? TEXT("block") : TEXT("") },
			{ TEXT("nodes"), FList{
				Node(TEXT("source"), TEXT("Punct termic S6"), 0.08, 0.5, 92, 1, TEXT("pump"), TEXT("")),
				Node(TEXT("pool"), TEXT("Primăverii · bazin de protocol"), 0.55, 0.12, bOpen ? 19 : 34, bOpen ? 0 : 1, TEXT("demand"),
					bOpen ? TEXT("închis pentru inventar") : TEXT("ap. 16 plătește")),
				Node(TEXT("ministry"), TEXT("AFI Park 1 · M.N.D."), 0.3, 0.2, 22, 0.4, TEXT("demand"), TEXT("")),
				Node(TEXT("titan"), TEXT("Titan"), 0.9, 0.3, City, bCity ? 1 : 0, TEXT("demand"), TEXT("")),
				Node(TEXT("militari"), TEXT("Militari"), 0.35, 0.86, City, bCity ? 1 : 0, TEXT("demand"), TEXT("")),
				Node(TEXT("berceni"), TEXT("Berceni"), 0.62, 0.9, City, bCity ? 1 : 0, TEXT("demand"), TEXT("")),
				Node(TEXT("scara-b"), TEXT("Blocul 32 · Scara B"), 0.85, 0.7, Block, bOpen ? 1 : 0, TEXT("demand"), TEXT("ap. 16")) } },
			{ TEXT("pipes"), FList{
				Pipe(TEXT("source"), TEXT("ministry"), true, 0.4), Pipe(TEXT("source"), TEXT("pool"), !bOpen, bOpen ? 0 : 1),
				Pipe(TEXT("source"), TEXT("scara-b"), bOpen, bBlock ? 1 : bCity ? 0.6 : 0), Pipe(TEXT("source"), TEXT("militari"), bCity, bCity ? 0.6 : 0),
				Pipe(TEXT("source"), TEXT("berceni"), bCity, bCity ? 0.6 : 0), Pipe(TEXT("source"), TEXT("titan"), bCity, bCity ? 0.6 : 0) } },
			{ TEXT("log"), Log },
		}) },
	});
}
