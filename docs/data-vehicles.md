# Vehicle meshes

`Data/vehicles/meshes.json` describes how to put every car together. `SourceArt/Vehicles/<slug>/<slug>.glb` holds the geometry and `Tools/unreal/build_vehicles.py` turns it into `/Game/Vehicles/<asset>/SM_<asset>_<Part>`. Physics numbers live in `Data/vehicles/fleet.json`, which the sim area owns. Join the two on `style`.

## Space

Everything is in the original's space: metres, +Y up, **-Z forward**, origin on the ground at the centre of the footprint. Convert with `AusterityAxes::FromRef`. Imported meshes are already in Unreal axes, with their origin at the part's pivot, so a part attached at `FromRef(pivot)` with no rotation is in place.

A rotation of `a` radians about `axis` in this file is right-handed. Unreal is left-handed, so use the converted axis and flip the sign:

```cpp
FVector Axis = AusterityAxes::FromRef(X, Y, Z).GetSafeNormal();
FQuat Turn(Axis, -Angle);
```

## A car

`cars` is keyed by slug. `style` is the registration 0-30, 31 for the van. `edition` tells the cars that share a style apart: `cruiser`, `prize`, `patrol`.

| Field | Meaning |
| --- | --- |
| `folder` | Content folder |
| `parts[].group` | `body`, `panel` (bonnet, boot), `bumper`, `door`, `glass`, `lamp`, `mirror`, `wheel`, `plate`, `cabin`, `seat`, `prop`, `load` |
| `parts[].mesh` | Alike wheels and the two front seats share one mesh, so do not assume one mesh per part |
| `parts[].pivot` | Mesh origin in car space |
| `parts[].parent` | Attach to this part instead of the body. The pivot is still in car space |
| `parts[].breakable` | Hide it when it breaks. Lamps and glass are separate for this |
| `parts[].detach` | The bumper can fall off: hide it and spawn the same mesh as a loose body |
| `parts[].swing` | Hangs from the mirror. Swing it about its pivot |
| `parts[].roll` | Loose on the floor: the water bottle |
| `parts[].axis`, `open` | Hinge axis and fully open angle in radians |
| `parts[].bounds` | Local bounds relative to the pivot |
| `doors[]` | Part, pivot, hinge axis, `open` angle, `stand` for the character on the ground |
| `rearDoors[]` | The same for the back doors. Kept apart so that opening the driver's door opens one door |
| `wheels[]` | `FL FR (ML MR) RL RR`, centre at rest, radius, width, `steer`. `part` is the rim, `tyre` is its child |
| `steeringWheel` | Pivot and column axis. Positive turns left, as seen by the driver |
| `needles` | `speed` and `tach`: pivot, axis, `sweep` radians from zero to `max`. Exported at zero |
| `pedals` | `clutch`, `brake`, `throttle`: pivot, axis and `travel` in radians, pressed forward |
| `gearLever` | Pivot, `knob`, number of `gears` and the `throw` in radians along and across the car. The ARO also has a `TransferLever` part that stands still |
| `handbrake` | Pivot, axis and `pull` in radians |
| `wipers[]` | Pivot, axis and `sweep` from the parked position |
| `seats`, `eye` | Origin of the seated character and the driver's eye |
| `lamps[]` | Lens centre, direction and the material parameter that lights it |
| `mirrors[]` | Glass centre, normal and size, for the reflection capture. `MirrorGlassL`, `MirrorGlassR` and `MirrorGlassI` (over the dashboard) are separate parts whose `UV0` runs once across the glass, so a rendered picture fits as it is |
| `damage` | Inputs for the dent field below |
| `collision.hulls` | Convex hulls in car space: lower body, then greenhouse |
| `plate` | Registration text in 2039 and in 1989, with the two sheets `T_<asset>_plate` and `T_<asset>_plate1989` |
| `look` | Paint colours as `0xRRGGBB` in sRGB and the default `Fade`, `Rust`, `Dirt`, `Salt`, `Flake`. The importer writes them into the instances |

## Material slots

Slot names are the same on every car. Each slot becomes `MI_<asset>_<Slot>` under one master per family (`/Game/Vehicles/Materials/M_Car*`): `Paint`, `PaintB`, `Enamel`, `Chrome`, `Steel`, `Rim`, `Rubber`, `Tyre`, `Plastic`, `Vinyl`, `Cloth`, `Carpet`, `Wood`, `Bakelite`, `Glass`, `GlassDark`, `Water`, `Mirror`, `Reflector`, `LensHead`, `LensFog`, `LensTail`, `LensAmber`, `LensReverse`, `LampBulb`, `Bulb`, `BeaconBlue`, `BeaconRed`, `Under`, plus printed `Print:*` and `Dial:*` sheets.

`PaintB` is the second colour of a two-tone car: the violet replacement panels of the Scara B and the blue lower half of the cruiser.

Parts in the groups `cabin`, `seat` and `prop`, and the interior mirror, use a second set of instances that end in `_In`. There `Exposed` is 0, so rain, salt and most of the dirt stay outside.

Vertex colour is the tint, stored with the sRGB curve because Unreal keeps it in bytes; the masters undo it. Alpha is occlusion. `UV0` is the surface in metres. `UV1` is the car-space `(x, y)` and `UV2.x` the car-space `z`, so dirt, rust and dents run across panel gaps.

## Material parameters

Set these on every dynamic instance of the car. They are scalar unless noted, 0 to 1.

| Parameter | Effect |
| --- | --- |
| `Wetness` | Water film, beads and darker cloth |
| `Dirt` | Road film from the sills up, with dust on the flats |
| `Damage` | Scratches, bare metal and cracked glass where the panel is dented |
| `PaintA`, `PaintB` (colour) | Body colour and the replacement-panel colour |
| `Headlamps`, `Brake`, `Indicator`, `Reverse`, `Beacon` | Lamp brightness |
| `IndicatorLeft`, `IndicatorRight` | One side only. The lens looks up which side of the car it is on, so both sides can share an instance |
| `Dash` | Instrument lighting |
| `Mist` | Breath on the inside of the glass |
| `Salt`, `Fade`, `Rust`, `Flake` | White winter bloom, chalked paint, rust from the seams out, metallic flake |
| `DamageFront`, `DamageRear`, `DamageLeft`, `DamageRight`, `DamageRoof` | Crumple depth per zone |

`Sheet` (texture) on `MI_<asset>_Print_plate` swaps the number plate. `DentHalf`, `DentShoulder`, `DentTall` and `DentHeight` come from `damage` and never change at run time. The `Slot` and `Lamp` parameter groups tell one slot from another and are set by the importer.

The dent field moves vertices in the material, so a crash costs nothing on the CPU and needs no second mesh. It follows the original's `displace()`; the roof zone is new. Collision hulls do not dent.

## Building

```sh
node Tools/ref-export/vehicles.mjs            # original -> Local/vehicles/ref
node Tools/ref-export/vehicles-prints.mjs     # plates, tyre lettering, cassette labels -> Local/vehicles/prints
blender --background --python-exit-code 1 --python Tools/blender/vehicles/build.py -- [slug ...] [--dry] [--render] [--view=cockpit]
Tools/ue py Tools/unreal/build_vehicles.py [slug ...] [--force] [--materials]
Tools/ue py Tools/unreal/showroom.py daewoo-tico:wet dacia1300-scarab:crash --views=front34,cockpit
Tools/ue game /Game/Vehicles/Showroom/Showroom -RenderOffscreen "-ExecCmds=Austerity.Shots Saved/showroom.json"

# The last three in one go and in one editor slot, with the pictures in Saved/Shots and the logs in Saved/look. No names imports the whole fleet, "-" imports nothing.
Tools/blender/vehicles/look.sh "daewoo-tico" "daewoo-tico:wet --views=front34,cockpit"
```

The GLBs are Draco compressed. Unreal's importer reads them, other tools may need the extension.

GLB nodes sit at the origin, because importers bake node transforms into the vertices. `build_vehicles.py` compares the bounds of every imported mesh with `parts[].bounds` and fails when an axis or a pivot is wrong.
