# Grand Theft Austerity • S-a dat apă!

**București, 20 decembrie 2039.** Pe scara B nu curge apă caldă de o lună. În aplicație, Ilie de la 16 a consumat 972 m³. La contestație a primit o poză cu robinetul deschis. Al lor.

An Unreal Engine 5.9 remake of [Grand Theft Austerity](https://github.com/alexdevmotion/austerity-after-hours), native on Apple Silicon. The rules of the game are written in [Blood](https://github.com/anomalyco/blood).

![The boulevard at AFI at sunset, with wet asphalt, a lorry and the hotel sign](docs/pictures/hero.jpg)

| | |
| --- | --- |
| ![The driver's seat of the yellow Dacia, with traffic in the mirror](docs/pictures/dacia.jpg) | ![The cable car on its way to Bâlea Lac](docs/pictures/cable-car.jpg) |
| ![Nine of the cars, lined up for the picture in front of AFI Park 1](docs/pictures/cars.jpg) | ![The big wheel of Luna Park at dusk](docs/pictures/luna-park.jpg) |
| ![The metro at Piața Unirii II, with the train for Pipera at the platform](docs/pictures/metro.jpg) | ![The beach at Costinești early in the morning, with the obelisk and the wreck](docs/pictures/beach.jpg) |

All pictures come from the running game. [More, next to the original](docs/comparison.md).

**This is a work in progress.** The table below says what plays today. [What works](docs/parity.md) lists every feature with its proof, and [What is left](docs/remaining.md) lists what is missing.

| | Today |
| --- | --- |
| **The city** | All of București from the original, with the coast at Costinești, the free port and the Transfăgărășan. Six kinds of weather, traffic, passers-by, metro, shops. |
| **Driving** | Tyres, load, gears, brakes, fuel and damage run at 120 steps a second in Blood. 31 cars and the Ministry van, each with its own cabin. Doors, takeovers, repairs, five camera views. |
| **The Miliția** | Five stars: patrols, roadblocks, a helicopter, detention with a fine the neighbours pay. |
| **The story** | Four acts, both endings, a checkpoint at every stage. A script with real key presses played the city ending from the first bill to the last shout in one sitting of 19 minutes. It failed seven times on the way, mostly at the wheel, and carried on from the last checkpoint each time. One long drive was cut to its last 45 metres, and in two places the police were called off. The block ending was played the same way from the Ministry gate on. |
| **București ’89** | Six starts, queues, the factory, Ignat, the savings book, the bus. The shift, the riser, the queue and the family portrait were played in the packaged game, the rest is tested by its rules and papers. |
| **New in the remake** | A riser repaired in 1989 and found in 2039, a heating network that answers, notices and laundry that remember, a yellow Dacia that needs care. |
| **After dark** | The boxing ring, the sound check, the Protocol garage, the power cut in the block and the night shift at the press were played to their prize in the packaged game. The motorcade and the outer circuit are built, but no run has finished them yet. |
| **Away** | The mountain with bears, bow, spray, cable car and chalet, the coast with hotel, chess, disco, boats, swimming and volleyball, and the metro with its lost property were played in the packaged game. The rally on the pass starts and drives, but no run has crossed its finish line. |
| **Sound** | 577 recordings that may be published. Another 58 from *Ce ne enervează* stay out until their use here is confirmed. |
| **Speed** | **Not at 60 fps yet.** Offscreen at 3024x1964 the five valid segments average 39 to 58 fps with 1% lows of 23 to 34. Driving at high speed, destruction and the cockpit at night have no valid measurement, and nothing has been verified on the display. [Performance](docs/performance.md) has the numbers. |

## Build it

You need an Apple Silicon Mac, Xcode 27, Unreal Engine 5.9 and Git LFS. [Building](docs/building.md) has the details.

```
git clone https://github.com/alexdevmotion/grand-theft-austerity-unreal.git
cd grand-theft-austerity-unreal
Tools/bootstrap.sh
```

The first run makes all Unreal assets from their sources. 

The art is 1.3 GB. GitHub gives this repository 10 GB of Git LFS downloads a month, so `Tools/bootstrap.sh` first tries the archive on the [releases page](https://github.com/alexdevmotion/grand-theft-austerity-unreal/releases), which has no such limit. `git lfs pull` works too.

| | |
| --- | --- |
| Play | `Tools/ue game /Game/Maps/Romania` |
| Open the editor | `Tools/ue run` |
| Make an app | `Tools/package.sh` |
| Run the tests | `Tools/ue test Austerity` |
| Play a scripted session in the app | `Tools/play.sh escape` |

## Play it

| Action | Keyboard and mouse | Gamepad |
| --- | --- | --- |
| Move or drive | W A S D | Left stick, triggers |
| Use, talk, take | E | A |
| Get in or out | F | Y |
| Sprint | Shift | Press the left stick |
| Jump, handbrake | Space | X |
| First or third person | C | See Controls |
| Strike, heavy, guard, dodge | Left mouse, V, G, Z | RT, RB, LB, B |
| Call the car, hold to repair | T | D-pad down |
| Menu | Esc | Menu |

Every key can be changed under **Settings → Controls**. Dialogue is in Romanian, controls and objectives are in English, and English subtitles can be switched on or off.

## How it is made

- [Architecture](docs/ARCHITECTURE.md): modules, units, and why no Unreal assets are committed.
- [The Blood trial](docs/blood-evaluation.md): what was tried, with commands and results.
- [Performance](docs/performance.md): the target, how it is measured and the numbers.
- [Testing](docs/testing.md): the scripts that play the game with real key presses.
- [Provenance](docs/provenance.md): the source and licence of every asset, and which recordings are left out.

## Credits

Based on Alex Constantin's [Grand Theft Austerity](https://github.com/alexdevmotion/grand-theft-austerity) and [Open World](https://github.com/alexdevmotion/grand-theft-austerity-open-world) story. Adrian Ciubotaru co-developed the original jam game. Independent political parody. No affiliation with the organizations and locations referenced.

The satirical cuts draw on [Recorder Talks, Ce ne enervează #46](https://www.youtube.com/watch?v=9rkZQB15JQQ) and [#43](https://www.youtube.com/watch?v=zJFbYezkC-Y). The show approved 58 recordings for the original game. They are not in this repository.

The AFI district is stylized from [office building references](https://www.iopartners.com/en/property/afi-park-1) and [the complex and mall entrance](https://danya-cebus.com/project/afi-park-romania/).
