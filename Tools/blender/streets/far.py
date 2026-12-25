"""One light mesh per registration for traffic that is too far away to be a real car.

    blender -b -P Tools/blender/streets/far.py -- <meshes.json> <SourceArt/Vehicles> <output folder> <name>=<slug> ...

Takes the finished car, leaves out the cabin, puts every other part on its pivot, joins them in car space and thins the
result out. UV sets and vertex colours stay, because the paint material reads its dirt, rust and rain from them.
"""
import json
import os
import sys

import bpy
from mathutils import Matrix, Vector

META, ART, OUT, *JOBS = sys.argv[sys.argv.index('--') + 1:]
KEEP = 30000
GROUPS = {'wheel', 'body', 'door', 'glass', 'panel', 'bumper', 'lamp', 'mirror', 'plate', 'load', 'trailer', 'rack'}
CABIN = {'cabin', 'seat', 'prop'}
cars = json.load(open(META))['cars']


def thin(made, limit):
    count = sum(len(p.vertices) - 2 for p in made.data.polygons)
    if count > limit:
        m = made.modifiers.new('thin', 'DECIMATE')
        m.ratio = limit / count
        m.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=m.name)
    return count


for job in JOBS:
    name, slug = job.split('=', 1)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(ART, slug, slug + '.glb'))
    scene = bpy.context.scene
    source = {o.name: o for o in scene.objects if o.type == 'MESH'}
    parts, odd = [], set()
    for part in cars[slug]['parts']:
        mesh = source.get(part['mesh'])
        if part['group'] in CABIN or not mesh:
            continue
        if part['group'] not in GROUPS:
            odd.add(part['group'])
        o = bpy.data.objects.new(part['name'], mesh.data.copy())
        x, y, z = part['pivot']
        # glTF is y up, Blender is z up.
        o.matrix_world = Matrix.Translation(Vector((x, -z, y))) @ mesh.matrix_world
        scene.collection.objects.link(o)
        for i, layer in enumerate(o.data.uv_layers):
            layer.name = f'UV{i}'
        for i, colour in enumerate(o.data.color_attributes):
            colour.name = f'Colour{i}'
        parts.append(o)
    bpy.ops.object.select_all(action='DESELECT')
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.join()
    made = bpy.context.view_layer.objects.active
    made.name = made.data.name = f'SM_Far_{name}'
    before = thin(made, KEEP)
    os.makedirs(OUT, exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    made.select_set(True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, f'far_{name}.glb'), use_selection=True, export_yup=True, export_apply=True, export_vertex_color='ACTIVE')
    after = sum(len(p.vertices) - 2 for p in made.data.polygons)
    print(f'far {name}: {slug}, {len(parts)} parts, {before} to {after} triangles, {tuple(round(v, 2) for v in made.dimensions)}{", also " + str(sorted(odd)) if odd else ""}')
