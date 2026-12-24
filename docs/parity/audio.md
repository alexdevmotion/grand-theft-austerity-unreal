# Audio parity

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| 528 cues with exact Romanian text, English, speaker, licence and trigger | `src/audio/*.json`, `english.ts` | verified as data | `Tools/ref-export/audio-cues.mjs` fails on a line without a recording or a subtitle |
| Import of every cue to `/Game/Audio` | | verified | `Tools/ue py Tools/unreal/build_audio.py` imported 633 of 633 |
| Engine voices for all 32 registrations | `engines.ts`, `engine.ts` | partial | `Tools/audio/render.sh <style>` renders and measures each one offline. Not in the game yet |
| 105 foley composites, three floor characters, climbing water | `foley.ts`, `street.ts`, `wild.ts` | partial | Rendered from the original's own code by `audio-foley.mjs`. Not in the game yet |
| Everything else | | missing | |
