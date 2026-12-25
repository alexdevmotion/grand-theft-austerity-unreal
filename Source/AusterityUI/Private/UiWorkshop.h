#pragma once

#include "CoreMinimal.h"

class AActor;
class ACameraActor;
class APlayerController;
class UStaticMesh;

/**
 * Atelier 06: the turntable behind the garage page. A closed room of boxes and lamps, built high above the city where no
 * weather reaches, with the same car the player will drive.
 */
class FUiWorkshop
{
public:
	/** Null when the material or the cars are missing, and the page keeps its picture. */
	static TUniquePtr<FUiWorkshop> Open(APlayerController* Player);
	~FUiWorkshop();

	/** Put another car on the floor. False when there is no such thing. */
	bool Show(int32 Style, float Length, float Height, bool bHeavy);
	void Tick(float Seconds, bool bReduced);
	/** Where the car belongs on the glass, -1 to 1 from the middle. */
	void Aim(float Across, float Aspect, float Space);
	void Turn(float Yaw, float Pitch);
	void Zoom(float By);
	void ToggleDoor();
	void ToggleDamage();
	bool IsDoorOpen() const { return bDoor; }
	bool IsDamaged() const { return bDamage; }

private:
	void Build();

	TWeakObjectPtr<APlayerController> Player;
	TWeakObjectPtr<AActor> Before;
	TWeakObjectPtr<AActor> Set;
	TWeakObjectPtr<AActor> Car;
	TWeakObjectPtr<ACameraActor> Camera;
	int32 Style = -1;
	float Yaw = 49, Pitch = 9, Distance = 1, Slide = 0;
	float Length = 4.3f, Height = 1.4f;
	bool bHeavy = false, bDoor = false, bDamage = false;
	float Across = 0, Aspect = 16.f / 9;
	/** Share of the window's width that is free for the car. */
	float Space = 1;
};
