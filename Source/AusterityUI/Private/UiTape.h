#pragma once

#include "CoreMinimal.h"

class APostProcessVolume;
class UMaterialInstanceDynamic;
class UUiStage;

/** The picture as a VHS-C cassette sees it: for good once the camcorder is on, and for half a second when a bump wears the tapes on the back seat. */
class FUiTape
{
public:
	/** The camcorder comes with 198.9 km/h, which Story keeps as `viteza`. False when it is still at home. */
	bool Toggle(UUiStage& Stage);
	void Hit() { Scuff = 0.46f; }
	void Tick(UUiStage& Stage, float Seconds);
	bool IsOn() const { return bOn; }

private:
	bool bOn = false;
	float Scuff = 0;
	TWeakObjectPtr<APostProcessVolume> Lens;
	TWeakObjectPtr<UMaterialInstanceDynamic> Look;
};
