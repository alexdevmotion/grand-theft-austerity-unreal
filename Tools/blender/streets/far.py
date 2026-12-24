"""One light mesh per registration for traffic that is too far away to be a real car.

    blender -b -P Tools/blender/streets/far.py -- <output folder> <style>=<car.glb> ...

Takes the finished car, drops the cabin and the small parts, joins the rest in car space and thins it out. UV sets and
vertex colours stay, because the paint material reads its dirt, rust and rain from them.
"""
import os
import sys

import bpy

args = sys.argv[sys.argv.index('--') + 1:]
OUT = args[0]
KEEP = 9000
DROP = ('Interior', 'Seat', 'Steering', 'Needle', 'Wiper', 'Gear', 'Pedal', 'Dash', 'Stalk', 'Belt', 'Bottle', 'Freshener', 'Clock', 'Radio')


def thin(made, limit):
    count = sum(len(p.vertices) - 2 for p in made.data.polygons)
    if count > limit:
        m = made.modifiers.new('thin', 'DECIMATE')
        m.ratio = limit / count
        m.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=m.name)
    return count


for item in args[1:]:
    style, path = item.split('=', 1)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    parts = [o for o in bpy.context.scene.objects if o.type == 'MESH' and not any(o.name.split('_')[-1].startswith(d) for d in DROP)]
    bpy.ops.object.select_all(action='DESELECT')
    for part in parts:
        part.select_set(True)
        # Joining matches UV sets and colours by name.
        for i, layer in enumerate(part.data.uv_layers):
            layer.name = f'UV{i}'
        for i, colour in enumerate(part.data.color_attributes):
            colour.name = f'Colour{i}'
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.make_single_user(object=True, obdata=True)
    bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM')
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.join()
    made = bpy.context.view_layer.objects.active
    made.name = made.data.name = f'SM_Far_{style}'
    before = thin(made, KEEP)
    os.makedirs(OUT, exist_ok=True)
    bpy.ops.object.select_all(action='DESELECT')
    made.select_set(True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, f'far_{style}.glb'), use_selection=True, export_yup=True, export_apply=True, export_vertex_color='ACTIVE')
    after = sum(len(p.vertices) - 2 for p in made.data.polygons)
    print(f'far {style}: {len(parts)} parts, {before} to {after} triangles, {tuple(round(v, 2) for v in made.dimensions)}')
