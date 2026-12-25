# Audio parity

`verified` needs a measurement from the running game or a check that fails when it breaks. Nobody has listened to any of this: levels come from `Tools/audio/proof.sh`, which plays a scene in the engine without a speaker and measures what each bus and the output rendered.

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| 635 cues with exact Romanian text, English, speaker, origin, licence and trigger | `src/audio/*.json`, `english.ts` | verified as data | `Tools/ref-export/audio-cues.mjs` fails on a line without a recording or a subtitle |
| Import of every cue to `/Game/Audio` | | verified | `Tools/ue py Tools/unreal/build_audio.py` imported 633 of 633 |
| No recording in Git that may not be published | | verified | `Tools/audio/check-public.py`, and it fails when an ElevenLabs file or the old vehicle bank is put back |
| Replacements for the ElevenLabs recordings | | playable | 178 cues within 0.5 dB of the loudness they stand in for, 63 composites within 6 dB. The songs are plainer than the originals |
| Engine voices for all 32 registrations | `engines.ts`, `engine.ts` | playable | `Tools/audio/render.sh <style>` renders and measures each one. The `drive` take runs a stand-in car, not yet a Chaos one |
| 105 foley composites | `foley.ts`, `street.ts`, `wild.ts` | playable | The `foley` take sends their events |
| Three floor characters and climbing water in Scara B | `foley.ts` | partial | The `stairs` take walks the floors. Not yet heard in the built stairwell |
| Four stations, news, songs, pirate tapes, pocket set | `airwaves.json`, `wireless.ts`, `tape.ts` | partial | The `radio` take and `Austerity.Audio` tests. Nothing sends `radio pirate` yet |
| Speech over ducked music and engines | `src/audio.ts` | partial | The `mix` take. Final levels not measured |
| Siren, helicopter, Miliția radio, traffic, crowd, weather | `dispatch.ts`, `street.ts`, `field.ts` | partial | Written and connected to their events. Final levels not measured |
| Trams | `field.json` | partial | Recordings and code exist. No tram announces itself yet |
| Voice limits and occlusion | | partial | 64 voices at most. Not measured in the full city |
| „S-a dat apă!” and „Închide, că se duce!” | caption only | playable | Made by `Tools/audio/shout.py`. A speech recogniser writes down both lines. No actor recorded them, see the register in `docs/provenance.md` |
| Packaged game with sound | | missing | Not run yet |
