# Night events, Planul cincinal, PECO and the garage

Owner: sim. The rules live in `Source/AusterityStory/Private/{AusterityNight,AusterityPlan,PlanArchive,LifeSunday,AusterityBook}` and in the sim library.

Statuses: missing, partial, playable, verified. A row is playable only when its script in `Tests/functional` has passed in `/Game/Maps/Romania` and the pictures have been looked at. "Headless" means `Austerity.Story.{Night,Plan.Jobs,Plan.Tapes,Merits}` in the test level: it proves the rules, not that a player can get there.

The code of the four night events, the five jobs and PECO was read side by side with the original on 25 December. Prizes, fees, time limits, radii, speeds, the banks of speakers, the van's 650 m, tips, the wear of the tape, the key times of the state car, the retry, the queue, fuel and the waybill agree. `Tests/sim/run.sh` replays 206,548 checks of the jobs and 141,334 of the ring against recordings of the original without a failure. The routes and places of every script were checked against `Data/world/collision.json`. No difference in the rules is known.

To run one in the packaged game: `Tools/play.sh <script>`. In the editor's game: `Tools/ue game "/Game/Maps/Romania?Start=free" -RenderOffscreen -windowed -ForceRes -ResX=1600 -ResY=900 -AusterityPlay=Tests/functional/<script>.json`.

| Item | Original | Status | Proof |
| --- | --- | --- | --- |
| The night shift: Doru, Vera and Anton in the ring, eighteen people on the stands, 125 lei | `src/night/ring.ts`, `club.ts`, `src/render/ringside.ts` | playable | `night-fight`, 25 December, packaged game. Pictures `2-doru`, `4-later`, `5-won` |
| Motorcade: the Ministry van, four stars, 650 m, 180 lei | `club.ts` | partial | `night-heist` in the packaged game: the van is there, F takes it, four stars and the medal follow. The getaway has not been driven to the prize. On 25 December patrols rammed the van, it lost a wheel after 73 s and the automatic driver crawled on for five minutes until the run was stopped. A player stops and holds T for 2.5 s, which puts the wheel back; the script does not do that yet. The original has no time limit here either, but its cars cannot lose a wheel |
| Sound check: 15 speakers in three banks in front of the beating bars, 72 lei | `src/night/gallery.ts`, `src/render/sound-wall.ts` | playable | `night-gallery`, 25 December, packaged game. Pictures `1-quay`, `3-singing`, `4-done` |
| Outer circuit: 32 gates, best lap, 210 lei | `club.ts`, `venues.ts` | partial | `night-circuit` in the packaged game: the clock runs and three of 32 gates count. Then the automatic driver left the ring road near the airport, was towed out of the water and got stuck at a hangar. No full lap yet |
| Retry with E within eight seconds, X gives up | `club.ts`, `activity.ts` | playable | `night-again` passed in the packaged game on 25 December: Ilie leaves the van, the card says "E to go again", E brings one new van into the bay, the stars go out and the card disappears. Pictures `1-lost` and `2-again` looked at. X is in `night-on-foot` and `job-on-foot`, still to be played |
| Ediție specială at the typewriter, 55 lei | `src/plan/workbench.ts` | playable | `job-press`, 25 December |
| A repeat that is no faster pays the desk fee of 8 lei | `activity.ts` | playable | `job-press-again`, 25 December |
| Lumină la bloc at the junction box, 80 lei | `workbench.ts` | playable | `job-power`, 25 December |
| Copie după copie: three copies, a tape that suffers, five stars, 110 lei | `activity.ts` | partial | `job-video` in the packaged game: the run starts at the Video Club. The three copies have not been driven yet |
| Taxi colectiv: three fares, the horn, four bays, tips by the clock | `src/plan/taxi.ts` | playable | `job-taxi`, 25 December, packaged game |
| Raliul R.S.R. against the state car, 175 lei | `activity.ts`, `pace.ts` | partial | `job-rally` in the packaged game: the clock and the state ghost run and two gates count, the second one 34 s behind the ghost because the automatic driver waits in traffic. On the last leg the game crashed on 25 December (a check in the engine's scene culling, seen once, see below). No finish yet |
| Own best as the second rally's ghost | `src/plan/archive.ts` | partial | `job-rally-ghost` |
| Archive slips, best times, profile apart from the campaign | `archive.ts` | partial | the jobs' scripts read them from the profile |
| Eight lost tapes and Radio 89,9 | `src/plan/cinema.ts` | partial | `tapes` in the packaged game on 25 December: the first four tapes are found, play with their picture and text, and are put away again. The run was closed from outside before the fifth. Tapes five to eight and the radio are not shown yet |
| Book of jobs: pages, pins, clues, from the map and the pause menu | `src/plan/book.ts`, `src/night/menu.ts` | partial | `book` |
| Protocol garage: all five annexes, any car at the kerb, three lent at most | `book.ts` | playable | `protocol` passed in the packaged game on 25 December: 31 cars in the book, Five orders the Dacia Nova, it stands at the kerb and Ilie sits in it. Pictures `3-delivered` and `4-behind-the-wheel` looked at. The script orders one car; the limit of three is not in it |
| Quick starts bring their own 75 lei and car, the campaign waits | `src/main.ts` | partial | `campaign-apart` |
| PECO: Cora's cars, the queue, the pump, a parcel and the waybill | `src/life/sunday.ts`, `peco-strip.ts` | partial | `peco` failed in the packaged game on 25 December before it began: the title menu was still open when the script went to Cora's window. Nothing of PECO itself has been shown yet |
| Garage drives and the best escape of each car | `src/garage.ts` | partial | `garage-drives`, owner drive |

## A crash seen once

On 25 December the packaged game stopped with a segmentation fault 106 seconds into the rally. The report names a check of the engine on a background render task, `FSceneCullingBuilder::ProcessPostSceneUpdate`, `UploadDataProxy == nullptr`. It reads like a race in the asynchronous culling update; no code of the game is in the stack. From the fifth package on `r.SceneCulling.Async.Update=0` takes that update off the background task. Whether that prevents the crash has not been shown yet.
