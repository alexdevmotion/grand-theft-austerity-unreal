# What works

Every feature of the original, and every new one, has a row in one of these tables with its source, its status and the test, trace or picture that proves it.

- **Verified:** a test or a measurement fails when it breaks, or a script played it in the city and the pictures were looked at.
- **Playable:** works in the running game. The row says what was not checked.
- **Headless:** the rules pass their tests in an empty test level. Nobody has yet shown that a player can get through it in the city.
- **Partial:** built, but not proven in the running game, or a named piece is missing.
- **Missing:** not there.

A feature counts as done when it is verified or playable.

<!-- counts: written by Tools/parity.py -->

| Area | Verified | Playable | Headless | Partial | Missing |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Story, both endings, București ’89](parity/story.md) | 0 | 1 | 25 | 4 | 0 |
| [Night events, Planul cincinal, PECO](parity/jobs.md) | 0 | 8 | 0 | 11 | 0 |
| [Driving and cameras](parity/drive.md) | 9 | 14 | 0 | 0 | 0 |
| [The 31 cars and the Ministry van](parity/cars.md) | 7 | 2 | 0 | 0 | 2 |
| [People, movement and combat](parity/people.md) | 0 | 12 | 0 | 6 | 1 |
| [Traffic and the Miliția](parity/streets.md) | 11 | 8 | 0 | 0 | 0 |
| [City, coast and mountains as places](parity/world.md) | 0 | 15 | 0 | 1 | 0 |
| [Metro, Transfăgărășan, Costinești](parity/away.md) | 7 | 19 | 0 | 10 | 0 |
| [Interface](parity/ui.md) | 0 | 31 | 0 | 1 | 0 |
| [Sound](parity/audio.md) | 5 | 9 | 0 | 0 | 0 |
| [Rules in Blood](parity/sim.md) | 35 | 0 | 0 | 2 | 0 |
| [Packaging, performance and tests](parity/qa.md) | 0 | 3 | 0 | 3 | 1 |
| **Total** | **74** | **122** | **25** | **38** | **4** |

<!-- end of counts -->

[What is left](remaining.md) lists the gaps in the order they matter.
