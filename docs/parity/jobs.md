# Night events, Planul cincinal, PECO and the garage

Owner: sim. The rules live in `Source/AusterityStory/Private/{AusterityNight,AusterityPlan,PlanArchive,LifeSunday,AusterityBook}` and in the sim library.

Statuses: missing, partial, playable, verified. A row is playable only when its script in `Tests/functional` has passed in `/Game/Maps/Romania` and the pictures have been looked at. "Headless" means `Austerity.Story.{Night,Plan.Jobs,Plan.Tapes,Merits}` in the test level: it proves the rules, not that a player can get there.

The code of the four night events, the five jobs and PECO was read side by side with the original on 25 December. Prizes, fees, time limits, radii, speeds, the banks of speakers, the van's 650 m, tips, the wear of the tape, the key times of the state car, the retry, the queue, fuel and the waybill agree. `Tests/sim/run.sh` replays 206,548 checks of the jobs and 141,334 of the ring against recordings of the original without a failure. The routes and places of every script were checked against `Data/world/collision.json`. No difference in the rules is known.

To run one in the packaged game: `Tools/play.sh <script>`. In the editor's game: `Tools/ue game "/Game/Maps/Romania?Start=free" -RenderOffscreen -windowed -ForceRes -ResX=1600 -ResY=900 -AusterityPlay=Tests/functional/<script>.json`.

| Item | Original | Status | Proof |
| --- | --- | --- | --- |
| The night shift: Doru, Vera and Anton in the ring, eighteen people on the stands, 125 lei | `src/night/ring.ts`, `club.ts`, `src/render/ringside.ts` | playable | `night-fight`, 25 December, packaged game. Pictures `2-doru`, `4-later`, `5-won` |
| Motorcade: the Ministry van, four stars, 650 m, 180 lei | `club.ts` | partial | headless. `night-heist` has not been played to the end yet |
| Sound check: 15 speakers in three banks in front of the beating bars, 72 lei | `src/night/gallery.ts`, `src/render/sound-wall.ts` | playable | `night-gallery`, 25 December, packaged game. Pictures `1-quay`, `3-singing`, `4-done` |
| Outer circuit: 32 gates, best lap, 210 lei | `club.ts`, `venues.ts` | partial | headless. `night-circuit` has not been played to the end yet |
| Retry with E within eight seconds, X gives up | `club.ts`, `activity.ts` | partial | `night-again`, `night-on-foot`, `job-on-foot` |
| Ediție specială at the typewriter, 55 lei | `src/plan/workbench.ts` | playable | `job-press`, 25 December |
| A repeat that is no faster pays the desk fee of 8 lei | `activity.ts` | playable | `job-press-again`, 25 December |
| Lumină la bloc at the junction box, 80 lei | `workbench.ts` | playable | `job-power`, 25 December |
| Copie după copie: three copies, a tape that suffers, five stars, 110 lei | `activity.ts` | partial | `job-video` |
| Taxi colectiv: three fares, the horn, four bays, tips by the clock | `src/plan/taxi.ts` | playable | `job-taxi`, 25 December, packaged game |
| Raliul R.S.R. against the state car, 175 lei | `activity.ts`, `pace.ts` | partial | `job-rally` |
| Own best as the second rally's ghost | `src/plan/archive.ts` | partial | `job-rally-ghost` |
| Archive slips, best times, profile apart from the campaign | `archive.ts` | partial | the jobs' scripts read them from the profile |
| Eight lost tapes and Radio 89,9 | `src/plan/cinema.ts` | partial | `tapes` |
| Book of jobs: pages, pins, clues, from the map and the pause menu | `src/plan/book.ts`, `src/night/menu.ts` | partial | `book` |
| Protocol garage: all five annexes, any car at the kerb, three lent at most | `book.ts` | partial | `protocol`. The annexes come from the harness, each job's own script proves that it hands out one |
| Quick starts bring their own 75 lei and car, the campaign waits | `src/main.ts` | partial | `campaign-apart` |
| PECO: Cora's cars, the queue, the pump, a parcel and the waybill | `src/life/sunday.ts`, `peco-strip.ts` | partial | `peco` |
| Garage drives and the best escape of each car | `src/garage.ts` | partial | `garage-drives`, owner drive |
