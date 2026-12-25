"""Finish one person for Unreal.

blender -b --python finish.py -- <studio-out> <SourceArt/People> <id>

Reads the studio's raw export, merges it into a few material slots, gives the eyes a separate cornea, folds the
cloth, paints a cold flush, adds a root and hem bones, and writes <id>.glb facing -Z plus its slot table.
"""
import json
import math
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector, noise

sys.path.insert(0, str(Path(__file__).parent))
import headgear  # noqa: E402

studio, art, pid = Path(sys.argv[-3]).resolve(), Path(sys.argv[-2]).resolve(), sys.argv[-1]
info = json.loads((studio / f'{pid}.json').read_text())
tex = json.loads((studio / f'{pid}.tex').read_text())
KEEP = ['eyeBlinkLeft', 'eyeBlinkRight', 'eyeWideLeft', 'eyeWideRight', 'eyeSquintLeft', 'eyeSquintRight', 'browDownLeft',
        'browDownRight', 'browInnerUp', 'jawOpen', 'mouthSmile', 'mouthFrown', 'mouthPucker', 'mouthPress',
        'mouthStretch', 'noseSneerLeft', 'mouthUpperUp']
PATCHES = {'bolt': 0, 'flag': 1, 'order': 2}


def rgb(code):
    c = [int(code[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    return [v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in c]


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(studio / f'{pid}.raw.glb'), bone_heuristic='BLENDER', merge_vertices=False)
for o in list(bpy.data.objects):
    if o.name.startswith('Icosphere'):
        bpy.data.objects.remove(o)
rig = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
body = next(o for o in bpy.data.objects if o.type == 'MESH')
me = body.data
for key in list(me.shape_keys.key_blocks)[1:]:
    if key.name not in KEEP:
        body.shape_key_remove(key)

# Every raw slot is "<index>|<name>". Decide where each one goes.
slots, table = {}, []


def slot(name, **look):
    if name not in slots:
        slots[name] = len(table)
        table.append({'slot': name, **look})
    return slots[name]


n = len(me.polygons)
source = np.empty(n, np.int32)
me.polygons.foreach_get('material_index', source)
names = [m.name.split('.')[0] if '|' not in m.name else m.name for m in me.materials]
start = np.empty(n, np.int32)
me.polygons.foreach_get('loop_start', start)
loops = np.empty(len(me.loops), np.int32)
me.loops.foreach_get('vertex_index', loops)
uv_layer = me.uv_layers.active
uv = np.empty(len(me.loops) * 2, np.float32)
uv_layer.data.foreach_get('uv', uv)
uv = uv.reshape(-1, 2)
co = np.empty(len(me.vertices) * 3, np.float32)
me.vertices.foreach_get('co', co)
co = co.reshape(-1, 3)
colour = np.ones((len(me.vertices), 4), np.float32)
target = np.zeros(n, np.int32)
loop_face = np.repeat(np.arange(n), 3)
skin = info['materials'][0]
cloth_faces, drop = [], np.zeros(n, bool)
head = Vector(info['joints']['Head'])  # studio space: +Y up, +Z ahead

for m, raw in enumerate(names):
    i = int(raw.split('|')[0])
    spec = info['materials'][i]
    name = spec['name']
    faces = source == m
    corner = faces[loop_face]
    verts = np.unique(loops[corner])
    maps = tex['maps'].get(str(i), {})

    def paint(c, rough=None):
        colour[verts, :3] = c
        if rough is not None:
            colour[verts, 3] = rough

    def place(box):
        x, y, size = box
        uv[corner, 0] = x + np.clip(uv[corner, 0], 0, 1) * size
        uv[corner, 1] = 1 - (y + (1 - np.clip(uv[corner, 1], 0, 1)) * size)

    if name == 'Skin':
        k = slot('Skin', kind='skin', map=tex['skin'], normal=tex['skin_n'])
    elif name == 'Skin details':
        drop |= faces
        continue
    elif name == 'Eyes':
        k = slot('Eyes', kind='eye', map=maps['map'])
    elif name in ('Eyebrows', 'Eyelashes') or name.startswith(('Beard', 'Buzz')):
        key = 'Buzz' if name.startswith('Buzz') else 'Beard' if name.startswith('Beard') else name
        k = slot('Fuzz', kind='fuzz', map=tex['fuzz'])
        place(tex['fuzz_places'].get(key) or tex['fuzz_places'].get('Beard'))
        tint = rgb(info.get('brow') or spec['color']) if name != 'Eyelashes' else [.05, .035, .03]
        paint(tint)
    elif name == 'Hair':
        k = slot('Hair', kind='hair', map=maps['map'], tint=spec['color'])
    elif name in ('Teeth', 'Tongue', 'Mouth'):
        k = slot('Teeth', kind='teeth', map='teeth_teeth_base.jpg')
        if name == 'Tongue':
            uv[corner] = (.5, .02)
            paint([.42, .13, .12])
        elif name == 'Mouth':
            # The hollow behind the teeth. Nothing shades it in the game, so it is dark by itself.
            uv[corner] = (.5, .02)
            paint([.07, .014, .012])
        else:
            paint([.8, .74, .66])
    elif name.startswith('patch_'):
        row = PATCHES[name[6:]]
        k = slot('PackPatch' if pid == 'ilie' else 'Patch', kind='cloth', map='patches.jpg', roughness=.75)
        uv[corner, 1] = 1 - (row + 1 - uv[corner, 1]) / 4
    elif name.startswith('kitpack_'):
        k = slot('Pack', kind='trim')
        paint(rgb(spec['color']), .45 if spec['metalness'] else .8)
    elif maps.get('map'):
        label = next((s['slot'] for s in table if s.get('map') == maps['map'] and s.get('tint') == spec['color']), None)
        k = slot(label or name.title().replace(' ', ''), kind='cloth', map=maps['map'], normal=maps.get('normal'),
                 tint=spec['color'], roughness=spec['roughness'])
        if not any(w in name for w in ('Shoes', 'Gloves', 'Boot', 'shoes')):
            cloth_faces.append(faces)
    else:
        metal = spec['metalness'] > .5
        k = slot('Metal' if metal else 'Trim', kind='metal' if metal else 'trim')
        paint(rgb(spec['color']), spec['roughness'])
    target[faces] = k
    if name == 'Skin':
        # Hands and forearms get their own slot, so a first-person view can hide the head and keep them.
        middle = co[loops[start[faces][:, None] + np.arange(3)]].mean(1)
        away = (np.abs(middle[:, 0]) > .2) | (middle[:, 2] < head[1] - .42)
        target[np.nonzero(faces)[0][away]] = slot('Limbs', kind='skin', map=tex['skin'], normal=tex['skin_n'])
        # textures.py --mask blanks the parts of the body that clothes cover.
        np.save(studio / f'{pid}.uv.npy', uv[start[faces][:, None] + np.arange(3)])

# Cold noses, cheeks, ears and knuckles. The material decides how cold it is.
B = {k: np.array(v, np.float32) for k, v in info['joints'].items()}
studio_co = np.column_stack([co[:, 0], co[:, 2], -co[:, 1]])  # Blender -> studio axes
face = np.isin(np.arange(len(co)), loops[np.isin(target, [slots['Skin']])[loop_face]])
p = studio_co - (B['LeftEye'] + B['RightEye']) / 2
near = lambda c, r: np.exp(-(((p - np.array(c)) / np.array(r)) ** 2).sum(1))
flush = 1.0 * near((0, -.040, .045), (.017, .017, .03))
for s in (-1, 1):
    flush += .75 * near((s * .047, -.042, .008), (.024, .022, .04)) + .9 * near((s * .078, -.012, -.075), (.02, .035, .03))
colour[face, 3] = np.clip(flush, 0, 1)[face]
# A little shade in the sockets and under the lower lip, where real light rarely reaches.
shade = 1 - .16 * (near((.032, .016, -.005), (.019, .011, .03)) + near((-.032, .016, -.005), (.019, .011, .03)))
shade -= .10 * near((0, -.098, .02), (.022, .008, .03))
colour[face, :3] *= shade[face, None]

if info.get('head') == 'kerchief':
    # Nobody is bald under a kerchief: grey hair, combed back from a middle parting, starts above the forehead.
    arch = .066 * np.sqrt(np.clip(1 - (p[:, 0] / .068) ** 2, 0, 1))
    arch = np.where(p[:, 2] < -.012, np.minimum(arch, .004), arch) + .002 * np.sin(p[:, 0] * 900)
    hair = np.clip((p[:, 1] - arch) / .006, 0, 1)
    strand = .8 + .2 * np.sin(p[:, 0] * 1500 + 40 * p[:, 2])
    parting = 1 - .45 * np.exp(-(p[:, 0] / .0025) ** 2)
    colour[face, :3] = (colour[:, :3] * (1 - hair[:, None]) + np.array([.33, .35, .4], np.float32) * (strand * parting * hair)[:, None])[face]

uv_layer.data.foreach_set('uv', uv.ravel())
me.materials.clear()
images = {}


def image(name, data=False):
    if name not in images:
        images[name] = bpy.data.images.load(str(art / 'Textures' / name))
        if data:
            images[name].colorspace_settings.name = 'Non-Color'
    return images[name]


def material(spec):
    """A stand-in for the Unreal master, close enough to judge faces in Blender."""
    m = bpy.data.materials.new(spec['slot'])
    m.use_nodes = True
    nodes, links = m.node_tree.nodes, m.node_tree.links
    b = nodes['Principled BSDF']
    kind = spec['kind']
    vc = nodes.new('ShaderNodeVertexColor')
    vc.layer_name = 'Color'
    mix = nodes.new('ShaderNodeMix')
    mix.data_type = 'RGBA'
    mix.blend_type = 'MULTIPLY'
    mix.inputs['Factor'].default_value = 1
    mix.inputs['A'].default_value = (1, 1, 1, 1)
    links.new(vc.outputs['Color'], mix.inputs['B'])
    if spec.get('map'):
        t = nodes.new('ShaderNodeTexImage')
        t.image = image(spec['map'])
        links.new(t.outputs['Color'], mix.inputs['A'])
        if kind in ('hair', 'fuzz'):
            links.new(t.outputs['Alpha'], b.inputs['Alpha'])
    out = mix.outputs['Result']
    if spec.get('tint'):
        tint = nodes.new('ShaderNodeMix')
        tint.data_type = 'RGBA'
        tint.blend_type = 'MULTIPLY'
        tint.inputs['Factor'].default_value = 1
        tint.inputs['B'].default_value = (*rgb(spec['tint']), 1)
        links.new(out, tint.inputs['A'])
        out = tint.outputs['Result']
    links.new(out, b.inputs['Base Color'])
    if spec.get('normal'):
        t = nodes.new('ShaderNodeTexImage')
        t.image = image(spec['normal'], True)
        nm = nodes.new('ShaderNodeNormalMap')
        links.new(t.outputs['Color'], nm.inputs['Color'])
        links.new(nm.outputs['Normal'], b.inputs['Normal'])
    b.inputs['Roughness'].default_value = {'skin': .5, 'eye': .12, 'cornea': .03, 'hair': .5, 'fuzz': .7, 'teeth': .3, 'metal': .3}.get(kind, spec.get('roughness', .8))
    b.inputs['Metallic'].default_value = 1 if kind == 'metal' else 0
    if kind == 'skin':
        b.inputs['Subsurface Weight'].default_value = .35
        b.inputs['Subsurface Radius'].default_value = (.012, .004, .002)
        b.inputs['Subsurface Scale'].default_value = 1
    if kind == 'cornea':
        b.inputs['Transmission Weight'].default_value = 1
        b.inputs['IOR'].default_value = 1.2
        b.inputs['Alpha'].default_value = .25
    return m


slot('Cornea', kind='cornea')
if info.get('head'):
    slot('Headgear', kind='trim')
for spec in table:
    me.materials.append(material(spec))
me.polygons.foreach_set('material_index', target)  # clearing the slots reset it
attribute = me.color_attributes.new('Color', 'FLOAT_COLOR', 'POINT')
attribute.data.foreach_set('color', colour.ravel())

bm = bmesh.new()
bm.from_mesh(me)
bm.faces.ensure_lookup_table()
bm.verts.ensure_lookup_table()
skins = {slots[n] for n in ('Skin', 'Limbs') if n in slots}
bmesh.ops.delete(bm, geom=[bm.faces[i] for i in np.nonzero(drop)[0]], context='FACES')
# The studio cuts covered skin along whole triangles, which leaves teeth above a collar. Continue the neck down inside it.
spot = lambda v: tuple(round(c, 5) for c in v.co)
shared = {}
for f in bm.faces:
    if f.material_index in skins:
        for e in f.edges:
            shared.setdefault(frozenset(map(spot, e.verts)), []).append(e)
low, high = B['Neck'][1] - .13, B['Neck'][1] + .07
# The lips are an open edge too, and on a short neck they come within reach.
lips = {spot(v) for f in bm.faces if f.material_index == slots['Teeth'] for v in f.verts}
rim = [e[0] for e in shared.values() if len(e) == 1 and all(low < v.co.z < high and abs(v.co.x) < .13 and spot(v) not in lips for v in e[0].verts)]
if rim:
    middle = Vector((0, -B['Neck'][2], 0))
    made = [v for v in bmesh.ops.extrude_edge_only(bm, edges=rim)['geom'] if isinstance(v, bmesh.types.BMVert)]
    shapes = [bm.verts.layers.shape[k.name] for k in me.shape_keys.key_blocks]
    for v in made:
        away = Vector((v.co.x, v.co.y, 0)) - middle
        by = Vector((0, 0, -.035)) - away.normalized() * .006
        v.co = v.co + by
        for k in shapes:
            v[k] = v[k] + by
    print('NECK', info['id'], len(rim))
# The rig stands with its arms out. Once they hang, the outer deltoid is pushed up into a football shoulder, so take some off.
bm.normal_update()
shapes = [bm.verts.layers.shape[k.name] for k in me.shape_keys.key_blocks]
for s in (-1, 1):
    joint = B['LeftArm' if s > 0 else 'RightArm']
    joint, outward = Vector((joint[0], -joint[2], joint[1])), Vector((.75 * s, 0, .66))
    if (joint.x > 0) != (s > 0):
        outward.x = -outward.x
    for v in bm.verts:
        d = (v.co - joint).length
        if d < .24:
            by = v.normal * -.021 * math.exp(-(d / .095) ** 2) * max(0, v.normal.dot(outward))
            v.co = v.co + by
            for k in shapes:
                v[k] = v[k] + by
# Under a closed coat the thighs come through the cloth at every step. Nobody sees how thin they are in there.
coat = [f for f in bm.faces if table[f.material_index]['slot'] == 'Overcoat']
if coat:
    hem = min(v.co.z for f in coat for v in f.verts)
    thighs = {v for f in bm.faces if any(w in table[f.material_index]['slot'] for w in ('Trousers', 'Jeans', 'Pants')) for v in f.verts}
    for v in thighs:
        deep = max(0, min(1, (v.co.z - hem - .03) / .12)) * max(0, min(1, (B['Hips'][1] + .02 - v.co.z) / .08))
        by = v.normal * -.034 * deep
        v.co = v.co + by
        for k in shapes:
            v[k] = v[k] + by
# The studio's teeth sit high for these faces: only the lower row ever showed, like an underbite. Lower both.
jaw = bm.verts.layers.shape['jawOpen']
for v in {v for f in bm.faces if f.material_index == slots['Teeth'] for v in f.verts}:
    row = colour[v.index, 0]
    if row > .1:
        drop = -.0054 if (v[jaw] - v.co).length < .004 else -.0056 if row > .5 else -.003
        v.co.z += drop
        for k in shapes:
            v[k] = v[k] + Vector((0, 0, drop))
col = bm.verts.layers.float_color['Color']
deform = bm.verts.layers.deform.verify()
uvl = bm.loops.layers.uv.active
groups = {g.name: g.index for g in body.vertex_groups}


def blender(v):
    """Studio metres (+Y up, +Z ahead) to Blender's import frame."""
    return Vector((v[0], -v[2], v[1]))


# Corneas: a clear cap in front of each iris, with its own bulge, turning with the eye bone.
for side, s in (('Left', 1), ('Right', -1)):
    ball = [v for f in bm.faces if f.material_index == slots['Eyes'] for v in f.verts if v.co.x * s > 0]
    xs = np.array([v.co[:] for v in ball])
    centre = Vector((xs.min(0) + xs.max(0)) / 2)
    radius = float((xs.max(0) - xs.min(0)).max() / 2)
    rings, sides = 6, 20
    grid = []
    for r in range(rings + 1):
        a = math.radians(50) * r / rings
        out = radius * 1.003 + .0011 * (1 - (a / math.radians(34)) ** 2 if a < math.radians(34) else 0)
        ring = []
        for k in range(sides if r else 1):
            t = 2 * math.pi * k / sides
            v = bm.verts.new(centre + Vector((math.sin(a) * math.cos(t), -math.cos(a), math.sin(a) * math.sin(t))) * out)
            v[col] = (1, 1, 1, 1)
            v[deform][groups[f'{side}Eye']] = 1
            ring.append(v)
        grid.append(ring)
    for r in range(rings):
        for k in range(sides):
            a, b = grid[r + 1][k], grid[r + 1][(k + 1) % sides]
            f = bm.faces.new([grid[0][0], a, b] if r == 0 else [grid[r][k], a, b, grid[r][(k + 1) % sides]])
            f.material_index, f.smooth = slots['Cornea'], True

if info.get('head'):
    headgear.build(info, bm, bm.faces, slots, col, deform, uvl, groups, blender)

# Cloth: subdivide the plain cut garments once and press folds into them where joints compress the fabric.
plain = {slots[s['slot']] for s in table if s['kind'] == 'cloth' and (s.get('map') or '').startswith('gen_') and s['slot'] not in ('BaseballCap',)
         and not any(w in s['slot'] for w in ('Glove', 'Boot', 'Shoe', 'Cap', 'Camera', 'Belt', 'Loafer', 'Oxford', 'HardHat'))}
bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 3])
edges = {e for f in bm.faces if f.material_index in plain for e in f.edges}
if edges:
    bmesh.ops.subdivide_edges(bm, edges=list(edges), cuts=1, use_grid_fill=True, smooth=.0)
    creases = [(B[f'{s}ForeArm'], .13, .0052) for s in ('Left', 'Right')] + [(B[f'{s}Leg'], .16, .0055) for s in ('Left', 'Right')]
    creases += [(B[f'{s}Arm'], .12, .004) for s in ('Left', 'Right')] + [(B[f'{s}UpLeg'], .14, .0045) for s in ('Left', 'Right')]
    creases += [(B['Spine'], .16, .004), (B[f'LeftFoot'] + [0, .07, 0], .09, .0045), (B[f'RightFoot'] + [0, .07, 0], .09, .0045)]
    bm.normal_update()
    moved = {}
    for v in {v for f in bm.faces if f.material_index in plain for v in f.verts}:
        s = Vector((v.co.x, v.co.z, -v.co.y))
        push = .0012 * noise.noise(s * 9)
        for centre, reach, depth in creases:
            d = (s - Vector(centre)).length / reach
            if d > 1.4:
                continue
            # Folds run across the limb and break up along it.
            wave = math.sin(74 * s.y + 24 * s.x + 16 * math.sin(21 * s.z + 7 * s.x) + 5 * noise.noise(s * 14))
            push += depth * math.exp(-d * d * 1.6) * (.55 * wave + .3 * noise.noise(s * 26))
        moved[v] = v.co + v.normal * push
    keys = [bm.verts.layers.shape[k.name] for k in me.shape_keys.key_blocks]
    for v, to in moved.items():
        delta = to - v.co
        v.co = to
        for k in keys:
            v[k] = v[k] + delta
bm.to_mesh(me)
bm.free()
for poly in me.polygons:
    poly.use_smooth = True

# Shape keys were edited through layers, so new vertices need their rest positions in every key.
basis = me.shape_keys.key_blocks[0]
base = np.empty(len(me.vertices) * 3, np.float32)
me.vertices.foreach_get('co', base)
base = base.reshape(-1, 3)
fresh = None
for key in me.shape_keys.key_blocks:
    data = np.empty(len(me.vertices) * 3, np.float32)
    key.data.foreach_get('co', data)
    data = data.reshape(-1, 3)
    if fresh is None:
        fresh = np.linalg.norm(data - base, axis=1) > .5
    data[fresh] = base[fresh]
    key.data.foreach_set('co', data.ravel())

# Teeth are dense. A quarter of the triangles is plenty behind the lips.
bpy.context.view_layer.objects.active = body

# Skeleton: a root on the ground, and six hem bones for coats, skirts and aprons.
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode='EDIT')
eb = rig.data.edit_bones
root = eb.new('Root')
root.head, root.tail = (0, 0, 0), (0, 0, .1)
eb['Hips'].parent = root
# What he wears round his neck came with a joint of its own beside the skeleton. It belongs to the chest.
stray = [b.name for b in eb if b.parent is None and b != root]
for name in stray:
    eb.remove(eb[name])
hip, knee = blender(B['Hips']), blender((B['LeftLeg'] + B['RightLeg']) / 2)
hems = []
for name, angle in (('HemFL', 35), ('HemL', 95), ('HemBL', 155), ('HemBR', 205), ('HemR', 265), ('HemFR', 325)):
    a = math.radians(angle)
    at = Vector((hip.x + .13 * math.sin(a), hip.y + .03 - .11 * math.cos(a), hip.z - .02))
    for level, (top, bottom) in enumerate(((0, .48), (.48, 1))):
        bone = eb.new(f'{name}{level + 1}')
        drop_to = hip.z - .02 - (hip.z - knee.z) * 1.0
        out = Vector((math.sin(a), -math.cos(a), 0)) * .045
        bone.head = at + out * top + Vector((0, 0, (drop_to - at.z) * top))
        bone.tail = at + out * bottom + Vector((0, 0, (drop_to - at.z) * bottom))
        bone.parent = eb['Hips'] if level == 0 else eb[f'{name}1']
    hems.append((name, a))
bpy.ops.object.mode_set(mode='OBJECT')
for name in stray:
    own, chest = body.vertex_groups[name], body.vertex_groups.get('Spine2') or body.vertex_groups.new(name='Spine2')
    for v in me.vertices:
        for weight in [g.weight for g in v.groups if g.group == own.index]:
            chest.add([v.index], weight, 'ADD')
    body.vertex_groups.remove(own)
    print('moved from', name, 'to the chest')

loose = {slots[s['slot']] for s in table if any(w in s['slot'] for w in ('Overcoat', 'Coat', 'Skirt', 'Apron', 'Gown', 'Tunic'))}
if loose:
    marks = np.zeros(len(me.vertices), bool)
    for f in me.polygons:
        if f.material_index in loose:
            marks[list(f.vertices)] = True
    for name, _ in hems:
        for level in (1, 2):
            body.vertex_groups.new(name=f'{name}{level}')
    top, bottom = hip.z + .02, hip.z - (hip.z - knee.z) * .5
    for i in np.nonzero(marks)[0]:
        v = me.vertices[i]
        w = float(smooth(top, top - .16, v.co.z))
        if w <= 0:
            continue
        low = float(smooth(bottom + .08, bottom - .12, v.co.z))
        a = math.atan2(v.co.x - hip.x, -(v.co.y - hip.y - .03)) % (2 * math.pi)
        share = np.array([max(0, 1 - abs((a - b + math.pi) % (2 * math.pi) - math.pi) / math.radians(62)) for _, b in hems])
        share /= max(1e-6, share.sum())
        old = [(g.group, g.weight) for g in v.groups]
        for g, weight in old:
            body.vertex_groups[g].add([int(i)], weight * (1 - w * .78), 'REPLACE')
        for (name, _), part in zip(hems, share):
            if part > .02:
                body.vertex_groups[f'{name}1'].add([int(i)], w * .78 * part * (1 - low), 'REPLACE')
                body.vertex_groups[f'{name}2'].add([int(i)], w * .78 * part * low, 'REPLACE')

# Face the original's -Z.
turn = Matrix.Rotation(math.pi, 4, 'Z')
rig.data.transform(turn)
me.transform(turn, shape_keys=True)
body.name = me.name = pid
rig.name = 'Armature'
bpy.ops.object.select_all(action='DESELECT')
body.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.vertex_group_limit_total(limit=4)
bpy.ops.object.vertex_group_normalize_all(lock_active=False)
bpy.ops.object.select_all(action='DESELECT')
art.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.save_as_mainfile(filepath=str(studio / f'{pid}.blend'), compress=True)
bpy.ops.export_scene.gltf(
    filepath=str(art / f'{pid}.glb'), export_format='GLB', export_image_format='NONE', export_animations=False,
    export_materials='EXPORT', export_vertex_color='ACTIVE', export_active_vertex_color_when_no_material=True,
    export_morph=True, export_morph_normal=True, export_skins=True, export_def_bones=False, export_yup=True,
    export_rest_position_armature=True, export_tangents=False)
(studio / f'{pid}.slots').write_text(json.dumps({'id': pid, 'name': info['name'], 'height': round(info['height'], 3), 'slots': table}, indent=1))
print('FINISHED', pid, len(me.vertices), 'verts', sum(len(f.vertices) - 2 for f in me.polygons), 'tris', [s['slot'] for s in table])
