# Controls and preferences for every module

**Bind to a name, never to a key.** `UAusterityControls` (Core) owns the actions, the default keys in `Data/ui/controls.json`, the player's own keys, dead zones and the pad's View-button combinations.

```cpp
void AMyPawn::SetupPlayerInputComponent(UInputComponent* Component)
{
	Super::SetupPlayerInputComponent(Component);
	UAusterityControls* Controls = UAusterityControls::Get(this);
	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(Component);
	Controls->Attach(Cast<APlayerController>(GetController()));
	Input->BindAction(Controls->Action("move"), ETriggerEvent::Triggered, this, &AMyPawn::Move);
	Input->BindAction(Controls->Action("interact"), ETriggerEvent::Started, this, &AMyPawn::Interact);
	Input->BindAction(Controls->Action("sprint"), ETriggerEvent::Completed, this, &AMyPawn::StopSprint);
}
```

| Analogue action | Value | Sources |
| --- | --- | --- |
| `move` | 2D, +Y forward, +X right | WASD, arrows, left stick |
| `look` | 2D mouse movement for this frame | Mouse. Multiply by `MouseSpeed` |
| `look_stick` | 2D, -1 to 1 | Right stick. Multiply by `StickSpeed` and the frame time |
| `steer` | -1 left to +1 right | A D, left stick |
| `throttle`, `brake` | 0 to 1 | W S, right and left triggers |

Keyboard driving is digital: `Drive.bDigital = !Controls->IsPad()`.

Buttons on foot: `sprint` `walk` `jump` `interact` `vehicle` `call` (hold to repair) `bag`\* `bus`\*. Fighting: `strike` `heavy` `guard` `dodge` `aim` `face` `draw` `recharge` `weapon_next` `weapon_previous` `weapon_1` to `weapon_8`. Driving: `handbrake` `shift_up` `shift_down` `look_back` `horn` `siren` `radio` `radio_next` `engine` (`vehicle` gets out). Anywhere: `view` `cancel` `portable_radio` `map`\* `photo`\* `camcorder`\* `hud`\* `pause`\*. The UI handles the ones with an asterisk.

None of the actions consumes its key. Space is both `jump` and `handbrake`, so bind only what your pawn needs and ignore input while `UAusterityState::bPlayerLocked` is set.

**Prompts.** `IAusterityInteractable::InteractionPrompt` returns the verb alone, such as "Read the maintenance bill". The HUD adds the key. In objective hints write the action in braces, `Press {interact} to read the bill`, and the HUD prints `E` or `A`.

**Preferences.** `UAusteritySettings::Read(this)` returns the player's current `FAusterityPreferences`: field of view, camera shake, reduced motion, driving help, volumes and the rest. `OnChanged` fires after every change. They are saved in the Profile slot.
