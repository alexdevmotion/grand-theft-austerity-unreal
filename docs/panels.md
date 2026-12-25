# Panels

Papers, consoles and minigames. **Story owns the rules, UI draws them.** UI never decides whether an answer is right and never closes a panel itself. It sends what the player did, and Story answers with a new model or closes the panel.

## The conversation

```
Story                                   UI
OpenPanel("bill", model, done)  ──────► OnPanel(panel, modelJson)          draw it, take focus
                                ◄────── SendPanelAction({"act":"choose","id":"take"})
UpdatePanel(model)              ──────► OnPanelUpdated(panel, modelJson)   redraw in place
ClosePanel(result)              ──────► OnPanelClosed(panel, resultJson)   put it away
```

All on `UAusterityState`. `HasPanel()` and `Panel()` say what is open. `PanelDial` is one live number, written by Story every frame while a panel moves on its own (the tuner needle, the turning valve). Read it in `Tick`, do not wait for a model.

While a panel is open the player is locked (`bPlayerLocked`), the world keeps running, and other modules leave the stick alone.

### Actions UI sends

| Action | When |
| --- | --- |
| `{"act":"choose","id":"<choice id>"}` | A row was picked: click, its number key, or E / Enter / pad A on the selected row. |
| `{"act":"tap","side":0}` or `1` | `pipes` only. ←, A, 1, pad LB or the left pipe is 0. →, D, 2, pad RB or the right pipe is 1. |
| `{"act":"lock"}` | `tuner` only. E, Space, Enter, pad A or a click. |
| `{"act":"cancel"}` | Esc, pad B. Send it only if `cancel` is true. |

Send one action per press. Ignore a key that was already down when the panel opened. Wait for the arrows first on a panel with `"arm": true`: until the player moves the selection, no row is selected and E does nothing. That stops the key that ended the last scene from answering this one.

An action that no longer applies is ignored, so a double click is harmless.

## The model every panel shares

```json
{
  "panel": "bill",
  "rev": 1,
  "issuer": "Blocul 32  /  Scara B  /  20 XII 2039",
  "title": "Lista de întreținere",
  "titleEnglish": "Maintenance list",
  "speaker": "Mara Scărescu · administrator de bloc",
  "text": "Am făcut contestație în aplicație. Mi-au trimis o poză cu robinetul deschis. Al lor.",
  "english": "I filed a complaint in the app. They sent me a photo of a running tap. Theirs.",
  "stamp": "Consum normal",
  "balance": "De plată 14 580 lei",
  "message": "",
  "messageEnglish": "",
  "messageTone": "",
  "cancel": true,
  "arm": false,
  "choices": [
    {"id": "take", "title": "Ia lista de la avizier", "titleEnglish": "Take the list off the notice board",
     "detail": "Find the matching water meter under the Ministry stairs.", "badge": "Ap. 16", "enabled": true}
  ],
  "print": {}
}
```

- `issuer` is the letterhead. `title` is the heading. `text` is what the speaker says or the paper says. All Romanian. `english` is the subtitle for `text`, shown small when English subtitles are on.
- `detail` is English (a control or an objective), as in the original.
- `message` is the reply to the last action. `messageTone` is `bad`, `good` or empty. Give a `bad` one a small shake and keep it until the next model.
- `badge` sits at the end of the row. `stamp` is a rubber stamp across the paper. `balance` is the figure at the top right.
- `choices` are in key order, 1 to 9. A row with `enabled: false` is drawn struck through or greyed and can still be selected so its `detail` explains why. Do not send it.
- `rev` goes up with each model. Play the entrance only for `rev` 1.
- Unknown fields may appear. Ignore them.

`print` is the part that is different for each panel.

## `bill`

Mara hands over the maintenance list outside AFI Park 1. The first paper in the game: it must be readable and funny.

```json
"print": {
  "consumption": [
    {"label": "Apă caldă", "value": "972", "unit": "m³"},
    {"label": "Persoane", "value": "1", "unit": ""},
    {"label": "Serie", "value": "2436", "unit": ""}
  ],
  "notes": [
    {"label": "Sesizare nr. 16", "value": "Apa e rece."},
    {"label": "Răspuns", "value": "Actualizați aplicația."},
    {"label": "Penalități", "value": "De la naștere. Aprobat: Indescifrabil."}
  ],
  "notesEnglish": "Complaint: the water is cold. Reply: please update the app. Late fees: from birth. Approved: Illegible.",
  "pencil": "Ne trebuie apometrul, nu poza lui. Seria e și în registrul lor.",
  "pencilEnglish": "We need the meter, not a photo of it. The number is in their register too.",
  "pencilSigned": "Mara",
  "rows": [
    {"ap": "15", "name": "Popescu R.", "persons": 2, "water": "3", "due": "214"},
    {"ap": "16", "name": "Bolojănescu I.", "persons": 1, "water": "972", "due": "14 580", "marked": true}
  ]
}
```

`rows` is the building's whole table, behind or under the headline figures. Ap. 16 is circled in pencil.

Result: `{"result":"take"}` or `{"result":"cancel"}`.

## `meter_register`

Match the serial on the meter with Alex's roll. The choices are the entries, and the `badge` is the serial printed on each. A wrong one comes back with Alex's comment in `message` and stays open.

```json
"print": {
  "counterfoil": {"label": "Apometru  /  Scara B", "serial": "2436"},
  "entries": [
    {"id": "kitchen", "consumer": "Cantina Ministerului", "volume": "12 m³", "serial": "2463", "struck": false},
    {"id": "pool", "consumer": "Bazinul de protocol", "volume": "972 m³", "serial": "2436", "struck": false},
    {"id": "laundry", "consumer": "Spălătoria Miliției", "volume": "31 m³", "serial": "2346", "struck": false}
  ]
}
```

`counterfoil` is the slip in Ilie's hand, lying next to the register. `struck` turns true for an entry Alex has already rejected.

Result: `{"result":"match"}` or `{"result":"cancel"}`.

## `pipes`

Tanti Anica collects the signatures by knocking on the heating pipes, a floor at a time. The code is printed as well as heard. A wrong knock restarts only that floor. Leaving keeps the floors already signed.

```json
"print": {
  "floor": 0,
  "note": 1,
  "floors": [
    {"label": "Etajul 1", "state": "asking", "code": [0, 1], "character": "cast iron, bright",  "hz": [293.66, 440.0]},
    {"label": "Etajul 2", "state": "waiting", "code": [1, 1, 0], "character": "painted steel, damped", "hz": [261.63, 392.0]},
    {"label": "Etajul 3", "state": "waiting", "code": [0, 0, 1, 0], "character": "long riser, hollow", "hz": [220.0, 329.63]}
  ],
  "pipes": [{"side": 0, "title": "Tur", "detail": "Left pipe"}, {"side": 1, "title": "Retur", "detail": "Right pipe"}],
  "consent": "Canal 0 cere acordul tuturor celor filmați. Blocul semnează. Bazinul n-a fost întrebat.",
  "consentEnglish": "Channel 0 needs consent from everyone on film. The block is signing. The pool was not asked.",
  "last": {"side": 0, "ok": true, "seq": 1}
}
```

- `state` is `signed`, `asking` or `waiting`. Draw the three floors as the stairwell itself, with the two risers running through them.
- Knocks before `note` are played, `code[note]` is next.
- `last` is the knock just made. `seq` changes for each one, so animate when it changes: the pipe rings from the tapped end and the ring travels up. Give each floor its own look for its own sound (`character`), so the puzzle works with the sound off. `ok: false` is the lift bell: `message` says „Ai chemat liftul. Mai încearcă o dată.”
- Story sends the sounds (`pipes.tap`, `pipes.floor`).

Result: `{"result":"signed"}` or `{"result":"cancel"}`.

## `tuner`

Lock three feeds at the TV tower: a Party meeting, the changing room, the pool.

```json
"print": {
  "channel": 0,
  "channels": [
    {"name": "Ședința de partid", "caption": "CANAL 1", "band": 0.22, "locked": false, "picture": "meeting"},
    {"name": "Vestiarul", "caption": "CANAL 2", "band": 0.72, "locked": false, "picture": "changing"},
    {"name": "Bazinul de protocol", "caption": "CANAL 3", "band": 0.44, "locked": false, "picture": "pool"}
  ],
  "halfWidth": 0.085
}
```

The needle is `PanelDial`, 0 to 1, moving continuously and never jumping between channels. The green band is `band ± halfWidth`. Inside it the picture clears, outside it snows: mix static by `|PanelDial - band|`. `pool` is the protocol pool in Primăverii with the invented official in his inflatable ring.

Result: `{"result":"locked"}` or `{"result":"cancel"}`.

## `valves`

The console between the two wheels: 38 °C for all București or 60 °C for Scara B. `arm` is true.

```json
"print": {
  "source": {"label": "Bazin", "state": "închis"},
  "prompt": "Deschide circuitul",
  "circuits": [
    {"id": "city", "label": "București", "celsius": 38, "wheel": 0},
    {"id": "block", "label": "Scara B", "celsius": 60, "wheel": 1}
  ]
}
```

The choice ids are `city` and `block`. After the choice the panel closes and the wheel in the room turns for 1.25 s with `PanelDial` running 0 to 1.

Result: `{"result":"city"}`, `{"result":"block"}` or `{"result":"cancel"}`.

## `dispatch`

The state of the heating network on the wall screen of the dispatch office, and from the noticeboard afterwards. Read only: it shows where the water went before the choice and where it goes after. Closes with `cancel`.

```json
"print": {
  "supply": "",
  "nodes": [
    {"id": "source", "label": "Punct termic S6", "x": 0.08, "y": 0.5, "celsius": 92, "flow": 1, "kind": "pump"},
    {"id": "pool", "label": "Primăverii · bazin de protocol", "x": 0.55, "y": 0.12, "celsius": 34, "flow": 1, "kind": "demand", "note": "ap. 16 plătește"},
    {"id": "scara-b", "label": "Blocul 32 · Scara B", "x": 0.85, "y": 0.8, "celsius": 11, "flow": 0, "kind": "demand"}
  ],
  "pipes": [{"from": "source", "to": "pool", "open": true, "warm": 1}],
  "log": [{"time": "03:10", "text": "Presiune scăzută la scara B. Cauză: apometru.", "english": "Low pressure at entrance B. Cause: water meter."}]
}
```

`x`, `y` are 0 to 1 on the diagram. `warm` is 0 to 1 and colours the pipe. `flow` animates it.

## `accounting`

The notice on the board once Mama has hung up: temperature, minutes, fines, and what is left to do. `arm` is true.

```json
"print": {
  "supply": "city",
  "figures": [
    {"label": "Apă caldă", "value": "38", "unit": "°C"},
    {"label": "Rezolvat în", "value": "41", "unit": "min"},
    {"label": "Amenzi", "value": "2", "unit": ""}
  ],
  "approved": "Aprobat: I. Bolojănescu, ap. 16",
  "signature": "Citeț",
  "signatureEnglish": "Signed: legibly"
}
```

The choices are leads. Each sets the map pin. The last one is always `walk`, „Ieși la plimbare”.

Result: `{"result":"<choice id>"}`.

## `form`

Every counter, desk, kitchen table and noticeboard in București ’89 and after the campaign. The shared model with `print` as one of the following, or empty. `page` says which place it is, so UI can pick the paper: `ration`, `fruit`, `shelf`, `returns`, `basket`, `neighbour`, `landing`, `stove`, `television`, `wireless`, `phone`, `foreman`, `slip`, `cafe`, `parts`, `hire`, `bank`, `paper`, `clothes`, `electro`, `pots`, `host`, `pen`, `confirm`, `table`, `bag`, `bottles`, `relay`, `panel1989`, `job`, `bus`, `metro`, `broadcast` (the television itself: `print` has `programme`, `clock` and `signal` 0 to 1) and more later. Draw an unknown page as a plain typed form.

```json
"page": "ration",
"print": {"slips": [{"label": "Pâine", "value": "1"}, {"label": "Lapte", "value": "1 L"}]}
```

`slips` is a list of label and value rows under the text.

More prints: `savings` `{"branch": "24", "number": "184 297", "mark": "ÎNSCRIS"}` on `passbook`, `cec` and `draw` is Dad's green book. `stations` (`title`, `band`, `mark` 0 to 1) and `channel` (0 is off) are the dial on `wireless`. `broadcast` also has `segment`, `minute` after 19:00, `dial` 0 to 10 and `blackout`.

On `clothes` a row is chosen twice: the first `choose` is a free fitting and comes back with `selected` on that row, the second pays. Pages added since: `marquee`, `circus`, `concert`, `review`, `evening`, `wardrobe`, `statement`, `passbook`, `cec`, `draw`, `collection`, `article`, `guide`, `postcard`. The book behind the map uses `book-plan`, `book-night`, `book-tapes`, `book-city` and `book-protocol`. Its rows can be `selected` (the pin on the GPS) or have `enabled: false`.

`valvebook` is the valve log at Primăverii 50, with `print.book`: rows of `year`, `text` and `english`. `garage` is nea Fănică’s yard at Scara B: a plain form for the diagnosis, the barter, the five steps on the ramps, the two tyres and the service book. A `badge` of `✓` marks what lies on the table or is done.

On `clothes` a row is chosen twice: the first `choose` is a free fitting and comes back with `selected` on that row, the second pays. Pages added since: `marquee`, `circus`, `concert`, `review`, `evening`, `wardrobe`, `statement`, `passbook`, `cec`, `draw`, `collection`, `article`, `guide`, `postcard`.
`panel1989` is the riser cover of Scara B. In 1989 it is a repair in four steps, a plain form. In 2039 it has `print` with `note` (the pencilled text), `card` (what the postcard says), `by` (`anica`, `ilie` or `block`) and `held` once the elbow has been tightened. `text` carries the note and the card together, so a plain form shows everything.

## `shift`

The factory line. `PanelDial` is the press pointer.

```json
"print": {
  "line": "inspection", "index": 0, "count": 8, "passed": 0, "quota": 6, "correct": 0,
  "part": {"diameter": 64, "holes": 4}, "limits": [62, 66], "holes": 4,
  "target": 0.5, "tolerance": 0.1, "remaining": 1.0
}
```

Actions: `{"act":"pass"}` (A), `{"act":"return"}` (D) on `inspection`, `{"act":"strike"}` (Space) on `press`, `{"act":"cancel"}` leaves without pay. `remaining` is refreshed with each model and runs down in `seconds` seconds. `last` is `{"ok": true, "seq": 3}`. `moving` is true for the 0.71 s in which the belt brings the next part and no answer counts. On `inspection` `PanelDial` is the time left, 1 to 0.

## `rhythm`

Two songs on the same panel: țambal with the tram drivers' orchestra at Sala Palatului (`kind` is `concert`) and the summer dance at Costinești (`dance`). Four lanes, notes fall to the line, the song never waits.

`PanelDial` is the position in the song **in seconds**. Draw every note from it, each frame.

```json
"print": {
  "kind": "concert", "length": 44.0, "window": 0.22, "perfect": 0.098,
  "lanes": [{"label": "A"}, {"label": "S"}, {"label": "D"}, {"label": "Space"}],
  "notes": [{"at": 2.0, "lane": 0, "grade": 0}],
  "score": 0, "hits": 0, "total": 80, "streak": 0,
  "last": {"lane": 0, "text": "Perfect!", "tone": "good", "seq": 1}
}
```

- `grade` is 0 not played yet, 1 good, 2 perfect, -1 missed.
- `concert` lanes are A, S, D, Space (pad: LB, X, B, A). `dance` lanes are ←, ↑, ↓, → (pad: the d-pad).
- Action: `{"act":"hit","lane":0}`. Send it on the press itself, the timing is judged on arrival.

Result: `{"result":"done","score":85}` or `{"result":"cancel"}`.

## `typewriter`

The clandestine front page at Tipografia: type the three words the censor blacked out, without accents.

```json
"print": {
  "row": 0, "letters": 2, "strikes": 1, "word": "PAINE",
  "masthead": "SCÂNTEIUȚA", "motto": "ORGAN NEAUTORIZAT AL SCĂRII B",
  "headlines": [{"lie": "EXCEDENT AGRICOL", "text": "La patru dimineața, la coadă după", "word": "PÂINE", "typed": 2, "done": false}],
  "last": {"key": "A", "ok": true, "seq": 3}
}
```

`PanelDial` is what is left of the ribbon, 1 to 0. It waits at 1 until the first letter of a line. Letters of `word` past `letters` are blacked out on the page. Action: `{"act":"type","key":"P"}` for each letter key. On a pad, show the next letters of the word mixed with three wrong ones, or send the letter under the cursor of an on-screen keyboard.

Result: `{"result":"done"}` or `{"result":"cancel"}`.

## `switchboard`

The block's junction box at Electrica: four columns and three rows of contacts. The feed enters row 2 from the left, the three bulbs hang on the right.

```json
"print": {
  "columns": 4, "rows": 3, "selected": 4, "moves": 0,
  "cells": [{"mask": 6, "live": false}],
  "bulbs": [{"label": "Lift", "lit": false}, {"label": "Bucătărie", "lit": false}, {"label": "TV", "lit": false}]
}
```

`cells` run along the rows. `mask` has a wire to the north 1, east 2, south 4, west 8. Actions: `{"act":"focus","dx":1,"dy":0}` for the arrows and `{"act":"turn","cell":4}` for a click, or without `cell` for E on the selected one. A turn is a quarter clockwise.

Result: `{"result":"done"}` or `{"result":"cancel"}`.

## `chess`

Three studies on the stone tables at Costinești. White is ivory, black is blue.

```json
"print": {
  "study": 0, "studies": 3, "movesLeft": 1, "cursor": 0, "selected": -1,
  "pieces": [{"id": 0, "kind": "k", "white": true, "at": 4}],
  "targets": [56], "previous": {"from": 0, "to": 56}, "hint": {"from": -1, "to": -1}, "won": false
}
```

A square is `file + 8 * rank`, a1 is 0. A piece keeps its `id`, so slide it when `at` changes. Actions: `{"act":"square","at":56}` for a click, `{"act":"focus","dx":1,"dy":0}` for the arrows, `{"act":"square"}` for E on the cursor, `{"act":"hint"}` (H), `{"act":"restart"}` (R).

Result: `{"result":"done"}` or `{"result":"cancel"}`.

## `cinema`

A tape from the archive, on the television at the crate, or on the wall facing the Palace. `tuning` is true while the tracking is off: `←` and `→` bring `offset` to 0.

```json
"print": {
  "place": "crate", "number": 1, "label": "LOTO 6/49", "voice": "Tanti Geta",
  "transcript": "În fiecare joi puneam aceleași șase numere…", "transcriptEnglish": "Every Thursday I played…",
  "tuning": false, "offset": 0, "found": 3
}
```

`found` counts the tapes in the bag, 0 to 8. `PanelDial` is the playback time in seconds. Actions: `{"act":"track","step":-1}` or `1`. To eject, send the choice `eject` or `{"act":"cancel"}`.

## HUD values that are not panels

| Where | What |
| --- | --- |
| `Objective()` | `Id` is the stage, `Act` the act's title, `Title` and `Hint` in English. `Progress` is the 25-second broadcast from 0 to 1, or negative. |
| Event `toast` | `Text` is a short English notice, `Value` its seconds on screen. |
| Event `receipt` | A slip in Ilie's hand for `Value` seconds: `Text` is `{"office","id","name","copy","english","stamp"}`. The fine after an arrest and the back of the register use it. |
| Event `story.stage`, `story.ending`, `story.act` | `Id` is the stage, `city`/`block`, or the act number `1` to `4`. |
