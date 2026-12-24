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
| `folder`, `parts[].mesh` | Content folder and static mesh name |
| `parts[].group` | `body`, `door`, `glass`, `lamp`, `mirror`, `wheel`, `cabin`, `load` |
| `parts[].pivot` | Mesh origin in car space |
| `parts[].parent` | Attach to this part instead of the body. The pivot is still in car space |
| `parts[].breakable` | Hide it when it breaks. Lamps and glass are separate for this |
| `parts[].axis`, `open` | Hinge axis and fully open angle in radians |
| `parts[].bounds` | Local bounds relative to the pivot |
| `doors[]` | Part, pivot, hinge axis, `open` angle, `stand` for the character on the ground |
| `wheels[]` | `FL FR (ML MR) RL RR`, centre at rest, radius, width, `steer` |
| `steeringWheel` | Pivot and column axis. Positive turns left, as seen by the driver |
| `needles` | `speed` and `tach`: pivot, axis, `sweep` radians from zero to `max`. Exported at zero |
| `wipers[]` | Pivot, axis and `sweep` from the parked position |
| `seats`, `eye` | Origin of the seated character and the driver's eye |
| `lamps[]` | Lens centre, direction and the material parameter that lights it |
| `mirrors[]` | Glass centre, normal and size, for the reflection capture |
| `damage` | Inputs for the dent field below |
| `collision.hulls` | Convex hulls in car space: lower body, then greenhouse |
| `plate` | Registration text in 2039 and in 1989 |

## Material slots

Slot names are the same on every car: `Paint`, `PaintB`, `Enamel`, `Chrome`, `Steel`, `Rim`, `Rubber`, `Tyre`, `Plastic`, `Vinyl`, `Cloth`, `Carpet`, `Wood`, `Bakelite`, `Glass`, `Mirror`, `Reflector`, `LensHead`, `LensFog`, `LensTail`, `LensAmber`, `LensReverse`, `Bulb`, `BeaconBlue`, `BeaconRed`, `Under`, plus printed `Print:*` and `Dial:*` sheets.

Vertex colour is the tint, alpha is occlusion. `UV0` is the surface in metres. `UV1` is the car-space `(x, y)` and `UV2.x` the car-space `z`, so dirt, rust and dents run across panel gaps.

## Material parameters

Set these on every dynamic instance of the car. They are scalar unless noted, 0 to 1.

| Parameter | Effect |
| --- | --- |
| `Wetness` | Water film, beads and darker cloth |
| `Dirt` | Road film from the sills up, with dust on the flats |
| `Damage` | Scratches, bare metal and cracked glass where the panel is dented |
| `PaintA`, `PaintB` (colour) | Body colour and the replacement-panel colour |
| `Headlamps`, `Brake`, `Indicator`, `Reverse` | Lamp brightness |
| `Dash` | Instrument lighting |
| `DamageFront`, `DamageRear`, `DamageLeft`, `DamageRight`, `DamageRoof` | Crumple depth per zone |
