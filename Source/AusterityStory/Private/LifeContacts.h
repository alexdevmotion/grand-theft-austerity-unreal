#pragma once

#include "CoreMinimal.h"

/** A counter, a desk or a table: how near in metres, and what E does there. No verb means somebody who only waits for a plate. */
struct FLifeContact
{
	FName Id;
	double Radius = 3;
	FString Verb;
};

namespace LifeContacts
{
	const TArray<FLifeContact>& All();
	const FLifeContact* Find(FName Id);
	/** What people in the milk queue say as it moves, one line per place. */
	const TCHAR* Gossip(int32 Step);
	/** Nae and Viorica, just ahead of Ilie. Another subject each visit, and every third time nobody feels like it. */
	const TCHAR* Exchange(int32 Ahead, int32 Visit, bool bGotFruit);
}
