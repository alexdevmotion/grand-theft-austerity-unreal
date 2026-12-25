"""The trams, the buses and the helicopter of the streets, built from scratch: ITB's single tram of the original, a Rocar
112 on line 105, and the air inspectorate's machine with its sections taken from the original.

    blender -b -P Tools/blender/streets/coaches.py -- SourceArt/Streets [preview folder [coaches|helicopter]]

Metres. Blender's +Y is the front, so the exported glTF faces -Z like everything else that comes from the original.
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index('--') + 1:]
OUT = os.path.abspath(args[0])
PREVIEW = os.path.abspath(args[1]) if len(args) > 1 else None
ONLY = args[2:]

PAINTS = {
    'Cream': (0.56, 0.50, 0.38, 0.45, 0.0),
    'Jade': (0.035, 0.17, 0.14, 0.42, 0.0),
    'Red': (0.33, 0.025, 0.02, 0.42, 0.0),
    'Dark': (0.02, 0.021, 0.023, 0.7, 0.0),
    'Metal': (0.22, 0.23, 0.24, 0.5, 0.8),
    'Glass': (0.018, 0.024, 0.027, 0.08, 0.0),
    'Rubber': (0.012, 0.012, 0.012, 0.85, 0.0),
    'Head': (0.9, 0.85, 0.7, 0.2, 0.0),
    'Tail': (0.45, 0.01, 0.008, 0.25, 0.0),
    'Board': (0.012, 0.012, 0.013, 0.5, 0.0),
    'Olive': (0.061, 0.087, 0.073, 0.5, 0.0),
    'Orange': (0.67, 0.27, 0.05, 0.5, 0.0),
}


def material(name):
    made = bpy.data.materials.get(name)
    if made:
        return made
    made = bpy.data.materials.new(name)
    made.use_nodes = True
    r, g, b, rough, metal = PAINTS[name]
    shader = made.node_tree.nodes['Principled BSDF']
    shader.inputs['Base Color'].default_value = (r, g, b, 1)
    shader.inputs['Roughness'].default_value = rough
    shader.inputs['Metallic'].default_value = metal
    return made


class Coach:
    def __init__(self, name):
        self.name = name
        self.parts = []

    def _add(self, bm, paint, smooth=True):
        mesh = bpy.data.meshes.new(self.name)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(mesh)
        bm.free()
        mesh.materials.append(material(paint))
        for p in mesh.polygons:
            p.use_smooth = smooth
        made = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(made)
        self.parts.append(made)
        return made

    def box(self, paint, x, y, z, w, d, h, bevel=0.0, turn=None):
        """Centre and size: w across, d along, h up."""
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1, matrix=Matrix.Diagonal((w, d, h, 1)))
        if bevel:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=min(bevel, w * 0.45, d * 0.45, h * 0.45), segments=2, affect='EDGES')
        place = Matrix.Translation((x, y, z))
        bmesh.ops.transform(bm, matrix=place @ turn if turn else place, verts=bm.verts)
        return self._add(bm, paint, bool(bevel))

    def tube(self, paint, a, b, radius, sides=12):
        a, b = Vector(a), Vector(b)
        bm = bmesh.new()
        way = b - a
        bmesh.ops.create_cone(bm, cap_ends=True, segments=sides, radius1=radius, radius2=radius, depth=way.length,
                              matrix=Matrix.Translation((a + b) / 2) @ way.to_track_quat('Z', 'Y').to_matrix().to_4x4())
        return self._add(bm, paint)

    def shell(self, paint, rings, corner, steps=6):
        """Rings of (height, half width, half length) with rounded corners in plan."""
        bm = bmesh.new()
        loops = []
        for z, w, l, *own in rings:
            r = own[0] if own else corner
            loop = []
            for sx, sy, start in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
                for k in range(steps + 1):
                    t = math.radians(start + 90 * k / steps)
                    loop.append(bm.verts.new((sx * (w - r) + math.cos(t) * r, sy * (l - r) + math.sin(t) * r, z)))
            loops.append(loop)
        n = len(loops[0])
        for low, high in zip(loops, loops[1:]):
            for i in range(n):
                bm.faces.new((low[i], low[(i + 1) % n], high[(i + 1) % n], high[i]))
        bm.faces.new(loops[0])
        bm.faces.new(loops[-1])
        return self._add(bm, paint)

    def pane(self, side, y, z, d, h, x, paint='Glass', frame=0.035, lean=0.0):
        """A side window with a rubber and a rounded frame, standing a few millimetres off the panel, which may lean in."""
        turn = Matrix.Rotation(-side * math.radians(lean), 4, 'Y')
        self.box('Rubber', side * (x + 0.002), y, z, 0.024, d + frame * 2, h + frame * 2, 0.009, turn)
        self.box(paint, side * (x + 0.012), y, z, 0.016, d, h, 0.007, turn)

    def arch(self, side, x, y, radius, floor):
        """The dark mouth over a wheel, cut off at the skirt."""
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=40, radius1=radius, radius2=radius, depth=0.03,
                              matrix=Matrix.Translation((side * x, y, 0.5)) @ Matrix.Rotation(math.pi / 2, 4, 'Y'))
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, floor), plane_no=(0, 0, -1), clear_outer=True)
        self._add(bm, 'Rubber', False)

    def wheel(self, x, y, radius, width, paint='Metal'):
        side = 1 if x > 0 else -1
        self.tube('Rubber', (x - width / 2, y, radius), (x + width / 2, y, radius), radius, 28)
        self.tube(paint, (x + side * (width / 2 - 0.02), y, radius), (x + side * (width / 2 + 0.012), y, radius), radius * 0.58, 20)
        self.tube('Dark', (x + side * (width / 2), y, radius), (x + side * (width / 2 + 0.05), y, radius), radius * 0.2, 12)

    def text(self, words, x, y, z, size, face, paint='Cream', squeeze=1.0, yaw=0.0):
        """Flat lettering. `face` is 'left', 'right', 'front' or 'rear'."""
        curve = bpy.data.curves.new('words', 'FONT')
        curve.body = words
        curve.size = size
        curve.align_x = 'CENTER'
        curve.align_y = 'CENTER'
        curve.space_character = 1.06
        curve.resolution_u = 2
        letters = bpy.data.objects.new('words', curve)
        bpy.context.scene.collection.objects.link(letters)
        up = Matrix.Rotation(math.pi / 2, 4, 'X')
        turn = {'rear': 0, 'right': 90, 'front': 180, 'left': -90}[face]
        letters.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(turn + yaw), 4, 'Z') @ up @ Matrix.Scale(squeeze, 4, (1, 0, 0))
        bpy.context.view_layer.update()
        mesh = bpy.data.meshes.new_from_object(letters.evaluated_get(bpy.context.evaluated_depsgraph_get()))
        mesh.transform(letters.matrix_world)
        mesh.materials.clear()
        mesh.materials.append(material(paint))
        bpy.data.objects.remove(letters)
        made = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(made)
        self.parts.append(made)

    def finish(self):
        bpy.ops.object.select_all(action='DESELECT')
        for part in self.parts:
            part.select_set(True)
        bpy.context.view_layer.objects.active = self.parts[0]
        bpy.ops.object.join()
        made = bpy.context.view_layer.objects.active
        made.name = made.data.name = self.name
        bpy.ops.object.shade_auto_smooth(angle=math.radians(38))
        for modifier in list(made.modifiers):
            bpy.ops.object.modifier_apply(modifier=modifier.name)
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.uv.cube_project(cube_size=1.0)
        bpy.ops.object.mode_set(mode='OBJECT')
        triangles = sum(len(p.vertices) - 2 for p in made.data.polygons)
        print(f'{self.name}: {triangles} triangles, {tuple(round(v, 2) for v in made.dimensions)}')
        os.makedirs(OUT, exist_ok=True)
        bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, self.name + '.glb'), use_selection=True, export_yup=True, export_apply=True)
        return made


def tram():
    """13.6 m between couplings, jade over the skirt, cream above, like the cars on line 41."""
    c = Coach('SM_Tram')
    c.shell('Dark', [(0.30, 1.06, 6.30), (0.62, 1.12, 6.55)], 0.3)
    c.shell('Jade', [(0.46, 1.15, 6.62, 0.4), (0.70, 1.205, 6.72), (1.22, 1.22, 6.745), (1.30, 1.22, 6.745)], 0.34)
    c.shell('Metal', [(1.295, 1.228, 6.752), (1.335, 1.228, 6.752)], 0.34)
    c.shell('Cream', [(1.33, 1.22, 6.745), (1.6, 1.22, 6.74), (2.95, 1.185, 6.66), (3.10, 1.13, 6.58), (3.20, 0.98, 6.40), (3.245, 0.72, 6.10)], 0.34)
    # Doors are on the kerb side at both ends and in the middle, as the windows leave room for them.
    doors = (-5.3, -0.05, 5.3)
    bays = (-3.95, -2.65, -1.35, 1.35, 2.65, 3.95)
    for y in bays:
        for side in (-1, 1):
            c.pane(side, y, 2.12, 1.12, 1.02, 1.2065, lean=1.49)
            c.box('Metal', side * 1.226, y, 2.36, 0.012, 1.12, 0.022)
    for y in doors:
        c.pane(-1, y, 2.12, 1.12, 1.02, 1.2065, lean=1.49)
        c.box('Dark', 1.206, y, 1.62, 0.03, 1.34, 2.26, 0.03)
        for leaf in (-0.5, -0.17, 0.17, 0.5):
            c.box('Jade', 1.226, y + leaf, 1.62, 0.022, 0.31, 2.18, 0.03)
            c.pane(1, y + leaf, 1.98, 0.17, 1.22, 1.232, frame=0.018)
            c.box('Rubber', 1.24, y + leaf + 0.163, 1.62, 0.012, 0.018, 2.16)
        c.box('Metal', 1.2, y, 0.40, 0.14, 1.3, 0.035)
        c.box('Head', 1.225, y, 2.83, 0.02, 0.14, 0.05, 0.008)
    for end in (-1, 1):
        # The windscreen, its pillar, wipers, line board and lamps.
        lean = Matrix.Rotation(end * math.radians(3.4), 4, 'X')
        c.box('Rubber', 0, end * 6.712, 2.08, 2.0, 0.05, 1.22, 0.022, lean)
        for side in (-1, 1):
            c.box('Glass', side * 0.488, end * 6.733, 2.08, 0.93, 0.03, 1.12, 0.013, lean)
            c.tube('Rubber', (side * 0.12, end * 6.765, 1.55), (side * 0.72, end * 6.752, 1.92), 0.012, 6)
            c.tube('Metal', (side * 0.79, end * 6.70, 0.98), (side * 0.79, end * 6.79, 0.98), 0.125, 20)
            c.tube('Head' if end > 0 else 'Tail', (side * 0.79, end * 6.76, 0.98), (side * 0.79, end * 6.802, 0.98), 0.098, 20)
            c.tube('Tail', (side * 0.51, end * 6.72, 0.80), (side * 0.51, end * 6.775, 0.80), 0.05, 14)
            c.box('Metal', side * 1.30, end * 6.42, 1.78, 0.03, 0.05, 0.30, 0.012)
            c.box('Dark', side * 1.42, end * 6.46, 1.95, 0.20, 0.05, 0.34, 0.02)
            c.tube('Metal', (side * 1.2, end * 6.4, 1.7), (side * 1.4, end * 6.46, 1.8), 0.012, 6)
        c.box('Board', 0, end * 6.68, 2.86, 1.72, 0.10, 0.25, 0.03)
        c.box('Rubber', 0, end * 6.72, 0.55, 2.0, 0.12, 0.17, 0.05)
        c.box('Metal', 0, end * 6.80, 0.52, 0.20, 0.26, 0.14, 0.03)
        c.box('Dark', 0, end * 3.9, 0.40, 1.72, 2.5, 0.30, 0.05)
        for side in (-1, 1):
            c.box('Metal', side * 0.96, end * 3.9, 0.42, 0.10, 2.2, 0.16, 0.03)
            for axle in (-0.92, 0.92):
                c.wheel(side * 0.76, end * 3.9 + axle, 0.34, 0.12)
                c.box('Dark', side * 0.96, end * 3.9 + axle, 0.36, 0.16, 0.26, 0.24, 0.04)
        c.box('Dark', 0, end * 3.6, 3.33, 1.55, 2.4, 0.22, 0.05)
        for k in range(8):
            c.box('Metal', 0, end * (2.75 + k * 0.24), 3.45, 1.45, 0.06, 0.03, 0.01)
    c.text('41  PIAȚA PRESEI', 0, 6.737, 2.86, 0.17, 'front', squeeze=0.94)
    c.text('41  GHENCEA', 0, -6.737, 2.86, 0.17, 'rear')
    for side, face in ((-1, 'left'), (1, 'right')):
        c.text('I.T.B.', side * 1.2225, 2.65 if side < 0 else -2.0, 0.98, 0.2, face)
        c.text('1989' if side < 0 else '3041', side * 1.2225, -3.9, 0.98, 0.16, face)
    # The bow collector on its frame.
    c.box('Metal', 0, 0.3, 3.30, 1.3, 1.5, 0.05, 0.015)
    for side in (-1, 1):
        for y in (-0.35, 0.95):
            c.tube('Dark', (side * 0.55, y, 3.24), (side * 0.55, y, 3.44), 0.05, 10)
        c.tube('Metal', (side * 0.52, 0.95, 3.44), (side * 0.48, -0.55, 4.55), 0.022, 8)
        c.tube('Metal', (side * 0.48, -0.55, 4.55), (side * 0.42, 0.45, 5.72), 0.018, 8)
    c.tube('Metal', (-0.48, -0.55, 4.55), (0.48, -0.55, 4.55), 0.018, 8)
    c.tube('Dark', (-0.92, 0.45, 5.74), (0.92, 0.45, 5.74), 0.028, 8)
    c.finish()


def bus():
    """A Rocar 112 UD: 11 m, three folding doors, the engine under the rear floor, red below the waist."""
    c = Coach('SM_Bus')
    half, length = 1.25, 5.55
    c.shell('Dark', [(0.32, 1.10, 5.30), (0.60, 1.18, 5.46)], 0.22)
    c.shell('Red', [(0.42, 1.21, 5.49), (0.62, 1.245, 5.54), (1.20, half, length)], 0.24)
    c.shell('Metal', [(1.195, 1.257, 5.557), (1.23, 1.257, 5.557)], 0.24)
    c.shell('Cream', [(1.225, half, length), (1.5, half, length), (2.72, 1.215, 5.49), (2.88, 1.16, 5.42), (2.98, 1.0, 5.24), (3.02, 0.7, 4.9)], 0.24)
    doors = (4.55, 0.1, -4.35)
    for y in (3.3, 2.05, 0.8, -0.6, -1.85, -3.1, -4.35, 4.45):
        c.pane(-1, y, 1.93, 1.12, 0.94, 1.2377, lean=1.64)
        c.box('Metal', -1.2525, y, 2.14, 0.012, 1.12, 0.02)
    for y in (3.12, 1.62, -1.35, -2.75):
        c.pane(1, y, 1.93, 1.22, 0.94, 1.2377, lean=1.64)
        c.box('Metal', 1.2525, y, 2.14, 0.012, 1.22, 0.02)
    for y in doors:
        c.box('Dark', 1.232, y, 1.50, 0.04, 1.26, 2.12, 0.03)
        for leaf in (-0.46, -0.155, 0.155, 0.46):
            c.box('Cream', 1.254, y + leaf, 1.50, 0.022, 0.29, 2.04, 0.025)
            c.pane(1, y + leaf, 1.66, 0.19, 1.48, 1.262, frame=0.016)
    for x in (-1, 1):
        for y in (3.05, -2.42):
            # Arches over the wheels.
            c.arch(x, 1.24, y, 0.60, 0.40)
            c.wheel(x * 1.135, y, 0.50, 0.28, 'Red')
    # The front: two panes, a grille band, four round lamps.
    lean = Matrix.Rotation(math.radians(3), 4, 'X')
    c.box('Rubber', 0, 5.518, 1.92, 2.22, 0.05, 1.14, 0.022, lean)
    for side in (-1, 1):
        c.box('Glass', side * 0.545, 5.54, 1.92, 1.05, 0.03, 1.05, 0.013, lean)
        c.tube('Rubber', (side * 0.18, 5.575, 1.42), (side * 0.80, 5.565, 1.76), 0.012, 6)
        for at, size in ((0.98, 0.105), (0.73, 0.085)):
            c.tube('Metal', (side * at, 5.50, 0.90), (side * at, 5.585, 0.90), size + 0.02, 20)
            c.tube('Head', (side * at, 5.56, 0.90), (side * at, 5.597, 0.90), size, 20)
        c.box('Tail', side * 1.02, -5.55, 0.98, 0.16, 0.05, 0.34, 0.02)
        c.box('Dark', side * 1.44, 5.36, 1.98, 0.18, 0.06, 0.38, 0.03)
        c.tube('Metal', (side * 1.18, 5.44, 2.32), (side * 1.44, 5.38, 2.14), 0.013, 6)
    c.box('Dark', 0, 5.545, 0.90, 1.08, 0.03, 0.20, 0.012)
    for k in range(5):
        c.box('Metal', 0, 5.562, 0.825 + k * 0.038, 1.04, 0.014, 0.012)
    c.box('Board', 0, 5.50, 2.66, 1.92, 0.06, 0.26, 0.02)
    c.text('105  AFI PARK 1', 0, 5.5335, 2.66, 0.175, 'front', squeeze=0.95)
    for y, z in ((5.52, 0.55), (-5.52, 0.55)):
        c.box('Metal', 0, y, z, 2.42, 0.14, 0.17, 0.05)
    c.box('Rubber', 0, -5.515, 1.98, 1.9, 0.04, 0.86, 0.018)
    c.box('Glass', 0, -5.53, 1.98, 1.8, 0.03, 0.76, 0.012)
    c.box('Board', 0.66, -5.52, 2.62, 0.5, 0.04, 0.24, 0.015)
    c.text('105', 0.66, -5.543, 2.62, 0.18, 'rear')
    for k in range(6):
        c.box('Dark', 0, -5.553, 0.83 + k * 0.055, 1.3, 0.014, 0.026)
    c.box('Cream', 0, -5.56, 0.70, 0.52, 0.012, 0.115)
    c.box('Cream', 0, 5.60, 0.55, 0.52, 0.012, 0.115)
    for y in (2.9, -2.6):
        c.box('Cream', 0, y, 3.04, 0.86, 0.86, 0.09, 0.03)
    c.text('I.T.B.', -1.2545, 3.3, 0.95, 0.19, 'left')
    c.text('I.T.B.', 1.2545, 1.62, 0.95, 0.19, 'right')
    c.tube('Dark', (-0.7, -5.3, 0.36), (-0.7, -5.66, 0.34), 0.05, 12)
    c.finish()


class Hull:
    """A body of squarish sections along the original's z, which runs backwards. Windows lie on its skin."""

    def __init__(self, bands, power, aside=0.0):
        self.bands, self.power, self.aside = bands, power, aside

    def section(self, z):
        rows = self.bands
        k = max(1, min(len(rows) - 1, next((i for i, r in enumerate(rows) if r[0] >= z), len(rows) - 1)))
        a, b = rows[k - 1], rows[k]
        before, after = rows[max(0, k - 2)], rows[min(len(rows) - 1, k + 1)]
        t = min(1.0, max(0.0, (z - a[0]) / (b[0] - a[0])))
        out = []
        for i in (1, 2, 3):
            # Fritsch and Carlson: smooth through the sections without bulging past them.
            here = (b[i] - a[i]) / (b[0] - a[0])
            left = (a[i] - before[i]) / (a[0] - before[0]) if a is not before else here
            right = (after[i] - b[i]) / (after[0] - b[0]) if b is not after else here
            m0 = 2 * left * here / (left + here) if left * here > 0 else 0
            m1 = 2 * right * here / (right + here) if right * here > 0 else 0
            d = b[0] - a[0]
            out.append(a[i] * (2 * t ** 3 - 3 * t ** 2 + 1) + m0 * d * (t ** 3 - 2 * t ** 2 + t) + b[i] * (3 * t ** 2 - 2 * t ** 3) + m1 * d * (t ** 3 - t ** 2))
        return out

    def at(self, z, turn, out=0.0):
        """A point on the skin in Blender's axes, `out` metres off it."""
        def skin(z, turn):
            wide, tall, up = self.section(z)
            c, s = math.cos(turn), math.sin(turn)
            return Vector((self.aside + wide * math.copysign(abs(c) ** self.power, c), -z, up + tall * math.copysign(abs(s) ** self.power, s)))
        here = skin(z, turn)
        if out:
            normal = (skin(z, turn + 0.01) - skin(z, turn - 0.01)).cross(skin(z + 0.01, turn) - skin(z - 0.01, turn))
            centre = Vector((self.aside, -z, self.section(z)[2]))
            normal.normalize()
            here += normal * (out if normal.dot(here - centre) > 0 else -out)
        return here

    def turn_of(self, x, y, z):
        wide, tall, up = self.section(z)
        c, s = (x - self.aside) / wide, (y - up) / tall
        turn = math.atan2(math.copysign(abs(s) ** (1 / self.power), s), math.copysign(abs(c) ** (1 / self.power), c))
        # Across the left side without a jump from half a turn to minus half a turn.
        return turn + 2 * math.pi if turn < -math.pi / 2 else turn

    def body(self, coach, paint, sides=48, step=0.07):
        bm = bmesh.new()
        first, last = self.bands[0][0], self.bands[-1][0]
        rings = max(2, round((last - first) / step))
        loops = [[bm.verts.new(self.at(first + (last - first) * r / rings, 2 * math.pi * i / sides)) for i in range(sides)] for r in range(rings + 1)]
        for low, high in zip(loops, loops[1:]):
            for i in range(sides):
                bm.faces.new((low[i], low[(i + 1) % sides], high[(i + 1) % sides], high[i]))
        bm.faces.new(loops[0])
        bm.faces.new(loops[-1])
        coach._add(bm, paint)

    def window(self, coach, corners, cells=10):
        """Four corners in the original's axes. A dark seal with the pane on it."""
        flat = [(z, self.turn_of(x, y, z)) for x, y, z in corners]
        middle = [sum(p[k] for p in flat) / 4 for k in (0, 1)]
        for paint, grow, out in (('Rubber', 0.045, 0.006), ('Glass', 0.0, 0.014)):
            wide = [tuple(p[k] + math.copysign(grow * (1.0 if k == 0 else 0.85), p[k] - middle[k]) if grow else p[k] for k in (0, 1)) for p in flat]
            bm = bmesh.new()
            grid = []
            for i in range(cells + 1):
                row = []
                for j in range(cells + 1):
                    u, v = i / cells, j / cells
                    z, turn = (wide[0][k] * (1 - u) * (1 - v) + wide[1][k] * u * (1 - v) + wide[2][k] * u * v + wide[3][k] * (1 - u) * v for k in (0, 1))
                    row.append(bm.verts.new(self.at(z, turn, out)))
                grid.append(row)
            for i in range(cells):
                for j in range(cells):
                    bm.faces.new((grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1]))
            made = coach._add(bm, paint)
            # A loose sheet has no inside, so turn it to face away from the cabin.
            mesh = made.data
            centre = Vector((self.aside, -middle[0], self.section(middle[0])[2]))
            if sum((p.normal.dot(p.center - centre)) for p in mesh.polygons) < 0:
                mesh.flip_normals()


def ref(x, y, z):
    return (x, -z, y)


def slab(coach, paint, points, thick):
    """A flat plate from an outline in Blender's axes."""
    bm = bmesh.new()
    face = bm.faces.new([bm.verts.new(p) for p in points])
    face.normal_update()
    way = face.normal * thick
    made = bmesh.ops.extrude_face_region(bm, geom=[face])
    bmesh.ops.translate(bm, vec=way, verts=[v for v in made['geom'] if isinstance(v, bmesh.types.BMVert)])
    bmesh.ops.translate(bm, vec=way * -0.5, verts=bm.verts)
    coach._add(bm, paint, False)


def helicopter():
    """The air inspectorate's machine: the original's sections, glass, skids, twin engines and fin, with more of each."""
    c = Coach('SM_Helicopter')
    hull = Hull([(-3.34, 0.32, 0.27, -0.32), (-3.14, 0.72, 0.48, -0.23), (-2.8, 0.99, 0.73, -0.13), (-2.12, 1.14, 1.02, 0), (-1.28, 1.18, 1.12, 0.02),
                 (1.18, 1.18, 1.12, 0.02), (1.91, 0.99, 1, 0.08), (2.67, 0.66, 0.72, 0.24), (3.3, 0.44, 0.49, 0.42), (4.4, 0.336, 0.36, 0.53),
                 (7.95, 0.18, 0.21, 1.03), (8.46, 0.16, 0.17, 1.09)], 0.74)
    hull.body(c, 'Olive')
    deck = Hull([(-1.35, 0.67, 0.085, 1.08), (-0.65, 0.85, 0.39, 1.12), (1.38, 0.8, 0.44, 1.16), (2.65, 0.36, 0.12, 0.89)], 0.65)
    deck.body(c, 'Olive', 36)
    for s in (-1, 1):
        for corners in (((0.05, -0.043, -3.27), (0.83, -0.065, -3.09), (0.92, 0.76, -2.2), (0.056, 1.0, -2.2)),
                        ((0.9, -0.1, -2.95), (1.16, -0.02, -2.06), (1.03, 0.72, -1.72), (0.95, 0.68, -2.1)),
                        ((1.18, -0.02, -1.9), (1.2, -0.04, -0.94), (1.1, 0.79, -0.94), (1.03, 0.745, -1.52)),
                        ((1.2, -0.06, -0.62), (1.2, -0.06, 0.18), (1.1, 0.72, 0.18), (1.1, 0.72, -0.62)),
                        ((1.2, -0.06, 0.42), (1.2, -0.06, 1.18), (1.1, 0.72, 1.12), (1.1, 0.72, 0.42)),
                        ((0.2, -0.62, -3.02), (0.62, -0.58, -2.86), (0.8, -0.3, -2.98), (0.24, -0.34, -3.2))):
            hull.window(c, [(s * x, y, z) for x, y, z in corners])
        # Stripes, sliding door rails, handles and rivets of light along the cabin.
        for paint, y, tall in (('Red', -0.378, 0.15), ('Cream', -0.49, 0.05)):
            for k in range(24):
                z = -2.0 + k * 0.145
                a, b = hull.at(z, hull.turn_of(s * 1.15, y, z), 0.012), hull.at(z + 0.147, hull.turn_of(s * 1.15, y, z + 0.147), 0.012)
                slab(c, paint, [a + Vector((0, 0, tall / 2)), b + Vector((0, 0, tall / 2)), b - Vector((0, 0, tall / 2)), a - Vector((0, 0, tall / 2))], 0.006)
        for z in (-0.78, 0.3, 1.3):
            low, high = [hull.at(z, hull.turn_of(s * 1.1, y, z), 0.004) for y in (-0.85, 0.76)]
            points = [hull.at(z, hull.turn_of(s * 1.1, -0.85 + 1.61 * k / 12, z), 0.004) for k in range(13)]
            for a, b in zip(points, points[1:]):
                c.tube('Rubber', a, b, 0.009, 6)
        c.box('Metal', *hull.at(1.3, hull.turn_of(s * 1.12, 0.84, 1.3), 0.02), 0.03, 1.5, 0.035, 0.01)
        for z in (-0.95, 0.18):
            c.box('Metal', *hull.at(z, hull.turn_of(s * 1.15, -0.17, z), 0.02), 0.03, 0.16, 0.035, 0.012)
        # An engine in each shoulder.
        engine = Hull([(-0.42, 0.15, 0.16, 1.35), (-0.3, 0.21, 0.21, 1.35), (0.07, 0.35, 0.32, 1.36), (1.13, 0.4, 0.36, 1.34), (1.81, 0.27, 0.25, 1.21)], 0.87, 0.58 * s)
        engine.body(c, 'Olive', 28)
        c.tube('Rubber', ref(0.58 * s, 1.35, -0.41), ref(0.58 * s, 1.35, -0.435), 0.13, 20)
        c.tube('Metal', ref(s * 0.7, 1.31, 1.3), ref(s * 1.06, 1.44, 2.1), 0.2, 20)
        c.tube('Rubber', ref(s * 1.055, 1.437, 2.09), ref(s * 1.066, 1.442, 2.115), 0.175, 20)
        for k in range(7):
            c.box('Rubber', s * 0.965, -(0.5 + k * 0.09), 1.3, 0.05, 0.045, 0.2, 0.008)
        # Skids with their bow and shoes.
        skid = s * 1.27
        run = [(skid, -1.16, -2.62), (skid, -1.36, -2.42), (skid, -1.5, -2.14), (skid, -1.57, -1.78), (skid, -1.57, 2.45)]
        for a, b in zip(run, run[1:]):
            c.tube('Dark', ref(*a), ref(*b), 0.055, 14)
        for z in (-1.34, 1.18):
            c.box('Metal', skid, -z - 0.16, -1.62, 0.13, 0.5, 0.03, 0.01)
            leg = [(0.62 * s, -0.95, z), (0.95 * s, -1.05, z + 0.05), (skid * 0.94, -1.3, z + 0.12), (skid, -1.55, z + 0.16)]
            for a, b in zip(leg, leg[1:]):
                c.tube('Dark', ref(*a), ref(*b), 0.045, 12)
        c.box('Metal', s * 1.2, 0.35, -1.12, 0.22, 0.42, 0.025, 0.01)
        c.tube('Dark', ref(1.12 * s, -0.24, -1.88), ref(1.46 * s, -0.08, -1.62), 0.018, 8)
        c.box('Dark', s * 1.49, 1.6, 0.0, 0.14, 0.05, 0.24, 0.02)
        c.box('Tail' if s < 0 else 'Jade', s * 1.21, -1.04, -0.2, 0.05, 0.13, 0.07, 0.02)
        # The stabiliser and its end plates.
        slab(c, 'Olive', [ref(0.13 * s, 1.0, 6.65), ref(1.72 * s, 1.08, 7.05), ref(1.72 * s, 1.08, 7.52), ref(0.14 * s, 1.0, 7.5)], 0.055)
        slab(c, 'Red', [ref(1.72 * s, 0.82, 7.0), ref(1.72 * s, 1.34, 7.06), ref(1.72 * s, 1.34, 7.58), ref(1.72 * s, 0.82, 7.54)], 0.03)
        c.text('MILIȚIA', s * 0.368, -4.32, 0.56, 0.34, 'left' if s < 0 else 'right', 'Cream', 1.15, s * -4.6)
        c.text('YR-116', s * 0.264, -6.2, 0.82, 0.2, 'left' if s < 0 else 'right', 'Cream', 1, s * -2.6)
    boom = lambda z: hull.section(z)
    for k, paint in enumerate(('Cream', 'Red', 'Cream')):
        z = 6.75 + k * 0.19
        Hull([(z, *[v + e for v, e in zip(boom(z), (0.006, 0.006, 0))]), (z + 0.18, *[v + e for v, e in zip(boom(z + 0.18), (0.006, 0.006, 0))])], 0.74).body(c, paint, 32)
    # Mast, gearbox, hub and the fin with its beacon.
    c.tube('Dark', ref(0, 1.27, 0.05), ref(0, 2.16, 0.05), 0.09, 18)
    c.tube('Metal', ref(0, 1.7, 0.05), ref(0, 1.82, 0.05), 0.22, 20)
    for k in range(3):
        a = 2 * math.pi * k / 3
        c.tube('Metal', ref(0.2 * math.cos(a), 1.5, 0.05 + 0.2 * math.sin(a)), ref(0.16 * math.cos(a), 1.98, 0.05 + 0.16 * math.sin(a)), 0.022, 8)
    slab(c, 'Olive', [ref(0, y, z) for y, z in ((0.3, 7.96), (0.92, 7.74), (1.4, 7.85), (2.84, 8.47), (2.9, 8.7), (2.84, 9.08), (1.3, 8.66), (0.92, 8.6), (0.28, 8.52))], 0.13)
    slab(c, 'Red', [ref(0, y, z) for y, z in ((2.38, 8.265), (2.845, 8.465), (2.905, 8.7), (2.845, 9.085), (2.38, 8.965))], 0.142)
    c.tube('Dark', ref(-0.36, 1.58, 8.34), ref(0.1, 1.58, 8.34), 0.075, 16)
    c.tube('Tail', ref(0, 2.88, 8.72), ref(0, 2.98, 8.72), 0.05, 14)
    c.tube('Dark', ref(0, 0.3, 8.3), ref(0, -0.35, 8.75), 0.03, 10)
    # The searchlight on its yoke, wire cutters, aerials.
    c.tube('Dark', ref(0, -0.95, -2.3), ref(0, -1.2, -2.35), 0.05, 12)
    for s in (-1, 1):
        c.box('Dark', s * 0.25, 2.42, -1.28, 0.03, 0.1, 0.24, 0.01)
    c.tube('Dark', ref(0, -1.12, -2.18), ref(0, -1.45, -2.62), 0.23, 28)
    c.tube('Metal', ref(0, -1.44, -2.61), ref(0, -1.46, -2.635), 0.235, 28)
    c.tube('Head', ref(0, -1.45, -2.62), ref(0, -1.47, -2.645), 0.2, 28)
    c.tube('Rubber', ref(0, -1.05, 0.64), ref(0, -1.62, 1.11), 0.014, 8)
    c.tube('Rubber', ref(0, 0.75, 4.2), ref(0, 1.35, 4.5), 0.012, 8)
    c.tube('Metal', ref(0.2, 0.98, -2.3), ref(0.2, 0.62, -3.02), 0.012, 6)
    c.finish()

    # Both rotors turn about their own middle. Blades droop a little and carry an orange tip.
    r = Coach('SM_Rotor')
    r.tube('Dark', (0, 0, -0.1), (0, 0, 0.1), 0.26, 24)
    r.tube('Metal', (0, 0, 0.1), (0, 0, 0.17), 0.13, 20)
    for k in range(4):
        turn = Matrix.Rotation(math.pi / 2 * k, 4, 'Z')
        put = lambda *p: turn @ Vector(p)
        r.tube('Dark', put(0.2, 0, 0), put(1.5, 0, 0.01), 0.075, 14)
        r.tube('Metal', put(0.24, 0.05, -0.22), put(0.95, 0.12, 0.0), 0.024, 8)
        for paint, a, b in (('Rubber', 1.0, 6.12), ('Orange', 6.12, 6.6)):
            drop = lambda x: 0.02 - 0.0022 * x * x
            slab(r, paint, [put(a, -0.13 if a > 1 else -0.08, drop(a)), put(b, -0.15, drop(b)), put(b, 0.17, drop(b) - 0.012), put(a, 0.17 if a > 1 else 0.09, drop(a) - 0.012)], 0.03)
    r.finish()
    t = Coach('SM_TailRotor')
    t.tube('Metal', (-0.06, 0, 0), (0.06, 0, 0), 0.09, 16)
    for k in range(3):
        turn = Matrix.Rotation(2 * math.pi / 3 * k, 4, 'X')
        put = lambda *p: turn @ Vector(p)
        slab(t, 'Rubber', [put(0, 0.1, -0.05), put(0.012, 0.98, -0.075), put(-0.012, 0.98, 0.075), put(0, 0.1, 0.05)], 0.018)
        slab(t, 'Orange', [put(0.012, 0.98, -0.075), put(0.012, 1.18, -0.075), put(-0.012, 1.18, 0.075), put(-0.012, 0.98, 0.075)], 0.018)
    t.finish()


def preview():
    scene = bpy.context.scene
    names = [o.name for o in scene.objects]
    for name, spot in (('SM_Tram', (-3.2, 0, 0)), ('SM_Bus', (3.2, 0, 0)), ('SM_Helicopter', (0, -3, 1.62)), ('SM_Rotor', (0, -3.05, 3.76)), ('SM_TailRotor', (-0.34, -11.34, 3.2))):
        if name in bpy.data.objects:
            bpy.data.objects[name].location = spot
    ground = bpy.data.meshes.new('ground')
    ground.from_pydata([(-60, -60, 0), (60, -60, 0), (60, 60, 0), (-60, 60, 0)], [], [(0, 1, 2, 3)])
    scene.collection.objects.link(bpy.data.objects.new('ground', ground))
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN'))
    sun.data.energy = 3.2
    sun.data.angle = 0.02
    sun.rotation_euler = (math.radians(48), math.radians(12), math.radians(40))
    scene.collection.objects.link(sun)
    world = bpy.data.worlds.new('sky')
    world.use_nodes = True
    world.node_tree.nodes['Background'].inputs[0].default_value = (0.5, 0.6, 0.72, 1)
    world.node_tree.nodes['Background'].inputs[1].default_value = 0.6
    scene.world = world
    scene.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [i.identifier for i in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
    scene.render.resolution_x, scene.render.resolution_y = 1500, 800
    camera = bpy.data.objects.new('camera', bpy.data.cameras.new('camera'))
    camera.data.lens = 32
    scene.collection.objects.link(camera)
    scene.camera = camera
    for shot, spot in (('front', (11.5, 13.5, 3.0)), ('rear', (-12.5, -12.5, 3.2)), ('kerb', (13.0, 0.5, 2.2))):
        camera.location = spot
        camera.rotation_euler = (Vector((0.5, 0, 1.5)) - Vector(spot)).to_track_quat('-Z', 'Y').to_euler()
        scene.render.filepath = os.path.join(PREVIEW, shot + '.png')
        bpy.ops.render.render(write_still=True)
    print('looked at', names)


bpy.ops.wm.read_factory_settings(use_empty=True)
if not ONLY or 'coaches' in ONLY:
    tram()
    bus()
if not ONLY or 'helicopter' in ONLY:
    helicopter()
if PREVIEW:
    preview()
