#include "LifeContacts.h"

/** From src/life/life.ts, src/life/queue.ts and src/audio/queue-lines.ts. */

const TArray<FLifeContact>& LifeContacts::All()
{
	static const TArray<FLifeContact> Contacts = {
		{ TEXT("marquee"), 5.2, TEXT("Circul de Stat · Show times") },
		{ TEXT("circus"), 4.65, TEXT("Watch the acrobats") },
		{ TEXT("concert"), 4.65, TEXT("Play țambal · Hora tramvaielor") },
		{ TEXT("landing"), 3.45, TEXT("Scara B · Read your note") },
		{ TEXT("stove"), 3.31, TEXT("Cook supper for two") },
		{ TEXT("neighbour"), 3.32, TEXT("Knock at No. 17") },
		{ TEXT("riser"), 1.95, TEXT("Riser cover · Look behind it") },
		{ TEXT("phone"), 2.19, TEXT("Telephone · Libret CEC") },
		{ TEXT("wireless"), 1.86, TEXT("Gloria 3 · Tune the radio") },
		{ TEXT("television"), 3.65, TEXT("TV · Evening programme") },
		{ TEXT("clothes"), 4.8, TEXT("Confecții · Try on clothes") },
		{ TEXT("fitting"), 3.2, TEXT("Changing room") },
		{ TEXT("electro"), 4.25, TEXT("Electrice · Portable radios") },
		{ TEXT("pots"), 4.05, TEXT("Shop for kitchenware") },
		{ TEXT("returns"), 2.35, TEXT("Nina · Return empty bottles") },
		{ TEXT("shelf"), 2.85, TEXT("Buy tinned food") },
		{ TEXT("basket"), 2.7, TEXT("Talk to Mioara") },
		{ TEXT("foreman"), 3.3, TEXT("Meet the foreman") },
		{ TEXT("inspection"), 4.65, TEXT("Take a shift · Quality control") },
		{ TEXT("press"), 4.65, TEXT("Take a shift · Mechanical press") },
		{ TEXT("paper"), 4.85, TEXT("Vasile · Newspapers from tomorrow") },
		{ TEXT("cafe"), 4.2, TEXT("Order at the cofetărie") },
		{ TEXT("parts"), 3.45, TEXT("Buy car supplies") },
		{ TEXT("hire"), 3.45, TEXT("Hire a car") },
		{ TEXT("peco"), 3.45, TEXT("PECO · Sunday deliveries") },
		{ TEXT("bank"), 3.25, TEXT("CEC · Savings account") },
		{ TEXT("host"), 4.65, TEXT("Talk to Veta") },
		{ TEXT("pen"), 3.65, TEXT("Visit the pig pen") },
		{ TEXT("table"), 3.8, TEXT("Visit the family table") },
		{ TEXT("porter"), 3.45, TEXT("") },
		{ TEXT("well"), 3.45, TEXT("Draw water from the well") },
		{ TEXT("fire"), 3.45, TEXT("") },
	};
	return Contacts;
}

const FLifeContact* LifeContacts::Find(FName Id)
{
	return All().FindByPredicate([Id](const FLifeContact& Contact) { return Contact.Id == Id; });
}

const TCHAR* LifeContacts::Gossip(int32 Step)
{
	static const TCHAR* const Lines[] = {
		TEXT("Tanti Mioara|Cine-i ultimul la lapte?"), TEXT("Rodica|N-au zis ce bagă, să știi."), TEXT("Tanti Mioara|Lasă sacoșa, ți-o păzesc eu!"),
		TEXT("Rodica|Mi-am adus și scăunelul."), TEXT("Rodica|Vezi dacă au adus butelii."), TEXT("Tanti Mioara|M-am întors. Tot aici sunteți?"),
		TEXT("Doina|Cartela la îndemână, vă rog!"), TEXT("Tanti Mioara|Se dă ulei! Ai sticlă?"),
	};
	return Lines[FMath::Clamp(Step, 0, int32(UE_ARRAY_COUNT(Lines)) - 1)];
}

const TCHAR* LifeContacts::Exchange(int32 Ahead, int32 Visit, bool bGotFruit)
{
	static const TCHAR* const Cold[] = { TEXT("Nae|Eu, tanti! Am tălpile bocnă."), TEXT("Viorica|Pune Scînteia sub picioare."), TEXT("Nae|Au băgat portocale?"),
		TEXT("Viorica|Alături, țin eu rândul."), TEXT("Nae|Las sticlele aici. Mulțumesc!") };
	static const TCHAR* const Lucky[] = { TEXT("Nae|Eu, tanti! Am tălpile bocnă."), TEXT("Viorica|Pune Scînteia sub picioare."), TEXT("Nae|Ai prins portocale?"),
		TEXT("Viorica|Două. Una o pun în brad."), TEXT("Nae|Iar coaja, pe calorifer!") };
	static const TCHAR* const Dark[] = { TEXT("Nae|Eu. Iar ne-au luat lumina!"), TEXT("Viorica|Fix când începea filmul!"), TEXT("Nae|Stați tot la scara B?"),
		TEXT("Viorica|Da, treci de fructe pe dreapta."), TEXT("Nae|Vă duc eu sticlele sus.") };
	const int32 At = 7 - Ahead;
	if (Visit % 3 == 2 || At < 0 || At > 4) return nullptr;
	return Visit % 3 == 1 ? Dark[At] : bGotFruit ? Lucky[At] : Cold[At];
}
