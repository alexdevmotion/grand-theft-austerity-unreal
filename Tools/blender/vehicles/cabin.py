"""Lining, seats, controls and the things people leave in their cars.

Built in the 1300's cabin space and moved to each car's hard points the way the original does it, so the driver, the
wheel and the pedals keep agreeing with one another.
"""
import numpy as np

import prints
from form import (ACR, ARO10, BREAK, CIELO, CLUB, D1100, LASTUN, LIBERTA, LOGAN, M3, MALUCH, MOSKVICH, NOVA, PAPUC, R5, SKODA, SPORT, TICO, TOURIST,
                  TRABANT, TURBO, TX, VFTS, VOLGA, W124, mix)
from meshlib import Piece, box, ellipsoid, grid_faces, join, lathe, rod, rounded_rect, sheet, smoothstep, spline, sweep, tube, unit
from shell import patch

# style: seat kind, bolster colour, centre colour, centre material, headlining, carpet
LOOKS = {
    0: ('pleat', 0x3a2d25, 0x73583f, 'Cloth', 0xa8987c, 0x2a221d), 8: ('skai', 0x2b2422, 0x3c302a, 'Vinyl', 0xb3a68c, 0x231e1b),
    BREAK: ('pleat', 0x2b322c, 0x515a4c, 'Cloth', 0xa9a593, 0x22241f), CLUB: ('cloth', 0x38373c, 0x8c5c36, 'Cloth', 0xa7a39a, 0x28262a),
    NOVA: ('cloth', 0x34373c, 0x596370, 'Cloth', 0xa9a8a2, 0x232529), CIELO: ('cloth', 0x45484d, 0x767a7c, 'Cloth', 0xb0ada4, 0x2a2c2f),
    LIBERTA: ('cloth', 0x33373e, 0x4c5a72, 'Cloth', 0xa9a69c, 0x23262b), PAPUC: ('cloth', 0x303236, 0x50565c, 'Cloth', 0x9d9a92, 0x222325),
    TICO: ('cloth', 0x3a3e45, 0x5c6f80, 'Cloth', 0xaaa89f, 0x25282c), LASTUN: ('low', 0x57291f, 0x6d3527, 'Vinyl', 0xb8ab90, 0x211b18),
    TRABANT: ('low', 0x585f58, 0x868c80, 'Cloth', 0xb9b39e, 0x2a2c29), LOGAN: ('cloth', 0x3f4144, 0x67676a, 'Cloth', 0xafaca4, 0x2a2b2d),
    VOLGA: ('pleat', 0x4c211c, 0x6b342b, 'Cloth', 0xb5a88e, 0x2b1d19), SPORT: ('sport', 0x222326, 0x46484c, 'Cloth', 0x8f8b82, 0x1d1e20),
    VFTS: ('sport', 0x1c1c1e, 0x7d2620, 'Cloth', 0x8b877e, 0x19191a), R5: ('sport', 0x1d3a78, 0xa02a26, 'Cloth', 0x9b978e, 0x1a2f5c),
    W124: ('sport', 0x232427, 0x2e2f33, 'Vinyl', 0xa19c92, 0x202124), M3: ('sport', 0x222225, 0x3f4248, 'Cloth', 0x97948d, 0x1f1f21),
    TURBO: ('tomb', 0x241f1c, 0x6a3a2a, 'Cloth', 0x2b2826, 0x1c1917), D1100: ('low', 0x5d6469, 0x7b8489, 'Vinyl', 0xbab09a, 0x27282a),
    ARO10: ('cloth', 0x2b2e2c, 0x4d5449, 'Cloth', 0xa09c90, 0x222421), MALUCH: ('low', 0x34291f, 0x6d5036, 'Vinyl', 0xb2a68d, 0x221d19),
    TOURIST: ('low', 0x484d48, 0x7a7f72, 'Cloth', 0xb3ad9a, 0x262825), MOSKVICH: ('low', 0x5e241c, 0x74322a, 'Vinyl', 0xb7ab92, 0x241b18),
    SKODA: ('skai', 0x2c3742, 0x4c6072, 'Vinyl', 0xb0aa9b, 0x21252a), TX: ('pleat', 0x2d4556, 0x607a85, 'Cloth', 0xaaa593, 0x222c33),
    ACR: ('rally', 0x1a1b1d, 0x213044, 'Cloth', 0x2a2b2d, 0x151617),
}
MODERN = (NOVA, CIELO, LIBERTA, PAPUC, TICO, LOGAN, W124, M3, R5, CLUB, SPORT, ACR)
# Pieces of the reference that this module draws again.
OLD = {'saloon:194', 'saloon:197', 'saloon:208', 'saloon:220', 'saloon:221', 'saloon:222', 'saloon:223', 'saloon:224', 'saloon:225',
       'bodyPanels:251', 'bodyPanels:262', 'bodyPanels:273', 'bodyPanels:285', 'bodyPanels:300', 'bodyPanels:301', 'bodyPanels:302', 'bodyPanels:303',
       'cockpit:134', 'rally:219', 'rally:222', 'rally:223', 'rally:234', 'rally:251', 'rally:262', 'prize:120'}


def replaced(p):
    if not p.site:
        return False
    s = p.site[0]
    if s in OLD:
        return True
    name, _, line = s.partition(':')
    return name == 'runningGear' and line.isdigit() and 500 <= int(line) <= 627


# ------------------------------------------------------------------ soft forms
def smooth_normals(v, f):
    a = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    n = np.zeros_like(v)
    for k in range(3):
        np.add.at(n, f[:, k], a)
    return unit(n)


def upholster(v, f, zones, seam=None, grid=None):
    """Split one closed form into materials. zones: [(test(centres, normals), family, tint)], first match wins. `grid` adds columns to the centres."""
    n = smooth_normals(v, f)
    c = v[f].mean(1) if grid is None else np.concatenate([v[f].mean(1), grid[f].mean(1)], 1)
    fn = unit(np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]]))
    axis = np.abs(fn).argmax(1)
    pick = np.array([[2, 1], [0, 2], [0, 1]])[axis]
    uv = np.stack([np.take_along_axis(v[f][:, k], pick, 1) for k in range(3)], 1)
    shade = np.ones(len(v)) if seam is None else seam
    left = np.ones(len(f), bool)
    out = []
    for test, mat, tint in zones:
        hit = left & (test(c, fn) if test else True)
        left &= ~hit
        if mat is None or not hit.any():
            continue
        used, idx = np.unique(f[hit], return_inverse=True)
        out.append(Piece(v[used], idx.reshape(-1, 3), uv[hit], mat, tint, shade=shade[used], normals=n[used]))
    return out


def cushion(size, r, n, bend=None):
    """A rounded block centred on the origin, bent by `bend(p)`. Returns points, faces and the points before bending: an insert
    chosen by those ends on whole rows and columns."""
    W = np.asarray(size, float) / 2
    sides = []
    for a in range(3):
        i, j = (a + 1) % 3, (a + 2) % 3
        A, B = np.linspace(-1, 1, n[i] + 1), np.linspace(-1, 1, n[j] + 1)
        for s in (-1, 1):
            G = np.zeros((len(B), len(A), 3))
            G[..., a], G[..., i], G[..., j] = s, A[None], B[:, None]
            sides.append(sheet(G[::-1] if s < 0 else G))
    cube = join(sides).weld(1e-6)
    p = cube.v * W
    inner = np.clip(p, -W + r, W - r)
    d = p - inner
    p = inner + d / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9) * r
    return bend(p) if bend else p, cube.f, p


def groove(x, at, w):
    return np.exp(-((x - at) / w) ** 2)


def seat(style, look, prize=False):
    """One front seat about x = 0, in cabin space. Returns pieces."""
    kind, main, centre, cloth, *_ = look
    sport = kind in ('sport', 'tomb', 'rally')
    out = []
    w = 0.505
    step = 0.043 if kind != 'cloth' else 0.085
    side = 0.045 if sport else 0.014

    # Seat cushion.
    def sit(p):
        x, y, z = p.T
        up = smoothstep((y + 0.01) / 0.06)
        lift = side * smoothstep((np.abs(x) - 0.15) / 0.055) * smoothstep((0.262 - np.abs(x)) / 0.03 + 0.55)
        dish = -0.014 * np.exp(-(x / 0.16) ** 2) * np.exp(-((z - 0.07) / 0.17) ** 2)
        nose = -0.022 * smoothstep((-z - 0.17) / 0.09)
        line = 0.0
        inside = (np.abs(x) < 0.168) & (np.abs(z) < 0.205)
        if kind in ('pleat', 'skai', 'low', 'sport'):
            k = (z + 0.205) / step
            line = -0.0055 * np.exp(-(((k - np.round(k)) * step) / 0.0042) ** 2) * inside
        line = line - 0.006 * (groove(np.abs(x), 0.172, 0.004) * (np.abs(z) < 0.22) + groove(np.abs(z), 0.212, 0.005) * (np.abs(x) < 0.172))
        return np.stack([x, y + up * (lift + dish + nose + line), z - 0.012 * smoothstep(-y / 0.05) * np.sign(z) * (np.abs(z) > 0.2)], 1)
    v, f, _ = cushion((w, 0.15, 0.53), 0.036, (44, 8, 66), sit)
    v = v + [0, 0.432, -0.105]
    low = lambda c, n: n[:, 1] < -0.8
    mid = lambda c, n: (np.abs(c[:, 0]) < 0.171) & (np.abs(c[:, 2] + 0.105) < 0.211) & (n[:, 1] > 0.5)
    out += upholster(v, f, [(low, None, 0), (mid, cloth, centre), (None, 'Vinyl', main)])

    # Backrest. Its front follows the line the original's backrest has.
    tall = 0.72 if kind == 'tomb' else 0.53
    cy = 0.46 + tall / 2

    def lean(p):
        x, y, z = p.T
        t = (y + tall / 2) / tall
        ahead = smoothstep((0.0 - z) / 0.05)
        wing = side * 1.15 * smoothstep((np.abs(x) - 0.15) / 0.05) * np.sin(np.clip(t * 1.25, 0, 1) * np.pi) ** 0.6 if sport else 0.012 * smoothstep((np.abs(x) - 0.15) / 0.05)
        lumbar = 0.012 * np.exp(-((t - 0.3) / 0.17) ** 2) * np.exp(-(x / 0.17) ** 2)
        line = 0.0
        inside = (np.abs(x) < 0.158) & (t > 0.08) & (t < (0.62 if kind == 'tomb' else 0.9))
        if kind in ('skai', 'sport', 'low', 'tomb', 'pleat'):
            across = kind != 'pleat'
            k = (y if across else x) / step
            line = -0.0055 * np.exp(-(((k - np.round(k)) * step) / 0.0042) ** 2) * inside
        line = line - 0.006 * (groove(np.abs(x), 0.163, 0.004) * (t > 0.06) * (t < 0.92) + groove(t, 0.92 if kind != 'tomb' else 0.63, 0.008) * (np.abs(x) < 0.163))
        narrow = 1 - (0.40 * smoothstep((t - 0.72) / 0.16) if kind == 'tomb' else 0.10 * smoothstep((t - 0.55) / 0.45))
        zz = z - ahead * (wing + lumbar + line)
        return np.stack([x * narrow, y, zz + 0.03 * smoothstep((t - 0.55) / 0.5)], 1)
    v, f, rest = cushion((w - 0.02, tall, 0.118), 0.034, (44, 60, 8), lean)
    a = 0.262
    c, s = np.cos(a), np.sin(a)
    centre_at = np.array([0, cy, 0.0586 + (cy - 0.73) * 0.268 + 0.064])
    turn = lambda p: np.stack([p[:, 0], p[:, 1] * c - p[:, 2] * s, p[:, 1] * s + p[:, 2] * c], 1) + centre_at
    v = turn(v)
    top = 0.62 if kind == 'tomb' else 0.92

    def panel(q, n):
        t = q[:, 4] / tall + 0.5
        return (np.abs(q[:, 3]) < 0.162) & (t > 4 / 60) & (t < top) & (q[:, 5] < -0.05)
    out += upholster(v, f, [(panel, cloth, centre), (None, 'Vinyl', main)], grid=rest)
    # Piping round the front of the backrest.
    if kind in ('pleat', 'skai', 'low') or style in (ACR, M3):
        loop = rounded_rect(w - 0.062, tall - 0.045, 0.05, 6)
        q = np.stack([loop[:, 0] * (1 - 0.10 * smoothstep((loop[:, 1] / tall + 0.5 - 0.55) / 0.45)), loop[:, 1], np.full(len(loop), -0.0535)], 1)
        q[:, 2] += 0.03 * smoothstep((q[:, 1] / tall + 0.5 - 0.55) / 0.5) - 0.012 * (kind not in ('sport',))
        out.append(tube(turn(q), 0.0042, 8, closed=True, mat='Vinyl', tint=0xb8231c if style == M3 else 0x15110f if style != 8 else 0xcfc4ae))
    # Headrest on two posts.
    if kind not in ('low', 'tomb'):
        def soft(p):
            x, y, z = p.T
            seam = 0.005 * (z < -0.03) * (groove(np.abs(x), 0.1069, 0.004) * (np.abs(y) < 0.056) + groove(np.abs(y), 0.0547, 0.004) * (np.abs(x) < 0.108))
            return np.stack([x * (1 - 0.12 * smoothstep(y / 0.09)), y, z + seam - 0.012 * np.exp(-(x / 0.09) ** 2) * (z < 0) * -1 + 0.02 * smoothstep(y / 0.1)], 1)
        v, f, rest = cushion((0.285, 0.175, 0.098), 0.036, (48, 32, 10), soft)
        v = v + [0, 1.098, 0.2]
        face = lambda q, n: (np.abs(q[:, 3]) < 0.107) & (np.abs(q[:, 4]) < 0.055) & (q[:, 5] < -0.04)
        out += upholster(v, f, [(face, cloth, centre), (None, 'Vinyl', main)], grid=rest)
        for x in (-0.072, 0.072):
            out.append(rod((x, 0.95, 0.168), (x, 1.05, 0.195), 0.0062, n=12, mat='Chrome', tint=0xb0b2b0))
            out.append(lathe([(0.0, 0.0), (0.0, 0.013), (0.006, 0.011), (0.007, 0.0)], 16, axis='y', mat='Plastic', tint=0x17181a).moved(lambda q, x=x: q + [x, 0.972, 0.172]))
    # Valance, runners, recliner.
    out.append(box((0, 0.352, -0.10), (0.44, 0.05, 0.44), 0.01, mat='Plastic', tint=0x1b1a1a))
    for x in (-0.19, 0.19):
        out.append(box((x, 0.345, -0.08), (0.032, 0.022, 0.56), 0.004, mat='Steel', tint=0x5b5d5c))
    for x in (-0.262, 0.262):
        out.append(rod((x * 0.93, 0.475, 0.1), (x * 1.02, 0.475, 0.1), 0.031, n=28, chamfer=0.004, mat='Plastic', tint=0x1d1d1f))
    out.append(tube(spline([(-0.05, 0.34, -0.345), (-0.05, 0.352, -0.385), (0.05, 0.352, -0.385), (0.05, 0.34, -0.345)], 6), 0.0055, 8, mat='Steel', tint=0x3a3b3c))
    return out


def bucket(look):
    """The rally car's one-piece seat about x = 0: a moulded shell with a quilted middle, high sides and wings at the shoulders.
    Heights, widths and lean are the original's."""
    _, pad, centre, cloth, *_ = look
    # Height, half width, middle of the thickness, how far the sides stand ahead of the middle.
    rows = np.array([(0.455, 0.226, 0.082, 0.045), (0.60, 0.219, 0.108, 0.050), (0.727, 0.216, 0.132, 0.047), (0.83, 0.230, 0.148, 0.056), (0.895, 0.236, 0.158, 0.068),
                     (0.94, 0.212, 0.167, 0.040), (0.985, 0.158, 0.174, 0.012), (1.03, 0.130, 0.182, 0.006), (1.10, 0.130, 0.198, 0.012), (1.182, 0.122, 0.216, 0.006)])
    fine = spline(rows, 12)
    lo, hi = rows[0, 0], rows[-1, 0]
    at = lambda y, k: np.interp(y, fine[:, 0], fine[:, k])
    across = lambda x: smoothstep((np.abs(x) - 0.58) / 0.24)
    quilt = lambda k: np.exp(-(((k - np.round(k)) * 0.062) / 0.0042) ** 2)

    def back(p):
        x, y, z = p.T
        h = y + (lo + hi) / 2
        ahead = smoothstep((0.012 - z) / 0.05)
        inside = (np.abs(x) < 0.61) & (h > 0.50) & (h < 1.15)
        line = 0.0045 * quilt(h / 0.062) * inside + 0.006 * groove(np.abs(x), 0.625, 0.016) * smoothstep((1.152 - h) / 0.03)
        belly = 0.010 * np.exp(-((h - 0.62) / 0.09) ** 2) * (1 - x ** 2)
        lip = 0.010 * smoothstep((np.abs(x) - 0.9) / 0.1)
        return np.stack([x * at(h, 1), h, z + at(h, 2) + ahead * (line - belly - at(h, 3) * across(x) + lip)], 1)
    v, f, rest = cushion((2.0, hi - lo, 0.118), 0.034, (2 * 32, 84, 8), None)
    # The block is two units wide while it is rounded, so its edges are rounded again at the width they get.
    edge = np.clip((np.abs(rest[:, 0]) - 0.78) / 0.22, 0, 1)
    turn = 1 - 0.5 * edge ** 3
    u = np.clip(rest[:, 0], -1, 1)
    p = np.stack([u, rest[:, 1], rest[:, 2] * turn], 1)
    # Rounded shoulders on the head piece.
    top = np.clip((rest[:, 1] - (hi - lo) / 2 + 0.05) / 0.05, 0, 1)
    p[:, 0] *= 1 - 0.30 * (1 - np.sqrt(np.maximum(0, 1 - top ** 2)))
    v = back(p)
    front = lambda q, n: (np.abs(q[:, 3]) < 0.625) & (np.abs(q[:, 4]) < (hi - lo) / 2 - 0.035) & (q[:, 5] < -0.05)
    shell = lambda q, n: q[:, 5] > 0.02
    out = upholster(v, f, [(front, cloth, centre), (shell, 'Plastic', 0x1a1c1f), (None, 'Vinyl', pad)], grid=rest)

    def sit(p):
        x, y, z = p.T
        up = smoothstep((y + 0.01) / 0.05)
        side = 0.085 * smoothstep((np.abs(x) - 0.142) / 0.045) * smoothstep((z + 0.245) / 0.10)
        inside = (np.abs(x) < 0.146) & (np.abs(z) < 0.2)
        line = -0.0045 * quilt(z / 0.062) * inside - 0.006 * groove(np.abs(x), 0.1500, 0.004)
        dish = -0.012 * np.exp(-(x / 0.13) ** 2) * np.exp(-((z - 0.05) / 0.15) ** 2)
        nose = 0.012 * smoothstep((-z - 0.12) / 0.08) - 0.026 * smoothstep((-z - 0.19) / 0.05)
        return np.stack([x * (1 - 0.05 * smoothstep(-y / 0.06)), y + up * (side + line + dish + nose), z], 1)
    v, f, rest = cushion((0.48, 0.165, 0.48), 0.034, (64, 10, 60), sit)
    v = v + [0, 0.42, -0.105]
    mid = lambda q, n: (np.abs(q[:, 3]) < 0.150) & (np.abs(q[:, 5]) < 0.2) & (q[:, 4] > 0.07)
    out += upholster(v, f, [(lambda q, n: q[:, 4] < -0.06, None, 0), (mid, cloth, centre), (None, 'Vinyl', pad)], grid=rest)
    # Side mounts on the floor.
    for x in (-0.215, 0.215):
        out.append(box((x, 0.352, -0.10), (0.006, 0.07, 0.36), 0.002, mat='Steel', tint=0x4c4f50))
    return out


def bench(look, lo, hi, blo, bhi):
    """Rear seat inside the boxes the original gave it."""
    kind, main, centre, cloth, *_ = look
    out = []
    size = hi - lo
    size[1] = max(size[1], 0.16)
    n = (72, 8, 44)
    bays = (-0.25, 0.25)

    def sit(p):
        x, y, z = p.T
        u = x / size[0]
        up = smoothstep(y / 0.05)
        line = 0
        k = (z + size[2] / 2) / 0.05
        inside = np.minimum(np.abs(u - bays[0]), np.abs(u - bays[1])) < 0.17
        if kind != 'cloth':
            line = -0.005 * np.exp(-(((k - np.round(k)) * 0.05) / 0.0045) ** 2) * inside * (np.abs(z) < size[2] * 0.4)
        dish = -0.016 * np.minimum(1, np.exp(-((u - bays[0]) / 0.13) ** 2) + np.exp(-((u - bays[1]) / 0.13) ** 2))
        seam = -0.006 * sum(groove(np.abs(u - b), 0.17, 0.004) for b in bays)
        return np.stack([x, y + up * (dish + line + seam), z], 1)
    v, f, _ = cushion(size, 0.04, n, sit)
    v = v + (lo + hi) / 2 + [0, 0.012, 0]
    W = size[0]
    zone = lambda c, q: (np.minimum(np.abs(c[:, 0] / W - bays[0]), np.abs(c[:, 0] / W - bays[1])) < 0.17) & (q[:, 1] > 0.5)
    out += upholster(v, f, [(lambda c, q: q[:, 1] < -0.8, None, 0), (zone, cloth, centre), (None, 'Vinyl', main)])
    tall = bhi[1] - blo[1] + 0.03
    slope = 0.36
    width = bhi[0] - blo[0]

    def lean(p):
        x, y, z = p.T
        u = x / width
        k = y / 0.05
        ahead = smoothstep(-z / 0.04)
        inside = np.minimum(np.abs(u - bays[0]), np.abs(u - bays[1])) < 0.17
        line = -0.005 * np.exp(-(((k - np.round(k)) * 0.05) / 0.0045) ** 2) * inside * (np.abs(y) < tall * 0.4) if kind != 'cloth' else 0
        dish = -0.012 * np.minimum(1, np.exp(-((u - bays[0]) / 0.13) ** 2) + np.exp(-((u - bays[1]) / 0.13) ** 2))
        seam = -0.006 * sum(groove(np.abs(u - b), 0.17, 0.004) for b in bays)
        return np.stack([x, y, z - ahead * (line + dish + seam) + slope * y], 1)
    v, f, rest = cushion((width, tall, 0.13), 0.04, (72, 30, 8), lean)
    v = v + [(blo[0] + bhi[0]) / 2, (blo[1] + bhi[1]) / 2, bhi[2] - 0.06 - slope * tall / 2]
    zone = lambda c, q: (np.minimum(np.abs(c[:, 3] / width - bays[0]), np.abs(c[:, 3] / width - bays[1])) < 0.17) & (np.abs(c[:, 4]) < tall / 2 - 0.02) & (c[:, 5] < -0.04)
    out += upholster(v, f, [(zone, cloth, centre), (None, 'Vinyl', main)], grid=rest)
    return out


# ----------------------------------------------------------------- door trims
def inner_x(F, Z, Y, y0):
    """Where the trim stands, across the car: nearly flat, and closer to the glass at the top."""
    t = np.clip((Y - y0) / (F.belt(Z) + 0.002 - y0), 0, 1)
    top = F.base(Z) - 0.024
    low = F.half(Z, y0 + 0.05) - 0.068
    return np.minimum(mix(np.minimum(low, top + 0.03), top, smoothstep((t - 0.35) / 0.65)), F.half(Z, Y) - 0.04)


def card(F, z0, z1, look, modern, lead):
    """The inside of one right-hand door or rear side, from the hinge at z0 to the lock at z1."""
    kind, main, centre, cloth, _, carpet = look
    out = []
    nz, ny = max(24, int((z1 - z0) / 0.014)), 58
    zs = np.linspace(z0 + 0.012, z1 - 0.012, nz + 1)
    y0 = F.sill + 0.045
    yt = F.belt(zs) + 0.002
    t = np.linspace(0, 1, ny + 1)[:, None]
    Y = y0 + (yt[None] - y0) * t
    Z = np.repeat(zs[None], ny + 1, 0)
    top = F.base(zs) - 0.024
    X = inner_x(F, Z, Y, y0)
    # Relief towards the cabin.
    e = np.minimum(np.minimum(Z - zs[0], zs[-1] - Z), Y - y0)
    d = 0.010 * smoothstep(e / 0.012)
    from_top = yt[None] - Y
    d = d + 0.017 * np.sin(np.clip(from_top / 0.085, 0, 1) * np.pi) ** 0.7
    # The insert follows whole rows and columns, so its seam is clean although the waistline rises.
    tall = float(yt.mean()) - y0
    cols = [int(round(q * nz)) / nz for q in (0.055 / (z1 - z0), 1 - 0.055 / (z1 - z0))]
    lines = [int(round(q * ny)) / ny for q in ((0.17 if modern else 0.13) / tall, 1 - 0.125 / tall)]
    U = (Z - zs[0]) / (zs[-1] - zs[0])
    T = np.repeat(t, nz + 1, 1)
    za, zb = (zs[0] + q * (zs[-1] - zs[0]) for q in cols)
    inside = (U > cols[0]) & (U < cols[1]) & (T > lines[0]) & (T < lines[1])
    if kind in ('pleat', 'skai', 'low'):
        k = (Z - za) / 0.036
        d = d + inside * (0.004 - 0.005 * np.exp(-(((k - np.round(k)) * 0.036) / 0.0042) ** 2))
    else:
        d = d + inside * 0.003
    across = np.minimum(np.abs(U - cols[0]), np.abs(U - cols[1])) * (zs[-1] - zs[0]) + 9 * ((T < lines[0] - 1e-6) | (T > lines[1] + 1e-6))
    along = np.minimum(np.abs(T - lines[0]), np.abs(T - lines[1])) * tall + 9 * ((U < cols[0] - 1e-6) | (U > cols[1] + 1e-6))
    border = np.minimum(across, along)
    d = d - 0.004 * np.exp(-(border / 0.004) ** 2)
    P = np.stack([X - d, Y, Z], -1)
    v, f = P.reshape(-1, 3), grid_faces(nz, ny)
    face = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    if face[:, 0].sum() > 0:
        f = f[:, ::-1]
    test = lambda c, n: (c[:, 3] > cols[0]) & (c[:, 3] < cols[1]) & (c[:, 4] > lines[0]) & (c[:, 4] < lines[1])
    foot = lambda c, n: c[:, 4] < round(0.09 / tall * ny) / ny
    out += upholster(v, f, [(test, cloth, centre), (foot, 'Carpet' if modern else 'Vinyl', carpet if modern else main), (None, 'Vinyl', main)], grid=np.stack([U.ravel(), T.ravel()], 1))
    # Capping between the card and the glass.
    rows = np.array([np.stack([top - 0.012, yt, zs], -1), np.stack([top + 0.004, yt + 0.006, zs], -1), np.stack([top + 0.018, yt + 0.003, zs], -1)])
    n = np.tile([0.0, 1.0, 0.0], (3, len(zs), 1))
    out.append(patch(rows, n, 'Rubber', 0x17181a))
    # A bright strip under the roll on the older cars.
    if not modern:
        q = np.stack([np.interp(zs, zs, X[int(ny * 0.8)]) - 0.012, yt - 0.108, zs], 1)[3:-3]
        out.append(tube(q, 0.0032, 8, mat='Chrome', tint=0xc0c2be))
    x_at = lambda y, z: float(np.interp(z, zs, P[np.abs(Y[:, nz // 2] - y).argmin(), :, 0]))
    trim = 0x17181a if modern else 0x201b18
    long = z1 - z0 > 0.6
    # Armrest with a finger well.
    az, ay = (z0 + z1) / 2 + (0.04 if lead else 0.0), y0 + (float(yt.mean()) - y0) * 0.60
    if long:
        def rest(p):
            x, y, z = p.T
            return np.stack([x, y - 0.012 * smoothstep((z + 0.05) / 0.2) * (y > 0) + 0.012 * smoothstep((-z - 0.05) / 0.1), z], 1)
        v, f, _ = cushion((0.066, 0.052, 0.34), 0.019, (8, 8, 26), rest)
        out += upholster(v + [x_at(ay, az) - 0.022, ay, az], f, [(None, 'Vinyl', main)])
        out.append(box((x_at(ay, az) - 0.025, ay + 0.029, az - 0.09), (0.03, 0.006, 0.085), 0.003, mat='Plastic', tint=0x0c0c0d))
    # Window winder.
    wz, wy = (z0 + (0.27 if lead else 0.24)), y0 + (float(yt.mean()) - y0) * 0.44
    x = x_at(wy, wz) - 0.004
    bright = 'Plastic' if modern else 'Chrome'
    tone = 0x1c1d1f if modern else 0xc0c2be
    out.append(lathe([(0, 0.0), (0, 0.027), (-0.004, 0.026), (-0.007, 0.018), (-0.016, 0.013), (-0.018, 0.0)], 28, mat=bright, tint=tone).moved(lambda q: q * [1, 1, 1] + [x, wy, wz]))
    a = 0.6 if lead else 2.4
    tip = np.array([x - 0.026, wy + np.sin(a) * 0.092, wz + np.cos(a) * 0.092])
    out.append(sweep(spline([(x - 0.013, wy, wz), (x - 0.022, mix(wy, tip[1], 0.45), mix(wz, tip[2], 0.45)), tuple(tip)], 8), rounded_rect(0.017, 0.007, 0.003, 3), mat=bright, tint=tone))
    out.append(lathe([(0, 0.0), (0, 0.0095), (-0.006, 0.0125), (-0.022, 0.0135), (-0.027, 0.0105), (-0.0285, 0.0)], 22, mat='Plastic' if modern else 'Bakelite', tint=0x101113 if modern else 0x1a1410).moved(lambda q: q + tip))
    # Latch handle in its cup.
    hz, hy = (z0 + 0.17 if modern else z1 - 0.2), y0 + (float(yt.mean()) - y0) * 0.755
    x = x_at(hy, hz)
    out.append(box((x + 0.004, hy, hz), (0.012, 0.052, 0.125), 0.005, mat='Plastic', tint=trim))
    out.append(box((x - 0.0025, hy, hz), (0.004, 0.036, 0.105), 0.002, mat='Plastic', tint=0x0a0a0b))
    out.append(sweep(spline([(x - 0.004, hy, hz + 0.045), (x - 0.013, hy, hz + 0.02), (x - 0.016, hy - 0.001, hz - 0.045)], 8), rounded_rect(0.02, 0.006, 0.0028, 3), side=(0, 1, 0), mat=bright if modern else 'Chrome', tint=0x2a2b2d if modern else tone))
    # Lock pin.
    pz = z1 - 0.055
    px = float(np.interp(pz, zs, top)) - 0.004
    py = float(np.interp(pz, zs, yt))
    out.append(rod((px, py - 0.004, pz), (px, py + 0.018, pz), 0.0036, 0.0048, mat='Plastic', tint=0x141416))
    # Pocket or speaker low down.
    if modern and lead:
        q = np.array([x_at(y0 + 0.09, z0 + 0.2) - 0.004, y0 + 0.1, z0 + 0.15])
        out.append(lathe([(0, 0.0), (-0.006, 0.0), (-0.0065, 0.058), (-0.010, 0.064), (-0.008, 0.071), (0, 0.073)], 40, mat='Plastic', tint=0x141516).moved(lambda p: p + q))
        for r in (0.018, 0.031, 0.044, 0.056):
            ring = np.linspace(0, 2 * np.pi, 41)[:-1]
            out.append(tube(np.stack([np.full(40, q[0] - 0.0085), q[1] + r * np.cos(ring), q[2] + r * np.sin(ring)], 1), 0.0022, 6, closed=True, mat='Plastic', tint=0x232426))
        pc = (z0 + z1) / 2 + 0.16
        w2 = max(0.2, (z1 - z0) * 0.42)
        px = x_at(y0 + 0.07, pc)
        out.append(box((px - 0.032, y0 + 0.062, pc), (0.012, 0.115, w2), 0.005, 3, mat='Plastic', tint=main))
        out.append(box((px - 0.018, y0 + 0.012, pc), (0.036, 0.012, w2), 0.004, mat='Plastic', tint=main))
        for s in (-1, 1):
            out.append(box((px - 0.016, y0 + 0.06, pc + s * (w2 / 2 - 0.005)), (0.036, 0.11, 0.01), 0.003, mat='Plastic', tint=main))
    return out


def skins(F, outer, z0, z1):
    """Painted inner pressing and the four edges of a door, from the outer panel's shut lines."""
    out = []
    zs = np.linspace(z0 + 0.007, z1 - 0.007, 24)
    y0 = F.sill + 0.008
    rows = []
    for t in np.linspace(0, 1, 9):
        y = y0 + (F.belt(zs) - 0.006 - y0) * t
        rows.append(np.stack([inner_x(F, zs, y, F.sill + 0.045) + 0.006, y, zs], -1))
    P = np.array(rows)
    out.append(patch(P, np.tile([-1.0, 0, 0], (*P.shape[:2], 1)), 'Paint', F.color))
    for k, s in ((0, -1.0), (-1, 1.0)):
        edge = P[:, k]
        a = np.stack([F.half(edge[:, 2], edge[:, 1]) - 0.010, edge[:, 1], edge[:, 2]], -1)
        out.append(patch(np.array([mix(edge, a, t) for t in (0, 0.5, 1)]), np.tile([0, 0, s], (3, len(edge), 1)), 'Paint', F.color))
        # Weather strip round the edge.
        out.append(tube(np.stack([edge[:, 0] + 0.012, edge[:, 1], edge[:, 2] + s * 0.001], 1), 0.0055, 8, mat='Rubber', tint=0x131415))
    b = np.stack([F.half(zs, y0) - 0.010, np.full(len(zs), y0), zs], -1)
    out.append(patch(np.array([mix(P[0], b, t) for t in (0, 0.5, 1)]), np.tile([0, -1.0, 0], (3, len(zs), 1)), 'Paint', F.color))
    # Lock plate.
    z = z1 - 0.0065
    x = float(F.half(z, 0.62)) - 0.032
    out.append(box((x, 0.62, z), (0.028, 0.075, 0.003), 0.001, mat='Steel', tint=0xa3a5a2))
    out.append(box((x + 0.002, 0.62, z + 0.004), (0.012, 0.03, 0.012), 0.002, mat='Steel', tint=0x77797a))
    return out


# -------------------------------------------------------------------- floor
def floor(F, look, base, single):
    """Carpet tub, tunnel, toe board, sill plates and ribbed mats. `base` moves cabin space to the car."""
    carpet = look[5]
    out = []
    fire = max(F.frontGlass - 0.17, -F.end + 0.3)
    y = base((0, 0.338, 0))[1]
    back = base((0, 0, 0.55))[2] if not single else base((0, 0, 0.36))[2]
    w = F.wide - 0.105
    xs = np.unique(np.concatenate([np.linspace(-w, w, 41), np.linspace(-0.15, 0.15, 23)]))
    toe = fire + 0.27
    zs = np.concatenate([np.linspace(fire, toe, 9)[:-1], np.linspace(toe, back, 34)])
    X, Z = np.meshgrid(xs, zs)
    hump = 0.165 * smoothstep((0.135 - np.abs(X)) / 0.055)
    ramp = 0.30 * smoothstep((toe - Z) / 0.27) ** 1.2
    sill = 0.045 * smoothstep((np.abs(X) - w + 0.05) / 0.05)
    Y = y + np.maximum(hump, ramp) + sill
    P = np.stack([X, Y, Z], -1)
    p = sheet(P, mat='Carpet', tint=carpet)
    p.shade = np.clip(0.45 + 0.55 * smoothstep((Z - toe + 0.1) / 0.5), 0, 1).ravel()
    face = np.cross(p.v[p.f[:, 1]] - p.v[p.f[:, 0]], p.v[p.f[:, 2]] - p.v[p.f[:, 0]])
    if face[:, 1].sum() < 0:
        p.flip()
    out.append(p)
    # Bulkhead above the toe board.
    q = np.array([np.stack([np.linspace(-w, w, 9), np.full(9, h), np.full(9, fire + 0.004)], -1) for h in np.linspace(y + 0.24, float(F.belt(F.frontGlass)) - 0.02, 5)])
    out.append(patch(q, np.tile([0, 0, 1.0], (5, 9, 1)), 'Under', 0x1b1b1c))
    # Kick panels beside the footwells.
    for s in (-1, 1):
        z = np.linspace(fire, F.doorStart + 0.02, 8)
        q = np.array([np.stack([s * (np.minimum(F.half(z, h), F.base(z) + 0.03) - 0.055), np.full(8, h), z], -1) for h in np.linspace(y, float(F.belt(F.frontGlass)) - 0.04, 6)])
        out.append(patch(q, np.tile([-s * 1.0, 0, 0], (6, 8, 1)), 'Vinyl', look[1]))
    # Scuff plates.
    ends = [(F.doorStart + 0.05, F.doorEnd - 0.04)] + ([] if F.twoDoor or F.pickup else [(F.doorEnd + 0.05, F.rearEnd - 0.04)])
    for a, b in ends:
        for s in (-1, 1):
            z = np.linspace(a, b, 14)
            x = F.half(z, F.sill) - 0.042
            rows = [np.stack([s * (x + dx), np.full(14, F.sill + 0.006 + (0.0016 if k % 2 else 0)), z], -1) for k, dx in enumerate(np.linspace(-0.032, 0.026, 11))]
            out.append(patch(np.array(rows), np.tile([0, 1.0, 0], (11, 14, 1)), 'Steel', 0xa9aaa6))
            z = np.linspace(F.doorStart, ends[-1][1] + 0.04, 16)
            q = np.array([np.stack([s * (F.half(z, F.sill) - 0.072), np.linspace(y + 0.02, F.sill + 0.006, 4)[k] * np.ones(16), z], -1) for k in range(4)])
            out.append(patch(q, np.tile([-s * 1.0, 0, 0], (4, 16, 1)), 'Paint', F.color))
    # Rubber mats with ribs.
    for s in (-1, 1):
        cx = base((s * 0.367, 0, 0))[0]
        for za, zb in ((toe + 0.01, base((0, 0, -0.36))[2]), (base((0, 0, 0.27))[2], back - 0.02)):
            if zb - za < 0.12 or (single and za > 0.1):
                continue
            z = np.linspace(za, zb, max(8, int((zb - za) / 0.006)))
            x = np.linspace(cx - 0.17, cx + 0.17, 9)
            X, Z = np.meshgrid(x, z)
            rim = np.minimum(np.minimum(X - x[0], x[-1] - X), np.minimum(Z - za, zb - Z))
            h = 0.007 + np.where(rim < 0.02, 0.005, 0.0024 * (np.arange(len(z)) % 3 == 0)[:, None])
            q = sheet(np.stack([X, y + h, Z], -1), mat='Rubber', tint=0x1a1b1b)
            face = np.cross(q.v[q.f[:, 1]] - q.v[q.f[:, 0]], q.v[q.f[:, 2]] - q.v[q.f[:, 0]])
            if face[:, 1].sum() < 0:
                q.flip()
            out.append(q)
    return out


def headlining(shell, look, modern):
    """Cloth under the roof with its bows, plus the rail covers and the interior lamp."""
    F = shell.form
    Q, N = shell.roof_grid
    rows = Q.shape[0]
    t = np.linspace(0, 1, rows)[:, None]
    length = Q[:, 20, 2]
    bow = (length - length[0]) / 0.29
    P = Q - N * 0.024
    P[..., 1] -= (0.004 * np.exp(-(((bow - np.round(bow)) * 0.29) / 0.012) ** 2))[:, None] if not modern else 0
    keep = slice(1, rows - 1)
    p = patch(P[keep], -N[keep], 'Cloth' if modern else 'Vinyl', look[4])
    p.shade = np.clip(0.55 + 0.45 * np.minimum(t[keep], 1 - t[keep]) * 6, 0, 1).repeat(Q.shape[1], 1).ravel()
    out = [p]
    # Interior lamp in the middle of the roof.
    mid = P[rows // 2, Q.shape[1] // 2]
    out.append(box(mid + [0, -0.007, 0], (0.075, 0.018, 0.11), 0.007, 3, mat='Plastic', tint=0xd9d4c5 if not modern else 0x2b2c2e))
    out.append(box(mid + [0, -0.0165, 0.008], (0.058, 0.007, 0.07), 0.003, 3, mat='Bulb', tint=0xe6e0cc))
    # Grab handles over the passenger's side and the back.
    if modern or F.style in (VOLGA, SKODA):
        for s, z in ((1, F.header + 0.3), (1, F.header + 1.0), (-1, F.header + 1.0)):
            if z > F.back - 0.2:
                continue
            x = float(F.side_half(z, F.eave)) - 0.045
            q = spline([(s * x, F.eave - 0.0, z - 0.09), (s * (x - 0.022), F.eave - 0.024, z - 0.07), (s * (x - 0.022), F.eave - 0.024, z + 0.07), (s * x, F.eave - 0.0, z + 0.09)], 6)
            out.append(tube(q, 0.0085, 10, mat='Plastic', tint=look[1]))
    return out


def linings(side, mid, look, modern, color):
    """Inner faces for the pillars and window frames, which the player sees all the time."""
    out = {}
    for group in (side, mid):
        for name, pieces in group.items():
            for p in pieces:
                if p.mat != 'Paint' or p.normals is None or p is mid['Body'][0]:
                    continue
                q = p.copy()
                q.v = q.v - q.normals * 0.0145
                q.flip()
                door = name.startswith('Door')
                if not door or modern:
                    q.mat, q.tint = 'Vinyl', Piece([[0, 0, 0]], [[0, 0, 0]], tint=0x1d1e20 if modern else look[1]).tint
                q.shade = np.full(len(q.v), 0.75)
                out.setdefault(name, []).append((q, group is side))
    return out


# ------------------------------------------------------------------ controls
def controls(b, style, look, modern, at):
    """Pedals, gear lever and handbrake as moving parts. `at`: the driver's x, the floor, the pads' z, and the pivots."""
    kind = look[0]
    x0, y, zp = at['x'], at['floor'], at['pads']
    rows = {}
    for name, dx, w, h in (('Clutch', -0.115, 0.056, 0.05), ('Brake', -0.01, 0.062, 0.05), ('Throttle', 0.095, 0.045, 0.105)):
        x = x0 + dx
        pivot = np.array([x, y + 0.27, zp - 0.065])
        pad = np.array([x, y + (0.115 if name != 'Throttle' else 0.10), zp])
        part = b.part('Pedal' + name, 'cabin', pivot, axis=[1, 0, 0], open=0.32 if name != 'Throttle' else 0.24)
        part.add(sweep(spline([tuple(pivot), tuple(mix(pivot, pad, 0.5) + [0, 0, 0.018]), tuple(pad + [0, 0.005, -0.012])], 8), rounded_rect(0.018, 0.008, 0.003, 2), side=(1, 0, 0), mat='Steel', tint=0x2f3031))
        tilt = 0.45
        c, s = np.cos(tilt), np.sin(tilt)
        lay = lambda q, pad=pad: np.stack([q[:, 0], q[:, 1] * c - q[:, 2] * s, q[:, 1] * s + q[:, 2] * c], 1) + pad
        part.add(box((0, 0, 0), (w, h, 0.010), 0.004, 3, mat='Rubber', tint=0x191a1a).moved(lay))
        for k in range(int(h / 0.0085) - 1):
            part.add(box((0, -h / 2 + 0.0085 * (k + 1), 0.0055), (w - 0.012, 0.0034, 0.004), 0.0012, mat='Rubber', tint=0x202121).moved(lay))
        if kind in ('sport', 'rally', 'tomb') and name != 'Throttle':
            part.add(box((0, 0, 0.0065), (w - 0.006, h - 0.006, 0.0022), 0.001, mat='Steel', tint=0xb2b4b1).moved(lay))
        rows[name.lower()] = dict(part='Pedal' + name, pivot=[round(float(v), 4) for v in pivot], axis=[1, 0, 0], travel=0.32 if name != 'Throttle' else 0.24)
    b.info['pedals'] = rows
    # Gear lever: gaiter, bent stick and a knob with the gate on it.
    foot, knob = np.array(at['foot'], float), np.array(at['knob'], float)
    gate = '4' if style in (0, 8, BREAK, CLUB, LASTUN, TRABANT, MOSKVICH, SKODA, D1100, MALUCH, TOURIST, VOLGA, ARO10, TX, TURBO) else '5'
    lever = b.part('GearLever', 'cabin', foot, axis=[1, 0, 0])
    lever.add(tube(spline([tuple(foot - [0, 0.02, 0]), tuple(mix(foot, knob, 0.45) + [0, 0.0, -0.014]), tuple(knob - [0, 0.02, 0.004])], 8), 0.0068, 12, mat='Chrome' if not modern else 'Steel', tint=0xb0b2b0 if not modern else 0x26272a))
    if kind in ('sport', 'tomb', 'cloth', 'rally'):
        def grip(p):
            return p * np.array([1, 1, 1]) * (1 - 0.16 * smoothstep(-p[:, 1:2] / 0.05))
        v, f, _ = cushion((0.042, 0.082, 0.046), 0.018, (10, 16, 10), grip)
        lever.add(*upholster(v + knob, f, [(None, 'Vinyl', 0x161618)]))
    else:
        lever.add(ellipsoid(knob, (0.0245, 0.0265, 0.0245), 28, mat='Bakelite', tint=0x17120f if style not in (0,) else 0x3a1210))
    top = knob + [0, 0.0268 if kind not in ('sport', 'tomb', 'cloth', 'rally') else 0.0415, 0]
    a = np.linspace(0, 2 * np.pi, 25)[:-1]
    disc = np.stack([0.0135 * np.cos(a), np.zeros(24), 0.0135 * np.sin(a)], 1)
    q = Piece(np.concatenate([disc, [[0, 0.0005, 0]]]) + top, np.stack([np.full(24, 24), (np.arange(24) + 1) % 24, np.arange(24)], 1),
              np.concatenate([np.stack([0.5 + 0.5 * np.cos(a), 0.5 - 0.5 * np.sin(a)], 1), [[0.5, 0.5]]]), 'Print', 0xffffff)
    b.stickers.append((lever, q, 'gate' + gate))
    gaiter = []
    for k, (h, r) in enumerate([(-0.012, 0.062), (0.0, 0.056), (0.012, 0.058), (0.022, 0.044), (0.034, 0.047), (0.044, 0.033), (0.056, 0.036), (0.066, 0.022), (0.078, 0.012)]):
        gaiter.append((h, r))
    b.part('Interior', 'cabin').add(lathe(gaiter, 32, axis='y', mat='Vinyl' if modern else 'Rubber', tint=0x151516).moved(lambda q: q + foot))
    b.info['gearLever'] = dict(part='GearLever', pivot=[round(float(v), 4) for v in foot], knob=[round(float(v), 4) for v in knob], gears=int(gate),
                               throw=dict(along=0.17, across=0.15), note='along turns about +x: positive pulls the knob back; across turns about -z: positive moves it to the right')
    # Handbrake between the seats.
    if at.get('brake') is None:
        return
    pivot = np.array(at['brake'], float)
    hb = b.part('Handbrake', 'cabin', pivot, axis=[1, 0, 0], open=0.42)
    tip = pivot + [0, 0.045, -0.225]
    hb.add(sweep(spline([tuple(pivot), tuple(mix(pivot, tip, 0.5) + [0, 0.004, 0]), tuple(tip)], 6), rounded_rect(0.017, 0.02, 0.005, 3), mat='Steel', tint=0x2c2d2e))
    hb.add(rod(mix(pivot, tip, 0.42) + [0, 0.004, 0], tip, 0.0135, n=20, chamfer=0.004, mat='Plastic', tint=0x161617))
    hb.add(rod(tip, tip + [0, 0.004, -0.013], 0.0055, mat='Chrome' if not modern else 'Plastic', tint=0xc0c2be if not modern else 0x2a2b2d))
    b.info['handbrake'] = dict(part='Handbrake', pivot=[round(float(v), 4) for v in pivot], axis=[1, 0, 0], pull=0.42)
    b.part('Interior', 'cabin').add(box(pivot + [0, -0.012, -0.01], (0.045, 0.03, 0.12), 0.008, 3, mat='Rubber', tint=0x141415))


def belts(b, base, look):
    """Webbing on the pillar, a buckle by the tunnel."""
    F = b.shell.form
    part = b.part('Interior', 'cabin')
    z = F.doorEnd + (0.03 if not F.twoDoor else 0.06)
    for s in (-1, 1):
        ytop = F.eave - 0.13
        x = float(F.side_half(z, ytop)) - 0.034
        foot = np.array([s * (float(F.half(z, F.sill + 0.1)) - 0.088), F.sill + 0.06, z + 0.02])
        strap(part, s, np.array([s * x, ytop, z]), foot, np.array(base((s * 0.105, 0.50, 0.10))))


def strap(part, s, ring, foot, a):
    if part:
        part.add(lathe([(0.0, 0.0), (0.0, 0.021), (-0.006, 0.018), (-0.007, 0.0)], 24, mat='Plastic', tint=0x1a1a1b).moved(lambda q: q * [s, 1, 1] + ring))
        path = spline([tuple(ring + [-s * 0.008, 0.01, 0]), tuple(ring + [-s * 0.012, -0.12, 0.0]), tuple(mix(ring, foot, 0.55) + [-s * 0.004, 0, 0.0]), tuple(foot)], 10)
        part.add(sweep(path, rounded_rect(0.0024, 0.046, 0.001, 1), side=(1, 0, 0), mat='Cloth', tint=0x17181a))
        part.add(box(mix(ring, foot, 0.42) + [-s * 0.012, 0, 0], (0.008, 0.055, 0.05), 0.003, mat='Chrome', tint=0xb0b2b0))
        part.add(box(foot, (0.05, 0.09, 0.075), 0.01, 3, mat='Plastic', tint=0x161617))
        part.add(tube(spline([tuple(a - [0, 0.09, -0.03]), tuple(a - [0, 0.04, -0.012]), tuple(a)], 6), 0.006, 8, mat='Plastic', tint=0x141415))
        part.add(box(a + [0, 0.018, -0.008], (0.028, 0.052, 0.018), 0.004, 3, mat='Plastic', tint=0x19191a))
        part.add(box(a + [0, 0.044, -0.011], (0.018, 0.006, 0.010), 0.002, mat='Plastic', tint=0xb0231a))


# -------------------------------------------------------- what people leave here
def bottle(part, at, lay, tint=0x7fa9b8, cap=0x2456a8):
    """A two-litre bottle of tap water on its side, two thirds full."""
    prof = [(0.0, 0.0), (0.004, 0.03), (0.0, 0.041), (0.012, 0.0505), (0.03, 0.0515)]
    for k in range(5):
        prof += [(0.05 + k * 0.03, 0.0515), (0.058 + k * 0.03, 0.0495), (0.066 + k * 0.03, 0.0515)]
    prof += [(0.205, 0.0515), (0.235, 0.049), (0.268, 0.034), (0.29, 0.019), (0.3, 0.0145), (0.315, 0.0142)]
    p = lathe(prof, 36, mat='Water', tint=tint)
    out = [p]
    out.append(lathe([(0.301, 0.0145), (0.301, 0.0162), (0.318, 0.0162), (0.321, 0.013), (0.321, 0.0)], 28, mat='Plastic', tint=cap))
    label = lathe([(0.085, 0.0522), (0.165, 0.0522)], 36, mat='Print', tint=0xffffff)
    return out, label


def meter_box(k=0.62):
    """The hero's water meter: enamel case, brass unions, numbered drums. After the original's own prop."""
    red, brass, ink, paper = 0xb92820, 0xdd9849, 0x191d1b, 0xffefd0
    out = []
    for s in (-1, 1):
        out.append(rod((0, 0, 0), (s * 0.262, 0, 0), 0.045, n=36, mat='Steel', tint=brass))
        out.append(rod((s * 0.151, 0, 0), (s * 0.202, 0, 0), 0.066, n=6, chamfer=0.006, mat='Steel', tint=brass))
        for i in range(9):
            x = s * (0.21 + i * 0.0055)
            out.append(rod((x, 0, 0), (x + 0.0028 * s, 0, 0), 0.0468, n=36, chamfer=0.001, mat='Steel', tint=0xa8743c))
        out.append(rod((s * 0.2621, 0, 0), (s * 0.2645, 0, 0), 0.034, n=28, mat='Plastic', tint=ink))
    case = lathe([(-0.105, 0.0), (-0.105, 0.128), (-0.095, 0.138), (0.07, 0.150), (0.078, 0.158), (0.105, 0.16), (0.112, 0.155), (0.113, 0.134), (0.106, 0.132), (0.106, 0.0)], 64, axis='z', mat='Enamel', tint=red)
    case = case.moved(lambda q: q * [1, 1, -1]).flip()
    out.append(case)
    out.append(lathe([(0.104, 0.137), (0.118, 0.136), (0.121, 0.131), (0.119, 0.1235), (0.108, 0.1225)], 64, axis='z', mat='Steel', tint=brass).moved(lambda q: q * [1, 1, -1]).flip())
    a = np.linspace(0, 2 * np.pi, 49)[:-1]
    face = Piece(np.concatenate([np.stack([0.123 * np.cos(a), 0.123 * np.sin(a), np.full(48, -0.110)], 1), [[0, 0, -0.110]]]),
                 np.stack([np.full(48, 48), (np.arange(48) + 1) % 48, np.arange(48)], 1),
                 np.concatenate([np.stack([0.5 - 0.5 * np.cos(a), 0.5 + 0.5 * np.sin(a)], 1), [[0.5, 0.5]]]), 'Print', 0xffffff)
    out.append(rod((0.003, -0.04, -0.112), (-0.048, -0.073, -0.112), 0.004, 0.0008, mat='Enamel', tint=red))
    out.append(rod((0.003, -0.04, -0.110), (0.003, -0.04, -0.116), 0.007, mat='Steel', tint=brass))
    out.append(tube(spline([(-0.17, 0.0, 0), (-0.19, -0.05, -0.012), (-0.188, -0.107, -0.02)], 6), 0.0014, 6, mat='Steel', tint=brass))
    out.append(box((-0.19, -0.128, -0.02), (0.03, 0.04, 0.009), 0.002, mat='Steel', tint=0x8b8d8e))
    pane = ellipsoid((0, 0, 0), (0.1235, 0.1235, 0.010), 40, mat='Glass', tint=0xffffff)
    keep = pane.v[pane.f].mean(1)[:, 2] < 0
    pane.f, pane.uv = pane.f[keep], pane.uv[keep]
    out.append(pane.moved(lambda q: q + [0, 0, -0.111]))
    scale = lambda p: p.moved(lambda q: q * k)
    return [scale(p) for p in out], scale(face)


def fir(w=0.062, h=0.095):
    """Both faces of a cardboard tree, cut along the outline of the picture."""
    # Half of each tier, in the picture's pixels: top y, half width, height.
    out = []
    for z in (0.0006, -0.0006):
        for y, r, d in ((0, 62, 120), (78, 92, 150), (172, 122, 170), (340, 20, 40)):
            p = [(128 - r, y), (128 + r, y), (128 + r, y + d), (128 - r, y + d)] if r == 20 else [(128, y), (128 + r, y + d), (128 - r, y + d)]
            uv = np.array([[a / 256, 1 - c / 392] for a, c in p])
            v = np.stack([(uv[:, 0] - 0.5) * w, (uv[:, 1] - 1) * h, np.full(len(p), z + np.sign(z) * y * 5e-7)], 1)
            f = np.array([[2, 1, 0], [0, 3, 2]] if len(p) == 4 else [[2, 1, 0]])
            out.append(Piece(v, f if z > 0 else f[:, ::-1], uv, 'Print', 0xffffff))
    return out


def turned(axis, angle, at):
    axis = unit(np.asarray(axis, float))
    c, s = np.cos(angle), np.sin(angle)

    def go(v):
        return v * c + np.cross(axis, v) * s + np.outer(v @ axis, axis) * (1 - c) + np.asarray(at, float)
    return go


def slab(size, picture):
    """A flat box whose top carries a picture. Lies in the x z plane, reads from the back seat's side."""
    w, h, d = size
    body = box((0, 0, 0), (w, h, d), min(0.002, h * 0.3), mat='Plastic', tint=0xd8d2c0)
    top = Piece([[-w / 2, 0, d / 2], [w / 2, 0, d / 2], [w / 2, 0, -d / 2], [-w / 2, 0, -d / 2]], [[0, 1, 2], [2, 3, 0]], [[0, 0], [1, 0], [1, 1], [0, 1]], 'Print', 0xffffff)
    top.v[:, 1] = h / 2 + 0.0004
    return [body], top


def clutter(b, base, look, modern):
    """Every car carries a little of its owner."""
    F = b.shell.form
    st = F.style
    slug = b.slug
    prop = lambda name, at: b.part(name, 'prop', at)
    y = base((0, 0.338, 0))[1]

    def put(name, at, pieces, sticker=None, picture=None, axis=(0, 1, 0), angle=0.0):
        go = turned(axis, angle, at)
        part = prop(name, at)
        part.add([p.moved(go) for p in pieces])
        if sticker is not None:
            b.stickers.append((part, sticker.moved(go), picture))
        return part
    if st in (0, D1100, CIELO, LOGAN, TOURIST, MOSKVICH):
        body, label = bottle(None, None, None, cap={0: 0x2456a8, CIELO: 0xb3261d}.get(st, 0x1f7a45))
        at = np.array(base((0.31, 0.338, -0.55))) + [0, 0.058, 0]
        put('Bottle', at, body, label, 'water', (0, 1, 0), 0.5)
        b.parts['Bottle'].meta['roll'] = True
    if slug == 'dacia1300-scarab':
        body, face = meter_box()
        # On its back in the passenger seat, dial towards the roof and turned to the driver.
        at = np.array(base((0.36, 0.0, -0.09)))
        at[1] = base((0, 0.505, 0))[1] + 0.068
        go1 = turned((1, 0, 0), -np.pi / 2 + 0.16, (0, 0, 0))
        put('Meter', at, [p.moved(go1) for p in body], face.moved(go1), 'meter', (0, 1, 0), -0.5)
    if st in (CIELO, LOGAN, TICO, NOVA, PAPUC, LIBERTA, SPORT):
        # A cardboard tree on its string, from the mirror.
        g = b.head.get('rearGlass')
        if g and not any(n == 'Pendant' and p.pieces for n, p in b.parts.items()):
            at = np.array([g['x'], g['y'] - g['h'] / 2 - 0.006, g['z'] - 0.012])
            part = b.part('Pendant', 'cabin', at, swing=True)
            part.add(rod(at, at - [0, 0.05, 0], 0.0008, n=6, mat='Plastic', tint=0xe8e2d0))
            b.stickers += [(part, q.moved(lambda v: v + at - [0, 0.048, 0]), 'tree') for q in fir()]
    if st in (8, VOLGA, SKODA, LASTUN, MALUCH, TRABANT, BREAK) and 'cruiser' not in slug:
        body, top = slab((0.056, 0.022, 0.086), 'smokes')
        put('Cigarettes', np.array(base((0.03, 0.535, -0.16))) + [0, 0.008, 0], body, top, 'smokes', (0, 1, 0), 0.4)
    if st in (NOVA, LIBERTA, TX, M3, W124, CLUB, R5):
        for k, (dx, dy, dz, a) in enumerate(((0.0, 0.51, -0.275, 0.2), (0.33, 0.515, -0.2, -0.5))):
            body, top = slab((0.108, 0.016, 0.07), 'cassette')
            put('Cassette' + 'AB'[k], np.array(base((dx, dy, dz))) + [0, 0.008, 0], body, top, 'cassette', (0, 1, 0), a)
    if st in (BREAK, TOURIST, D1100, VOLGA, PAPUC, ARO10) or 'cruiser' in slug:
        body, top = slab((0.29, 0.009, 0.20), 'paper')
        put('Newspaper', np.array(base((0.36, 0.516, -0.08))), body, top, 'paper', (0.1, 1, 0), -0.35)
    if st in (0, LASTUN, MALUCH, TRABANT, PAPUC):
        # Parcel tape over a split in the driver's seat.
        c = np.array(base((-0.367, 0.517, -0.2)))
        for k, a in enumerate((0.25, -0.45)):
            u, v = np.meshgrid(np.linspace(-0.085, 0.085, 12), np.linspace(-0.024, 0.024, 3))
            q = sheet(np.stack([u, 0.0015 + 0.0012 * k + 0 * u, v], -1), mat='Plastic', tint=0x8d6c44)
            if np.cross(q.v[q.f[0, 1]] - q.v[q.f[0, 0]], q.v[q.f[0, 2]] - q.v[q.f[0, 0]])[1] < 0:
                q.flip()
            b.tape.append(q.moved(turned((0, 1, 0), a, c)))


# ------------------------------------------------------------------- put it in
def fit_out(b):
    """Everything inside a car that follows the 1300's plan."""
    F, spec, size = b.shell.form, b.spec, b.head['size']
    style = F.style
    look = LOOKS.get(style, LOOKS[0])
    modern = style in MODERN
    vintage = F.vintage
    dx, dy, dz = (1, 0, 0) if vintage else (size['seatX'] / 0.37, size['seatY'] + 0.02, size['seatZ'] + 0.1)
    base = lambda p: [p[0] * dx, p[1] + dy, p[2] + dz]
    move = lambda p: p.moved(lambda v: v * [dx, 1, 1] + [0, dy, dz])
    room = b.part('Interior', 'cabin')
    old = {k: [p for p in b.ref.prims if p.site and p.site[0] == f'runningGear:{k}' and not p.mesh.endswith('wheel')] for k in (603, 604)}
    rear = old[603] and old[604] and style != ACR
    prize = b.head.get('edition') == 'prize'
    # Front seats share one mesh.
    if style != ACR:
        made = seat(style, look, prize)
        for tag, s in (('SeatL', -1), ('SeatR', 1)):
            pivot = np.array(base((s * 0.367, 0.338, -0.05)))
            part = b.part(tag, 'seat', pivot, mesh=f'SM_{b.asset}_SeatL' if s > 0 else None)
            keep = []
            for p in made:
                q = p.moved(lambda v: v + [s * 0.367 * dx, dy, dz])
                q.normals = None if p.normals is None else p.normals.copy()
                keep.append(q)
            part.add(keep)
    else:
        for x in (-0.367, 0.367):
            room.add([p.moved(lambda v, x=x: v + [x * dx, 0, 0]) for p in bucket(look)])
        # The stopwatch's plate ends above the switches, whose names it half covered.
        for p in b.ref.prims:
            if p.site and 'rally-dashboard:195' in p.site:
                p.v = p.v + np.outer(p.v[:, 1] < 0.85, [0, 0.029, 0])
    if rear:
        lo, hi = old[603][0].lo.copy(), old[603][0].hi.copy()
        blo, bhi = old[604][0].lo.copy(), old[604][0].hi.copy()
        w = float(F.half(hi[2], 0.6)) - 0.09
        for a in (lo, blo):
            a[0] = max(a[0], -w)
        for a in (hi, bhi):
            a[0] = min(a[0], w)
        room.add(bench(look, lo, hi, blo, bhi))
        # Parcel shelf with its speakers.
        shelf = [p for p in b.ref.prims if p.site and p.site[0] in ('runningGear:615', 'runningGear:617', 'runningGear:619') and not p.mesh.endswith('wheel')]
        for p in shelf:
            room.add(p.piece('Carpet' if p.site[0].endswith('615') else 'Plastic'))
    for p in b.ref.prims:
        if p.site and p.site[0] in ('runningGear:502', 'runningGear:501') and not p.mesh.endswith('wheel') and p.mid[2] > 0:
            room.add(p.piece('Under'))
    room.add(floor(F, look, base, not rear))
    room.add(headlining(b.shell, look, modern))
    fire = max(F.frontGlass - 0.17, -F.end + 0.3)
    controls(b, style, look, modern, dict(x=base((-0.37, 0, 0))[0], floor=base((0, 0.338, 0))[1], pads=fire + 0.235, foot=base((0.0, 0.50, -0.435)),
                                          knob=base((0.0, 0.692, -0.385)), brake=base((0.0, 0.515, 0.06))))
    if style != ACR:
        belts(b, base, look)
    # Doors.
    doors = [('DoorF', F.doorStart, F.doorEnd, True)]
    if 'DoorRR' in b.parts:
        doors.append(('DoorR', F.doorEnd, F.rearEnd, False))
    for name, a, z, lead in doors:
        for p in card(F, a, z, look, modern, lead) + skins(F, None, a, z):
            q = p.mirrored()
            b.at(name + 'R').add(p)
            b.at(name + 'L').add(q)
    if 'DoorRR' not in b.parts and rear and F.glass - F.doorEnd > 0.5:
        end = min(F.rearEnd, old[603][0].hi[2])
        if end - F.doorEnd > 0.3:
            for p in card(F, F.doorEnd + 0.01, end, look, modern, False):
                room.add(p, p.mirrored())
    clutter(b, base, look, modern)
    room.add(b.tape)
