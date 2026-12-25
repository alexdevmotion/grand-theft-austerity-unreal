"""Draw baked moves on a finished person: one row per move, a few moments across.

blender -b --python moves_sheet.py -- <person.blend> <moves.bin> <out-folder> <set> [move,move,...] [columns] [view] [x,y,z,distance for a close-up]
"""
import json
import math
import struct
import sys

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

args = sys.argv[sys.argv.index('--') + 1:]
blend, source, out, which = args[:4]
only = args[4].split(',') if len(args) > 4 and args[4] else None
columns = int(args[5]) if len(args) > 5 else 6
view = args[6] if len(args) > 6 else 'quarter'
raw = open(source, 'rb').read()
size = struct.unpack('<I', raw[4:8])[0]
head = json.loads(raw[8:8 + size])
data = np.frombuffer(raw[8 + size:], np.int16)
stride = 3 + 4 * len(head['bones'])
bpy.ops.wm.open_mainfile(filepath=blend)
s = bpy.context.scene
s.render.engine = 'BLENDER_WORKBENCH'
s.display.shading.light = 'STUDIO'
s.display.shading.color_type = 'TEXTURE'
s.display.shading.show_cavity = True
s.render.resolution_x, s.render.resolution_y = 230, 300
s.render.film_transparent = False
rig = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
bones = list(rig.data.bones)
rest = {b.name: b.matrix_local.copy() for b in bones}
hips = rest['Hips'].translation.copy()
scale = hips.z / .98
bpy.ops.mesh.primitive_plane_add(size=8)
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam'))
bpy.context.collection.objects.link(cam)
cam.data.lens = 62
s.camera = cam
cam.location = {'quarter': (2.7, 3.6, 1.5), 'side': (4.4, .2, 1.1), 'front': (0, 4.5, 1.2), 'back': (-2.6, -3.7, 1.6)}[view]
cam.rotation_euler = (Vector((0, .1, .88)) - cam.location).to_track_quat('-Z', 'Y').to_euler()
if len(args) > 7:
    x, y, z, away = map(float, args[7].split(','))
    at = Vector((x, y, z))
    cam.location = at + (cam.location - Vector((0, .1, .88))).normalized() * away
    s.render.resolution_x, s.render.resolution_y = 800, 800
for clip in head['clips']:
    if clip['set'] != which or (only and clip['name'] not in only):
        continue
    for c in range(columns):
        f = round((clip['frames'] - 1) * c / (columns - (0 if clip['loop'] else 1)))
        row = data[clip['offset'] + f * stride:][:stride].astype(np.float64)
        d = {}
        for i, name in enumerate(head['bones']):
            x, y, z, w = row[3 + i * 4:7 + i * 4] / 32767
            d[name] = Quaternion((w, -y, -x, -z)).normalized()  # Unreal (ahead, right, up) -> Blender (right, ahead, up)
        posed = {}
        for b in bones:
            r = rest[b.name]
            turn = d.get(b.name)
            if turn is None:
                turn = posed[b.parent.name][1] if b.parent else Quaternion()
            if b.name == 'Hips':
                at = hips + Vector((row[1], row[0], row[2])) / 10000 * scale
            elif b.parent:
                pm, pd = posed[b.parent.name]
                at = pm.translation + pd @ (r.translation - rest[b.parent.name].translation)
            else:
                at = r.translation
            m = Matrix.Translation(at) @ (turn @ r.to_quaternion()).to_matrix().to_4x4()
            posed[b.name] = (m, turn)
            local = m if not b.parent else posed[b.parent.name][0].inverted() @ m
            base = r if not b.parent else rest[b.parent.name].inverted() @ r
            rig.pose.bones[b.name].matrix_basis = base.inverted() @ local
        s.render.filepath = f"{out}/{clip['name']}.{c}.png"
        bpy.ops.render.render(write_still=True)
