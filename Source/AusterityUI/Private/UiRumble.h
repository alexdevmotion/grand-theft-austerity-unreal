#pragma once

struct FAusterityEvent;
class UUiStage;

/** The pad's motors: one pulse for each thing that touches the player, as short as the original's. */
namespace UiRumble
{
	void Listen(UUiStage& Stage);
}
