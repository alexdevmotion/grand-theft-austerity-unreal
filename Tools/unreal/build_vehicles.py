"""Import the fleet: `Tools/ue py Tools/unreal/build_vehicles.py [slug ...] [--force]`.

Each GLB in SourceArt/Vehicles becomes one static mesh per part, named as Data/vehicles/meshes.json says, with material
instances for its slots. Named cars come in the order given. A car is skipped while its GLB, its entry and this folder's scripts are unchanged.
Arguments after a + go to showroom.py in the same run; a - before it imports nothing.
"""
import hashlib
import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import import_glb as importer
import vehicle_materials as mats
from import_glb import ROOT, asset, assign, import_glb, say, source, texture

library = unreal.EditorAssetLibrary
# The editor subsystem does not exist in a commandlet. This library does the same work.
meshes_lib = unreal.EditorStaticMeshLibrary
REPORT = 'Saved/vehicles-import.json'


def linear(h):
    c = [((h >> s) & 255) / 255 for s in (16, 8, 0)]
    return [x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4 for x in c]


def digest(car, glb):
    h = hashlib.sha1(json.dumps(car, sort_keys=True).encode())
    s = os.stat(glb)
    h.update(f'{s.st_size}:{int(s.st_mtime)}'.encode())
    for f in (__file__, importer.__file__):
        h.update(open(f, 'rb').read())
    return h.hexdigest()


def split(slot):
    """'Print:dial' arrives as 'Print_dial'. Returns the family and the image."""
    for family in ('Print', 'Dial'):
        if slot.startswith(family) and slot != family:
            return family, slot[len(family) + 1:]
    return slot.split('.')[0], ''


def see_through(mesh):
    names = [str(s.get_editor_property('imported_material_slot_name')) for s in mesh.get_editor_property('static_materials')]
    return any(split(n)[0] in ('Glass', 'GlassDark', 'Water', 'LensHead', 'LensFog') for n in names)


def finish(mesh, part, wheel):
    """Nanite for solid parts, simple collision where the car needs it."""
    solid = not see_through(mesh)
    nanite = mesh.get_editor_property('nanite_settings')
    if nanite.get_editor_property('enabled') != solid:
        nanite.set_editor_property('enabled', solid)
        mesh.set_editor_property('nanite_settings', nanite)
    meshes_lib.remove_collisions(mesh)
    if part['group'] in ('door', 'wheel', 'load', 'bumper'):
        shape = unreal.ScriptingCollisionShapeType
        meshes_lib.add_simple_collisions(mesh, shape.BOX if part['group'] != 'wheel' else shape.SPHERE)


def build(car, force=False):
    slug, folder = car['slug'], car['folder']
    glb = source(f'SourceArt/Vehicles/{slug}/{slug}.glb')
    if not os.path.exists(glb):
        return None
    mark = digest(car, glb)
    marker = f"{folder}/{car['parts'][0]['mesh']}"
    have = asset(marker)
    if have and not force and library.get_metadata_tag(have, 'AusterityCar') == mark:
        return 'kept'
    made = import_glb(f'SourceArt/Vehicles/{slug}/{slug}.glb', folder, save=False, nanite=True)
    short = slug.replace('-', '_')
    look = car.get('look', {})
    dent = dict(DentHalf=car['damage']['halfLength'], DentShoulder=car['damage']['shoulder'], DentTall=1.0 if car['damage']['field'] == 'high' else 0.0,
                DentHeight=car['size']['height'])
    car_wide = dict(dent, Fade=look.get('fade', 0.3), Rust=look.get('rust', 0.2), Dirt=look.get('dirt', 0.25), Salt=look.get('salt', 0.0), Flake=look.get('flake', 0.0))
    if 'paintA' in look:
        car_wide['PaintA'] = linear(look['paintA'])
    if 'paintB' in look:
        car_wide['PaintB'] = linear(look['paintB'])

    def choose(slot, inside=False):
        kind, image = split(slot)
        if kind not in mats.SLOTS:
            return None
        sheet = None
        name = f'MI_{short}_{kind}'
        if image:
            name += '_' + ''.join(c if c.isalnum() else '_' for c in image)
            file = f'SourceArt/Vehicles/{slug}/{image}.png'
            sheet = texture(file, folder, name=f'T_{short}_' + ''.join(c if c.isalnum() else '_' for c in image)) if os.path.exists(source(file)) else None
        master = asset(f'{mats.FOLDER}/{mats.SLOTS[kind][0]}')
        known = {str(n) for n in unreal.MaterialEditingLibrary.get_scalar_parameter_names(master)} | \
                {str(n) for n in unreal.MaterialEditingLibrary.get_vector_parameter_names(master)}
        extra = {k: v for k, v in car_wide.items() if k in known}
        if inside and 'Exposed' in known and mats.SLOTS[kind][1].get('Exposed', 0.0 if master.get_name() in ('M_CarSoft', 'M_CarDial') else 1.0) > 0:
            name += '_In'
            extra['Exposed'] = 0.0
        return mats.instance(name, folder, kind, extra, sheet)

    parts = {p['mesh']: p for p in car['parts']}
    inside = {n for n, p in parts.items() if p['group'] in ('cabin', 'seat', 'prop') or p['name'] == 'MirrorGlassI'}
    assign({n: m for n, m in made.items() if n not in inside}, choose, save=False)
    assign({n: m for n, m in made.items() if n in inside}, lambda slot: choose(slot, True), save=False)
    rows = {}
    for name, mesh in made.items():
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        if name not in parts:
            say('unlisted mesh', name)
            continue
        finish(mesh, parts[name], None)
        box = mesh.get_bounding_box()
        rows[name] = dict(min=[round(x, 2) for x in box.min.to_tuple()], max=[round(x, 2) for x in box.max.to_tuple()],
                          triangles=mesh.get_num_triangles(0), nanite=mesh.get_editor_property('nanite_settings').get_editor_property('enabled'))
    missing = sorted(set(parts) - set(made))
    if missing:
        raise RuntimeError(f'{slug}: the GLB has no {", ".join(missing)}')
    for name, part in parts.items():
        check(slug, part, rows[name])
    library.set_metadata_tag(asset(marker), 'AusterityCar', mark)
    library.save_directory(folder, only_if_is_dirty=False, recursive=False)
    return rows


def check(slug, part, row):
    """The pivot and the axes of every mesh against the JSON."""
    lo, hi = part['bounds']
    want = [-hi[2] * 100, lo[0] * 100, lo[1] * 100, -lo[2] * 100, hi[0] * 100, hi[1] * 100]
    got = row['min'] + row['max']
    worst = max(abs(a - b) for a, b in zip(want, got))
    if worst > 0.6:
        raise RuntimeError(f"{slug} {part['name']}: bounds are off by {worst:.1f} cm: want {want}, got {got}")


def main(args):
    if '+' in args:
        k = args.index('+')
        if args[:k] != ['-']:
            try:
                main(args[:k])
            except SystemExit:
                pass
        import showroom
        return showroom.main(args[k + 1:])
    force = '--force' in args
    wanted = [a for a in args if not a.startswith('-')]
    mats.build(force='--materials' in args)
    data = json.load(open(source('Data/vehicles/meshes.json')))
    cars = data['cars'].values() if isinstance(data['cars'], dict) else data['cars']
    if wanted:
        cars = sorted((c for c in cars if c['slug'] in wanted), key=lambda c: wanted.index(c['slug']))
    report, failed = {}, []
    for car in cars:
        try:
            result = build(car, force)
        except Exception as error:
            say('FAILED', car['slug'], error)
            failed.append(car['slug'])
            continue
        if result is None:
            say('no GLB yet for', car['slug'])
            continue
        report[car['slug']] = result
        say(car['slug'], 'kept' if result == 'kept' else f"{len(result)} parts, {sum(r['triangles'] for r in result.values())} triangles")
        unreal.SystemLibrary.collect_garbage()
    os.makedirs(os.path.dirname(source(REPORT)), exist_ok=True)
    json.dump(report, open(source(REPORT), 'w'), indent=1)
    say('vehicles:', len(report), 'ready,', len(failed), 'failed', ' '.join(failed))
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main(sys.argv[1:])
