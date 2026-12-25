"""Kerchiefs, knitted caps, sheepskin hats and the peaked service cap, fitted to each skull.

Everything is measured from the middle of the skull. A garment is a grid of directions with a distance for each: the
skin's distance, relaxed like stretched cloth so it bridges the hollows, plus its own thickness.
"""
import math

import numpy as np
from mathutils import Vector, noise
from mathutils.bvhtree import BVHTree


def rgb(code):
    c = [int(code[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    return [v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in c]


class Fitting:
    def __init__(self, info, bm, slots, col, deform, uvl, groups, blender):
        self.bm, self.slots, self.col, self.deform, self.uvl, self.groups, self.blender = bm, slots, col, deform, uvl, groups, blender
        j = {k: np.array(v, float) for k, v in info['joints'].items()}
        self.eyes = (j['LeftEye'] + j['RightEye']) / 2
        self.neck = j['Neck']
        self.centre = self.eyes + (0, .035, -.082)
        verts, faces, index = [], [], {}
        for f in bm.faces:
            if f.material_index != slots['Skin']:
                continue
            tri = []
            for v in f.verts:
                if v not in index:
                    index[v] = len(verts)
                    verts.append(self.studio(v.co))
                tri.append(index[v])
            if min(verts[i][1] for i in tri) > self.neck[1] + .02:
                faces.append(tri)
        self.skin = BVHTree.FromPolygons(verts, faces)
        self.made = []

    @staticmethod
    def studio(p):
        return Vector((p.x, p.z, -p.y))

    def reach(self, way, start=.45):
        """How far the skin is from the middle of the skull in this direction, or None past the jaw."""
        way = Vector(way).normalized()
        hit = self.skin.ray_cast(Vector(self.centre) + way * start, -way)
        return start - hit[3] if hit[0] else None

    def hull(self, ways, thickness, pulls=60, loop=True):
        """Distances for a grid of directions, bridged like cloth under a little tension."""
        rows, cols, _ = ways.shape
        skin = np.array([[self.reach(w) or np.nan for w in row] for row in ways])
        r = np.where(np.isnan(skin), np.nanmean(skin), skin)
        floor = np.where(np.isnan(skin), 0, skin + thickness)
        for _ in range(pulls):
            side = (np.roll(r, 1, 1) + np.roll(r, -1, 1)) / 2 if loop else r
            up, down = np.vstack([r[:1], r[:-1]]), np.vstack([r[1:], r[-1:]])
            r = np.maximum(floor, .45 * side + .25 * (up + down) + .05 * r)
        return r

    def vert(self, p, colour, rough, neck=0.0):
        v = self.bm.verts.new(self.blender(p))
        v[self.col] = (*colour, rough)
        if neck < 1:
            v[self.deform][self.groups['Head']] = 1 - neck
        if neck > 0:
            v[self.deform][self.groups['Neck']] = neck
        return v

    def skinned(self, grid, loop=True, flip=False):
        """Faces between rows of vertices."""
        out = []
        for a, b in zip(grid, grid[1:]):
            n = len(a)
            for i in range(n if loop else n - 1):
                quad = [a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]]
                quad = [v for k, v in enumerate(quad) if v is not quad[k - 1]]
                if len(quad) < 3:
                    continue
                f = self.bm.faces.new(quad[::-1] if flip else quad)
                f.material_index, f.smooth = self.slots['Headgear'], True
                for l in f.loops:
                    l[self.uvl].uv = (.5, .5)
                out.append(f)
        self.made += out
        return out

    def outward(self):
        """Turn the shell the right way round by asking which way most of it looks."""
        self.bm.normal_update()
        centre = self.blender(self.centre)
        score = sum((f.calc_center_median() - centre).dot(f.normal) for f in self.made)
        if score < 0:
            for f in self.made:
                f.normal_flip()

    def flatten_hair(self, keep=.003):
        """Hair under the hat lies flat instead of poking through it."""
        verts, faces, index = [], [], {}
        for f in self.made:
            ring = []
            for v in f.verts:
                if v not in index:
                    index[v] = len(verts)
                    verts.append(self.studio(v.co))
                ring.append(index[v])
            faces.append(ring)
        shell = BVHTree.FromPolygons(verts, faces)
        centre = Vector(self.centre)
        hairy = {self.slots[k] for k in ('Hair', 'Fuzz') if k in self.slots}
        for v in {v for f in self.bm.faces if f.material_index in hairy for v in f.verts}:
            p = self.studio(v.co)
            way = (p - centre).normalized()
            hit = shell.ray_cast(centre, way)
            if hit[0] and (p - centre).length > hit[3] - keep:
                q = centre + way * max(.02, hit[3] - keep)
                v.co = self.blender(q)


def kerchief(fit, colour):
    """Folded square over the hair, drawn past the ears and knotted under the chin."""
    around, deep = 72, 22
    ways = np.zeros((deep, around, 3))
    for a in range(around):
        u = 2 * math.pi * a / around  # 0 over the forehead, pi under the chin
        up = (1 + math.cos(u)) / 2
        # Angle away from straight ahead at which the cloth begins.
        edge = math.radians(np.interp(up, [0, .22, .5, .8, 1], [76, 67, 64, 44, 27]))
        for d in range(deep):
            t = edge + (math.pi - edge) * (d / (deep - 1)) ** 1.05
            ways[d, a] = (math.sin(t) * math.sin(u), math.sin(t) * math.cos(u), math.cos(t))
    r = fit.hull(ways, .0065, 90)
    dark = [c * .55 for c in colour]
    grid = []
    for d in range(-1, deep):
        row = []
        for a in range(around):
            u = 2 * math.pi * a / around
            low = max(0, -math.cos(u))
            k = max(d, 0)
            # Gathers run from the knot over the cheeks and die out over the crown.
            fold = .0026 * math.sin(u * 13 + 2.2 * math.sin(k * .5)) * (.25 + low) * min(1, k / 3)
            fold += .0016 * noise.noise(Vector(ways[k, a]) * 9)
            p = fit.centre + ways[k, a] * (r[k, a] + (fold if d >= 0 else -.0055))
            if d < 0:
                p = p - np.array([0, 0, .004])
            band = d in (1, 2)
            shade = dark if band else [c * (1 + .1 * noise.noise(Vector(ways[k, a]) * 5)) for c in colour]
            y = p[1] - fit.neck[1]
            row.append(fit.vert(p, shade, .86, float(np.clip((.07 - y) / .07, 0, .7))))
        grid.append(row)
    fit.skinned(grid)
    # The knot and its two ends.
    chin = fit.centre + ways[1, around // 2] * (r[1, around // 2])
    chin = np.array([0, chin[1] - .004, max(chin[2], fit.eyes[2] - .045)])
    ball = []
    for i in range(7):
        t = math.pi * i / 6
        ball.append([fit.vert(chin + np.array([.017 * math.sin(t) * math.cos(s), .013 * math.cos(t), .012 * math.sin(t) * math.sin(s)]), colour, .86, .5)
                     for s in np.linspace(0, 2 * math.pi, 12, endpoint=False)])
    fit.skinned(ball)
    for side in (-1, 1):
        tail = []
        for i in range(8):
            t = i / 7
            mid = chin + np.array([side * (.008 + .035 * t), -.075 * t - .004, .008 + .012 * math.sin(t * 3)])
            wide = .007 + .022 * math.sin(min(1, t * 1.25) * math.pi * .62)
            tail.append([fit.vert(mid + np.array([x * wide, -abs(x) * .004 * t, z]), dark if abs(x) > .9 else colour, .86, .75)
                         for x, z in ((-1, 0), (0, .004), (1, 0), (0, -.002))])
        fit.skinned(tail)


def cap_ways(front, back, around, deep):
    """Rings from the brim to the crown. Heights are metres above the eyes in front and behind."""
    ways = np.zeros((deep, around, 3))
    for a in range(around):
        u = 2 * math.pi * a / around
        ahead = (1 + math.cos(u)) / 2
        low = math.atan2(front * ahead + back * (1 - ahead) - .035, .098)
        for d in range(deep):
            t = low + (math.pi / 2 - low) * d / (deep - 1)
            ways[d, a] = (math.cos(t) * math.sin(u), math.sin(t), math.cos(t) * math.cos(u))
    return ways


def beanie(fit, colour):
    around, deep = 96, 20
    ways = cap_ways(.052, -.03, around, deep)
    r = fit.hull(ways, .007, 40)
    grid = []
    for d in range(-1, deep):
        k = max(d, 0)
        row = []
        for a in range(around):
            rib = .0012 * math.cos(a * math.pi / 1.5)
            cuff = .0055 if 0 <= d <= 5 else 0
            slouch = .012 * (k / deep) ** 2
            p = fit.centre + ways[k, a] * (r[k, a] + rib + cuff + slouch - (.008 if d < 0 else 0))
            tone = [c * (.88 + .12 * math.cos(a * math.pi / 1.5)) for c in colour]
            row.append(fit.vert(p, tone, .92))
        grid.append(row)
    fit.skinned(grid)


def flatcap(fit, colour):
    """Tweed: a low crown drawn forward and stitched down to a short stiff peak."""
    around, deep = 96, 22
    ways = cap_ways(.050, -.012, around, deep)
    r = fit.hull(ways, .006, 60)
    grid = []
    for d in range(-1, deep):
        k = max(d, 0)
        t = k / (deep - 1)
        row = []
        for a in range(around):
            u = 2 * math.pi * a / around
            ahead = max(0, math.cos(u))
            fleck = .82 + .3 * noise.noise(Vector(ways[k, a]) * 60) + .06 * math.cos(a * math.pi / 2)
            p = fit.centre + ways[k, a] * (r[k, a] + .013 * math.sin(math.pi * min(1, t * 1.5)) ** .7 - (.008 if d < 0 else 0))
            # The cloth over the forehead hangs towards the peak, and the top is pressed flat.
            p = p + np.array([0, -.006 * t * t, .020 * ahead ** 1.5 * math.sin(math.pi * min(1, t * 1.7 + .12))])
            row.append(fit.vert(p, [c * fleck for c in colour], .93))
        grid.append(row)
    fit.skinned(grid)
    for thick, flip in ((.0, False), (-.0035, True)):
        rows = []
        for i in range(6):
            t = i / 5
            row = []
            for n in range(25):
                s = (n / 24 - .5) * 2
                a = s * 58 / 360 * around
                at = float(np.interp(a % around, range(around + 1), [*r[0], r[0][0]]))
                way = cap_ways(.050, -.012, 1, 2)[0, 0]
                u = math.radians(58) * s
                flat = np.array([math.sin(u), 0, math.cos(u)])
                out = at * math.hypot(way[0], way[2]) - .004 + .046 * (1 - abs(s) ** 2.4) * t
                p = fit.centre + flat * out + np.array([0, way[1] * at + .003 - .015 * t * (1 - .3 * s * s) + thick, 0])
                row.append(fit.vert(p, [c * .8 for c in colour], .9))
            rows.append(row)
        fit.skinned(rows, loop=False, flip=flip)


def caciula(fit, colour):
    """Sheepskin: tall, soft and curly."""
    around, deep = 84, 22
    ways = cap_ways(.055, -.02, around, deep)
    r = fit.hull(ways, .012, 60)
    grid = []
    for d in range(-1, deep):
        k = max(d, 0)
        row = []
        for a in range(around):
            curl = .0065 * noise.noise(Vector(ways[k, a]) * 17) + .004 * noise.noise(Vector(ways[k, a]) * 38)
            tall = 1 + .22 * math.sin(k / (deep - 1) * math.pi / 2) ** 2
            p = fit.centre + ways[k, a] * ((r[k, a] + .012) * tall + curl - (.014 if d < 0 else 0))
            row.append(fit.vert(p, [c * (1 + 26 * curl) for c in colour], .95))
        grid.append(row)
    fit.skinned(grid)


def peaked(fit, colour):
    """The service cap: band, stiff crown rising in front, red piping, badge and a black peak."""
    around = 72
    low, high = .046, .084  # above the eyes
    base = []
    for a in range(around):
        u = 2 * math.pi * a / around
        widest = 0
        for y in np.linspace(low, high, 5):
            way = np.array([math.sin(u) * .1, y - .035, math.cos(u) * .1])
            d = fit.reach(way) or .1
            widest = max(widest, d * .1 / np.linalg.norm(way))
        base.append(widest + .006)
    base = np.array(base)
    for _ in range(12):
        base = np.maximum(base, (np.roll(base, 1) + np.roll(base, -1)) / 2)
    red, black, gold = (.32, .012, .015), (.012, .012, .014), (.75, .5, .12)
    # height above the eyes, how far out, how much the front rises, colour, roughness
    rings = [(low + .004, .97, 0, black, .7), (low, 1.0, 0, black, .7), (high - .004, 1.005, 0, black, .7), (high - .003, 1.03, 0, red, .7), (high, 1.03, 0, red, .7),
             (high + .001, 1.0, 0, colour, .78), (high + .009, 1.10, .008, colour, .78), (high + .019, 1.215, .019, colour, .78), (high + .0225, 1.232, .022, colour, .78), (high + .023, 1.236, .0225, red, .7),
             (high + .026, 1.225, .024, red, .7), (high + .0265, 1.215, .024, colour, .78), (high + .029, .8, .022, colour, .78), (high + .026, .4, .016, colour, .78), (high + .025, .02, .013, colour, .78)]
    tilt = -.07  # it sits a little down over the brow
    middle = fit.eyes + (0, 0, fit.centre[2] - fit.eyes[2])

    def at(y, r, u):
        z = r * math.cos(u)
        return middle + np.array([r * math.sin(u), y + z * tilt, z])

    grid = []
    for y, out, rise, tone, rough in rings:
        row = []
        for a in range(around):
            u = 2 * math.pi * a / around
            ahead = (1 + math.cos(u)) / 2
            soft = .0015 * noise.noise(Vector((math.sin(u) * 3, y * 40, math.cos(u) * 3))) if out > 1.1 else 0
            row.append(fit.vert(at(y + rise * ahead ** 1.4, base[a] * out + soft, u), tone, rough))
        grid.append(row)
    fit.skinned(grid)
    # The peak, thick enough to catch a highlight.
    for thick, flip in ((.0, False), (-.003, True)):
        rows = []
        for i in range(7):
            t = i / 6
            row = []
            for k in range(25):
                s = (k / 24 - .5) * 2
                u = s * math.radians(66)
                a = u / (2 * math.pi) * around
                r = float(np.interp(a % around, range(around + 1), [*base, base[0]]))
                length = .052 * (1 - abs(s) ** 2.6)
                p = at(low + .004 - .020 * t * (1 - .35 * s * s) - .006 * t * t, r + length * t, u) + np.array([0, thick, 0])
                row.append(fit.vert(p, black, .16))
            rows.append(row)
        fit.skinned(rows, loop=False, flip=flip)
    # Cockade.
    r = base[0]
    for size, depth, tone in ((.017, .006, gold), (.010, .009, red)):
        disc = []
        for i in range(5):
            t = i / 4
            disc.append([fit.vert(at((low + high) / 2 + .004 + size * 1.15 * (1 - t) * math.sin(s), r + depth * (.4 + .6 * t), size * (1 - t) * math.cos(s) / r), tone, .32)
                         for s in np.linspace(0, 2 * math.pi, 16, endpoint=False)])
        fit.skinned(disc)


def build(info, bm, faces, slots, col, deform, uvl, groups, blender):
    fit = Fitting(info, bm, slots, col, deform, uvl, groups, blender)
    {'kerchief': kerchief, 'beanie': beanie, 'caciula': caciula, 'flatcap': flatcap, 'peaked': peaked}[info['head']](fit, rgb(info.get('headColor') or '#4a4038'))
    fit.outward()
    fit.flatten_hair()
