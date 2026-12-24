"""Build the fleet.

  blender --background --python-exit-code 1 --python Tools/blender/vehicles/build.py -- [slug ...] [--render]

Reads Local/vehicles/ref, writes SourceArt/Vehicles/<slug>/<slug>.glb with one
node per part and Data/vehicles/meshes.json with everything a C++ actor needs
to put the car together again.
"""
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import bpy  # noqa: E402
import numpy as np  # noqa: E402

import car as carlib  # noqa: E402
from meshlib import REF, ROOT, to_blender  # noqa: E402
from materials import material  # noqa: E402

args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
slugs = [a for a in args if not a.startswith('--')] or sorted(p.stem for p in REF.glob('*.json'))
DATA = ROOT / 'Data/vehicles/meshes.json'
ART = ROOT / 'SourceArt/Vehicles'


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def export(slug, objects):
    out = ART / slug / f'{slug}.glb'
    out.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    for o in objects:
        o.select_set(True)
    bpy.ops.export_scene.gltf(
        filepath=str(out), export_format='GLB', use_selection=True, export_yup=True, export_apply=False,
        export_materials='EXPORT', export_image_format='NONE', export_normals=True, export_tangents=False,
        export_vertex_color='ACTIVE', export_all_vertex_colors=False, export_animations=False, export_skins=False,
        export_morph=False, export_extras=False, export_cameras=False, export_lights=False)
    return out


def main():
    table = json.loads(DATA.read_text()) if DATA.exists() else {}
    table.setdefault('space', 'ref-m-yup-negz')
    table['version'] = 1
    cars = table.setdefault('cars', {})
    for slug in slugs:
        t = time.time()
        clear()
        built = carlib.assemble(slug)
        objects = []
        tris = 0
        for name, part in built.parts.items():
            if not part.pieces:
                continue
            ob = to_blender(part.pieces, f'SM_{built.asset}_{name}', part.pivot, material)
            objects.append(ob)
            tris += len(ob.data.polygons)
        path = export(slug, objects)
        cars[slug] = built.describe()
        print(f'{slug}: {len(objects)} parts, {tris} triangles, {path.stat().st_size / 1e6:.1f} MB, {time.time() - t:.1f} s', flush=True)
        if '--render' in args or '--shots' in args:
            import render
            render.shots(slug, built, objects, [a.split('=')[1] for a in args if a.startswith('--view=')])
    DATA.parent.mkdir(parents=True, exist_ok=True)
    DATA.write_text(carlib.dumps(table))


main()
