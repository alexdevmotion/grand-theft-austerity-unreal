# Parity: cars

Meshes, cockpits and materials of all 31 registrations, the Ministry van and the Miliția cruiser. How they drive is in
the vehicle area. Part names, pivots and material parameters are described in [data-vehicles.md](../data-vehicles.md).

`verified` means seen in the packaged game, `playable` means built, imported and seen in Blender renders only.
Two sets of pictures from packaged games are the proof below:

- *turntable*, commit 1e2c8f0: all 32 vehicles shut, with open doors and dented.
  `<app>/Contents/MacOS/Austerity "/Engine/Maps/Entry?game=/Script/Engine.GameModeBase" -Atelier=<folder> -AtelierCars=0,1,2`
- *seat*, commit 2acb9e5: the Scara B Dacia at dusk, by day and at night, standing, moving and turning, from the driver's eyes
  (a script for `-AusterityPlay` that starts `garage?Style=0?Mode=Sunset` and `?Mode=Night` and presses C).

Nine cars also stood side by side on the boulevard in the package of commit 2acb9e5, placed there for the picture.

Not checked again in the last package: the cockpits of the other 31 vehicles, and the signs on the turntable, which were
blurred in 1e2c8f0 and whose textures the turntable has asked for in advance since then.

| Feature | Source | Status | Proof |
| --- | --- | --- | --- |
| Scara B Dacia 1300: body with shut lines, separate doors, bonnet, boot, glass, lamps, wheels, controls | `src/models/vehicles/saloon.ts`, `bodyPanels.ts`, `coachwork.ts`, `cockpit.ts` | verified | turntable and seat |
| 28 more cars built on a body of their own from the original's hard points | `saloon.ts`, `classics.ts`, `profiles.ts`, `sport-panels.ts` | verified | turntable; the prize edition of the Dacia and the Miliția cruiser are not on it and are `playable` |
| ARO 244, ROMAN 8.135 F, DAC 26.280, Dacia D6 Estafette, Ministry van (also the Miliția's patrol van): the original's panels, with new glass, bumpers, cabins and running gear | `aro-body.ts`, `truck-cab.ts`, `estafette.ts`, `service.ts` | verified | turntable |
| Cockpits: dashboard with printed faces, needles, wheel, stalks, heater, radio, seats, door cards, headlining, belts, pedals, levers | `cockpit.ts`, `*-dashboard.ts`, `truck-cockpit.ts`, `aro-cab.ts`, `van-cab.ts`, `runningGear.ts` | verified | seat, for the Dacia: dials, needles, wheel, hands, pennant and three working mirrors. The other cockpits were seen in Blender only and are `playable` |
| Rally seats with harness, stopwatch and pace notes in the 1310 A.C.R. | `rally.ts`, `rally-dashboard.ts` | playable | `look.sh - "dacia1310-acr:dry --views=cockpit"` |
| Belongings: the meter on the passenger seat, bottle, papers, cassettes, cigarettes, flask, loaf, helmet, parcel, cardboard tree | `keepsake.ts`, `holiday.ts`, `prize.ts`, new | playable | `look.sh`, view `cockpit` |
| Number plates of 1989 and after 1992, as separate parts with two pictures each | `markings.ts`, `period-plates.ts` | verified | turntable and seat for the later plates; those of 1989 are `playable` |
| Paint, chrome, trim, glass, lenses, prints and dials as seven Unreal masters with wetness, dirt, damage and lamp inputs | `enamel.ts`, `rain.ts` | verified | turntable and seat, dry by day and wet at night; `Tools/unreal/vehicle_materials.py`. Known fault: at night in the rain the breath on the windscreen is too thick and blocky while the engine is cold |
| Dents, cracked glass, lamps and panes that break, bumpers that come off | `damage.ts` | verified | turntable, dented. There the paint came off in a camouflage pattern and the plates sank into the bumper; `look.sh - "bmw-m3-e30:crash dacia1310-acr:crash"` shows both fixed in the editor. The stripes on a badly crushed bonnet still break up |
| Inside of the bonnet and the boot lid, engine bay | not in the original | missing | the lids have no underside, so the garage keeps them shut |
| Fuel, temperature and pressure needles that move | painted on the face in the original too | missing | |

## Sizes against the real cars

The original sets the sizes and the missions rely on them, so these meshes keep them. Its widths and lengths include the
bumpers, trims and wheels, and its 1300 family has a wheelbase 8 cm longer than the real one.

| Car | Here, length x width x height, wheelbase (mm) | Published (mm) | Source |
| --- | --- | --- | --- |
| Dacia 1300 | 4340 x 1710 x 1450, 2520 | 4340 x 1636 x 1435, 2441 | [Wikipedia](https://wikiwand.com/en/Dacia_1300) |
| Daewoo Tico | 3390 x 1490 x 1430, 2330 | 3340 x 1400 x 1394, 2334 | [Wikipedia](https://en.wikipedia.org/wiki/Daewoo_Tico) |
| ARO 244 | 4270 x 1810 x 1980, 2350 | 4138 to 4165 x 1775 x 1810 to 1850, 2350 | [encycarpedia](https://www.encycarpedia.com/aro/94-244-2-3-suvar), [cararac](https://cararac.com/spec/aro/24/) |
| BMW M3 E30 | 4345 x 1743 x 1356, 2562 | 4345 x 1680 x 1370, 2565 | [vehiclesizes](https://www.vehiclesizes.com/cars/bmw/m3/m3-coupe-e30-1986) |
| Porsche 911 Turbo (930) | 4291 x 1800 x 1320, 2274 | 4291 x 1775 x 1320, 2272 | [CarsGuide](https://www.carsguide.com.au/porsche/930/car-dimensions/1976) |
| Trabant 601 | 3600 x 1550 x 1450, 2045 | 3555 x 1505 x 1440, 2020 | [Wikipedia](https://en.wikipedia.org/wiki/Trabant_601) |
| Dacia Logan | 4290 x 1770 x 1540, 2630 | 4247 x 1740 x 1534, 2630 | [auto-data](https://auto-data.net/en/dacia-logan-i-1.6-8v-87hp-15893) |
| Polski Fiat 126p | 3054 x 1377 x 1335, 1840 | 3054 x 1377 x 1335, 1840 | [carsized](https://www.carsized.com/en/cars/fiat-126-1972-2-door-sedan/) |
| GAZ-24 Volga | 4860 x 1855 x 1530, 2820 | 4735 x 1800 x 1490, 2800 | [vehiclesizes](https://www.vehiclesizes.com/cars/gaz/24/2401-sedan-1970) |
| Mercedes-Benz 500 E | 4750 x 1798 x 1426, 2800 | 4750 x 1796 x 1431, 2800 | [carsized](https://www.carsized.com/en/cars/mercedes-benz-e-1984-sedan/) |
| Renault 5 Turbo | 3674 x 1808 x 1379, 2430 | 3660 x 1750 x 1320, 2430 | [Wikipedia](https://en.wikipedia.org/wiki/Renault_5_Turbo) |

No reliable published figures turned up for the ROMAN 8.135 F, the DAC 26.280 and the Lăstun.
