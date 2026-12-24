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

Bus stops with their boarding point and bay, metro landings, the platform layout shared by the four stations (local metres, stairs at +Z), the river's centreline, landmarks with parking poses, and the 864 street lamps in the original's order.

## collision.json, props.json, scene.json

`collision.json` has every fixed solid as `[x, y, z, w, h, d, yaw, material, floor]` with `y` at the underside. `floor` 1 is upstairs in the Ministry. The Unreal level already contains this collision. The file is for tests, planning and minigames that need plain numbers.

`props.json` has the street furniture that gives way: `{id, kind, x, z, volume, boxes}`. Several boxes with one id fall as one assembly. The breakable actor in the level carries the same id, so `UAusterityEvents` `prop_broken` events and saves can name it.

`scene.json` has overhangs that only a camera has to avoid, and the braziers and wreck fires.
