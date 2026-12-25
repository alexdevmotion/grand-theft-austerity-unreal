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
    """Every node sits at the origin: importers bake node transforms, and the pivots are in meshes.json."""
    out = ART / slug / f'{slug}.glb'
    places = [(o, o.location.copy()) for o in objects]
    for o in objects:
        o.location = (0, 0, 0)
    out.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    for o in objects:
        o.select_set(True)
    bpy.ops.export_scene.gltf(
        filepath=str(out), export_format='GLB', use_selection=True, export_yup=True, export_apply=False,
        export_materials='EXPORT', export_image_format='NONE', export_normals=True, export_tangents=False,
        export_vertex_color='ACTIVE', export_all_vertex_colors=False, export_animations=False, export_skins=False,
        export_morph=False, export_extras=False, export_cameras=False, export_lights=False,
        # Sixteen bits over the longest part is a tenth of a millimetre, and the files shrink to a tenth.
        export_draco_mesh_compression_enable=True, export_draco_mesh_compression_level=7, export_draco_position_quantization=16,
        export_draco_normal_quantization=10, export_draco_texcoord_quantization=15, export_draco_color_quantization=8, export_draco_generic_quantization=12)
    for o, at in places:
        o.location = at
    return out


def twin(ob, built):
    """True for a part that borrows the mesh of another."""
    part = built.parts.get(ob.name.removeprefix(f'SM_{built.asset}_'))
    return bool(part and part.meta.get('mesh'))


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
            if part.meta.get('mesh') and '--render' not in args:
                continue
            ob = to_blender(part.pieces, f'SM_{built.asset}_{name}', part.pivot, material)
            objects.append(ob)
            tris += len(ob.data.polygons)
        if '--dry' in args:
            print(f'{slug}: {len(objects)} parts, {tris} triangles', flush=True)
            if '--render' in args:
                import render
                render.shots(slug, built, objects, [a.split('=')[1] for a in args if a.startswith('--view=')], quick='--quick' in args)
            continue
        path = export(slug, [o for o in objects if not twin(o, built)])
        cars[slug] = built.describe()
        print(f'{slug}: {len(objects)} parts, {tris} triangles, {path.stat().st_size / 1e6:.1f} MB, {time.time() - t:.1f} s', flush=True)
        if '--render' in args:
            import render
            render.shots(slug, built, objects, [a.split('=')[1] for a in args if a.startswith('--view=')], quick='--quick' in args)
    if '--dry' in args:
        return
    DATA.parent.mkdir(parents=True, exist_ok=True)
    DATA.write_text(carlib.dumps(table))


main()
