"""Tyres, lamp units, underside and running gear shared by the whole fleet."""
import numpy as np

import classify
from meshlib import Piece, box, ellipsoid, grid_faces, join, lathe, rod, sheet, smoothstep, spline, sweep, tube, unit
from shell import patch

RUBBER = 0x1b1c1d


def mix(a, b, t):
    return a + (b - a) * t


# ----------------------------------------------------------------------- tyres
TREADS = {
    # grooves at these fractions of the half width, blocks round the tyre, slant, depth
    'road': dict(grooves=(-0.62, -0.2, 0.2, 0.62), pitch=66, slant=0.35, depth=0.0075, land=0.80),
    'sport': dict(grooves=(-0.55, 0.0, 0.55), pitch=48, slant=1.1, depth=0.007, land=0.90),
    'mud': dict(grooves=(-0.42, 0.42), pitch=30, slant=0.55, depth=0.015, land=0.86),
    'truck': dict(grooves=(-0.55, 0.0, 0.55), pitch=54, slant=0.12, depth=0.017, land=0.88),
}


def tyre(radius, rim, half, kind, side):
    """A tyre about the x axis, outer wall towards `side`. Returns pieces with their origin at the hub."""
    t = TREADS[kind]
    n = 264
    a = np.linspace(0, 2 * np.pi, n + 1)
    land = half * t['land']
    # Cross-section from the inner bead to the outer bead.
    wall = []
    for u in np.linspace(0, 1, 13):
        r = mix(rim - 0.006, radius - 0.014, u)
        bulge = np.sin(np.clip(u, 0, 1) ** 0.85 * np.pi * 0.62) / 0.93
        x = mix(half * 0.74, half, min(1, bulge)) if u < 0.68 else mix(half, land + 0.004, ((u - 0.68) / 0.32) ** 2.4)
        wall.append((x, r))
    # A protector rib over the rim edge.
    wall[1] = (wall[1][0] + 0.0035, wall[1][1])
    g = 0.0034 if kind != 'mud' else 0.008
    cut = sorted({round(x, 5) for c in t['grooves'] for x in (c * land - g * 1.6, c * land - g, c * land + g, c * land + g * 1.6)}
                 | set(np.round(np.linspace(-land, land, 17), 5)))
    crown = [(x, radius - 0.008 * abs(x / land) ** 3) for x in cut]
    prof = [(-x, r) for x, r in wall] + crown + [(x, r) for x, r in wall[::-1]]
    P = np.array(prof)
    X = np.repeat(P[:, :1], n + 1, 1)
    R = np.repeat(P[:, 1:], n + 1, 1)
    on = (R > radius - 0.0155) & (np.abs(X) <= land + 0.005)
    phase = (a[None] * t['pitch'] / (2 * np.pi) + t['slant'] * np.abs(X) / land * 1.4) % 1
    slot = np.clip((0.17 - np.abs(phase - 0.5)) / 0.05, 0, 1) * (np.abs(X) > land * (0.3 if kind != 'mud' else 0.1))
    ring = np.zeros_like(X)
    for c in t['grooves']:
        ring = np.maximum(ring, np.clip((g * 1.35 - np.abs(X - c * land)) / (g * 0.4), 0, 1))
    deep = np.maximum(ring, slot * np.where(np.abs(X) > land * 0.62, 0.95, 0.6)) * on
    R = R - deep * t['depth']
    # Shoulder lugs run a little way down the wall.
    edge = (np.abs(X) > land) & (R > radius - 0.05)
    R = R - edge * np.clip((0.2 - np.abs(phase - 0.5)) / 0.06, 0, 1) * 0.002
    rows = np.stack([X * side, R * np.cos(a)[None], R * np.sin(a)[None]], -1)
    rows[:, -1] = rows[:, 0]
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    U, V = np.meshgrid(a * radius, d)
    p = sheet(rows, uv=np.stack([U, V], -1), mat='Tyre', tint=RUBBER, shade=(1 - deep * 0.72).ravel())
    outward(p, np.array([0, 0, 0]), ring_axis=True)
    return [p.weld()]


def outward(p, centre, ring_axis=False):
    """Turn faces away from a point, or from a ring's core."""
    f = p.f
    face = np.cross(p.v[f[:, 1]] - p.v[f[:, 0]], p.v[f[:, 2]] - p.v[f[:, 0]])
    mid = p.v[f].mean(1)
    if ring_axis:
        r = np.hypot(p.v[:, 1], p.v[:, 2])
        core = 0.5 * (r.min() + r.max())
        c = np.stack([np.zeros(len(mid)), *(mid[:, 1:] * (core / np.maximum(np.hypot(mid[:, 1], mid[:, 2]), 1e-6))[:, None]).T], -1)
        out = mid - c
    else:
        out = mid - centre
    if (face * out).sum() < 0:
        p.flip()
    return p


def lettering(radius, rim, half, side, turns=2):
    """Strips on the outer wall that carry the raised brand and size. UV runs 0..1 along each strip."""
    out = []
    r0, r1 = mix(rim, radius, 0.40), mix(rim, radius, 0.68)
    for k in range(turns):
        a = np.linspace(0, 1, 41) * np.pi * 0.72 + k * 2 * np.pi / turns
        rows = []
        for v in np.linspace(0, 1, 5):
            r = mix(r0, r1, v)
            u = (r - rim + 0.006) / (radius - 0.014 - rim + 0.006)
            bulge = np.sin(u ** 0.85 * np.pi * 0.62) / 0.93
            x = mix(half * 0.74, half, min(1, bulge)) if u < 0.68 else mix(half, half * 0.84, ((u - 0.68) / 0.32) ** 2.4)
            # Read from outside: letters stand with their feet to the hub.
            ang = -a if side > 0 else a
            rows.append(np.stack([np.full(41, side * (x + 0.0009)), r * np.cos(ang), r * np.sin(ang)], -1))
        U, V = np.meshgrid(np.linspace(0, 1, 41), np.linspace(0, 1, 5))
        p = sheet(np.array(rows), uv=np.stack([U, V], -1), mat='Print', tint=0xffffff)
        f = p.f
        face = np.cross(p.v[f[:, 1]] - p.v[f[:, 0]], p.v[f[:, 2]] - p.v[f[:, 0]])
        if face[:, 0].sum() * side < 0:
            p.flip()
        out.append(p)
    return out


def hub_parts(rim, half, side, kind):
    """Barrel of the wheel, brake and valve, seen through the slots."""
    w = half * 0.76
    s = side
    barrel = [(-w, rim + 0.004), (-w - 0.004, rim - 0.001), (-w + 0.004, rim - 0.008), (-w * 0.55, rim - 0.02), (-w * 0.2, rim - 0.034), (w * 0.3, rim - 0.03),
              (w * 0.7, rim - 0.014), (w * 0.94, rim - 0.008), (w, rim - 0.001), (w + 0.0035, rim + 0.004)]
    p = lathe([(x * s, r) for x, r in barrel], 72, mat='Steel', tint=0x6b6d6c)
    f = p.f
    face = np.cross(p.v[f[:, 1]] - p.v[f[:, 0]], p.v[f[:, 2]] - p.v[f[:, 0]])
    mid = p.v[f].mean(1)
    if (face[:, 1:] * mid[:, 1:]).sum() > 0:
        p.flip()
    p.shade = np.full(len(p.v), 0.55)
    out = [p]
    back = p.copy(tint=0x222322, mat='Under').flip()
    out.append(back)
    br = rim * 0.74
    if kind == 'sport':
        d = lathe([(0.012 * s, 0.05), (0.012 * s, br), (0.0, br + 0.001), (-0.012 * s, br), (-0.012 * s, 0.05)], 64, mat='Steel', tint=0x9a9b98)
        out.append(d)
        out.append(box((0.004 * s, 0.0, br * 0.84), (0.062, 0.12, 0.05), 0.008, mat='Enamel', tint=0x4a4d50))
    else:
        d = lathe([(0.02 * s, 0.03), (0.024 * s, br * 0.86), (0.016 * s, br), (-0.05 * s, br), (-0.055 * s, br * 0.9), (-0.055 * s, 0.03)], 64, mat='Steel', tint=0x5b4a3e)
        for k in range(24):
            pass
        out.append(d)
    for q in out[2:3]:
        f = q.f
        face = np.cross(q.v[f[:, 1]] - q.v[f[:, 0]], q.v[f[:, 2]] - q.v[f[:, 0]])
        m = q.v[f].mean(1)
        if (face * m).sum() < 0:
            q.flip()
    a = 0.7
    c = np.array([w * 0.8 * s, np.cos(a) * (rim - 0.022), np.sin(a) * (rim - 0.022)])
    out.append(rod(c, c + [0.03 * s, -0.008 * np.cos(a), -0.008 * np.sin(a)], 0.0042, mat='Rubber', tint=0x161616))
    return out


def tyre_kind(b):
    s, style = b.spec, b.head['style']
    if style in (9, 10):
        return 'truck'
    if style in (15, 24) or b.head['size'].get('offroad'):
        return 'mud'
    if s.get('fit') or b.slug == 'dacia1310-acr':
        return 'sport'
    return 'road'


# ----------------------------------------------------------------------- lamps
def hull2(p):
    """Convex hull, counter-clockwise."""
    p = np.unique(np.round(p, 5), axis=0)
    p = p[np.lexsort((p[:, 1], p[:, 0]))]

    def half(q):
        out = []
        for c in q:
            while len(out) > 1 and np.cross(out[-1] - out[-2], c - out[-2]) <= 0:
                out.pop()
            out.append(c)
        return out[:-1]
    return np.array(half(p) + half(p[::-1]))


def even(loop, n):
    q = np.concatenate([loop, loop[:1]])
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=0), axis=1))])
    t = np.linspace(0, d[-1], n, endpoint=False)
    return np.stack([np.interp(t, d, q[:, k]) for k in range(2)], 1)


def lamp(prim, sign, depth=0.022, mat='LensHead', tint=0xffffff, bulb=0xfff0cf):
    """Glass, reflector, bulb and shade for one headlamp. `sign` is -1 for lamps that face the nose."""
    v = prim.v
    n = 72
    loop = even(hull2(v[:, :2]), n)
    c = loop.mean(0)
    front = v[np.argsort(sign * v[:, 2])[-max(40, len(v) // 3):]]
    d = front[:, :2] - c
    A = np.stack([np.ones(len(d)), d[:, 0], d[:, 1], d[:, 0] ** 2, d[:, 1] ** 2], 1)
    k, *_ = np.linalg.lstsq(A, front[:, 2], rcond=None)
    size = loop.max(0) - loop.min(0)
    flat = front[:, 2].std() < 0.004
    if flat:
        k = np.array([np.median(front[:, 2]), 0, 0, 0, 0])
    elif np.hypot(*(d / (size / 2)).T).min() > 0.5:
        # Only an outline to go by: lay a plane through it instead of guessing how deep the middle is.
        flat = True
        near = np.hypot(loop[:, None, 0] - v[None, :, 0], loop[:, None, 1] - v[None, :, 1]) < 0.025
        rim = sign * np.where(near, sign * v[None, :, 2], -9).max(1)
        e = loop - c
        k = np.concatenate([np.linalg.lstsq(np.stack([np.ones(n), e[:, 0], e[:, 1]], 1), rim, rcond=None)[0], [0, 0]])
    dome = 0.008 if flat else 0.0

    def z(xy, t):
        e = xy - c
        e = np.clip(e, -size * 0.55, size * 0.55)
        return k[0] + k[1] * e[:, 0] + k[2] * e[:, 1] + k[3] * e[:, 0] ** 2 + k[4] * e[:, 1] ** 2 + sign * dome * (1 - t * t)

    def disc(ts, off):
        rows = []
        for t in ts:
            xy = c + (loop - c) * t
            rows.append(np.concatenate([xy, (z(xy, t) - sign * off(t))[:, None]], 1))
        P = np.array(rows)
        P = np.concatenate([P, P[:, :1]], 1)
        U = (P[..., 0] - c[0]) + size[0]
        V = (P[..., 1] - c[1]) + size[1]
        return P, np.stack([U, V], -1)
    ts = [1.0, 0.985, 0.96, 0.9, 0.8, 0.65, 0.5, 0.35, 0.2, 0.08, 0.0]
    P, uv = disc(ts, lambda t: 0.006 * max(0, (t - 0.95) / 0.05) ** 2)
    out = [_facing(sheet(P, uv=uv, mat=mat, tint=tint), (0, 0, sign))]
    ts = [0.985, 0.95, 0.9, 0.82, 0.72, 0.6, 0.48, 0.36, 0.24, 0.12, 0.0]
    P, uv = disc(ts, lambda t: 0.004 + depth * (1 - t ** 2.2))
    # The bowl is as shallow as the nose allows, but it reflects like the deep parabola of a real lamp.
    e = (P[..., :2] - c) / (size / 2)
    m = np.concatenate([-e * 1.5, np.full((*e.shape[:2], 1), float(sign))], -1)
    bowl = sheet(P, uv=uv, mat='Reflector', tint=0xf4f4ee, normals=unit(m).reshape(-1, 3),
                 shade=np.repeat(np.interp(ts, [0, 0.6, 1], [1, 0.9, 0.35])[:, None], P.shape[1], 1).ravel())
    f = bowl.f
    if (np.cross(bowl.v[f[:, 1]] - bowl.v[f[:, 0]], bowl.v[f[:, 2]] - bowl.v[f[:, 0]])[:, 2].sum()) * sign < 0:
        bowl.f, bowl.uv = f[:, ::-1], bowl.uv[:, ::-1]
    bowl.weld()
    # The bulb sits off the bottom of the bowl behind a small bright cap.
    r = min(size) * 0.085
    zc = z(c[None], 0)[0]
    at = np.array([c[0], c[1], zc - sign * (0.004 + depth * 0.6)])
    parts = [bowl, ellipsoid(at, (r, r, min(r, depth * 0.3)), 18, mat='LampBulb', tint=bulb),
             ellipsoid(at + [0, 0, sign * depth * 0.25], (r * 0.62, r * 0.62, depth * 0.07), 16, mat='Chrome', tint=0xd0d0cc)]
    # A bright rim with a dark lip holds the glass.
    rim = np.concatenate([loop, z(loop, 1.0)[:, None] + sign * 0.0005], 1)
    w = 0.0055 if min(size) > 0.1 else 0.0035
    parts.append(sweep(rim, [(w * np.cos(q), w * 0.8 * np.sin(q)) for q in np.linspace(0, 2 * np.pi, 11)[:-1]], closed=True, up=(0, 0, 1), mat='Chrome', tint=0xd0d0cc))
    return out, parts


def _facing(p, d):
    f = p.f
    face = np.cross(p.v[f[:, 1]] - p.v[f[:, 0]], p.v[f[:, 2]] - p.v[f[:, 0]])
    if (face @ np.asarray(d, float)).sum() < 0:
        p.flip()
    return p.weld()


def surround(p, block, sign):
    """A frame around lamp `p` in the shape of the solid block it was glued to, so the bowl has room to be deep."""
    n = 96
    inner, outer = hull2(p.v[:, :2]), hull2(block.v[:, :2])
    c = inner.mean(0)

    def ray(loop):
        a = np.linspace(0, 2 * np.pi, n, endpoint=False)
        d = np.stack([np.cos(a), np.sin(a)], 1)
        q, e = loop, np.roll(loop, -1, 0) - loop
        # Distance from the centre to the outline along every direction.
        t = np.full(n, 9.0)
        for q0, e0 in zip(q, e):
            det = d[:, 0] * -e0[1] + d[:, 1] * e0[0]
            with np.errstate(all='ignore'):
                r = q0 - c
                k = (r[0] * -e0[1] + r[1] * e0[0]) / det
                w = (d[:, 0] * r[1] - d[:, 1] * r[0]) / det
            ok = (k > 0) & (w >= -1e-6) & (w <= 1 + 1e-6) & np.isfinite(k)
            t = np.where(ok, np.minimum(t, k), t)
        return c + d * t[:, None]

    def face(v, xy):
        """Depth of a prim's front over these points."""
        near = v[np.argsort(sign * v[:, 2])[-max(24, len(v) // 3):]]
        d = near[:, :2] - c
        A = np.stack([np.ones(len(d)), d[:, 0], d[:, 1]], 1)
        k, *_ = np.linalg.lstsq(A, near[:, 2], rcond=None)
        e = xy - c
        return k[0] + k[1] * e[:, 0] + k[2] * e[:, 1]
    skin = block.v[sign * block.v[:, 2] > sign * block.v[:, 2].mean() - 0.6 * np.ptp(block.v[:, 2])]

    def over(xy):
        """Height of the block's own front, so the frame wraps round the corner as the block did."""
        d = np.hypot(xy[:, None, 0] - skin[None, :, 0], xy[:, None, 1] - skin[None, :, 1]) + 1e-4
        k = np.argsort(d, 1)[:, :6]
        w = 1 / np.take_along_axis(d, k, 1) ** 2
        return (np.take(skin[:, 2], k) * w).sum(1) / w.sum(1)
    a, o = ray(inner), ray(outer)
    za, zo = face(p.v, a), over(o)
    back = block.hi[2] if sign < 0 else block.lo[2]
    row = lambda xy, z: np.concatenate([xy, np.broadcast_to(z, len(xy))[:, None]], 1)
    between = [row(o + (a - o) * t, over(o + (a - o) * t)) for t in (0.12, 0.3, 0.5, 0.7, 0.86)]
    rows = np.array([row(o, back), row(o, zo - sign * 0.004), row(o + (a - o) * 0.04, zo - sign * 0.001), *between, row(a + (o - a) * 0.05, za - sign * 0.003),
                     row(a, za - sign * 0.005), row(a, za - sign * 0.05)])
    rows = np.concatenate([rows, rows[:, :1]], 1)
    q = sheet(rows, mat=classify.family(block, -1), tint=block.color)
    m = q.v[q.f].mean(1)
    f = np.cross(q.v[q.f[:, 1]] - q.v[q.f[:, 0]], q.v[q.f[:, 2]] - q.v[q.f[:, 0]])
    if f[:, 2].sum() * sign < 0:
        q.flip()
    return q.weld()


def headlamps(b, prims, home=lambda p: 'Body', bend=lambda q: q):
    """Replace every painted headlamp face with a real unit. Returns the prims this swallowed."""
    gone = set()
    ref = b.ref
    big = [p for p in prims if p.dims[0] < 0.5 and (classify.family(p, -1) == 'LensHead' and p.dims[0] > 0.1 and p.dims[1] > 0.08
                                                    or classify.family(p, -1) == 'LensFog' and p.dims[0] > 0.06 and p.dims[1] > 0.04)]
    for p in big:
        sign = -1 if p.mid[2] < 0 else 1
        if sign > 0:
            continue
        lo, hi = p.lo - 0.012, p.hi + 0.012
        tip = p.lo[2]
        back = []
        for q in ref.prims:
            if q is p or q.meta.get('proxy') or q.finish < -0.4:
                continue
            a, c = q.lo, q.hi
            if a[0] > lo[0] and c[0] < hi[0] and a[1] > lo[1] and c[1] < hi[1] and a[2] > tip - 0.02 and c[2] < p.hi[2] + 0.03:
                fam = classify.family(q, -1)
                small = min(q.dims[0], q.dims[1]) < 0.02 or fam == 'Plastic' and q.kind == 'rod'
                # Flutes, elements and backings go. Tape crosses and grilles that reach past the edge stay.
                if fam in ('LensHead', 'Bulb') or not small:
                    gone.add(id(q))
                    continue
            if a[0] < p.mid[0] < c[0] and a[1] < p.mid[1] < c[1] and a[2] > tip + 0.003:
                tight = np.all(a[:2] < p.lo[:2] + 0.004) and np.all(c[:2] > p.hi[:2] - 0.004) and max(p.lo[0] - a[0], c[0] - p.hi[0], p.lo[1] - a[1], c[1] - p.hi[1]) < 0.15 and q.kind in ('grid', 'bezel')
                if tight and a[2] < tip + 0.018 and c[2] - a[2] > 0.02 and classify.family(q, -1) in ('Rubber', 'Plastic', 'Chrome') and q.mesh == p.mesh:
                    gone.add(id(q))
                    b.at(home(q)).add(bend(surround(p, q, sign)))
                    continue
                back.append(a[2])
        depth = float(np.clip((min(back) if back else tip + 0.05) - tip - 0.007, 0.008, 0.045))
        fog = classify.family(p, -1) == 'LensFog'
        glass, rest = lamp(p, sign, min(depth, 0.02) if fog else depth, mat='LensFog' if fog else 'LensHead')
        glass, rest = [bend(q) for q in glass], [bend(q) for q in rest]
        side = 'L' if p.mid[0] < 0 else 'R'
        b.part(('LampFog' if fog else 'LampHead') + side, 'lamp', breakable=True).add(glass)
        b.at(home(p)).add(rest)
        gone.add(id(p))
    return gone


# ------------------------------------------------------------------- underside
REAR_ENGINE = (11, 21, 22, 25, 28)
REAR_DRIVE = (14, 17, 19, 20, 27)


def underside(b, F=None):
    """Floor, tunnel, exhaust, axles and springs. The old car had a black box here."""
    F = F or b.shell.form
    body = b.at('Body')
    style = F.style
    front, rear, hx, R = F.hub['front'], F.hub['rear'], F.hub['x'], F.radius
    y0 = F.sill - 0.045
    w = F.wide - 0.15
    seal, dust = 0x211d19, 0x3a332b
    # Floor pressed with ribs and a tunnel, from bulkhead to tail.
    xs = np.linspace(-w, w, 45)
    zs = np.linspace(front + F.arch * 0.75, rear + F.arch + 0.02, 70)
    X, Z = np.meshgrid(xs, zs)
    tunnel = 0.105 * smoothstep((0.16 - np.abs(X)) / 0.06)
    rib = 0.009 * smoothstep((np.sin(Z * 34) - 0.3) / 0.4) * smoothstep((np.abs(X) - 0.2) / 0.05) * smoothstep((w - 0.06 - np.abs(X)) / 0.05)
    up = 0.13 * smoothstep((Z - rear + F.arch * 1.35) / 0.18)
    Y = y0 + tunnel + rib + up + 0.02 * smoothstep((np.abs(X) - w + 0.05) / 0.05)
    floor = _facing(sheet(np.stack([X, Y, Z], -1), mat='Under', tint=seal), (0, -1, 0))
    floor.shade = np.full(len(floor.v), 0.6)
    body.add(floor)
    for x in (-w * 0.62, w * 0.62):
        body.add(box((x, y0 - 0.012, (front + rear) / 2), (0.075, 0.05, rear - front - F.arch * 1.6), 0.008, mat='Under', tint=0x26211c))
    # Engine bay floor or front boot floor, sump and radiator.
    body.add(box((0, y0 + 0.05, (front - F.end) / 2 - 0.02), (hx * 1.05, 0.03, F.end + front - 0.1), 0.01, mat='Under', tint=0x1b1917))
    eng = rear if style in REAR_ENGINE else front
    ez = eng + (0.28 if style in REAR_ENGINE else -0.24)
    body.add(box((0.0, y0 + 0.045, ez), (0.3, 0.13, 0.36), 0.03, 3, mat='Steel', tint=0x4b4844))
    body.add(rod((0.0, y0 - 0.026, ez + 0.05), (0.0, y0 - 0.018, ez + 0.05), 0.012, mat='Steel', tint=0x77726a))
    if style in REAR_DRIVE:
        body.add(rod((0, y0 + 0.055, front + 0.25), (0, y0 + 0.075, rear - 0.1), 0.032, mat='Steel', tint=0x3f3a34))
        body.add(ellipsoid((0, y0 + 0.08, rear), (0.115, 0.105, 0.13), 24, mat='Steel', tint=0x35312d))
    # Exhaust: down pipe, silencer, over the axle, tail pipe.
    if style not in REAR_ENGINE:
        tail = F.end + 0.03
        px = -0.34 if not F.fit else 0.4
        path = spline([(0.1, y0 + 0.06, front + 0.02), (0.11, y0 - 0.012, front + 0.3), (0.06, y0 + 0.01, -0.1), (-0.02, y0 + 0.012, 0.35), (px * 0.7, y0 + 0.02, rear - 0.35),
                       (px, y0 + 0.13, rear), (px, y0 + 0.09, rear + 0.3), (px - 0.02, y0 + 0.02, tail - 0.2), (px - 0.02, y0 + 0.005, tail)], 10)
        body.add(tube(path, 0.0225, 16, mat='Steel', tint=0x6a4f3c))
        body.add(rod((0.02, y0 + 0.004, 0.12), (-0.03, y0 + 0.006, 0.55), 0.062, mat='Steel', tint=0x7b6552, chamfer=0.012))
        body.add(rod((px - 0.01, y0 + 0.055, rear + 0.32), (px - 0.02, y0 + 0.03, tail - 0.17), 0.066, mat='Steel', tint=0x6d5848, chamfer=0.012))
        for z in (-0.25, 0.75, rear + 0.24):
            body.add(rod((0.0 if z < 0.9 else px, y0 + 0.02, z), (0.0 if z < 0.9 else px, y0 + 0.1, z), 0.006, mat='Rubber', tint=0x151515))
    else:
        for x in (-0.12, 0.12):
            body.add(rod((x, y0 + 0.02, F.end - 0.25), (x, y0 + 0.01, F.end + 0.03), 0.02, mat='Steel', tint=0x6a4f3c))
        body.add(rod((-0.24, y0 + 0.03, F.end - 0.22), (0.24, y0 + 0.03, F.end - 0.22), 0.07, mat='Steel', tint=0x6d5848, chamfer=0.014))
    # Fuel tank and spare wheel well.
    if style not in REAR_ENGINE and not F.pickup:
        # Short tails have no room behind the axle, so their tank sits ahead of it.
        z = rear + F.arch + 0.09 if rear + F.arch + 0.24 < F.end - 0.08 else rear - F.arch - 0.12
        body.add(box((0.2, y0 + 0.055, z), (0.5, 0.15, 0.3), 0.03, 3, mat='Under', tint=0x24211e))
    # Lower arms, springs and dampers. They stand still, the wheels move past them.
    inner = hx - 0.13
    for sx in (-1, 1):
        for d in (-0.13, 0.15):
            body.add(rod((sx * 0.2, y0 + 0.02, front + d), (sx * inner, R * 0.62, front), 0.016, 0.012, mat='Steel', tint=dust))
        body.add(rod((sx * inner, R * 0.55, front), (sx * inner, R * 0.72, front), 0.02, mat='Rubber', tint=0x161616))
        body.add(rod((sx * 0.18, R * 0.95, front + 0.12), (sx * inner, R * 0.95, front + 0.1), 0.009, mat='Steel', tint=dust))
        coil(body, (sx * (inner - 0.05), R * 0.8, front + 0.01), (sx * (inner - 0.08), R * 1.95, front + 0.03), 0.055)
        coil(body, (sx * (inner - 0.06), R * 1.0, rear + 0.02), (sx * (inner - 0.08), R * 1.75, rear + 0.02), 0.052)
        body.add(rod((sx * (inner - 0.02), R * 0.75, rear + 0.1), (sx * (inner - 0.08), R * 2.0, rear + 0.16), 0.02, 0.026, mat='Steel', tint=0x23221f))
        body.add(rod((sx * 0.36, y0 + 0.03, rear - 0.5), (sx * (inner - 0.02), R * 0.9, rear), 0.017, mat='Steel', tint=dust))
    if style in REAR_ENGINE or (F.fit and style not in (17, 16)):
        for sx in (-1, 1):
            body.add(rod((sx * 0.1, y0 + 0.1, rear), (sx * inner, R, rear), 0.014, mat='Steel', tint=0x55504a))
    else:
        body.add(rod((-inner, R * 0.98, rear), (inner, R * 0.98, rear), 0.029, mat='Steel', tint=0x2b2824))


def coil(part, a, b, r, turns=6, wire=0.0058):
    a, b = np.asarray(a, float), np.asarray(b, float)
    t = np.linspace(0, 1, turns * 16 + 1)
    d = unit(b - a)
    u = unit(np.cross(d, [0, 0, 1.0]))
    v = np.cross(d, u)
    ang = t * turns * 2 * np.pi
    path = a + (b - a) * t[:, None] + r * (np.cos(ang)[:, None] * u + np.sin(ang)[:, None] * v)
    part.add(tube(path, wire, 7, mat='Steel', tint=0x2c2b29))
    part.add(rod(a, b, 0.017, mat='Steel', tint=0x34322f))
