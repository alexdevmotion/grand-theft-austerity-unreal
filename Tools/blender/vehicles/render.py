"""Turntable stills for judging the work. Cycles on the GPU, no denoiser tricks."""
import math
from pathlib import Path

import bpy
from mathutils import Vector

from meshlib import ROOT

VIEWS = {
    # name: (azimuth from the nose, height, distance, target height, lens)
    'front34': (38, 1.35, 6.2, 0.62, 58),
    'rear34': (218, 1.5, 6.2, 0.62, 58),
    'side': (90, 0.95, 8.0, 0.66, 62),
    'front': (0, 0.85, 7.0, 0.66, 70),
    'rear': (180, 0.95, 7.0, 0.66, 70),
    'low34': (320, 0.45, 5.2, 0.6, 50),
    'top': (60, 4.2, 5.2, 0.6, 50),
    'nose': (20, 0.85, 3.6, 0.6, 60),
    'tail': (200, 0.95, 3.6, 0.6, 60),
    'wheel': (75, 0.45, 2.6, 0.4, 60),
}


def world():
    sc = bpy.context.scene
    w = bpy.data.worlds.new('Studio')
    sc.world = w
    w.use_nodes = True
    n, l = w.node_tree.nodes, w.node_tree.links
    sky = n.new('ShaderNodeTexGradient')
    co = n.new('ShaderNodeTexCoord')
    sep = n.new('ShaderNodeSeparateXYZ')
    ramp = n.new('ShaderNodeValToRGB')
    ramp.color_ramp.elements[0].position = 0.47
    ramp.color_ramp.elements[0].color = (0.10, 0.10, 0.10, 1)
    ramp.color_ramp.elements[1].position = 0.53
    ramp.color_ramp.elements[1].color = (0.62, 0.66, 0.70, 1)
    e = ramp.color_ramp.elements.new(0.75)
    e.color = (0.30, 0.42, 0.62, 1)
    mp = n.new('ShaderNodeMapRange')
    mp.inputs[1].default_value = -1
    l.new(co.outputs['Generated'], sep.inputs[0])
    l.new(sep.outputs[2], mp.inputs[0])
    l.new(mp.outputs[0], ramp.inputs[0])
    l.new(ramp.outputs[0], n['Background'].inputs[0])
    n['Background'].inputs[1].default_value = 0.9
    n.remove(sky)
    sun = bpy.data.lights.new('Sun', 'SUN')
    sun.energy, sun.angle, sun.color = 3.2, 0.03, (1, 0.93, 0.82)
    o = bpy.data.objects.new('Sun', sun)
    o.rotation_euler = (math.radians(48), math.radians(8), math.radians(150))
    sc.collection.objects.link(o)
    for x, y, e, s in [(-4, 3, 160, 3), (4, -4, 120, 3)]:
        a = bpy.data.lights.new('Panel', 'AREA')
        a.energy, a.size, a.size_y, a.shape = e, 0.5, 6, 'RECTANGLE'
        q = bpy.data.objects.new('Panel', a)
        q.location = (x, y, 4.2)
        q.rotation_euler = (Vector((0, 0, 0.5)) - q.location).to_track_quat('-Z', 'Y').to_euler()
        sc.collection.objects.link(q)
    me = bpy.data.meshes.new('Ground')
    me.from_pydata([(-30, -30, 0), (30, -30, 0), (30, 30, 0), (-30, 30, 0)], [], [(0, 1, 2, 3)])
    g = bpy.data.objects.new('Ground', me)
    m = bpy.data.materials.new('Ground')
    m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (0.16, 0.155, 0.15, 1)
    b.inputs['Roughness'].default_value = 0.8
    me.materials.append(m)
    sc.collection.objects.link(g)


def setup(size=(1280, 720), samples=48):
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    p = bpy.context.preferences.addons['cycles'].preferences
    p.compute_device_type = 'METAL'
    p.get_devices()
    for d in p.devices:
        d.use = True
    sc.cycles.device = 'GPU'
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 8
    sc.cycles.transparent_max_bounces = 16
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.view_settings.view_transform = 'AgX'
    sc.view_settings.look = 'AgX - Medium High Contrast'
    sc.render.image_settings.file_format = 'JPEG'
    sc.render.image_settings.quality = 88


def camera(pos, target, lens, name='Cam'):
    c = bpy.data.cameras.new(name)
    c.lens = lens
    c.clip_start = 0.01
    o = bpy.data.objects.new(name, c)
    o.location = pos
    o.rotation_euler = (Vector(target) - Vector(pos)).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.collection.objects.link(o)
    bpy.context.scene.camera = o
    return o


def shots(slug, built, objects, views=None, out=None):
    world()
    setup()
    views = views or ['front34', 'rear34', 'side', 'cockpit']
    out = Path(out or ROOT / 'Local/vehicles/shots')
    out.mkdir(parents=True, exist_ok=True)
    k = built.head['size']['d'] / 4.42
    for v in views:
        if v.startswith('cockpit') or v == 'driver':
            e = built.head['eye']
            pos = (e['x'], -e['z'], e['y'])
            yaw = {'cockpit': 0, 'cockpitR': -38, 'cockpitL': 50, 'cockpitdown': -12, 'cockpitback': 168}.get(v, 0)
            pitch = {'cockpit': -0.181, 'cockpitR': -0.42, 'cockpitL': -0.45, 'cockpitdown': -0.95, 'cockpitback': -0.3}.get(v, -0.18)
            a = math.radians(yaw)
            t = (pos[0] - math.sin(a) * math.cos(pitch), pos[1] + math.cos(a) * math.cos(pitch), pos[2] + math.sin(pitch))
            c = camera(pos, t, 18)
            c.data.sensor_width = 36
            c.data.lens = 18 / math.tan(math.radians(built.head['eye']['fov']) / 2) * 0.62
        else:
            az, h, d, th, lens = VIEWS[v]
            a = math.radians(az)
            camera((math.sin(a) * d * k, math.cos(a) * d * k, h * max(1, k * 0.9)), (0, 0, th * max(1, k)), lens)
        bpy.context.scene.render.filepath = str(out / f'{slug}-{v}.jpg')
        bpy.ops.render.render(write_still=True)
        print('shot', bpy.context.scene.render.filepath, flush=True)
