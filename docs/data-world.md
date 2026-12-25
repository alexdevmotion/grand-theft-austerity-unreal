# World data

Files in `Data/world/`, exported from the original by `Tools/ref-export/world.sh`. Every file is in the original's metres and axes (`"space": "ref-m-yup-negz"`): +X east, +Y up, +Z south. `yaw` is radians about +Y and 0 faces -Z. Convert with `AusterityAxes::FromRef` and `YawFromRef`.

**The asphalt is 12 cm lower than the original.** The original painted its kerbs on a flat plane. The remake has real ones: pavements, yards and floors stay at the original height (0 in the city), and asphalt is at -0.12. Every point in `roads.json` already includes this. Place anything that stands on a road with a trace, or use the `y` from the file.

## anchors.json

Poses are `{x, y, z, yaw}`. `y` is the ground.

| Key | What |
| --- | --- |
| `sites` | Campaign places: `brief`, `meter`, `alex`, `nicu`, `tower`, `gate`, `lift`, `desk`, `down` |
| `story` | Where Ilie (`hero`) and the yellow Dacia (`dacia`) start |
| `stages` | Campaign stage names in order |
| `contacts` | Standing cast: `mara`, `alex`, `nicu` and ten in the crowd |
| `ministry` | Lobby and dispatch office boxes, barrier, desks, `upstairsY` (5.1), 180 m escape and 55 m broadcast radii |
| `kiosks`, `race`, `offices`, `tapes`, `projector`, `rally`, `copies`, `fares` | Planul cincinal jobs, relays and cassettes |
| `stations`, `lots`, `bottles`, `outings`, `residents` | 1989 life: counters, plots, deposits, the six starts and the people behind the counters |
| `mapStops` | Everything the map can pin |
| `coast`, `peco`, `circus`, `venues`, `lapGates`, `mountain`, `fountains` | The rest by place. `lapGates` are the 32 gates of the Outer circuit |

## roads.json

| Key | What |
| --- | --- |
| `classes` | Per road class: `half` width, lane offsets, `speed` in m/s, `walk` (pavement centre from the axis), `surface` |
| `nodes` | `{id, x, y, z, kind, reach, edges}`. `kind` is `signal`, `junction`, `bend` or `end`. Lanes stop `reach` metres short of the node |
| `edges` | Carriageways: `{id, class, a, b, length, pts}`. `pts` are `[x, y, z]` along the centreline from `a` to `b` |
| `lanes` | Directed: `{id, edge, class, dir, index, count, from, to, offset, speed, pts}`. `index` 0 is nearest the centreline. Traffic keeps right |
| `turns` | How lanes join: `{from, to, node, turn, pts}` with lane ids and `turn` of `straight`, `left`, `right` or `uturn`. `pts` is the curve through the junction |
| `signals` | One 20 s cycle with a phase per junction. Lights stand at all 81 junctions of the old grid |
| `tram` | Two tracks on z = 100, with stops |
| `tracks` | Gravel tracks beyond the old city |
| `pass` | Knots every 12 m along the 10.84 km mountain road with curve `radius` and the original's `up`/`down` speeds, tunnel, dam and terraces |

## transit.json, landmarks.json, lamps.json

Bus stops with their boarding point and bay, metro landings, the platform layout shared by the four stations (metres from each station's `origin`, 40 m below its entrance, stairs at +Z), the river's centreline, landmarks with parking poses, and the 864 street lamps in the original's order.

## collision.json, props.json, scene.json

`collision.json` has every fixed solid as `[x, y, z, w, h, d, yaw, material, floor]` with `y` at the underside. `floor` 1 is upstairs in the Ministry. The Unreal level already contains this collision. The file is for tests, planning and minigames that need plain numbers.

`props.json` has the street furniture that gives way: `{id, kind, x, z, volume, boxes}`. Several boxes with one id fall as one assembly. The breakable actor in the level carries the same id, so `UAusterityEvents` `prop_broken` events and saves can name it.

`scene.json` has overhangs that only a camera has to avoid, and the braziers and wreck fires.

## placements.json, scatter.json, lights.json, clutter.json

`placements.json` says where each prop mesh stands, `[prop id, x, y, z, yaw]` per mesh of `SourceArt/World/props.glb`, and lists the city's trees as `[prop id, x, y, z, height, spread]`. `scatter.json` has the spruces, rocks and grass of the mountains as `[x, y, z, yaw, width, height, depth]`. `lights.json` has every lamp under a roof and along the bridges. `clutter.json` has the scanned things in the streets, flats and yards (manholes, barrels, crates, covered cars, boulders) as `[x, y, z, yaw, scale, pitch in degrees]` per mesh of `/Game/World/Clutter`. `AAusterityStreet` reads all four with `lamps.json` and `scene.json` when the level starts.

The fires in `scene.json` burn as `AAusterityStreet` flames, smoke and a flickering lamp. `Quench(Id)` puts one out, and breaking its brazier does so too.

## The level

`Tools/build-world.sh` imports everything and saves `/Game/Maps/Romania`. `Content/` is not in Git, so run it once in a new checkout, or `Tools/warm.sh` to clone it from the main one. It skips files that have not changed. It needs only what is in Git: `SourceArt/World` holds the geometry as `.glb.gz`, which it unpacks beside the originals. After an export, `Tools/ref-export/world/pack.mjs` packs what changed.

    Tools/build-world.sh                              # everything
    Tools/build-world.sh meshes,level '_-1_0\.'      # one 512 m region
    Tools/build-world.sh materials                    # after editing Tools/unreal/world_materials.py

| In the level | What |
| --- | --- |
| `solid_*`, `block_*`, `ground_*` | Buildings (32 m pieces in the middle of the city, 128 m beyond) and ground. Collision is the picture itself, with a physical material per surface |
| `soft_*`, `paint_*`, `water_*` | Cables, cloth, glass, road paint and water. No collision |
| `AusterityWeather` | Sun, moon, sky, fog, rain, exposure. `AAusterityWeather::Get(this)->SetPreset("night_rain", 20)`. Presets: `dry_day`, `wet_dusk`, `night_rain`, `blackout`, `mountain_after_rain`, `snow`. It writes `UAusterityState::Rain` and `Clock` |
| `AusterityStreet` | Props, trees and lamps as instances. `Break(Id, Velocity)`, `IsBroken(Id)`. Vehicles that implement `IAusterityVehicle` break props on their own |
| Player starts | Tagged `story`, `continue` and `free` |

Physical materials are `/Game/World/Physics/PM_<Surface>`, and the surface types are named in `Config/DefaultEngine.ini`: Asphalt, Paving, Concrete, Cobbles, Gravel, Mud, Grass, Snow, Sand, Metal, Wood, Glass, Fabric, Water, Ice, Foliage, Rock.

Left out on purpose, because the story spawns them and they change with its stage: the "Punct termic" rack with the meter, the "Ministry barricade" and the "SIGILAT" sign.

Console: `Austerity.Weather <preset> [seconds]`, `Austerity.Hour <0-24>`, and `Austerity.Shots <file.json>`, which photographs a list of views to `Saved/Shots` and logs frame times.
