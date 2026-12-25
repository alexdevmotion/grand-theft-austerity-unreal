"""The off-roader, the vans and the lorries.

Their bodies come from the original's own panels, which already carry the shapes that matter. This module gives them the
parts a car gets from `shell` and `cabin`: glass with a thickness, bumpers that come off, trimmed doors, upholstered
seats, controls that move, and the things their drivers left behind.
"""
import numpy as np

import cabin
import detail
from cabin import card, controls, cushion, seat, slab, strap, turned, upholster
from meshlib import Piece, box, ellipsoid, join, lathe, rod, rounded_rect, sheet, smoothstep, spline, sweep, tube, unit

ARO, ROMAN, DAC, POST, VAN = 'aro244', 'roman-8135', 'dac-26280', 'dacia-d6-estafette', 'militia-van'


def sites(name, *lines):
    return {f'{name}:{n}' for n in lines}


TRUCK_DROP = sites('truck-cab', 422, 426, 427, 428, 429, 431, 446, 447) | sites('truck-cab', 395, 396, 397, 398)
TRUCK_FRONT = sites('truck-cab', 251, 252, 254, 260, 270, 274, 277)
TRUCK_REAR = sites('truck-frame', 357, 358, 365)

PLANS = {
    ARO: dict(paint=0x2d5949, look=('pleat', 0x3a3527, 0x5d5037, 'Cloth', 0x9b9580, 0x23241f), low=0.029, floor=0.532, pads=-0.80, foot=(-0.035, 0.55, -0.316),
              knob=(-0.035, 0.912, -0.226), brake=(0.0, 0.70, 0.10), gears=5, door=dict(z0=-0.80, z1=0.11, y0=0.49, y1=0.955, x=0.745),
              drop=sites('aro-body', 384, 385, 386, 387, 390, 392, 399, 400, 410, 160, 162, 163, 164, 165, 166, 167),
              front=sites('aro-body', 277, 280, 285, 291, 313, 314, 316, 317), rear=sites('aro-body', 341, 342),
              belt=dict(z=0.15, x=0.765, top=1.62, foot=(0.72, 0.60, 0.17))),
    ROMAN: dict(look=('skai', 0x2c2723, 0x5b4a34, 'Cloth', 0x8f8672, 0x1d1b19), low=0.10, gears=5, drop=TRUCK_DROP, front=TRUCK_FRONT, rear=TRUCK_REAR),
    DAC: dict(look=('skai', 0x26282a, 0x5a3a26, 'Cloth', 0x8f8672, 0x1c1c1c), low=0.10, gears=5, drop=TRUCK_DROP, front=TRUCK_FRONT, rear=TRUCK_REAR),
    POST: dict(look=('low', 0x4a3a2f, 0x5f4a3a, 'Vinyl', 0xb3a68c, 0x26221f), low=0.0, floor=0.772, pads=-1.50, foot=(0.0, 0.93, -1.19), knob=(0.0, 1.122, -1.14),
               brake=(0.0, 0.945, -0.70), gears=4, door=dict(z0=-1.575, z1=-0.62, y0=0.765, y1=1.128, x=0.79),
               drop=sites('estafette', 164, 175, 185), front=set(), rear=set(), belt=dict(z=-0.55, x=0.80, top=1.62, foot=(0.75, 0.86, -0.50))),
    VAN: dict(paint=0x233339, look=('cloth', 0x24282b, 0x3b454b, 'Cloth', 0x9a988f, 0x1c1e20), low=0.0, floor=0.80, pads=-1.80, foot=(-0.02, 0.82, -1.56),
              knob=(-0.03, 1.19, -1.45), brake=(0.0, 0.98, -1.02), gears=5, door=dict(z0=-2.04, z1=-0.665, y0=0.845, y1=1.285, x=0.925),
              drop=sites('service', 162, 163, 214, 215, 216, 217, 154, 155, 156, 157, 158), front=sites('service', 318, 320, 322, 324, 334),
              rear=sites('service', 60, 62, 63, 81, 83), belt=dict(z=-0.57, x=0.91, top=1.98, foot=(0.87, 0.90, -0.55))),
}


class Rig:
    """Which part each of the original's pieces belongs to on one of these vehicles."""

    def __init__(self, b):
        self.b, self.slug = b, b.slug
        self.plan = p = dict(PLANS[b.slug])
        s = b.spec
        self.truck = b.slug in (ROMAN, DAC)
        self.paint = p.get('paint', s.get('cab', s.get('color', -1)))
        size = b.head['size']
        x, y, z = self.seat = [size['seatX'], size['seatY'], size['seatZ']]
        if self.truck:
            n, f = s['nose'], s['floor']
            p.update(floor=f + 0.012, pads=n + 0.40, foot=(-0.246, y + 0.40, z - 0.39), knob=(-0.317, y + 0.835, z - 0.207), brake=None,
                     door=dict(z0=s['hinge'] + 0.02, z1=s['hinge'] + 0.02 + 1.04, y0=f + 0.045, y1=s['belt'] - 0.055, x=s['out'] - 0.085),
                     belt=dict(z=z + 0.36, x=s['out'] - 0.09, top=y + 1.28, foot=(s['out'] - 0.13, f + 0.09, z + 0.34)))
        self.zones = {}
        for name, want in (('BumperF', p['front']), ('BumperR', p['rear'])):
            q = [r for r in b.ref.prims if self.key(r) & want]
            if q:
                self.zones[name] = (np.min([r.lo for r in q], 0), np.max([r.hi for r in q], 0))

    @staticmethod
    def key(p):
        return set(p.site[:1])

    def dropped(self, p):
        return bool(self.key(p) & self.plan['drop']) or self.slug == POST and cabin.replaced(p)

    def owner(self, p):
        """The bumper for what stands on it, else the body."""
        site = set(getattr(p, 'site', None) or ())
        if site & self.plan['front'] and 'BumperF' in self.zones:
            return 'BumperF'
        if site & self.plan['rear'] and 'BumperR' in self.zones:
            return 'BumperR'
        lo, hi = p.lo, p.hi
        if hi[2] - lo[2] < 0.12:
            for name, (a, c) in self.zones.items():
                s = -1 if name.endswith('F') else 1
                face = c[2] if s > 0 else -a[2]
                if lo[1] > a[1] - 0.02 and hi[1] < c[1] + 0.02 and lo[0] > a[0] - 0.02 and hi[0] < c[0] + 0.02 and s * (lo[2] + hi[2]) / 2 > face - 0.07:
                    return name
        return 'Body'


# ---------------------------------------------------------------------- glass
def pane(p, thick=0.0045):
    """Give a sheet of glass a back and an edge. Closed boxes stay as they are."""
    q = Piece(p.v, p.f, p.uv, 'Glass', p.color, shade=p.tint).weld()
    e = np.concatenate([q.f[:, [0, 1]], q.f[:, [1, 2]], q.f[:, [2, 0]]])
    key = np.sort(e, 1)
    _, inv, count = np.unique(key, axis=0, return_inverse=True, return_counts=True)
    rim = e[count[inv.reshape(-1)] == 1]
    if len(rim) < 6:
        return p.piece('Glass')
    n = np.zeros_like(q.v)
    a, b, c = (q.v[q.f[:, k]] for k in range(3))
    for k in range(3):
        np.add.at(n, q.f[:, k], np.cross(b - a, c - a))
    n = unit(n)
    # Outwards is away from the middle of the cab.
    if (n * (q.v - [0, q.v[:, 1].mean(), q.v[:, 2].mean() * 0.8])).sum() < 0:
        q.flip()
        n = -n
        rim = rim[:, ::-1]
    back = q.copy().flip()
    back.v = back.v - n * thick
    m = len(rim)
    i, j = rim[:, 0], rim[:, 1]
    v = np.concatenate([q.v[i], q.v[j], q.v[j] - n[j] * thick, q.v[i] - n[i] * thick])
    k = np.arange(m)
    edge = Piece(v, np.concatenate([np.stack([k + m, k, k + 3 * m], 1), np.stack([k + 3 * m, k + 2 * m, k + m], 1)]), None, 'Glass', p.color).weld()
    return join([q, back, edge])


# ---------------------------------------------------------------------- cabin
class Flat:
    """A flat door, spoken to like the curved ones."""

    def __init__(self, d, paint):
        self.sill, self.top, self.x, self.color = d['y0'] - 0.045, d['y1'], d['x'], paint

    def belt(self, z):
        return np.zeros_like(np.asarray(z, float)) + self.top - 0.002

    def base(self, z):
        return np.zeros_like(np.asarray(z, float)) + self.x + 0.024

    def half(self, z, y):
        return np.zeros(np.broadcast(z, y).shape) + self.x + 0.068


class Chassis:
    """What `detail.underside` wants to know about a van."""
    fit, pickup, style = False, True, -1

    def __init__(self, b, sill, wide, end, arch):
        self.hub, self.radius = b.spec['hub'], b.spec['hub']['y']
        self.sill, self.wide, self.end, self.arch = sill, wide, end, arch


def behind_glass(piece):
    """The post van's fascia was drawn for the driver only and reaches through the windscreen."""
    v = piece.v
    limit = np.maximum(-1.82 + (v[:, 1] - 1.13) * 0.21, -1.84) + 0.125 * np.clip(np.abs(v[:, 0]) / 0.8, 0, 1) ** 2
    piece.v = np.stack([v[:, 0], v[:, 1], np.maximum(v[:, 2], limit)], 1)
    return piece


def pedestal(kind, x, y0, y1, z):
    """What stands between the floor and the seat's runners."""
    out = []
    if y1 - y0 < 0.02:
        return out
    if kind == 'air':
        # A sprung seat: scissor base under a rubber concertina.
        out.append(box((x, y0 + 0.012, z), (0.40, 0.024, 0.42), 0.006, mat='Enamel', tint=0x1e1f20))
        n = max(4, int((y1 - y0 - 0.03) / 0.022))
        rows = []
        for k in range(2 * n + 1):
            t = k / (2 * n)
            w = 0.355 if k % 2 else 0.325
            loop = rounded_rect(w, w + 0.03, 0.05, 5)
            loop = np.concatenate([loop, loop[:1]])
            rows.append(np.stack([loop[:, 0] + x, np.full(len(loop), y0 + 0.024 + (y1 - y0 - 0.024) * t), loop[:, 1] + z], 1))
        p = sheet(np.array(rows), mat='Rubber', tint=0x17181a).weld()
        face = np.cross(p.v[p.f[:, 1]] - p.v[p.f[:, 0]], p.v[p.f[:, 2]] - p.v[p.f[:, 0]])
        if (face * (p.v[p.f].mean(1) - [x, 0, z]))[:, [0, 2]].sum() < 0:
            p.flip()
        out.append(p)
        out.append(rod((x - 0.19, y1 - 0.02, z - 0.16), (x - 0.235, y1 - 0.02, z - 0.16), 0.016, mat='Plastic', tint=0x151617))
        return out
    out.append(box((x, (y0 + y1) / 2, z), (0.40, y1 - y0, 0.40), 0.012, 3, mat='Enamel', tint=0x23262a))
    for s in (-1, 1):
        out.append(box((x + s * 0.19, y0 + 0.008, z), (0.05, 0.016, 0.44), 0.004, mat='Enamel', tint=0x1c1e20))
        for d in (-0.17, 0.17):
            out.append(rod((x + s * 0.2, y0 + 0.016, z + d), (x + s * 0.2, y0 + 0.023, z + d), 0.009, n=6, mat='Steel', tint=0x8d8f8c))
    return out


def ribbed(x0, x1, z0, z1, y, tint=0x191a1a):
    """A rubber floor covering with studs in rows and a raised edge."""
    nx, nz = max(8, int((x1 - x0) / 0.012)), max(8, int((z1 - z0) / 0.012))
    X, Z = np.meshgrid(np.linspace(x0, x1, nx + 1), np.linspace(z0, z1, nz + 1))
    rim = np.minimum(np.minimum(X - x0, x1 - X), np.minimum(Z - z0, z1 - Z))
    h = np.where(rim < 0.018, 0.0085, 0.004 + 0.0022 * (np.arange(nx + 1) % 2 == 0)[None])
    h[0] = h[-1] = 0
    h[:, 0] = h[:, -1] = 0
    p = sheet(np.stack([X, y + h, Z], -1), mat='Rubber', tint=tint)
    if np.cross(p.v[p.f[0, 1]] - p.v[p.f[0, 0]], p.v[p.f[0, 2]] - p.v[p.f[0, 0]])[1] < 0:
        p.flip()
    return p


def lining(x, y, z0, z1, crown, tint, mat='Vinyl'):
    """A cloth ceiling with bows."""
    nz = max(12, int((z1 - z0) / 0.03))
    X, Z = np.meshgrid(np.linspace(-x, x, 25), np.linspace(z0, z1, nz + 1))
    bow = (Z - z0) / 0.32
    Y = y + crown * (1 - (X / x) ** 2) - 0.005 * np.exp(-(((bow - np.round(bow)) * 0.32) / 0.013) ** 2)
    p = sheet(np.stack([X, Y, Z], -1), mat=mat, tint=tint)
    if np.cross(p.v[p.f[0, 1]] - p.v[p.f[0, 0]], p.v[p.f[0, 2]] - p.v[p.f[0, 0]])[1] > 0:
        p.flip()
    p.shade = np.full(len(p.v), 0.8)
    return p


def quilt(size, at, tint):
    """The padded cover over a lorry's engine, sewn in diamonds."""
    w, h, d = size

    def sew(p):
        x, y, z = p.T
        a, c = (x + z) / 0.105, (x - z) / 0.105
        seam = np.minimum(np.abs(a - np.round(a)), np.abs(c - np.round(c))) * 0.105
        inside = smoothstep((w / 2 - 0.03 - np.abs(x)) / 0.02) * smoothstep((d / 2 - 0.03 - np.abs(z)) / 0.02)
        return np.stack([x, y + (y > 0) * inside * (0.007 * np.minimum(seam / 0.03, 1) ** 0.6 - 0.002), z], 1)
    v, f, _ = cushion(size, 0.026, (60, 6, 110), sew)
    return upholster(v + np.asarray(at, float), f, [(None, 'Vinyl', tint)])


def flask(cup=0xb3261d, body=0x37506b):
    out = [lathe([(0, 0), (0, 0.043), (0.006, 0.0465), (0.215, 0.0465), (0.232, 0.040), (0.24, 0.036)], 40, mat='Enamel', tint=body)]
    for k in range(2):
        out.append(lathe([(0.02 + 0.18 * k, 0.0465), (0.022 + 0.18 * k, 0.0478), (0.03 + 0.18 * k, 0.0478), (0.032 + 0.18 * k, 0.0465)], 40, mat='Chrome', tint=0xc2c4c0))
    out.append(lathe([(0.236, 0.036), (0.238, 0.040), (0.295, 0.0375), (0.305, 0.032), (0.306, 0.0)], 40, mat='Plastic', tint=cup))
    return out


def loaf():
    """A long white loaf with three cuts in its crust."""
    def bake(p):
        x, y, z = p.T
        k = np.clip(np.abs(x) / 0.17, 0, 1)
        thin = np.sqrt(1 - 0.72 * k ** 3)
        cut = sum(np.exp(-((x + 0.35 * z - c) / 0.007) ** 2) for c in (-0.085, 0.0, 0.085)) * smoothstep((0.045 - np.abs(z)) / 0.02)
        return np.stack([x, (y + 0.05) * thin - 0.05 - 0.009 * cut * (y > 0), z * thin], 1)
    v, f, _ = cushion((0.34, 0.095, 0.125), 0.045, (60, 12, 24), bake)
    c = v[f].mean(1)
    slit = sum(np.exp(-((c[:, 0] + 0.35 * c[:, 2] - q) / 0.006) ** 2) for q in (-0.085, 0.0, 0.085)) * (np.abs(c[:, 2]) < 0.038) * (c[:, 1] > 0)
    return upholster(v, f, [(lambda q, n: slit > 0.4, 'Cloth', 0xd9b983), (lambda q, n: n[:, 1] < -0.7, 'Cloth', 0xc59a5e), (None, 'Cloth', 0xa8662c)])


def helmet(tint=0xd98a1e):
    """A site helmet with its peak and ribs."""
    a = np.linspace(0, 2 * np.pi, 49)
    t = np.linspace(0, np.pi / 2, 15)
    rows = []
    for q in t:
        rib = 1 + 0.02 * np.exp(-((np.abs(np.cos(a)) * np.sin(q)) / 0.12) ** 2)
        rows.append(np.stack([0.112 * np.sin(q) * np.cos(a) * rib, 0.135 * np.cos(q) * rib, 0.14 * np.sin(q) * np.sin(a) * rib], 1))
    peak = 0.012 + 0.045 * smoothstep((-np.sin(a) - 0.2) / 0.8)
    rows.append(np.stack([(0.112 + peak) * np.cos(a), np.full(49, -0.006), (0.14 + peak) * np.sin(a)], 1))
    rows.append(np.stack([(0.110 + peak) * np.cos(a), np.full(49, -0.010), (0.138 + peak) * np.sin(a)], 1))
    p = sheet(np.array(rows), mat='Plastic', tint=tint).weld()
    face = np.cross(p.v[p.f[:, 1]] - p.v[p.f[:, 0]], p.v[p.f[:, 2]] - p.v[p.f[:, 0]])
    if (face * p.v[p.f].mean(1)).sum() < 0:
        p.flip()
    inside = p.copy(tint=0x241d16).flip()
    inside.v = inside.v * 0.985
    return [p, inside]


def parcel():
    out = [box((0, 0, 0), (0.30, 0.16, 0.22), 0.006, 3, mat='Cloth', tint=0x9a7a50)]
    for path in ([(-0.151, -0.081, 0.02), (-0.151, 0.081, 0.02), (0.151, 0.081, 0.02), (0.151, -0.081, 0.02)],
                 [(0.03, -0.081, -0.111), (0.03, 0.081, -0.111), (0.03, 0.081, 0.111), (0.03, -0.081, 0.111)]):
        out.append(tube(path, 0.0016, 6, closed=True, mat='Cloth', tint=0xd9cba8))
    out.append(box((0.03, 0.084, 0.02), (0.012, 0.007, 0.012), 0.003, mat='Plastic', tint=0x8d1f1a))
    return out


def weatherstrips(b):
    """Rubber around the inside of every door. The old doors stand a finger clear of the body and let the sun in."""
    for tag in ('DoorFL', 'DoorFR', 'DoorRL', 'DoorRR'):
        if tag not in b.parts:
            continue
        v = np.concatenate([q.v for q in b.parts[tag].pieces if q.mat == 'Paint'])
        s = np.sign(v[:, 0].mean())
        loop = detail.even(detail.hull2(v[:, [2, 1]]), 160)
        near = np.hypot(loop[:, None, 0] - v[None, :, 2], loop[:, None, 1] - v[None, :, 1])
        # Sparse panels have no point close by at the middle of a long edge: go by the nearest few.
        reach = np.maximum(0.07, np.sort(near, 1)[:, 7:8])
        x = np.where(near <= reach, np.abs(v[None, :, 0]), 9).min(1)
        x = np.array([np.mean(np.take(x, range(i - 3, i + 4), mode='wrap')) for i in range(len(x))])
        path = np.stack([s * (x - 0.004), loop[:, 1], loop[:, 0]], 1)
        lip = [(-0.017, -0.004), (0.017, -0.004), (0.019, 0.0), (0.017, 0.004), (0.0, 0.007), (-0.017, 0.004), (-0.019, 0.0)]
        b.at(tag).add(sweep(path, lip, closed=True, up=(1, 0, 0), mat='Rubber', tint=0x151618).outward())


def fit_out(b, rig):
    """Seats, trims, controls and belongings."""
    plan, slug = rig.plan, rig.slug
    x, y, z = rig.seat
    look = plan['look']
    drop = y + 0.02 - plan['low']
    base = lambda p: [p[0] * x / 0.37, p[1] + drop, p[2] + z + 0.1]
    room = b.part('Interior', 'cabin')
    floor = plan['floor']
    # Seats.
    made = seat(None, look)
    runner = 0.334 + drop
    for tag, s in (('SeatL', -1), ('SeatR', 1)):
        part = b.part(tag, 'seat', [s * x, floor, z], mesh=f'SM_{b.asset}_SeatL' if s > 0 else None)
        for p in made:
            q = p.moved(lambda v: v + [s * x, drop, z + 0.1])
            q.normals = None if p.normals is None else p.normals.copy()
            part.add(q)
        for p in pedestal('air' if rig.truck else 'box', 0, floor, runner, z + 0.02):
            part.add(p.moved(lambda v: v + [s * x, 0, 0]))
    # Doors.
    d = plan['door']
    flat = Flat(d, rig.paint)
    for p in card(flat, d['z0'], d['z1'], look, False, True):
        b.at('DoorFR').add(p)
        b.at('DoorFL').add(p.mirrored())
    # Controls.
    controls(b, None, look, False, dict(x=-x, floor=floor, pads=plan['pads'], foot=plan['foot'], knob=plan['knob'], brake=plan['brake']))
    b.info['gearLever']['gears'] = plan['gears']
    if plan['brake'] is not None:
        c = plan['brake']
        if c[1] - floor > 0.06:
            room.add(box((c[0], (floor + c[1]) / 2 - 0.012, c[2]), (0.07, c[1] - floor - 0.02, 0.16), 0.01, 3, mat='Enamel', tint=0x1f2122))
    if slug == ARO:
        # The second stick picks the axles and the low range.
        foot, knob = np.array([0.08, 0.55, -0.316]), np.array([0.08, 0.785, -0.226])
        lever = b.part('TransferLever', 'cabin', foot, axis=[1, 0, 0])
        lever.add(tube(spline([tuple(foot - [0, 0.02, 0]), tuple((foot + knob) / 2 + [0, 0, -0.012]), tuple(knob)], 8), 0.0065, 12, mat='Steel', tint=0x2c2d2e))
        lever.add(ellipsoid(knob, (0.019, 0.025, 0.019), 24, mat='Bakelite', tint=0x8d1f1a))
        room.add(lathe([(-0.012, 0.05), (0.0, 0.046), (0.012, 0.047), (0.022, 0.036), (0.034, 0.038), (0.046, 0.022), (0.056, 0.011)], 28, axis='y', mat='Rubber', tint=0x151516)
                 .moved(lambda q: q + foot))
    # Belts.
    t = plan['belt']
    for s in (-1, 1):
        strap(room, s, np.array([s * t['x'], t['top'], t['z']]), np.array(t['foot']) * [s, 1, 1], np.array([s * (x - 0.27), 0.50 + drop, z + 0.2]))
    # Floors.
    for s in (-1, 1):
        room.add(ribbed(s * x - 0.24, s * x + 0.24, plan['pads'] - 0.04, z - 0.18, floor))
    # Ceilings.
    if slug == ARO:
        room.add(lining(0.775, 1.742, -0.56, 1.80, 0.055, look[4]))
    if slug == POST:
        detail.underside(b, Chassis(b, 0.36, 0.86, 1.92, 0.36))
        room.add(box((0, floor - 0.022, -1.10), (1.60, 0.04, 1.40), 0.004, mat='Under', tint=0x1d1b19))
        room.add(ribbed(-0.79, 0.79, -1.52, -0.45, floor - 0.002, 0x1f1f1e))
        # Toe board and bulkhead, painted like the body.
        t = np.linspace(0, 1, 9)[:, None]
        X = np.repeat(np.linspace(-0.79, 0.79, 25)[None], 9, 0)
        q = sheet(np.stack([X, np.repeat(floor + 0.36 * t, 25, 1), np.repeat(-1.52 - 0.22 * t ** 0.7, 25, 1)], -1), mat='Under', tint=0x26231f)
        if np.cross(q.v[q.f[0, 1]] - q.v[q.f[0, 0]], q.v[q.f[0, 2]] - q.v[q.f[0, 0]])[2] < 0:
            q.flip()
        room.add(q)
        room.add(lining(0.77, 1.755, -1.55, -0.44, 0.075, look[4]))
    if slug == VAN:
        detail.underside(b, Chassis(b, 0.40, 0.97, 2.38, 0.42))
    if rig.truck:
        room.add(quilt((0.60, 0.07, 1.14), (0, y + 0.47, z - 0.053), 0x2a2623 if slug == ROMAN else 0x25282b))
        room.add(ribbed(-0.95, 0.95, z + 0.30, z + 0.52, plan['floor']))
        # Curtains on a wire behind the seats' headrests, tied back.
        for s in (-1, 1):
            zc, xc, top, low = z + 0.44, s * (b.spec['out'] - 0.16), b.spec['roof'] - 0.17, b.spec['belt'] + 0.03
            u = np.linspace(0, 1, 61)
            rows = []
            for h in np.linspace(0, 1, 20):
                w = 0.16 - 0.075 * np.exp(-((h - 0.62) / 0.2) ** 2)
                rows.append(np.stack([xc - s * w * u, np.full(61, top + (low - top) * h), zc + 0.017 * np.sin(u * 2 * np.pi * 6)], 1))
            p = sheet(np.array(rows), mat='Cloth', tint=0x7a2a22 if slug == DAC else 0x6e6a4b)
            back = p.copy().flip()
            back.v = back.v + [0, 0, 0.0008]
            room.add(p, back)
        room.add(rod((-b.spec['out'] + 0.12, b.spec['roof'] - 0.165, z + 0.44), (b.spec['out'] - 0.12, b.spec['roof'] - 0.165, z + 0.44), 0.003, mat='Steel', tint=0x9a9c98))
    left_behind(b, rig, base, floor)


def left_behind(b, rig, base, floor):
    slug = rig.slug
    x, y, z = rig.seat
    top = base((0, 0.505, 0))[1]

    def put(name, at, pieces, sticker=None, picture=None, axis=(0, 1, 0), angle=0.0):
        go = turned(axis, angle, at)
        part = b.part(name, 'prop', at)
        part.add([p.moved(go) for p in pieces])
        if sticker is not None:
            b.stickers.append((part, sticker.moved(go), picture))
        return part
    paper, face = slab((0.29, 0.009, 0.20), 'paper')
    smokes, pack = slab((0.056, 0.022, 0.086), 'smokes')
    if slug in (ARO, DAC, VAN):
        put('Newspaper', np.array([x + 0.02, top + 0.012, z + 0.02]), paper, face, 'paper', (0.1, 1, 0), -0.35)
    if slug == ROMAN:
        put('Newspaper', np.array([x, top + 0.012, z + 0.02]), paper, face, 'paper', (0.1, 1, 0), 0.3)
        put('Loaf', np.array([x, top + 0.066, z + 0.02]), loaf(), axis=(0, 1, 0), angle=0.55)
    if slug == DAC:
        put('Helmet', np.array([0.04, y + 0.53, z + 0.27]), helmet(), axis=(0, 1, 0), angle=0.5)
    if slug in (ROMAN, ARO, VAN):
        # A flask lying against the passenger's side of the floor.
        c = np.array([x + 0.02, floor + 0.056, z - 0.45])
        put('Flask', c, flask(*((0xb3261d, 0x37506b) if slug != VAN else (0x23262a, 0x5a5f55))), axis=(0, 1, 0), angle=0.45).meta['roll'] = True
    if slug == POST:
        put('Parcel', np.array([x, top + 0.09, z + 0.02]), parcel(), axis=(0, 1, 0), angle=0.2)
    if slug in (ROMAN, DAC):
        put('Cigarettes', np.array([0.12, y + 0.522, z - 0.32]), smokes, pack, 'smokes', (0, 1, 0), 0.7)
