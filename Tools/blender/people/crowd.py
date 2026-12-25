"""The light copy of a person for the crowd: one painted sheet, one material, about six thousand triangles.

blender -b --python crowd.py -- <studio-out> <SourceArt/People> <id> [triangles]
"""
import sys
from pathlib import Path

import bpy

args = sys.argv[sys.argv.index('--') + 1:]
studio, art, pid = Path(args[0]).resolve(), Path(args[1]).resolve(), args[2]
budget = int(args[3]) if len(args) > 3 else 6500
SIZE = 1024

bpy.ops.wm.open_mainfile(filepath=str(studio / f'{pid}.blend'))
body = bpy.data.objects[pid]
rig = bpy.data.objects['Armature']
bpy.context.view_layer.objects.active = body
body.select_set(True)
body.shape_key_clear()

# Nothing behind the lips and no clear corneas at twenty metres.
bpy.ops.object.mode_set(mode='EDIT')
bpy.ops.mesh.select_all(action='DESELECT')
bpy.context.tool_settings.mesh_select_mode = (False, False, True)
bpy.ops.object.mode_set(mode='OBJECT')
gone = {i for i, m in enumerate(body.data.materials) if m.name.split('.')[0] in ('Teeth', 'Cornea')}
for f in body.data.polygons:
    f.select = f.material_index in gone
bpy.ops.object.mode_set(mode='EDIT')
bpy.ops.mesh.delete(type='FACE')
bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.mesh.remove_doubles(threshold=.0002)
bpy.ops.object.mode_set(mode='OBJECT')

high = body.copy()
high.data = body.data.copy()
bpy.context.collection.objects.link(high)
high.modifiers.clear()

# Faces and hands keep more triangles than coats.
keep = body.vertex_groups.new(name='Keep')
detail = {i for i, m in enumerate(body.data.materials) if m.name.split('.')[0] in ('Skin', 'Eyes', 'Headgear', 'Fuzz')}
marks = set()
for f in body.data.polygons:
    if f.material_index in detail:
        marks.update(f.vertices)
everything = list(range(len(body.data.vertices)))
keep.add(everything, .0, 'REPLACE')
keep.add(list(marks), .55, 'REPLACE')
total = sum(len(f.vertices) - 2 for f in body.data.polygons)
for modifier in list(body.modifiers):
    if modifier.type != 'ARMATURE':
        body.modifiers.remove(modifier)
cut = body.modifiers.new('Cut', 'DECIMATE')
cut.ratio = min(1, budget / total)
cut.vertex_group = 'Keep'
cut.invert_vertex_group = True
cut.vertex_group_factor = 1
while body.modifiers[0].name != 'Cut':
    bpy.ops.object.modifier_move_up(modifier='Cut')
bpy.ops.object.modifier_apply(modifier='Cut')
body.vertex_groups.remove(body.vertex_groups['Keep'])

# Which clothes a passer-by may have in another colour: 1 above the belt, 2 below it.
ABOVE = ('Shirt', 'Jacket', 'Overcoat', 'Outfit', 'Blouse', 'BikerVest')
BELOW = ('Trousers', 'Pants', 'Jeans', 'Skirt')
wear = [next((n for n, words in ((1, ABOVE), (2, BELOW)) if any(w in m.name for w in words)), 0) for m in body.data.materials]
worn = [wear[f.material_index] for f in body.data.polygons]

# New layout on the light mesh, old pictures on the full one.
sheet = body.data.uv_layers.new(name='Sheet')
body.data.uv_layers.active = sheet
bpy.ops.object.select_all(action='DESELECT')
body.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.mode_set(mode='EDIT')
bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=.004, area_weight=.2)
bpy.ops.object.mode_set(mode='OBJECT')

scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.samples = 1
scene.cycles.device = 'CPU'
scene.render.bake.use_selected_to_active = True
scene.render.bake.cage_extrusion = .012
scene.render.bake.max_ray_distance = .03
scene.render.bake.margin = 6


def bake():
    picture = bpy.data.images.new('sheet', SIZE, SIZE, alpha=False, float_buffer=False)
    for m in high.data.materials:
        tree = m.node_tree
        out = next(n for n in tree.nodes if n.type == 'OUTPUT_MATERIAL')
        glow = tree.nodes.new('ShaderNodeEmission')
        pin = tree.nodes['Principled BSDF'].inputs['Base Color']
        if pin.is_linked:
            tree.links.new(pin.links[0].from_socket, glow.inputs['Color'])
        else:
            glow.inputs['Color'].default_value = pin.default_value
        tree.links.new(glow.outputs[0], out.inputs['Surface'])
    paper = bpy.data.materials.new('Crowd')
    paper.use_nodes = True
    node = paper.node_tree.nodes.new('ShaderNodeTexImage')
    node.image = picture
    paper.node_tree.nodes.active = node
    body.data.materials.clear()
    body.data.materials.append(paper)
    bpy.ops.object.select_all(action='DESELECT')
    high.select_set(True)
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.bake(type='EMIT')
    # Hair cards come out solid, which reads better than thin strands at this size.
    picture.filepath_raw = str(art / 'Textures' / f'{pid}_crowd.jpg')
    picture.file_format = 'JPEG'
    picture.save(quality=90)


layers = body.data.uv_layers  # changing mode made the old handle stale
layers.active_index = layers.find('Sheet')
layers['Sheet'].active_render = True
bake()
for layer in [l for l in body.data.uv_layers if l.name != 'Sheet']:
    body.data.uv_layers.remove(layer)
for layer in list(body.data.color_attributes):
    body.data.color_attributes.remove(layer)
bpy.data.objects.remove(high)
marked = body.data.color_attributes.new('Color', 'FLOAT_COLOR', 'CORNER')
for f in body.data.polygons:
    for i in f.loop_indices:
        marked.data[i].color = (worn[f.index] == 1, worn[f.index] == 2, 0, 1)
body.data.color_attributes.active_color = marked
body.name = body.data.name = f'{pid}_crowd'
for f in body.data.polygons:
    f.use_smooth = True
    f.material_index = 0
bpy.ops.object.select_all(action='SELECT')
bpy.ops.export_scene.gltf(
    filepath=str(art / f'{pid}_crowd.glb'), export_format='GLB', export_image_format='NONE', export_animations=False,
    export_materials='EXPORT', export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True, export_morph=False, export_skins=True, export_def_bones=False, export_yup=True,
    export_rest_position_armature=True, export_tangents=False)
print('CROWD', pid, total, '->', sum(len(f.vertices) - 2 for f in body.data.polygons), 'triangles')
