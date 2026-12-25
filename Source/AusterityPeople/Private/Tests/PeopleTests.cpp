#if WITH_DEV_AUTOMATION_TESTS

#include "AusterityBody.h"
#include "AusterityData.h"
#include "AusterityFight.h"
#include "AusterityMoves.h"
#include "AusterityPerson.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
	constexpr float Frame = 1.f / 60;

	/** Runs a fight until something happens. Returns the time that took, or -1. */
	float Until(FAusterityFight& Fight, float& Now, uint8 What, float Longest = 3)
	{
		for (float T = 0; T < Longest; T += Frame)
		{
			Now += Frame;
			if (Fight.Step(Frame, true, Now) & What) return T + Frame;
		}
		return -1;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeopleMovesTest, "Austerity.People.Moves", Flags)
bool FPeopleMovesTest::RunTest(const FString&)
{
	const FAusterityMoves& Moves = FAusterityMoves::Get();
	TestTrue(TEXT("At least a hundred moves"), Moves.Num() >= 100);
	// Everything the code or a story line may ask for.
	const TSharedPtr<FJsonObject> File = AusterityData::Load(TEXT("people/gestures.json"));
	const TSharedPtr<FJsonObject>* List = nullptr;
	if (!TestTrue(TEXT("gestures.json loads"), File && File->TryGetObjectField(TEXT("gestures"), List))) return false;
	for (const auto& Entry : (*List)->Values)
	{
		const FString Move = Entry.Value->AsObject()->GetStringField(TEXT("move"));
		for (const bool bWoman : {false, true})
			TestNotNull(*FString::Printf(TEXT("%s has %s"), *FString(*Entry.Key), *Move), Moves.Find(FName(*Move), bWoman));
	}
	for (const TCHAR* Name : {TEXT("enter_left"), TEXT("enter_right"), TEXT("exit_left"), TEXT("exit_right"), TEXT("haul"), TEXT("dragged"), TEXT("drive"), TEXT("jab"), TEXT("cross"), TEXT("kick"),
		TEXT("overhand"), TEXT("iron_1"), TEXT("iron_2"), TEXT("iron_3"), TEXT("iron_heavy"), TEXT("parry"), TEXT("guard_hit"), TEXT("stagger"), TEXT("vault"), TEXT("climb"), TEXT("get_up"), TEXT("fall_back")})
	{
		const FAusterityMove* Move = Moves.Find(Name, false);
		if (!TestNotNull(Name, Move)) continue;
		for (const float T : {0.f, 0.37f, 1.f})
		{
			FAusterityPose Pose;
			Moves.Sample(*Move, Move->Duration * T, Pose);
			TestTrue(TEXT("Hips stay near the body"), Pose.Hips.Size() < 220);
			for (const FQuat4f& Turn : Pose.Turns) TestTrue(TEXT("Turns are unit length"), Turn.IsNormalized());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeopleCastTest, "Austerity.People.Cast", Flags)
bool FPeopleCastTest::RunTest(const FString&)
{
	for (const TCHAR* Id : {TEXT("ilie"), TEXT("mara"), TEXT("alex"), TEXT("nicu"), TEXT("anica"), TEXT("mama"), TEXT("inspector"), TEXT("militian")})
	{
		const FAusterityCastMember* Who = FAusterityCastMember::Find(Id);
		if (TestNotNull(Id, Who)) TestTrue(TEXT("Heights are human"), Who->Height > 1.45f && Who->Height < 2);
	}
	TSet<FName> Faces;
	for (int32 I = 0; I < 10; ++I) Faces.Add(AAusterityPerson::Dress(FName(*FString::Printf(TEXT("crowd-%d"), I))));
	TestEqual(TEXT("crowd-0 to crowd-9 are different people"), Faces.Num(), 10);
	TestEqual(TEXT("An officer is dressed as one"), AAusterityPerson::Dress(TEXT("militia")), FName(TEXT("militian")));
	TMap<FString, FName> Voices;
	for (const FAusterityCastMember& M : FAusterityCastMember::All())
		for (const FString& Speaker : M.Speakers)
		{
			TestFalse(*FString::Printf(TEXT("%s speaks through one mouth"), *Speaker), Voices.Contains(Speaker));
			Voices.Add(Speaker, M.Id);
		}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPeopleFightTest, "Austerity.People.Fight", Flags)
bool FPeopleFightTest::RunTest(const FString&)
{
	using EDefence = FAusterityFight::EDefence;
	{
		FAusterityFight Fight;
		float Now = 10;
		Fight.Press(false, false, Now);
		const float Hit = Until(Fight, Now, FAusterityFight::Contact);
		TestTrue(TEXT("A jab lands after 0.15 s"), FMath::Abs(Hit - 0.35f * 0.43f) < 0.035f);
		Fight.Landed(Now);
		const int32 First = Fight.Combo;
		Fight.Press(false, false, Now);
		TestTrue(TEXT("The second blow follows"), Until(Fight, Now, FAusterityFight::Contact) > 0);
		TestEqual(TEXT("Second in the combination"), Fight.Combo, First + 1);
		Fight.Landed(Now);
		Fight.Press(false, false, Now);
		Until(Fight, Now, FAusterityFight::Contact);
		TestTrue(TEXT("The third blow is the powerful one"), Fight.Combo == 3 && Fight.IsPowerful());
	}
	{
		FAusterityFight Fight;
		float Now = 10;
		Fight.Press(true, false, Now);
		const float Hit = Until(Fight, Now, FAusterityFight::Contact);
		TestTrue(TEXT("A heavy blow takes longer"), Hit > 0.24f && Hit < 0.4f);
		TestTrue(TEXT("and hurts more"), Fight.Damage() > 25);
	}
	{
		FAusterityFight Fight;
		float Now = 10;
		TestTrue(TEXT("An open guard is hit"), Fight.Defend(true, false, Now) == EDefence::Hit);
		Fight.Hold(true, true, Now);
		Now += 0.12f;
		Fight.Step(0.12f, true, Now);
		TestTrue(TEXT("A guard raised in time parries"), Fight.Defend(true, false, Now) == EDefence::Parry);
		TestTrue(TEXT("and earns a counter"), Fight.HasCounter(Now));
		Now += 0.4f;
		Fight.Step(0.2f, true, Now);
		TestTrue(TEXT("A held guard blocks"), Fight.Defend(true, false, Now) == EDefence::Block);
		TestTrue(TEXT("but not from behind"), Fight.Defend(false, false, Now) == EDefence::Hit);
	}
	{
		FAusterityFight Fight;
		float Now = 10;
		TestTrue(TEXT("A dodge starts"), Fight.TryDodge(Now));
		Now += Frame * 6;
		for (int32 I = 0; I < 6; ++I) Fight.Step(Frame, true, Now);
		TestTrue(TEXT("and slips the blow"), Fight.Defend(true, false, Now) == EDefence::Dodge);
		TestFalse(TEXT("One at a time"), Fight.TryDodge(Now));
	}
	return true;
}

#endif
