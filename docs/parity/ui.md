# Interface parity

Proof prints come from `Tools/ue game "" -game -UiGallery=<dir>`: the real Slate pages, drawn with the models in `SourceArt/UI/proofs.json`. A row is `partial` until it has been used with live input in the running game.

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| Objective, marker, stars, money, speed and gear, prompt, toast | `src/hud.ts`, `hud.css` | partial | Gallery pages `hud0`, `hud1`, `hud2` |
| Round mini-map with district names, route and militia | `src/cartography.ts` | partial | Gallery pages `hud0`, `hud1` |
| Romanian subtitles, optional English, speaker, sizes, sound captions | `src/subtitles.ts` | partial | Gallery page `hud2` |
| The bill | `src/paperwork.ts` | partial | Gallery page `bill` at 1920x1080 and 3024x1964 |
| Meter register | `src/paperwork.ts` | partial | Gallery page `meter_register` at 1920x1080 and 2560x1080 |
| Accounting, final notice, form | `src/paperwork.ts` | partial | Gallery page `accounting` printed |
| Preferences and key bindings, saved in the Profile slot | `src/settings.ts` | partial | `UAusteritySettings`, `Data/ui/controls.json`. No page yet |
| Pipes, tuner, valves, dispatch, shift | `src/arrival.ts`, `src/paperwork.ts` | missing | |
| Title, opening, pause | `src/home.css`, `src/game.ts` | missing | |
| Settings page and remapping | `src/settings.ts` | missing | |
| City map, bus map, bag, ledger, wardrobe, postcards | `src/cartography.ts`, `src/life` | missing | Art and data are baked |
| Photo mode, album, contact sheet | `src/photo` | missing | |
