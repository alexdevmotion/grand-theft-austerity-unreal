"""Render a face, a bust and a full figure of a character file. blender -b --python look.py -- <glb> <out-prefix> [views]"""
import math
import sys

import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index('--') + 1:]
source, prefix = args[:2]
views = args[2].split(',') if len(args) > 2 else ['face', 'side', 'body']


def scene():
    s = bpy.context.scene
    s.render.engine = 'CYCLES'
    s.cycles.samples = 48
    s.cycles.use_denoising = True
    prefs = bpy.context.preferences.addons['cycles'].preferences
    try:
        prefs.compute_device_type = 'METAL'
        prefs.get_devices()
        for d in prefs.devices:
            d.use = True
        s.cycles.device = 'GPU'
    except Exception as error:
        print('CPU render:', error)
    s.view_settings.view_transform = 'AgX'
    s.world = bpy.data.worlds.new('sky')
    s.world.use_nodes = True
    s.world.node_tree.nodes['Background'].inputs[0].default_value = (.42, .5, .62, 1)
    s.world.node_tree.nodes['Background'].inputs[1].default_value = .55
    return s


def light(kind, at, target, energy, size, colour):
    data = bpy.data.lights.new('light', kind)
    data.energy = energy
    data.color = colour
    if kind == 'AREA':
        data.size = size
    o = bpy.data.objects.new('light', data)
    bpy.context.collection.objects.link(o)
    o.location = at
    o.rotation_euler = (Vector(target) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()


if source.endswith('.blend'):
    bpy.ops.wm.open_mainfile(filepath=source)
else:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=source)
for o in list(bpy.data.objects):
    if o.name.startswith('Icosphere'):
        bpy.data.objects.remove(o)
s = scene()
rig = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
head = rig.matrix_world @ rig.data.bones['Head'].head_local
nose = rig.matrix_world @ rig.data.bones['LeftToeBase'].tail_local - rig.matrix_world @ rig.data.bones['LeftFoot'].head_local
front = -1 if nose.y < 0 else 1
eye = head + Vector((0, 0, .075))
light('AREA', eye + Vector((-1.1, front * 1.3, .9)), eye, 42, .7, (1, .93, .84))
light('AREA', eye + Vector((1.5, front * .5, .3)), eye, 11, 1.4, (.7, .82, 1))
light('AREA', eye + Vector((.8, -front * 1.4, .9)), eye, 40, .6, (1, .85, .7))
light('AREA', Vector((-1.6, front * 3, 2)), Vector((0, 0, .8)), 90, 2, (1, .95, .9))
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam'))
bpy.context.collection.objects.link(cam)
s.camera = cam
for view in views:
    at, target, lens, size = {
        'face': (eye + Vector((.10, front * .82, .0)), eye + Vector((0, 0, -.015)), 85, (900, 1000)),
        'eyes': (eye + Vector((.05, front * .5, .01)), eye, 125, (1100, 600)),
        'side': (eye + Vector((.72, front * .42, .02)), eye + Vector((0, 0, -.03)), 80, (900, 1000)),
        'bust': (eye + Vector((.25, front * 1.7, .0)), eye + Vector((0, 0, -.22)), 70, (900, 1000)),
        'body': (Vector((.9, front * 4.2, 1.2)), Vector((0, 0, .92)), 70, (800, 1200)),
        'back': (Vector((-1.2, -front * 4.0, 1.4)), Vector((0, 0, .92)), 70, (800, 1200)),
        'hand': (rig.matrix_world @ rig.data.bones['LeftHand'].head_local + Vector((.25, front * .4, .05)), rig.matrix_world @ rig.data.bones['LeftHandMiddle1'].head_local, 85, (900, 800)),
    }[view]
    cam.location = at
    cam.rotation_euler = (target - at).to_track_quat('-Z', 'Y').to_euler()
    cam.data.lens = lens
    s.render.resolution_x, s.render.resolution_y = size
    s.render.filepath = f'{prefix}-{view}.png'
    bpy.ops.render.render(write_still=True)
