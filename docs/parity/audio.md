# Audio parity

`verified` needs a measurement from the running game or a check that fails when it breaks. Nobody has listened to any of this: levels come from `Tools/audio/proof.sh`, which plays a scene in the engine without a speaker and measures what each bus and the output rendered.

| Feature | Original | Status | Proof |
| --- | --- | --- | --- |
| 635 cues with exact Romanian text, English, speaker, origin, licence and trigger | `src/audio/*.json`, `english.ts` | verified as data | `Tools/ref-export/audio-cues.mjs` fails on a line without a recording or a subtitle |
| Import of every cue to `/Game/Audio` | | verified | `Tools/ue py Tools/unreal/build_audio.py` imported 635 of 635 |
| No recording in Git that may not be published | | verified | `Tools/audio/check-public.py`, and it fails when an ElevenLabs file or the old vehicle bank is put back |
| Replacements for the ElevenLabs recordings | | playable | 178 cues within 0.5 dB of the loudness they stand in for, 63 composites within 6 dB. The songs are plainer than the originals |
| Engine voices for all 32 registrations | `engines.ts`, `engine.ts` | playable | `Tools/audio/render.sh <style>` renders and measures each one. In the `drive` take a Dacia cruises at −28.7 LUFS and reaches −17.4 at full load |
| 105 foley composites | `foley.ts`, `street.ts`, `wild.ts` | playable | The `foley` take sends their events |
| Three floor characters and climbing water in Scara B | `foley.ts` | playable | `stairs` take: the taps of the three floors peak at −25, −29 and −22 dBFS with different spectra, and the water climbs from −41 to −33 LUFS over an ambience of −58. Not measured in the built stairwell |
| Four stations, news, songs, pirate tapes, pocket set | `airwaves.json`, `wireless.ts`, `tape.ts` | playable | `radio` take and `Austerity.Audio.Radio`. All stations, the songs and the pirate broadcast play in the packaged game too. A song in the car is as loud as the cruising engine, −29 beside −28 LUFS |
| Speech over ducked music and engines | `src/audio.ts` | verified | `mix` take: speech −17 to −19 LUFS, and a Dacia at full load drops from −18 to −32 under it, so a line stands 14 dB above the engine. `Tools/audio/understand.py Saved/Audio/mix`: a speech recogniser writes down the same words from the whole mix as from the voices alone (93 to 98 % over full load, 96 to 100 % over a cruise and over the radio). The output never peaked above −2.8 dBFS |
| Siren, helicopter, Miliția radio, traffic, crowd, weather | `dispatch.ts`, `street.ts`, `field.ts` | playable | `pursuit`, `street` and `weather` takes: sirens −27 to −30 LUFS beside pursuit engines at −20 to −22, a full street −20 to −23. Five stars in Romania, packaged: speech −17 to −24, effects with sirens and shots −22 to −30, music −28 to −35 |
| Trams and buses | `field.json` | playable | `Austerity.Audio.Traffic` and the `street` take. Streets announces every tram and bus within 120 m five times a second |
| Voice limits and occlusion | | playable | 64 voices at most, and `Austerity.Audio.Traffic` keeps a riot from taking them all. 80 seconds of a five-star search in the packaged city never used more than 17 voices and 8 engines |
| „S-a dat apă!” and „Închide, că se duce!” | caption only | playable | Made by `Tools/audio/shout.py`. In the `payoff` take the recogniser writes down both from the finished mix, over the ticking engine and the pipes. No actor recorded them, see the register in `docs/provenance.md` |
| Packaged game with sound | | verified | Recorded from the packaged app of 05:21 by the engine’s offline renderer: the `payoff`, `radio`, `street`, `weather` and `pursuit` takes, and 80 seconds of `Tests/functional/pursuit.json` in Romania with −3.1 dBFS as the highest peak. The container of 1e2c8f0 holds all 577 public cues, none of the 58 *Ce Ne Enervează* extracts and no withheld recording. The real audio device was never opened, so as not to play aloud at night: listen once |
