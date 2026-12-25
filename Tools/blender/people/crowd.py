"""The light copy of a person for the crowd: one painted sheet, one material, about six thousand triangles.

blender -b --python crowd.py -- <studio-out> <SourceArt/People> <id> [triangles]
"""
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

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

# Nor the lining of the mouth, whose few triangles would come out through the chin. It is the skin with more skin before it.
slots = [m.name.split('.')[0] for m in body.data.materials]
eyes = [f.center for f in body.data.polygons if slots[f.material_index] == 'Eyes']
eye = sum(eyes, Vector()) / len(eyes)
ahead = Vector((0, 1 if eye.y > rig.data.bones['Head'].head_local.y else -1, 0))
skin = [f for f in body.data.polygons if slots[f.material_index] == 'Skin']
face = BVHTree.FromPolygons([v.co for v in body.data.vertices], [tuple(f.vertices) for f in skin])
for f in body.data.polygons:
    f.select = False
lining = 0
for f in skin:
    d = f.center - eye
    if abs(d.x) < .04 and -.115 < d.z < -.035 and face.ray_cast(f.center + ahead * .002, ahead, .09)[0] is not None:
        f.select = True
        lining += 1
# A beard is hair. Only brows and lashes let the skin through.
for i, slot in enumerate(slots):
    if slot != 'Fuzz':
        continue
    beard = [f for f in body.data.polygons if f.material_index == i and f.center.z < eye.z - .03]
    if beard:
        own = body.data.materials[i].copy()
        own.name = 'Hair.beard'
        body.data.materials.append(own)
        for f in beard:
            f.material_index = len(body.data.materials) - 1
bpy.ops.object.mode_set(mode='EDIT')
bpy.ops.mesh.delete(type='FACE')
bpy.ops.mesh.select_all(action='SELECT')
bpy.ops.object.mode_set(mode='OBJECT')
print('lining of the mouth:', lining, 'faces')

high = body.copy()
high.data = body.data.copy()
bpy.context.collection.objects.link(high)
high.modifiers.clear()

# Faces and hands keep more triangles than coats.
keep = body.vertex_groups.new(name='Keep')
detail = {i for i, m in enumerate(body.data.materials) if m.name.split('.')[0] in ('Skin', 'Eyes', 'Headgear', 'Fuzz') or m.name == 'Hair.beard'}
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
bearded = [f.index for f in body.data.polygons if body.data.materials[f.material_index].name == 'Hair.beard']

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


def bake(name, look, raw=False):
    """Paint the light mesh with what `look` returns for each material of the full one: a socket or a colour. Returns the pixels."""
    picture = bpy.data.images.new(name, SIZE, SIZE, alpha=False, float_buffer=False)
    if raw:
        picture.colorspace_settings.name = 'Non-Color'
    for m in high.data.materials:
        tree = m.node_tree
        out = next(n for n in tree.nodes if n.type == 'OUTPUT_MATERIAL')
        glow = tree.nodes.get('Glow') or tree.nodes.new('ShaderNodeEmission')
        glow.name = 'Glow'
        for link in list(glow.inputs['Color'].links):
            tree.links.remove(link)
        colour = look(m, tree)
        if isinstance(colour, tuple):
            glow.inputs['Color'].default_value = colour
        else:
            tree.links.new(colour, glow.inputs['Color'])
        tree.links.new(glow.outputs[0], out.inputs['Surface'])
    node.image = picture
    bpy.ops.object.select_all(action='DESELECT')
    high.select_set(True)
    body.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.bake(type='EMIT')
    pixels = np.empty(SIZE * SIZE * 4, dtype=np.float32)
    picture.pixels.foreach_get(pixels)
    return picture, pixels.reshape(-1, 4)


def kind(m):
    return m.name.split('.')[0]


def paint(m, tree):
    pin = tree.nodes['Principled BSDF'].inputs['Base Color']
    return pin.links[0].from_socket if pin.is_linked else tuple(pin.default_value)


def mask(m, tree):
    """Red on hair, green on brows and lashes, blue where a strand is."""
    if kind(m) not in ('Hair', 'Fuzz'):
        return 0., 0., 1., 1.
    pin = tree.nodes['Principled BSDF'].inputs['Alpha']
    join = tree.nodes.new('ShaderNodeCombineColor')
    join.inputs[0].default_value = kind(m) == 'Hair'
    join.inputs[1].default_value = kind(m) == 'Fuzz'
    join.inputs[2].default_value = pin.default_value
    if pin.is_linked:
        tree.links.new(pin.links[0].from_socket, join.inputs[2])
    return join.outputs[0]


def texels(faces):
    """Where these faces of the light mesh lie on the sheet, with a pixel around them."""
    inside = np.zeros((SIZE, SIZE), dtype=bool)
    uv = body.data.uv_layers['Sheet'].data
    for i in faces:
        corners = np.array([uv[k].uv for k in body.data.polygons[i].loop_indices]) * SIZE
        low, high_ = np.maximum(corners.min(axis=0).astype(int) - 1, 0), np.minimum(corners.max(axis=0).astype(int) + 2, SIZE)
        y, x = np.mgrid[low[1]:high_[1], low[0]:high_[0]] + .5
        middle = corners.mean(axis=0)
        ok = np.ones(x.shape, dtype=bool)
        for a, b in zip(corners, np.roll(corners, -1, axis=0)):
            edge = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])
            sense = (b[0] - a[0]) * (middle[1] - a[1]) - (b[1] - a[1]) * (middle[0] - a[0])
            ok &= edge * np.sign(sense) > -np.hypot(*(b - a))
        inside[low[1]:high_[1], low[0]:high_[0]] |= ok
    return inside.ravel()


def sheets():
    picture, all_of_it = bake('sheet', paint)
    _, strands = bake('mask', mask, True)
    # Once more without brows and lashes, for the skin between them.
    data = bmesh.new()
    data.from_mesh(high.data)
    fuzz = {i for i, m in enumerate(high.data.materials) if kind(m) == 'Fuzz'}
    bmesh.ops.delete(data, geom=[f for f in data.faces if f.material_index in fuzz], context='FACES')
    data.to_mesh(high.data)
    data.free()
    _, bare = bake('bare', paint)
    hair, brow, there = strands[:, 0] > .5, strands[:, 1] > .5, strands[:, 2:3]
    done = all_of_it.copy()
    # Cards are solid at this size. What was clear between the strands takes the colour of the hair, not black.
    solid = hair & (there[:, 0] > .7)
    if solid.any():
        fill = all_of_it[solid].mean(axis=0) * .88
        done[hair] = (fill + (all_of_it - fill) * np.clip(there * 1.4 - .2, 0, 1))[hair]
    missed = bare[:, :3].max(axis=1) < .02
    brow &= ~missed
    done[brow] = (bare + (all_of_it - bare) * there * .85)[brow]
    # Strands of a beard are too thin for the rays, which land on the skin behind them.
    if bearded:
        beard = texels(bearded)
        sure = beard & solid
        if sure.any():
            fill = all_of_it[sure].mean(axis=0) * .8
            done[beard] = fill + (all_of_it - fill)[beard] * np.where(solid, .5, 0)[beard, None]
    done[:, 3] = 1
    picture.pixels.foreach_set(done.ravel())
    picture.update()
    picture.filepath_raw = str(art / 'Textures' / f'{pid}_crowd.jpg')
    picture.file_format = 'JPEG'
    picture.save(quality=90)


# Long hair lies on the coat, not in it.
strand = {i for i, m in enumerate(body.data.materials) if kind(m) == 'Hair'}
coat = [tuple(f.vertices) for f, w in zip(body.data.polygons, worn) if w == 1]
if coat and strand:
    tree = BVHTree.FromPolygons([v.co for v in body.data.vertices], coat)
    lock = {v for f in body.data.polygons if f.material_index in strand for v in f.vertices}
    moved = 0
    for i in lock:
        v = body.data.vertices[i]
        spot, normal, _, gap = tree.find_nearest(v.co, .05)
        if spot is None or (v.co - spot).dot(normal) > .010:
            continue
        v.co = spot + normal * .012
        moved += 1
    print('hair lifted off the coat:', moved, 'of', len(lock))
paper = bpy.data.materials.new('Crowd')
paper.use_nodes = True
node = paper.node_tree.nodes.new('ShaderNodeTexImage')
paper.node_tree.nodes.active = node
body.data.materials.clear()
body.data.materials.append(paper)

layers = body.data.uv_layers  # changing mode made the old handle stale
layers.active_index = layers.find('Sheet')
layers['Sheet'].active_render = True
sheets()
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
