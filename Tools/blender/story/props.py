"""The things the campaign is about, built from scratch: the meter and its rack, the sealed shutter, the valve wheels of
the dispatch room, the riser hatch of Scara B, a radio relay, a zinc tub, a bucket, the staircase's tap, the signs, the manholes and the candles of a power cut.

    blender -b -P Tools/blender/story/props.py -- SourceArt/Story [preview folder]

Written in the original's metres (x, y up, z). Every mesh keeps the origin that StorySet.cpp places it by.
The vertex colour's alpha is how sheltered a corner is: the material puts dirt there and rubs the open edges bare.
"""
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

args = sys.argv[sys.argv.index('--') + 1:]
OUT = os.path.abspath(args[0])
PREVIEW = os.path.abspath(args[1]) if len(args) > 1 else None

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paints import PAINTS


def ref(p):
    return Vector((p[0], -p[2], p[1]))


def material(name):
    made = bpy.data.materials.get(name)
    if made:
        return made
    made = bpy.data.materials.new(name)
    r, g, b, rough, metal = PAINTS[name][:5]
    made.use_nodes = True
    shader = next(n for n in made.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    shader.inputs['Base Color'].default_value = (r, g, b, 1)
    shader.inputs['Roughness'].default_value = rough
    shader.inputs['Metallic'].default_value = metal
    return made


class Prop:
    def __init__(self, name):
        self.name, self.parts = name, []

    def _add(self, mesh, paint, smooth=30):
        mesh.materials.clear()
        mesh.materials.append(material(paint))
        body = bpy.data.objects.new('part', mesh)
        bpy.context.scene.collection.objects.link(body)
        for face in mesh.polygons:
            face.use_smooth = True
        self.parts.append((body, smooth))
        return body

    def box(self, at, size, paint, bevel=.006, turn=(0, 0, 0)):
        """`turn` is degrees about the original's x, y and z."""
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1)
        w, h, d = size
        bmesh.ops.scale(bm, vec=(w, d, h), verts=bm.verts)
        if bevel:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=min(bevel, min(size) * .3), segments=2, affect='EDGES', profile=.6)
        spin = Matrix.Rotation(math.radians(turn[0]), 4, 'X') @ Matrix.Rotation(math.radians(turn[1]), 4, 'Z') @ Matrix.Rotation(-math.radians(turn[2]), 4, 'Y')
        bm.transform(Matrix.Translation(ref(at)) @ spin)
        mesh = bpy.data.meshes.new('box')
        bm.to_mesh(mesh)
        bm.free()
        return self._add(mesh, paint)

    def turned(self, a, b, profile, paint, sides=28, caps=True):
        """A lathe between two points. `profile` is [(share of the way, radius), ...]."""
        a, b = ref(a), ref(b)
        way = b - a
        frame = way.to_track_quat('Z', 'Y').to_matrix().to_4x4()
        bm, rings = bmesh.new(), []
        for along, radius in profile:
            rings.append([bm.verts.new((radius * math.cos(t), radius * math.sin(t), along * way.length)) for t in (i * math.tau / sides for i in range(sides))])
        for low, high in zip(rings, rings[1:]):
            for i in range(sides):
                bm.faces.new((low[i], low[(i + 1) % sides], high[(i + 1) % sides], high[i]))
        if caps:
            bm.faces.new(list(reversed(rings[0])))
            bm.faces.new(rings[-1])
        bm.transform(Matrix.Translation(a) @ frame)
        mesh = bpy.data.meshes.new('turned')
        bm.to_mesh(mesh)
        bm.free()
        return self._add(mesh, paint, 40)

    def rod(self, a, b, radius, paint, sides=16, bevel=None):
        length = (ref(b) - ref(a)).length
        cut = min((radius * .18 if bevel is None else bevel) / length, .3)
        return self.turned(a, b, [(0, radius * .82), (cut, radius), (1 - cut, radius), (1, radius * .82)], paint, sides)

    def nut(self, a, b, radius, paint):
        return self.turned(a, b, [(0, radius * .9), (.12, radius), (.88, radius), (1, radius * .9)], paint, 6)

    def cutout(self, half, at, depth, paint):
        """A flat figure in the xy plane, mirrored about x = 0. `half` is [(x, y), ...] from the bottom to the top."""
        bm = bmesh.new()
        outline = [(x, y) for x, y in half] + [(-x, y) for x, y in reversed(half)]
        face = bm.faces.new([bm.verts.new(ref((at[0] + x, at[1] + y, at[2]))) for x, y in outline])
        out = bmesh.ops.extrude_face_region(bm, geom=[face])
        bmesh.ops.translate(bm, vec=ref((0, 0, depth)), verts=[v for v in out['geom'] if isinstance(v, bmesh.types.BMVert)])
        bmesh.ops.triangulate(bm, faces=bm.faces[:])
        mesh = bpy.data.meshes.new('cutout')
        bm.to_mesh(mesh)
        bm.free()
        return self._add(mesh, paint)

    def ring(self, at, radius, thick, paint, axis='x', part=1.0, start=0.0, sides=12, steps=48):
        """A torus, or part of one, about an axis of the original."""
        bm = bmesh.new()
        turns = max(3, round(steps * part))
        loops = []
        for i in range(turns + (part < 1)):
            t = start + i * math.tau * part / turns
            centre = Vector((math.cos(t) * radius, math.sin(t) * radius, 0))
            loops.append([bm.verts.new(centre * (1 + thick * math.cos(s) / radius) + Vector((0, 0, thick * math.sin(s)))) for s in (j * math.tau / sides for j in range(sides))])
        pairs = list(zip(loops, loops[1:])) + ([(loops[-1], loops[0])] if part >= 1 else [])
        for low, high in pairs:
            for j in range(sides):
                bm.faces.new((low[j], high[j], high[(j + 1) % sides], low[(j + 1) % sides]))
        if part < 1:
            bm.faces.new(loops[0])
            bm.faces.new(list(reversed(loops[-1])))
        # The ring is made in Blender's xy, about its z, which is the original's y.
        spin = {'y': Matrix.Identity(4), 'x': Matrix.Rotation(math.pi / 2, 4, 'Y'), 'z': Matrix.Rotation(math.pi / 2, 4, 'X')}[axis]
        bm.transform(Matrix.Translation(ref(at)) @ spin)
        bm.normal_update()
        mesh = bpy.data.meshes.new('ring')
        bm.to_mesh(mesh)
        bm.free()
        return self._add(mesh, paint, 60)

    def text(self, words, at, height, paint, face='-x', depth=.003, font=None):
        """Raised letters that look towards `face`."""
        curve = bpy.data.curves.new('text', 'FONT')
        curve.body, curve.size, curve.extrude, curve.resolution_u = words, height * 1.38, depth, 3
        curve.align_x, curve.align_y = 'CENTER', 'CENTER'
        curve.font = load_font(font)
        body = bpy.data.objects.new('text', curve)
        bpy.context.scene.collection.objects.link(body)
        bpy.context.view_layer.update()
        mesh = bpy.data.meshes.new_from_object(body.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        bpy.data.objects.remove(body)
        spin = {'-x': Matrix.Rotation(-math.pi / 2, 4, 'Z'), '+x': Matrix.Rotation(math.pi / 2, 4, 'Z'), '+z': Matrix.Identity(4), '-z': Matrix.Rotation(math.pi, 4, 'Z')}
        flat = {'up': Matrix.Rotation(math.pi, 4, 'Z'), 'floor': Matrix.Identity(4)}
        turn = flat[face] if face in flat else spin[face] @ Matrix.Rotation(math.pi / 2, 4, 'X')
        mesh.transform(Matrix.Translation(ref(at)) @ turn)
        return self._add(mesh, paint, 20)

    def bake(self):
        """Join, then store how sheltered every vertex is."""
        for body, angle in self.parts:
            bpy.context.view_layer.objects.active = body
            body.select_set(True)
            bm = bmesh.new()
            bm.from_mesh(body.data)
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            for edge in bm.edges:
                edge.smooth = edge.calc_face_angle(0) < math.radians(angle)
            bm.to_mesh(body.data)
            bm.free()
            body.select_set(False)
        for body, _ in self.parts:
            body.select_set(True)
        bpy.context.view_layer.objects.active = self.parts[0][0]
        bpy.ops.object.join()
        whole = bpy.context.view_layer.objects.active
        whole.name = whole.data.name = self.name
        mesh = whole.data
        tree = BVHTree.FromPolygons([v.co for v in mesh.vertices], [p.vertices for p in mesh.polygons])
        rays = [Vector((math.cos(i * 2.39996) * math.sqrt(1 - z * z), math.sin(i * 2.39996) * math.sqrt(1 - z * z), z)) for i, z in ((i, 1 - (i + .5) / 24) for i in range(24))]
        shelter = []
        for v in mesh.vertices:
            frame = v.normal.to_track_quat('Z', 'Y') if v.normal.length else None
            hits = 0
            for ray in rays:
                way = frame @ ray if frame else ray
                if tree.ray_cast(v.co + v.normal * .002, way, .12)[0] is not None:
                    hits += 1
            shelter.append(hits / len(rays))
        colours = mesh.color_attributes.new('Col', 'FLOAT_COLOR', 'CORNER')
        for loop in mesh.loops:
            open_ = 1 - shelter[loop.vertex_index]
            colours.data[loop.index].color = (open_, open_, open_, 1)
        mesh.color_attributes.active_color = colours
        mesh.color_attributes.render_color_index = 0
        whole.select_set(False)
        return whole


fonts = {}


def load_font(name):
    name = name or 'BarlowCondensed-900'
    if name not in fonts:
        fonts[name] = bpy.data.fonts.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../../Data/ui/fonts', name + '.ttf'))
    return fonts[name]


def gate_valve(p, at, axis, size=.085, paint='Red'):
    """A bonnet, a stem and a small handwheel that looks up."""
    x, y, z = at
    p.turned((x, y - .01, z), (x, y + size * 1.1, z), [(0, size * .42), (.35, size * .46), (.5, size * .3), (.8, size * .3), (.81, size * .42), (1, size * .42)], 'Iron', 18)
    p.rod((x, y + size * 1.05, z), (x, y + size * 1.7, z), size * .1, 'Brass', 10)
    p.ring((x, y + size * 1.62, z), size * .62, size * .085, paint, 'y', steps=28, sides=8)
    for i in range(3):
        t = i * math.pi / 3
        dx, dz = math.cos(t) * size * .6, math.sin(t) * size * .6
        p.rod((x - dx, y + size * 1.62, z - dz), (x + dx, y + size * 1.62, z + dz), size * .06, paint, 8)


def rack():
    """Origin on the floor under the meter. The stairs are behind it, at +x."""
    p = Prop('SM_MeterRack')
    for x in (-.3, .3):
        for z in (-.61, .61):
            p.box((x, .3, z), (.045, .6, .045), 'Green', .004)
            p.box((x, .012, z), (.1, .024, .1), 'Iron', .004)
            for dx, dz in ((-.032, -.032), (.032, .032)):
                p.nut((x + dx, .02, z + dz), (x + dx, .038, z + dz), .009, 'Steel')
    for y in (.09, .56):
        for x in (-.3, .3):
            p.box((x, y, 0), (.035, .045, 1.22), 'Green', .004)
        for z in (-.61, .61):
            p.box((0, y, z), (.58, .045, .035), 'Green', .004)
    # Sheet with louvres in front, a mesh of bars at the ends.
    p.box((-.302, .325, 0), (.012, .42, 1.17), 'Green', .003)
    for i in range(6):
        p.box((-.314, .19 + i * .026, -.36), (.016, .008, .3), 'Green', .002, (0, 0, 28))
        p.box((-.314, .19 + i * .026, .36), (.016, .008, .3), 'Green', .002, (0, 0, 28))
    p.box((-.312, .4, 0), (.008, .19, .86), 'Cream', .003)
    p.text('SERIA  2436', (-.317, .4, 0), .115, 'Red', '-x', .002)
    for y, z in ((.32, -.4), (.32, .4), (.48, -.4), (.48, .4)):
        p.nut((-.309, y, z), (-.322, y, z), .009, 'Steel')
    # Drip tray with a lip.
    p.box((0, .6, 0), (.69, .025, 1.32), 'Brass', .004)
    for x in (-.345, .345):
        p.box((x, .628, 0), (.016, .055, 1.33), 'Brass', .003)
    for z in (-.66, .66):
        p.box((0, .628, z), (.69, .055, .016), 'Brass', .003)
    # The mains rise at both ends and turn in to the unions that hold the meter.
    for s in (-1, 1):
        z = s * .51
        p.rod((-.1, .02, z), (-.1, .83, z), .037, 'Iron', 20)
        p.turned((-.1, .6, z), (-.1, .66, z), [(0, .068), (.2, .072), (.8, .072), (1, .068)], 'Iron', 24)
        for i in range(6):
            t = i * math.tau / 6
            p.nut((-.1 + math.cos(t) * .054, .655, z + math.sin(t) * .054), (-.1 + math.cos(t) * .054, .674, z + math.sin(t) * .054), .008, 'Steel')
        gate_valve(p, (-.1 - .034, .75, z), 'x', .075, 'Red')
        p.turned((-.1, .82, z), (-.1, .965, z), [(0, .037), (.55, .043), (.85, .04), (1, .02)], 'Iron', 20)
        p.rod((-.1, .92, z), (-.1, .92, s * .36), .034, 'Iron', 20)
        p.nut((-.1, .92, s * .4), (-.1, .92, s * .335), .056, 'Brass')
    return p.bake()


def meter():
    """Origin at the axis of the pipe, which runs along x. The dial looks up and the serial plate towards -z."""
    p = Prop('SM_WaterMeter')
    p.turned((0, -.145, 0), (0, .125, 0), [(0, .05), (.05, .085), (.16, .125), (.3, .147), (.5, .152), (.72, .147), (.86, .15), (.9, .158), (1, .158)], 'Red', 48)
    for i in range(12):
        t = (i + .5) * math.tau / 12
        c, s = math.cos(t), math.sin(t)
        if abs(s) > .93 and s < 0:
            continue
        p.box((c * .15, -.012, s * .15), (.016, .12, .014), 'Red', .004, (0, -math.degrees(t), 0))
    p.turned((0, .118, 0), (0, .15, 0), [(0, .161), (.15, .165), (.85, .165), (1, .158)], 'Brass', 48)
    for i in range(8):
        t = i * math.tau / 8 + .2
        p.nut((math.cos(t) * .152, .146, math.sin(t) * .152), (math.cos(t) * .152, .16, math.sin(t) * .152), .009, 'Brass')
    p.turned((0, .13, 0), (0, .143, 0), [(0, .137), (1, .137)], 'Dial', 48)
    p.ring((0, .147, 0), .136, .008, 'Brass', 'y', sides=8)
    # Register: a window with four figures, a red sweep hand and two small dials.
    p.box((0, .146, -.045), (.125, .006, .042), 'Black', .002)
    for i, figure in enumerate('2436'):
        p.box((.045 - i * .03, .1485, -.045), (.026, .005, .035), 'White', .001)
        p.text(figure, (.045 - i * .03, .1515, -.045), .026, 'Black', 'up', .0008)
    for i in range(50):
        t = i * math.tau / 50
        far = .128 if i % 5 else .122
        p.box((math.cos(t) * (far + .131) / 2, .1445, math.sin(t) * (far + .131) / 2), (.133 - far + .003, .0015, .0022), 'Black', 0, (0, -math.degrees(t), 0))
    for x in (-.055, .055):
        p.ring((x, .145, .045), .027, .0014, 'Black', 'y', sides=6, steps=24)
        p.box((x + .008, .1465, .04), (.024, .002, .004), 'Red', 0, (0, 38 if x < 0 else -61, 0))
    p.box((.022, .149, .02), (.09, .003, .006), 'Red', 0, (0, -34, 0))
    p.rod((0, .143, 0), (0, .155, 0), .009, 'Brass', 14)
    # The lid stands open on its hinge, away from the reader.
    p.rod((-.05, .158, .158), (.05, .158, .158), .008, 'Brass', 12)
    p.turned((0, .29, .206), (0, .2846, .221), [(0, .128), (.3, .134), (1, .134)], 'Brass', 40)
    p.box((0, .165, .163), (.07, .03, .012), 'Brass', .003, (-20, 0, 0))
    # Pipe stubs, unions and the lead seal nobody was meant to touch.
    for s in (-1, 1):
        p.turned((s * .12, 0, 0), (s * .235, 0, 0), [(0, .085), (.4, .066), (1, .062)], 'Red', 28)
        p.nut((s * .225, 0, 0), (s * .285, 0, 0), .083, 'Brass')
        p.turned((s * .285, 0, 0), (s * .33, 0, 0), [(0, .052), (.15, .052), (.2, .046), (.4, .05), (.6, .046), (.8, .05), (1, .044)], 'Brass', 24)
    p.box((0, -.005, -.153), (.15, .062, .008), 'Brass', .003)
    p.text('2436', (0, -.005, -.158), .042, 'Black', '-z', .0012)
    p.ring((.13, .075, -.115), .045, .0022, 'Steel', 'x', .6, 1.2, 6, 40)
    p.turned((.13, .012, -.136), (.13, .012, -.149), [(0, .017), (.5, .02), (1, .016)], 'Zinc', 18)
    return p.bake()


def shutter():
    """One curved slat of the Ministry's shutter, 4 m along z."""
    p = Prop('SM_ShutterSlat')
    for i, (x, y) in enumerate(((-.03, .05), (-.055, .018), (-.055, -.018), (-.03, -.05))):
        p.box((x, y, 0), (.012, .052, 4), 'Violet', .003, (0, 0, (-38, -12, 12, 38)[i]))
    p.rod((-.018, -.074, -2), (-.018, -.074, 2), .012, 'Violet', 10)
    for z in (-1.95, 1.95):
        p.box((-.03, 0, z), (.075, .15, .05), 'Iron', .006)
    p.bake()
    p = Prop('SM_ShutterFrame')
    p.box((0, 1.93, 0), (.07, 3.84, 3.96), 'Violet', .004)
    for z in (-1.99, 1.99):
        p.box((-.05, 1.93, z), (.22, 3.86, .07), 'Iron', .008)
    p.box((-.05, 3.8, 0), (.3, .22, 4.02), 'Iron', .01)
    p.box((-.12, .05, 0), (.12, .1, 3.9), 'Iron', .01)
    for z in (-.6, .6):
        p.box((-.19, .12, z), (.03, .16, .1), 'Steel', .004)
        p.ring((-.215, .09, z), .032, .009, 'Steel', 'z', sides=8, steps=24)
        p.box((-.215, .035, z), (.026, .06, .065), 'Brass', .006)
    p.bake()
    p = Prop('SM_Trestle')
    for z in (-1.5, 1.5):
        for s in (-1, 1):
            p.box((s * .14, .62, z), (.055, 1.28, .07), 'Iron', .006, (0, 0, s * 9))
            p.box((s * .25, .02, z), (.12, .04, .14), 'Rubber', .01)
        p.box((0, .36, z), (.36, .045, .05), 'Iron', .004)
        p.box((0, 1.25, z), (.2, .07, .13), 'Iron', .006)
    p.bake()
    p = Prop('SM_BarrierPlank')
    for i in range(16):
        p.box((0, 0, -1.875 + i * .25), (.055, .24, .2502), 'Red' if i % 2 else 'White', 0)
    for y in (-.13, .13):
        p.box((0, y, 0), (.07, .02, 4.02), 'Iron', .003)
    p.bake()
    p = Prop('SM_SealPlate')
    p.box((0, 0, 0), (.03, 1.17, 3.57), 'Red', .012)
    for y in (-.545, .545):
        p.box((-.018, y, 0), (.008, .014, 3.44), 'White', .002)
    for z in (-1.72, 1.72):
        p.box((-.018, 0, z), (.008, 1.1, .014), 'White', .002)
        for y in (-.48, .48):
            p.nut((-.015, y, z * .97), (-.036, y, z * .97), .024, 'Steel')
    p.text('SIGILAT', (-.017, .12, 0), .56, 'White', '-x', .006)
    p.text('M.N.D.   ·   NU SE TRECE   ·   M.N.D.', (-.017, -.36, 0), .115, 'White', '-x', .004)
    # Wire through both leaves, and the lead that makes it official.
    p.ring((-.05, -.58, .9), .16, .006, 'Steel', 'x', sides=6, steps=36)
    p.turned((-.04, -.75, .9), (-.075, -.75, .9), [(0, .05), (.3, .062), (.7, .062), (1, .048)], 'Zinc', 26)
    return p.bake()


def wheels():
    """The dispatch room's two valves. Origin where the original turns them, about x. The knob points at the operator, -x."""
    for name, paint in (('SM_WheelCity', 'Teal'), ('SM_WheelBlock', 'Red')):
        p = Prop(name)
        p.ring((0, 0, 0), .235, .028, paint, 'x', sides=16, steps=72)
        for i in range(5):
            t = i * math.tau / 5
            c, s = math.cos(t), math.sin(t)
            p.turned((-.012, c * .03, s * .03), (0, c * .23, s * .23), [(0, .024), (.3, .017), (.85, .016), (1, .024)], paint, 12)
        for i in range(20):
            t = (i + .5) * math.tau / 20
            p.turned((-.014, math.cos(t) * .235, math.sin(t) * .235), (.014, math.cos(t) * .235, math.sin(t) * .235), [(0, .026), (.5, .034), (1, .026)], paint, 10)
        p.turned((-.034, 0, 0), (.05, 0, 0), [(0, .046), (.15, .066), (.8, .066), (1, .05)], paint, 30)
        p.nut((-.03, 0, 0), (-.058, 0, 0), .04, 'Brass')
        p.turned((0, .235, 0), (-.085, .235, 0), [(0, .014), (.25, .014), (.3, .026), (.85, .03), (1, .02)], 'White', 16)
        p.bake()


def hatch():
    """The riser hatch on the landing. Origin on the wall, which is behind it at -z. The cover is a mesh of its own, hinged at -x."""
    p = Prop('SM_RiserFrame')
    for x in (-.41, .41):
        p.box((x, 0, .1), (.04, 1.48, .2), 'Green', .005)
    for y in (-.76, .76):
        p.box((0, y, .1), (.86, .04, .2), 'Green', .005)
    p.box((0, 0, .012), (.8, 1.5, .02), 'Wood', 0)
    for y in (-.5, 0, .5):
        p.rod((-.432, y - .05, .205), (-.432, y + .05, .205), .011, 'Steel', 12)
    # The return keeps its place whatever happens to the feed.
    p.rod((-.26, -.75, .09), (-.26, .75, .09), .036, 'Iron', 22)
    for y in (-.46, .5):
        p.box((-.26, y, .075), (.12, .035, .1), 'Steel', .004)
        for s in (-1, 1):
            p.nut((-.26 + s * .048, y, .122), (-.26 + s * .048, y, .14), .009, 'Steel')
    p.bake()

    def feed(p, gap):
        for s in (-1, 1):
            p.turned((.24, s * .75, .09), (.24, s * gap, .09), [(0, .038), (.8, .038), (.82, .046), (.97, .046), (1, .04)], 'Rust', 22)
            p.box((.24, s * .62, .075), (.12, .035, .1), 'Steel', .004)

    p = Prop('SM_RiserCut')
    feed(p, .25)
    for s in (-1, 1):
        # Two bright saw cuts where the ministry took what it wanted.
        p.turned((.24, s * .25, .09), (.24, s * .246, .09), [(0, .037), (1, .037)], 'Steel', 22)
        p.turned((.24, s * .247, .09), (.24, s * .2445, .09), [(0, .03), (1, .03)], 'Black', 22)
    p.bake()
    p = Prop('SM_RiserMended')
    feed(p, .4)
    for s in (-1, 1):
        # Two factory elbows round the missing piece, dope squeezed out of the threads.
        p.turned((.24, s * .41, .09), (.24, s * .355, .1), [(0, .052), (.2, .056), (.8, .056), (1, .048)], 'Brass', 24)
        p.turned((.24, s * .37, .1), (.24, s * .29, .1), [(0, .04), (.5, .052), (1, .044)], 'Brass', 24)
        p.rod((.235, s * .33, .1), (.02, s * .33, .1), .031, 'Brass', 22)
        p.nut((.16, s * .33, .1), (.115, s * .33, .1), .05, 'Brass')
        p.turned((0, s * .375, .1), (0, s * .285, .1), [(0, .034), (.4, .05), (1, .043)], 'Brass', 24)
        p.nut((0, s * .285, .1), (0, s * .24, .1), .05, 'Iron')
        p.turned((.24, s * .352, .1), (.24, s * .345, .1), [(0, .057), (1, .055)], 'White', 20)
    p.rod((0, -.3, .1), (0, .3, .1), .033, 'Copper', 22)
    for i in range(7):
        p.ring((0, -.045 + i * .015, .1), .0335, .0085, 'Black', 'y', sides=8, steps=20)
    p.bake()
    # The covers' origin is the line of the hinges.
    for name, paint, big, small, ink in (('SM_RiserCover', 'Violet', 'TERMOENERGETICA', 'NU DESCHIDEȚI', 'Red'), ('SM_RiserCoverThen', 'Green', 'I.D.G.B.', 'COLOANA B', 'Navy')):
        p = Prop(name)
        p.box((.43, 0, 0), (.86, 1.52, .016), paint, .005)
        p.box((.43, -.46, .01), (.6, .34, .008), paint, .003)
        for i in range(8):
            p.box((.43, -.59 + i * .037, .018), (.5, .009, .016), paint, .002, (28, 0, 0))
        p.box((.43, .42, .012), (.62, .2, .008), 'Cream', .003)
        p.text(big, (.43, .455, .0165), .07, ink, '+z', .0012)
        p.text(small, (.43, .37, .0165), .045, ink, '+z', .0012)
        for x in (.05, .81):
            for y in (-.7, .7):
                p.nut((x, y, .004), (x, y, .018), .012, 'Steel')
        p.turned((.79, 0, .006), (.79, 0, .03), [(0, .026), (.7, .024), (1, .018)], 'Brass', 18)
        p.box((.79, 0, .033), (.012, .034, .008), 'Brass', .002)
        p.bake()
    # In pencil on the board behind the pipes, whoever it was.
    for name, who in (('anica', 'A., ap. 17'), ('ilie', 'I., ap. 16'), ('block', 'Scara B')):
        p = Prop('SM_RiserNote_' + name)
        p.text('13 dec. 1989', (0, .035, 0), .042, 'Pencil', '+z', .0004, 'Mansalva-Regular')
        p.text(who, (.01, -.03, 0), .046, 'Pencil', '+z', .0004, 'Mansalva-Regular')
        p.bake()
    # Costinești from the beach: sea, sand, and a ship that is not going anywhere.
    p = Prop('SM_Postcard')
    p.box((0, 0, 0), (.15, .105, .002), 'Cream', .0004)
    p.box((0, .012, .0015), (.138, .062, .001), 'Sea', 0)
    p.box((0, -.034, .0015), (.138, .026, .001), 'Sand', 0)
    p.box((.022, -.006, .0024), (.052, .009, .001), 'Rust', 0, (0, 0, -9))
    p.box((.034, .004, .0024), (.012, .014, .001), 'Rust', 0, (0, 0, -9))
    p.text('Costinești', (-.028, .032, .0022), .013, 'White', '+z', .0003, 'Mansalva-Regular')
    return p.bake()


def signs():
    """What the endings hang on the street. Origin in the middle of the board, letters towards +x."""
    for name, lit in (('SM_LaundryOpen', True), ('SM_LaundryShut', False)):
        p = Prop(name)
        board, ink = ('Navy', 'White') if lit else ('Iron', 'Steel')
        p.box((-.03, 0, 0), (.06, .5, 4.6), board, .01)
        for y in (-.23, .23):
            p.box((.004, y, 0), (.01, .014, 4.5), ink, .002)
        p.text('SPĂLĂTORIA NR. 32', (.002, 0, 0), .32, ink, '+x', .012)
        for z in (-2.1, 2.1):
            p.rod((-.02, .24, z), (-.3, .42, z), .012, 'Iron', 8)
        p.bake()
    for name, rows, ink in (('SM_NoticeOpen', (('DESCHIS', .15, .09), ('APĂ CALDĂ ORA 6-22', .075, -.1)), 'Navy'), ('SM_NoticeShut', (('ÎNCHIS', .15, .09), ("N-AVEM APĂ CALDĂ", .075, -.1)), 'Red'),
                             ('SM_NoticeTap', (('60 °C', .11, .06), ('CÂTE DOUĂ GĂLEȚI', .05, -.075)), 'Red')):
        p = Prop(name)
        tap = name.endswith('Tap')
        p.box((-.006, 0, 0), (.012, .3 if tap else .44, .5 if tap else 1.0), 'White', .003)
        for words, height, y in rows:
            p.text(words, (0, y, 0), height, ink, '+x', .001)
        for z in (-1, 1):
            for y in (-1, 1):
                p.nut((0, y * (.13 if tap else .19), z * (.23 if tap else .47)), (.007, y * (.13 if tap else .19), z * (.23 if tap else .47)), .008, 'Steel')
        p.bake()


def relay():
    """The relay on a newspaper kiosk's roof. Origin at the lamp."""
    p = Prop('SM_RadioRelay')
    p.box((0, -.2, 0), (.34, .2, .26), 'Green', .012)
    p.box((0, -.32, 0), (.44, .04, .34), 'Iron', .006)
    for i in range(5):
        p.box((-.172, -.25 + i * .022, 0), (.012, .007, .17), 'Iron', .002)
    p.rod((.12, -.1, .06), (.12, 1.35, .06), .008, 'Steel', 8)
    for i, y in enumerate((.5, .72, .94, 1.16)):
        w = .34 - i * .05
        p.rod((.12, y, .06 - w), (.12, y, .06 + w), .006, 'Steel', 8)
    p.turned((0, -.1, 0), (0, -.055, 0), [(0, .075), (.6, .075), (1, .06)], 'Iron', 24)
    p.rod((-.02, -.28, .13), (.02, -.6, .16), .009, 'Black', 8)
    p.bake()
    p = Prop('SM_RelayLamp')
    p.turned((0, -.06, 0), (0, .095, 0), [(0, .058), (.55, .06), (.8, .048), (.94, .026), (1, .008)], 'Lamp', 26)
    for i in range(4):
        t = i * math.pi / 2 + math.pi / 4
        p.rod((math.cos(t) * .066, -.06, math.sin(t) * .066), (math.cos(t) * .056, .075, math.sin(t) * .056), .004, 'Steel', 6)
    p.ring((0, .02, 0), .067, .004, 'Steel', 'y', sides=6, steps=28)
    p.ring((0, .074, 0), .056, .004, 'Steel', 'y', sides=6, steps=28)
    return p.bake()


def bath():
    """A zinc tub, 1.5 m along x. Origin on the floor at its middle."""
    p = Prop('SM_ZincTub')
    bm, steps = bmesh.new(), 56
    inner, outer = [], []
    levels = [(.03, .8), (.05, .86), (.2, .9), (.4, .955), (.55, 1.0)]

    def loop(y, share, inset):
        out = []
        for i in range(steps):
            t = i * math.tau / steps
            c, s = math.cos(t), math.sin(t)
            q = 3.2
            r = (abs(c) ** q + abs(s) ** q) ** (-1 / q)
            out.append(bm.verts.new(ref((c * r * (.75 * share - inset), y, s * r * (.345 * share - inset)))))
        return out
    shell = [loop(y, s, 0) for y, s in levels] + [loop(y + (.012 if i == len(levels) - 1 else 0), s, .012) for i, (y, s) in reversed(list(enumerate(levels)))]
    for low, high in zip(shell, shell[1:]):
        for i in range(steps):
            bm.faces.new((low[i], low[(i + 1) % steps], high[(i + 1) % steps], high[i]))
    bm.faces.new(shell[0])
    bm.faces.new(shell[-1])
    mesh = bpy.data.meshes.new('tub')
    bm.to_mesh(mesh)
    bm.free()
    p._add(mesh, 'Zinc', 50)
    bm = bmesh.new()
    rim = []
    for i in range(steps):
        t = i * math.tau / steps
        c, s = math.cos(t), math.sin(t)
        r = (abs(c) ** 3.2 + abs(s) ** 3.2) ** (-1 / 3.2)
        rim.append(Vector((c * r * .752, .56, s * r * .347)))
    for i in range(steps):
        a, b = rim[i], rim[(i + 1) % steps]
        p.rod(tuple(a), tuple(b + (b - a) * .1), .014, 'Zinc', 8, 0)
    bm.free()
    for s in (-1, 1):
        p.ring((s * .79, .47, 0), .06, .009, 'Iron', 'z', .5, -math.pi / 2 if s > 0 else math.pi / 2, 8, 30)
        p.box((s * .755, .47, 0), (.02, .16, .05), 'Zinc', .004)
    p.box((.5, .602, 0), (.05, .02, .74), 'Wood', .004)
    p.box((.5, .627, .1), (.075, .032, .05), 'Cream', .01)
    return p.bake()


def pail():
    p = Prop('SM_Pail')
    p.turned((0, 0, 0), (0, .3, 0), [(0, .098), (.02, .102), (.05, .1), (.5, .124), (.52, .128), (.55, .126), (.96, .146), (1, .151)], 'Zinc', 32)
    p.turned((0, .301, 0), (0, .05, 0), [(0, .144), (.05, .14), (1, .096)], 'Zinc', 32)
    p.turned((0, .245, 0), (0, .25, 0), [(0, .134), (1, .134)], 'Glass', 32)
    p.ring((0, .298, 0), .15, .006, 'Zinc', 'y', sides=8, steps=36)
    p.ring((0, .29, 0), .152, .0042, 'Iron', 'x', .5, math.pi / 2 + math.pi / 2, 6, 40)
    p.rod((0, .442, -.045), (0, .442, .045), .013, 'Wood', 12)
    for s in (-1, 1):
        p.box((0, .275, s * .15), (.04, .05, .012), 'Iron', .003)
    return p.bake()


def standpipe():
    """The staircase's hot tap. Origin on the ground under the spout, the wall is at -x."""
    p = Prop('SM_Standpipe')
    p.rod((-.23, 0, 0), (-.23, 1.02, 0), .026, 'Copper', 20)
    p.turned((-.23, 1.0, 0), (-.23, 1.09, 0), [(0, .03), (.3, .037), (.8, .034), (1, .015)], 'Brass', 20)
    p.rod((-.23, 1.045, 0), (-.02, 1.045, 0), .02, 'Brass', 18)
    p.turned((-.02, 1.07, 0), (-.02, .93, 0), [(0, .022), (.3, .03), (.55, .026), (.6, .034), (1, .03)], 'Brass', 20)
    p.rod((-.1, 1.05, 0), (-.1, 1.13, 0), .009, 'Brass', 10)
    p.rod((-.1, 1.13, -.055), (-.1, 1.13, .055), .011, 'Red', 12)
    p.rod((-.235, .1, 0), (-.9, .1, 0), .026, 'Copper', 20)
    p.turned((-.23, .06, 0), (-.23, .14, 0), [(0, .034), (.5, .038), (1, .034)], 'Brass', 20)
    for y in (.45, .85):
        p.box((-.27, y, 0), (.05, .03, .09), 'Iron', .004)
    p.box((-.23, .6, 0), (.075, .34, .075), 'Rubber', .02)
    for i in range(4):
        p.ring((-.23, .47 + i * .085, 0), .046, .004, 'Steel', 'y', sides=6, steps=20)
    p.rod((-.02, .93, 0), (-.02, .38, 0), .008, 'Glass', 10)
    return p.bake()


def patch(name, paint, seed, blobs):
    """Stains on the pavement: flat blobs with ragged edges, [(x, z, reach), ...]."""
    rng = random.Random(seed)
    p = Prop(name)
    for index, (x, z, reach) in enumerate(blobs):
        waves = [(n, rng.uniform(.03, .11) / n ** .4, rng.uniform(0, math.tau)) for n in (2, 3, 5, 7, 11, 17)]
        bm, steps, rings, up = bmesh.new(), 72 if reach > .5 else 28, [], .003 + index * .0002
        for share, rise in ((1, 0), (.86, .002), (.45, .003)):
            ring = []
            for i in range(steps):
                t = i * math.tau / steps
                r = reach * share * (1 + sum(a * math.sin(n * t + q) for n, a, q in waves))
                ring.append(bm.verts.new(ref((x + math.cos(t) * r * 1.15, up + rise, z + math.sin(t) * r))))
            rings.append(ring)
        for low, high in zip(rings, rings[1:]):
            for i in range(steps):
                bm.faces.new((low[(i + 1) % steps], low[i], high[i], high[(i + 1) % steps]))
        bm.faces.new(list(reversed(rings[-1])))
        # Closed underneath, so that joining finds which way is up.
        bm.faces.new(rings[0])
        mesh = bpy.data.meshes.new('patch')
        bm.to_mesh(mesh)
        bm.free()
        p._add(mesh, paint)
    return p.bake()


def scatter(seed, count, low, high, near, far):
    rng = random.Random(seed)
    out = []
    for _ in range(count):
        t, r = rng.uniform(0, math.tau), near + (far - near) * rng.random() ** .7
        out.append((math.cos(t) * r, math.sin(t) * r, rng.uniform(low, high)))
    return out


def heating():
    """The heating network's street end: a manhole, what it does to the pavement, a gauge, a valve and a book.
    Origins on the ground, but the needle's is its axle. The dial looks towards +z."""
    p = Prop('SM_Manhole')
    p.turned((0, -.02, 0), (0, .022, 0), [(0, .47), (.8, .47), (1, .455)], 'Iron', 48)
    p.ring((0, .02, 0), .395, .012, 'Iron', 'y', steps=48, sides=8)
    p.turned((0, .0, 0), (0, .03, 0), [(0, .37), (.85, .37), (1, .36)], 'Iron', 48)
    for ring, count in ((.3, 20), (.24, 16)):
        for i in range(count):
            t = (i + .5) * math.tau / count
            p.box((math.cos(t) * ring, .031, math.sin(t) * ring), (.052, .008, .02), 'Steel', .002, (0, math.degrees(-t) + 90, 0))
    p.text('TERMOFICARE', (0, .03, -.035), .062, 'Steel', 'floor', .003)
    p.text('BUCUREȘTI', (0, .03, .06), .045, 'Steel', 'floor', .003)
    for side in (-1, 1):
        p.turned((side * .33, .024, 0), (side * .33, .0335, 0), [(0, .022), (1, .022)], 'Black', 14)
    p.bake()

    patch('SM_WetPatch', 'Wet', 5, [(0, 0, 1.2)] + scatter(3, 9, .06, .2, 1.3, 1.9))
    patch('SM_FrostPatch', 'Frost', 9, scatter(9, 60, .025, .13, .5, 1.25))

    p = Prop('SM_GaugePost')
    p.turned((0, -.02, 0), (0, .05, 0), [(0, .1), (.6, .1), (1, .055)], 'Iron', 24)
    p.rod((0, 0, 0), (0, .86, 0), .03, 'Red', 20)
    for y in (.18, .3):
        p.ring((0, y, 0), .031, .005, 'White', 'y', steps=24, sides=8)
    p.nut((0, .82, 0), (0, .87, 0), .045, 'Brass')
    p.rod((0, .98, -.03), (0, .98, .05), .125, 'Brass', 48, .008)
    p.ring((0, .98, .05), .118, .011, 'Brass', 'z', steps=48, sides=10)
    p.turned((0, .98, .048), (0, .98, .055), [(0, .11), (1, .11)], 'Dial', 48)
    # 0 to 120 degrees over three quarters of the dial, clockwise.
    for i in range(13):
        t = math.radians(-135 + 270 * i / 12)
        long = i % 3 == 0
        r = .092
        p.box((math.sin(t) * r, .98 + math.cos(t) * r, .0565), (.004 if long else .0022, .02 if long else .012, .002), 'Rubber' if i >= 9 else 'Black', 0, (0, 0, -math.degrees(t)))
        if long:
            p.text(str(i * 10), (math.sin(t) * .066, .98 + math.cos(t) * .066, .0565), .02, 'Black', '+z', .0008)
    p.text('°C', (0, .94, .0565), .018, 'Black', '+z', .0008)
    p.box((0, .7, .034), (.1, .06, .006), 'White', .002)
    p.text('I.D.G.B.', (0, .7, .038), .026, 'Navy', '+z', .001)
    p.bake()

    p = Prop('SM_GaugeNeedle')
    p.box((0, .034, 0), (.006, .088, .003), 'Red', .001)
    p.turned((0, 0, -.004), (0, 0, .006), [(0, .011), (1, .009)], 'Black', 16)
    p.bake()

    p = Prop('SM_StreetValve')
    p.turned((0, -.02, 0), (0, .62, 0), [(0, .17), (.06, .17), (.09, .11), (.55, .085), (.8, .085), (.82, .12), (.95, .12), (1, .07)], 'Green', 28)
    p.rod((0, .6, 0), (0, .84, 0), .022, 'Brass', 16)
    p.ring((0, .8, 0), .24, .02, 'Red', 'y', steps=56, sides=12)
    for i in range(3):
        t = i * math.pi / 3
        p.rod((-math.cos(t) * .235, .8, -math.sin(t) * .235), (math.cos(t) * .235, .8, math.sin(t) * .235), .013, 'Red', 12)
    p.turned((0, .78, 0), (0, .835, 0), [(0, .05), (.8, .05), (1, .04)], 'Red', 24)
    p.rod((.24, .81, 0), (.24, .89, 0), .014, 'Black', 12)
    p.turned((0, .84, 0), (0, .848, 0), [(0, .042), (1, .042)], 'White', 24)
    p.text('3', (0, .848, 0), .05, 'Red', 'floor', .001)
    p.bake()

    p = Prop('SM_ValveBook')
    for side in (-1, 1):
        p.rod((side * .22, 0, 0), (side * .22, 1.0, 0), .022, 'Iron', 14)
    # A tin desk with a lid that nobody has shut since 1989.
    p.box((0, 1.02, 0), (.62, .04, .46), 'Green', .006, (12, 0, 0))
    p.box((0, 1.06, .215), (.62, .06, .02), 'Green', .004, (12, 0, 0))
    for side in (-1, 1):
        p.box((side * .305, 1.1, -.01), (.014, .18, .44), 'Green', .004, (12, 0, 0))
    p.box((0, 1.3, -.215), (.64, .44, .014), 'Green', .004, (-8, 0, 0))
    p.text('REGISTRU', (0, 1.38, -.196), .07, 'White', '+z', .001)
    p.text('RACORD 3 · PROVIZORIU', (0, 1.29, -.206), .04, 'White', '+z', .001)
    # The book, open in the middle, with a pencil on a string.
    for side in (-1, 1):
        p.box((side * .115, 1.068, 0), (.22, .026, .31), 'White', .004, (12, 0, side * 5))
        for row in range(9):
            p.box((side * .115, 1.084 - (-.11 + row * .028) * .213, -.11 + row * .028), (.17 - (row * 37 % 5) * .012, .0015, .003), 'Pencil', 0, (12, 0, side * 5))
    p.box((0, 1.05, 0), (.48, .012, .33), 'Rubber', .003, (12, 0, 0))
    p.rod((.255, 1.075, -.08), (.255, 1.045, .07), .0045, 'Red', 8)
    # The lamp over it.
    p.rod((.29, 1.1, -.2), (.29, 1.78, -.2), .011, 'Iron', 10)
    p.rod((.29, 1.77, -.2), (.05, 1.77, -.02), .011, 'Iron', 10)
    p.turned((.05, 1.8, -.02), (.05, 1.68, -.02), [(0, .03), (.3, .04), (1, .12)], 'Green', 24, False)
    p.turned((.05, 1.74, -.02), (.05, 1.69, -.02), [(0, .02), (.5, .034), (1, .02)], 'Bulb', 16)
    return p.bake()


def candles():
    """The power cut: two windows with somebody behind a candle, the green door of Costel's staircase and the Ministry's fuses.
    Windows and the box have their origin in the middle of the back, the door on the ground. All look towards +z."""
    for name, lean, tall in (('SM_CandleWindowA', -.17, 0), ('SM_CandleWindowB', .2, -.12)):
        p = Prop(name)
        p.box((0, 0, .02), (1.3, 1.45, .03), 'Candle', 0)
        for x, w in ((-.66, .07), (.66, .07), (.02, .045)):
            p.box((x, 0, .058), (w, 1.4, .052), 'White', .004)
        for y in (-.73, .73, .34):
            p.box((0, y, .06), (1.38, .07 if abs(y) > .5 else .04, .06), 'White', .006)
        p.box((0, -.79, .1), (1.5, .04, .2), 'Zinc', .006)
        # Head, neck and shoulders against the light.
        head = [(.105 * math.sin(t), .26 - .135 * math.cos(t)) for t in (math.pi * (.16 + .84 * i / 14) for i in range(14))]
        p.cutout([(.3, -.72 - tall), (.31, -.3), (.285, -.08), (.22, .03), (.09, .08), (.055, .12)] + head, (lean, tall, .036), .012, 'Black')
        # The curtain is pulled aside.
        for i in range(5):
            p.rod((.6 * (1 if lean < 0 else -1) - i * .055 * (1 if lean < 0 else -1), .7, .045), (.6 * (1 if lean < 0 else -1) - i * .045 * (1 if lean < 0 else -1), -.7, .045), .03, 'Cream', 8)
        x = lean + (.33 if lean < 0 else -.33)
        p.rod((x, -.72, .1), (x, -.46, .1), .022, 'White', 12)
        p.turned((x, -.46, .1), (x, -.33, .1), [(0, .008), (.3, .021), (.6, .014), (1, .002)], 'Bulb', 12)
        p.bake()

    p = Prop('SM_StairDoor')
    for side in (-1, 1):
        p.box((side * .72, 1.15, .07), (.12, 2.3, .16), 'Iron', .01)
        p.box((side * .335, 1.1, .05), (.64, 2.16, .05), 'Green', .008)
        p.box((side * .335, 1.55, .077), (.42, .86, .01), 'Glass', .004)
        p.box((side * .335, .5, .08), (.44, .62, .014), 'Teal', .006)
        for i in range(4):
            p.rod((side * .335 - .15 + i * .1, 1.13, .092), (side * .335 - .15 + i * .1, 1.97, .092), .007, 'Iron', 8)
        p.rod((side * .06, .98, .1), (side * .06, 1.2, .1), .012, 'Brass', 10)
    p.box((0, 2.33, .08), (1.56, .12, .2), 'Iron', .01)
    p.box((0, 2.62, .3), (1.9, .06, .62), 'Zinc', .01, (-8, 0, 0))
    p.box((0, 2.47, .1), (.5, .16, .02), 'White', .004)
    p.text('SCARA C', (0, 2.47, .112), .1, 'Navy', '+z', .002)
    p.turned((.62, 2.56, .32), (.62, 2.45, .32), [(0, .05), (.4, .075), (1, .05)], 'Bulb', 18)
    p.box((0, .03, .32), (1.7, .06, .5), 'Zinc', .01)
    p.box((.95, 1.35, .03), (.2, .3, .04), 'Steel', .006)
    for i in range(8):
        p.turned((.91 + (i % 2) * .08, 1.45 - (i // 2) * .065, .05), (.91 + (i % 2) * .08, 1.45 - (i // 2) * .065, .062), [(0, .014), (1, .012)], 'Black', 10)
    p.bake()

    p = Prop('SM_FuseBox')
    p.box((0, 0, .08), (.52, .7, .16), 'Green', .012)
    p.box((0, -.01, .163), (.42, .54, .01), 'Black', .004)
    for i in range(3):
        x = -.13 + i * .13
        out = i == 1
        p.turned((x, .1, .16), (x, .1, .165 if out else .225), [(0, .04), (.6, .04), (1, .03)], 'White', 18)
        if out:
            p.turned((x, .1, .162), (x, .1, .168), [(0, .026), (1, .026)], 'Copper', 14)
        p.box((x, .0, .17), (.07, .03, .004), 'White', .001)
    # The third fuse hangs by its wire.
    p.turned((.0, -.13, .19), (.03, -.2, .19), [(0, .03), (.6, .04), (1, .04)], 'White', 18)
    p.ring((.0, -.02, .18), .075, .003, 'Rubber', 'z', part=.5, start=-math.pi / 2, sides=6, steps=24)
    p.turned((.17, .24, .165), (.17, .24, .19), [(0, .018), (1, .015)], 'Lamp', 14)
    p.text('ÎNALTĂ TENSIUNE', (-.05, .235, .17), .042, 'White', '+z', .001)
    p.text('LIFT', (0, -.27, .17), .06, 'White', '+z', .001)
    p.rod((-.18, .35, .06), (-.18, 2.2, .06), .02, 'Steel', 12)
    return p.bake()


def garage():
    """Nea Fănică's yard. The ramp has its origin on the ground under the wheel and slopes towards +z, behind the car. The cap looks towards +z."""
    p = Prop('SM_CarRamp')
    slope = math.degrees(math.atan2(.2, .8))
    p.box((0, .191, 0), (.32, .018, .46), 'Rust', .003)
    p.box((0, .232, -.235), (.32, .1, .02), 'Rust', .004)
    p.box((0, .092, .62), (.32, .016, .826), 'Rust', .003, (slope, 0, 0))
    for side in (-1, 1):
        p.box((side * .17, .19, 0), (.022, .05, .48), 'Red', .004)
        p.box((side * .17, .1, .62), (.022, .05, .826), 'Red', .004, (slope, 0, 0))
        for z in (-.2, .2):
            p.box((side * .15, .09, z), (.04, .18, .04), 'Red', .004)
        p.box((side * .15, .02, 0), (.03, .03, .42), 'Red', .003)
        p.rod((side * .15, .03, -.18), (side * .15, .17, .18), .01, 'Red', 10)
    p.box((0, .02, -.2), (.3, .03, .03), 'Red', .003)
    p.box((0, .02, .2), (.3, .03, .03), 'Red', .003)
    for i in range(9):
        z = .28 + i * .085
        p.box((0, .2 - (z - .22) * .25 + .008, z), (.29, .012, .014), 'Steel', .002, (slope, 0, 0))
    for i in range(4):
        p.box((0, .204, -.13 + i * .09), (.29, .01, .014), 'Steel', .002)
    p.bake()

    p = Prop('SM_RedCap')
    p.turned((0, 0, 0), (0, 0, .042), [(0, .178), (.25, .182), (.45, .168), (.62, .12), (.8, .112), (1, .062)], 'Red', 48)
    p.ring((0, 0, .013), .166, .004, 'Cream', 'z', steps=48, sides=8)
    for i in range(8):
        t = i * math.tau / 8
        p.box((math.cos(t) * .143, math.sin(t) * .143, .0235), (.036, .015, .006), 'Black', .002, (0, 0, math.degrees(t)))
    p.text('F', (0, 0, .042), .07, 'Cream', '+z', .0015)
    p.bake()

    def tyre(p, at, axis, rim):
        p.ring(at, .235, .068, 'Black', axis, steps=44, sides=14)
        p.ring(at, .262, .058, 'Black', axis, steps=44, sides=10)
        out = {'y': (0, 1, 0), 'z': (0, 0, 1)}[axis]
        a, b = (tuple(at[i] + out[i] * d for i in range(3)) for d in (-.05, .05))
        if rim:
            p.turned(a, b, [(0, .172), (.1, .178), (.25, .16), (.75, .16), (.9, .178), (1, .172)], 'Steel', 32)

    p = Prop('SM_TyreStand')
    # A board on two legs, painted by hand.
    p.box((-.42, .52, .1), (.7, .92, .022), 'Navy', .004, (-9, 0, 0))
    p.box((-.42, .52, -.14), (.7, .92, .022), 'Wood', .004, (9, 0, 0))
    for y in (.08, .96):
        p.box((-.42, y, .1 - (y - .52) * .158 + .004), (.72, .035, .03), 'Wood', .004, (-9, 0, 0))
    face = lambda y: .1 - (y - .52) * .158 + .0135
    for words, y, tall, paint in (('VULCANIZARE', .84, .078, 'White'), ('la nea Fănică', .7, .06, 'Cream'), ('PETIC LA CALD', .52, .05, 'White'), ('FRÂNE · RAMPE', .41, .05, 'White'), ('claxonați', .25, .045, 'Cream')):
        p.text(words, (-.42, y, face(y)), tall, paint, '+z', .001)
    p.box((-.42, .615, face(.615)), (.5, .006, .002), 'White', 0, (-9, 0, 0))
    # Three tyres that have seen the country, and one that leans.
    for i, (dx, dz) in enumerate(((0, 0), (.02, -.015), (-.015, .02))):
        tyre(p, (.38 + dx, .07 + i * .125, -.02 + dz), 'y', i == 2)
    tyre(p, (.79, .3, .06), 'z', True)
    # The toolbox, open, with a cross spanner over the edge.
    p.box((.28, .06, .5), (.44, .02, .22), 'Red', .003)
    for side in (-1, 1):
        p.box((.28, .11, .5 + side * .105), (.44, .12, .012), 'Red', .003)
        p.box((.28 + side * .215, .11, .5), (.012, .12, .22), 'Red', .003)
    p.rod((.12, .19, .5), (.46, .21, .47), .011, 'Steel', 12)
    p.rod((.29, .2, .36), (.29, .2, .64), .011, 'Steel', 12)
    for i in range(5):
        p.rod((.13 + i * .06, .085, .43), (.15 + i * .06, .1 + i % 2 * .02, .57), .008 + i % 3 * .003, 'Steel', 10)
    return p.bake()


for item in list(bpy.data.objects):
    bpy.data.objects.remove(item)
rack(), meter(), shutter(), wheels(), hatch(), signs(), relay(), bath(), pail(), standpipe(), heating(), candles(), garage()
made = [o for o in bpy.data.objects if o.name.startswith('SM_')]
os.makedirs(OUT, exist_ok=True)
for o in bpy.data.objects:
    o.select_set(o in made)
bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, 'props.glb'), export_format='GLB', use_selection=True, export_yup=True, export_apply=True,
                          export_vertex_color='ACTIVE', export_all_vertex_colors=False, export_materials='EXPORT')
for o in made:
    size = o.dimensions
    print('prop %-18s %6d triangles  %.2f x %.2f x %.2f m' % (o.name, sum(len(p.vertices) - 2 for p in o.data.polygons), size.x, size.z, size.y))

if PREVIEW:
    os.makedirs(PREVIEW, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.samples, scene.cycles.use_denoising = 24, True
    scene.render.resolution_x, scene.render.resolution_y = 720, 560
    world = scene.world or bpy.data.worlds.new('World')
    scene.world = world
    world.use_nodes = True
    next(n for n in world.node_tree.nodes if n.type == 'BACKGROUND').inputs[0].default_value = (.32, .36, .42, 1)
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'AREA'))
    sun.data.energy, sun.data.size = 260, 1.6
    eye = bpy.data.objects.new('eye', bpy.data.cameras.new('eye'))
    scene.collection.objects.link(sun)
    scene.collection.objects.link(eye)
    scene.camera = eye
    eye.data.lens = 50
    front = lambda name: (-.35, .25, 1) if name.startswith(('SM_Riser', 'SM_Post')) else (1, .3, .5) if name.startswith(('SM_Laundry', 'SM_Notice')) else (-.35, .85, -1) if name == 'SM_WaterMeter' else (.2, .9, .6) if name.startswith(('SM_CarRamp', 'SM_Man', 'SM_Wet', 'SM_Frost', 'SM_Street')) else (-.3, .35, 1) if name.startswith(('SM_Red', 'SM_Tyre', 'SM_Gauge', 'SM_Valve', 'SM_Candle', 'SM_Stair', 'SM_Fuse')) else (-1, .45, -.55)
    for o in made:
        for other in made:
            other.hide_render = other is not o
        corners = [Vector(c) for c in o.bound_box]
        middle = sum(corners, Vector()) / 8
        far = max((c - middle).length for c in corners)
        way = ref(front(o.name)).normalized()
        eye.location = middle + way * far * 3.4
        eye.rotation_euler = (-way).to_track_quat('-Z', 'Y').to_euler()
        sun.location = middle + (way + Vector((.5, -.3, .9))).normalized() * max(far * 3, 1.2)
        sun.rotation_euler = (middle - sun.location).to_track_quat('-Z', 'Y').to_euler()
        sun.data.energy = 60 * max(far * 3, 1.2) ** 2
        scene.render.filepath = os.path.join(PREVIEW, o.name + '.png')
        bpy.ops.render.render(write_still=True)
