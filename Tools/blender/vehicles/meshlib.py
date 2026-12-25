"""Mesh pieces in the original's space (metres, +Y up, -Z forward).

A piece is one welded surface with one material family. A part is a list of
pieces that Unreal will receive as a single static mesh. Everything is numpy
until the last step, when a part becomes one Blender object.
"""
import json
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
REF = ROOT / 'Local/vehicles/ref'


def srgb(h):
    c = np.array([(h >> 16) & 255, (h >> 8) & 255, h & 255], float) / 255
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def coded(c):
    """Linear to the sRGB curve. Unreal keeps vertex colours in bytes, and dark trim needs the steps."""
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def unit(a, axis=-1):
    a = np.asarray(a, float)
    n = np.linalg.norm(a, axis=axis, keepdims=True)
    return a / np.where(n < 1e-12, 1, n)


def mixed(a, b, t):
    return a + (b - a) * t


# Ways to halve one, two or three edges of a triangle. 3 to 5 are the middles of the edges opposite corners 0 to 2.
HALVES = ([(0, 1, 2)], [(0, 1, 3), (0, 3, 2)], [(0, 5, 4), (5, 1, 2), (5, 2, 4)], [(0, 5, 4), (5, 1, 3), (4, 3, 2), (3, 4, 5)])


class Piece:
    """v: (n,3) points, f: (m,3) corners, uv: (m,3,2) per corner."""

    def __init__(self, v, f, uv=None, mat='Plastic', tint=(1, 1, 1), shade=None, tag='', normals=None, sharp=None):
        self.v = np.asarray(v, float).reshape(-1, 3)
        self.f = np.asarray(f, int).reshape(-1, 3)
        self.uv = np.zeros((len(self.f), 3, 2)) if uv is None else np.asarray(uv, float)
        if self.uv.ndim == 2:
            self.uv = self.uv[self.f]
        self.mat = mat
        self.tint = srgb(tint) if isinstance(tint, (int, np.integer)) else np.asarray(tint, float)
        self.shade = np.ones(len(self.v)) if shade is None else np.asarray(shade, float)
        self.tag = tag
        self.normals = normals
        self.sharp = sharp

    def copy(self, **kw):
        p = Piece(self.v.copy(), self.f.copy(), self.uv.copy(), self.mat, self.tint.copy(), self.shade.copy(), self.tag,
                  None if self.normals is None else self.normals.copy(), self.sharp)
        for k, v in kw.items():
            setattr(p, k, srgb(v) if k == 'tint' and isinstance(v, int) else v)
        return p

    def weld(self, tol=2e-5):
        key = np.round(self.v / tol).astype(np.int64)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        inv = inv.reshape(-1)
        f = inv[self.f]
        keep = (f[:, 0] != f[:, 1]) & (f[:, 1] != f[:, 2]) & (f[:, 2] != f[:, 0])
        if self.normals is not None:
            self.normals = self.normals[first]
        self.v, self.shade = self.v[first], self.shade[first]
        self.f, self.uv = f[keep], self.uv[keep]
        return self

    def flip(self):
        self.f = self.f[:, ::-1]
        self.uv = self.uv[:, ::-1]
        if self.normals is not None:
            self.normals = -self.normals
        return self

    def moved(self, fn):
        p = self.copy()
        p.v = np.asarray(fn(p.v), float)
        p.normals = None
        return p

    def mirrored(self):
        p = self.copy()
        p.v = p.v * [-1, 1, 1]
        if p.normals is not None:
            p.normals = p.normals * [-1, 1, 1]
        p.f = p.f[:, ::-1]
        p.uv = p.uv[:, ::-1]
        return p

    def dice(self, step):
        """Halve every edge longer than step, so a flat panel can be bent. The surface stays where it is."""
        p = self.copy()
        for _ in range(8):
            e = np.concatenate([p.f[:, [1, 2]], p.f[:, [2, 0]], p.f[:, [0, 1]]])
            pairs, inv = np.unique(np.sort(e, 1), axis=0, return_inverse=True)
            long = np.linalg.norm(p.v[pairs[:, 0]] - p.v[pairs[:, 1]], axis=1) > step
            if not long.any():
                break
            n, m = len(p.v), len(p.f)
            at = np.where(long, n + np.cumsum(long) - 1, -1)[inv.reshape(-1)].reshape(3, m).T
            a, b = pairs[long].T
            p.v = np.concatenate([p.v, (p.v[a] + p.v[b]) / 2])
            p.shade = np.concatenate([p.shade, (p.shade[a] + p.shade[b]) / 2])
            if p.normals is not None:
                p.normals = np.concatenate([p.normals, unit(p.normals[a] + p.normals[b])])
            F, U = [], []
            count = (at >= 0).sum(1)
            # Turn every triangle so that its cut edges come in the same place, then use one pattern per count.
            for c in range(4):
                k = np.where(count == c)[0]
                if not len(k):
                    continue
                first = np.argmax(at[k] >= 0, 1) if c == 1 else np.argmax(at[k] < 0, 1) if c == 2 else np.zeros(len(k), int)
                turn = (first[:, None] + np.arange(3)) % 3
                f, h = np.take_along_axis(p.f[k], turn, 1), np.take_along_axis(at[k], turn, 1)
                u = np.take_along_axis(p.uv[k], turn[..., None], 1)
                half = (u[:, [1, 2, 0]] + u[:, [2, 0, 1]]) / 2
                # Corners 0 to 2, then the middle of the edge opposite each.
                f, u = np.concatenate([f, h], 1), np.concatenate([u, half], 1)
                for corners in HALVES[c]:
                    F.append(f[:, corners])
                    U.append(u[:, corners])
            p.f, p.uv = np.concatenate(F), np.concatenate(U)
        return p

    def split(self, field, smooth=True):
        """Cut along field(v) = 0. Returns the pieces where the field is positive and negative, either may be None."""
        d = np.asarray(field(self.v), float)
        d = np.where(np.abs(d) < 1e-6, 1e-6, d)
        # The normals come from the whole press, or the highlight would break at the cut.
        m = self.normals
        if not smooth:
            m = self.v
        elif m is None:
            face = np.cross(self.v[self.f[:, 1]] - self.v[self.f[:, 0]], self.v[self.f[:, 2]] - self.v[self.f[:, 0]])
            m = np.zeros_like(self.v)
            for k in range(3):
                np.add.at(m, self.f[:, k], face)
        s = d[self.f] > 0
        count = s.sum(1)
        V, S, M = [self.v], [self.shade], [m]
        size = len(self.v)
        out = {True: ([self.f[count == 3]], [self.uv[count == 3]]), False: ([self.f[count == 0]], [self.uv[count == 0]])}
        cut = np.where((count == 1) | (count == 2))[0]
        if len(cut):
            alone = s[cut] == (count[cut] == 1)[:, None]
            k = np.argmax(alone, 1)
            turn = (k[:, None] + np.arange(3)) % 3
            f = np.take_along_axis(self.f[cut], turn, 1)
            uv = np.take_along_axis(self.uv[cut], turn[..., None], 1)
            t = [d[f[:, 0]] / (d[f[:, 0]] - d[f[:, j]]) for j in (1, 2)]
            n = len(cut)
            for j in (0, 1):
                V.append(mixed(self.v[f[:, 0]], self.v[f[:, j + 1]], t[j][:, None]))
                S.append(mixed(self.shade[f[:, 0]], self.shade[f[:, j + 1]], t[j]))
                M.append(mixed(unit(m[f[:, 0]]), unit(m[f[:, j + 1]]), t[j][:, None]))
            a, b = size + np.arange(n), size + n + np.arange(n)
            ua, ub = (mixed(uv[:, 0], uv[:, j + 1], t[j][:, None]) for j in (0, 1))
            tip = s[cut, k]
            for side in (True, False):
                m = tip == side
                out[side][0].append(np.stack([f[m, 0], a[m], b[m]], 1))
                out[side][1].append(np.stack([uv[m, 0], ua[m], ub[m]], 1))
                m = ~m
                out[side][0].extend([np.stack([a[m], f[m, 1], f[m, 2]], 1), np.stack([a[m], f[m, 2], b[m]], 1)])
                out[side][1].extend([np.stack([ua[m], uv[m, 1], uv[m, 2]], 1), np.stack([ua[m], uv[m, 2], ub[m]], 1)])
        V, S, M = np.concatenate(V), np.concatenate(S), unit(np.concatenate(M))
        done = []
        for side in (True, False):
            f, uv = np.concatenate(out[side][0]), np.concatenate(out[side][1])
            if not len(f):
                done.append(None)
                continue
            used, f = np.unique(f, return_inverse=True)
            done.append(Piece(V[used], f.reshape(-1, 3), uv, self.mat, self.tint.copy(), S[used], self.tag, M[used] if smooth else None, self.sharp))
        return done

    def outward(self):
        """Turn a closed form the right way out."""
        q = self.copy().weld()
        e = np.sort(np.concatenate([q.f[:, [0, 1]], q.f[:, [1, 2]], q.f[:, [2, 0]]]), 1)
        _, count = np.unique(e, axis=0, return_counts=True)
        a, b, c = (q.v[q.f[:, k]] - q.v.mean(0) for k in range(3))
        if (count == 1).any() or (a * np.cross(b, c)).sum() >= 0:
            return self
        n = self.normals
        self.flip()
        self.normals = n
        return self

    @property
    def lo(self):
        return self.v.min(0)

    @property
    def hi(self):
        return self.v.max(0)

    @property
    def mid(self):
        return (self.lo + self.hi) / 2


# ---------------------------------------------------------------- primitives

def grid_faces(nu, nv):
    """Corners for an (nv+1) x (nu+1) sheet, row major."""
    i, j = np.meshgrid(np.arange(nu), np.arange(nv))
    a = (j * (nu + 1) + i).ravel()
    b, c, d = a + 1, a + nu + 2, a + nu + 1
    return np.concatenate([np.stack([a, b, c], 1), np.stack([c, d, a], 1)])


def sheet(rows, uv=None, **kw):
    """rows: (nv+1, nu+1, 3). Arc-length texture coordinates in metres."""
    P = np.asarray(rows, float)
    nv, nu = P.shape[0] - 1, P.shape[1] - 1
    if uv is None:
        du = np.linalg.norm(np.diff(P, axis=1), axis=2).mean(0)
        dv = np.linalg.norm(np.diff(P, axis=0), axis=2).mean(1)
        u = np.concatenate([[0], np.cumsum(du)])
        v = np.concatenate([[0], np.cumsum(dv)])
        U, V = np.meshgrid(u, v)
        uv = np.stack([U, V], -1)
    return Piece(P.reshape(-1, 3), grid_faces(nu, nv), np.asarray(uv).reshape(-1, 2), **kw)


def fan(points, uv=None, **kw):
    P = np.asarray(points, float)
    n = len(P)
    c = P.mean(0)
    f = np.stack([np.full(n, n), np.arange(n), (np.arange(n) + 1) % n], 1)
    if uv is None:
        nrm = np.abs(np.cross(P[1] - P[0], P[n // 2] - P[0]))
        a = [(1, 2), (0, 2), (0, 1)][int(np.argmax(nrm))]
        uv = P[:, a]
    uv = np.concatenate([uv, uv.mean(0, keepdims=True)])
    return Piece(np.concatenate([P, c[None]]), f, uv, **kw)


def frames(path, closed=False, up=(0, 1, 0)):
    P = np.asarray(path, float)
    n = len(P)
    if closed:
        t = np.roll(P, -1, 0) - np.roll(P, 1, 0)
    else:
        t = np.gradient(P, axis=0)
    t = unit(t)
    up = np.asarray(up, float)
    if abs(up @ t[0]) > 0.95:
        up = np.array([1.0, 0, 0]) if abs(t[0][0]) < 0.9 else np.array([0, 0, 1.0])
    r = np.zeros_like(P)
    u = np.zeros_like(P)
    for i in range(n):
        ri = np.cross(up, t[i])
        ri /= np.linalg.norm(ri)
        ui = np.cross(t[i], ri)
        r[i], u[i], up = ri, ui, ui
    return t, r, u


def sweep(path, section, closed=False, up=(0, 1, 0), caps=True, scale=None, close_section=True, side=None, **kw):
    """Sweep a 2D section (right, up) along a path. `side` fixes the frame's
    right vector instead of transporting it."""
    P = np.asarray(path, float)
    S = np.asarray(section, float)
    if closed and np.allclose(P[0], P[-1]):
        P = P[:-1]
    if side is None:
        t, r, u = frames(P, closed, up)
    else:
        t = unit(np.roll(P, -1, 0) - np.roll(P, 1, 0)) if closed else unit(np.gradient(P, axis=0))
        side = np.broadcast_to(np.asarray(side, float), P.shape)
        r = unit(side - t * (side * t).sum(1, keepdims=True))
        u = np.cross(t, r)
    k = np.ones(len(P)) if scale is None else np.asarray(scale, float)
    if close_section:
        S = np.concatenate([S, S[:1]])
    rows = P[:, None] + (S[None, :, 0:1] * r[:, None] + S[None, :, 1:2] * u[:, None]) * k[:, None, None]
    if closed:
        rows = np.concatenate([rows, rows[:1]])
    p = sheet(rows, **kw)
    out = [p]
    if caps and not closed and close_section:
        out += [fan(rows[0][:-1][::-1], **kw), fan(rows[-1][:-1], **kw)]
    return join(out)


def join(pieces):
    pieces = [p for p in pieces if len(p.f)]
    n = np.cumsum([0] + [len(p.v) for p in pieces])
    a = pieces[0]
    nrm = None
    if all(p.normals is not None for p in pieces):
        nrm = np.concatenate([p.normals for p in pieces])
    return Piece(np.concatenate([p.v for p in pieces]), np.concatenate([p.f + k for p, k in zip(pieces, n)]),
                 np.concatenate([p.uv for p in pieces]), a.mat, a.tint, np.concatenate([p.shade for p in pieces]), a.tag, nrm, a.sharp)


def ring(r, n, start=0.0):
    a = start + np.arange(n) / n * 2 * np.pi
    return np.stack([np.cos(a) * r, np.sin(a) * r], 1)


def tube(path, r, n=10, closed=False, **kw):
    return sweep(path, ring(r, n), closed=closed, **kw)


def rounded_rect(w, h, r, n=4):
    r = min(r, w * 0.499, h * 0.499)
    out = []
    for q, (sx, sy) in enumerate([(1, 1), (-1, 1), (-1, -1), (1, -1)]):
        for k in range(n + 1):
            a = (q + k / n) * np.pi / 2
            out.append([sx * (w / 2 - r) + r * np.cos(a), sy * (h / 2 - r) + r * np.sin(a)])
    return np.array(out)


def lathe(profile, n=48, axis='x', **kw):
    """profile: [(along, radius)]. Revolves about x (wheels) or another axis."""
    P = np.asarray(profile, float)
    a = np.linspace(0, 2 * np.pi, n + 1)
    a[-1] = 0
    x = np.repeat(P[:, None, 0], n + 1, 1)
    y = P[:, None, 1] * np.cos(a)[None]
    z = P[:, None, 1] * np.sin(a)[None]
    rows = {'x': np.stack([x, y, z], -1), 'y': np.stack([y, x, -z], -1), 'z': np.stack([y, z, x], -1)}[axis]
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    U, V = np.meshgrid(np.linspace(0, 2 * np.pi * P[:, 1].max(), n + 1), d)
    return sheet(rows, uv=np.stack([U, V], -1), **kw)


def box(c, size, r=0.003, n=2, **kw):
    """Rounded box. Few triangles on the flats, real radii on the edges."""
    H = np.abs(np.asarray(size, float)) / 2
    r = min(r, H.min() * 0.95)
    if r < 2e-4:
        r, n = 0.0, 0
    out = []
    ang = np.tan(np.linspace(-np.pi / 4, 0, n + 1)) if n else np.array([0.0])
    for a in range(3):
        i, j = (a + 1) % 3, (a + 2) % 3
        for s in (-1, 1):
            def along(k):
                if not n:
                    return np.array([-H[k], H[k]])
                lo = -H[k] + r + r * ang
                return np.concatenate([lo, -lo[::-1]])
            A, B = along(i), along(j)
            G = np.zeros((len(B), len(A), 3))
            G[..., a] = s * H[a]
            G[..., i] = A[None]
            G[..., j] = B[:, None]
            if n:
                inner = np.clip(G, -H + r, H - r)
                d = G - inner
                m = np.linalg.norm(d, axis=-1, keepdims=True)
                G = inner + d / np.maximum(m, 1e-9) * r
            if s < 0:
                G = G[::-1]
            out.append(sheet(G + np.asarray(c, float), **kw))
    return join(out).weld()


def ellipsoid(c, radii, n=20, **kw):
    t = np.linspace(0, np.pi, n // 2 + 1)
    a = np.linspace(0, 2 * np.pi, n + 1)
    a[-1] = 0
    rows = np.stack([np.sin(t)[:, None] * np.cos(a), np.repeat(-np.cos(t)[:, None], n + 1, 1), np.sin(t)[:, None] * np.sin(a)], -1)
    return sheet(rows * np.asarray(radii) + np.asarray(c), **kw).weld().flip()


def rod(a, b, r, r2=None, n=None, chamfer=None, **kw):
    a, b = np.asarray(a, float), np.asarray(b, float)
    r2 = r if r2 is None else r2
    big = max(r, r2)
    n = n or (8 if big < 0.004 else 12 if big < 0.01 else 20 if big < 0.03 else 36)
    l = np.linalg.norm(b - a)
    d = (b - a) / l
    u = unit(np.cross([1, 0, 0] if abs(d[1]) > 0.9 else [0, 1, 0], d))
    w = np.cross(d, u)
    e = min(big * 0.2, 0.0025, l * 0.2) if chamfer is None else chamfer
    g = np.linspace(0, 2 * np.pi, n + 1)
    g[-1] = 0
    dirs = np.cos(g)[:, None] * u + np.sin(g)[:, None] * w
    st = [(0, r - e), (e, r), (l - e, r2), (l, r2 - e)] if e > 0 else [(0, r), (l, r2)]
    rows = np.array([a + d * t + dirs * max(q, 0) for t, q in st])
    return join([sheet(rows, **kw), fan(rows[0][:-1][::-1], **kw), fan(rows[-1][:-1], **kw)]).weld()


def smoothstep(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def resample(points, n=None, step=None):
    P = np.asarray(points, float)
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    if n is None:
        n = max(2, int(np.ceil(d[-1] / step)) + 1)
    t = np.linspace(0, d[-1], n)
    return np.stack([np.interp(t, d, P[:, k]) for k in range(P.shape[1])], 1)


def spline(points, per=8, closed=False):
    """Catmull-Rom through the points."""
    P = np.asarray(points, float)
    n = len(P)
    out = []
    seg = n if closed else n - 1
    for i in range(seg):
        g = lambda k: P[k % n] if closed else P[min(max(k, 0), n - 1)]
        p0, p1, p2, p3 = g(i - 1), g(i), g(i + 1), g(i + 2)
        t = np.linspace(0, 1, per, endpoint=False)[:, None]
        out.append(0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t ** 2 + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3))
    if not closed:
        out.append(P[-1:])
    return np.concatenate(out)


# ------------------------------------------------------------------ reference

class Prim:
    __slots__ = ('mesh', 'kind', 'color', 'finish', 'site', 'files', 'v', 'uv', 'f', 'tint', 'meta', 'matrix')

    @property
    def lo(self):
        return self.v.min(0)

    @property
    def hi(self):
        return self.v.max(0)

    @property
    def mid(self):
        return (self.lo + self.hi) / 2

    @property
    def dims(self):
        return self.hi - self.lo

    def at(self, *sites):
        """True if any frame of the call site matches 'file' or 'file:line'."""
        return any(s == w or s.split(':')[0] == w for s in self.site for w in sites)

    def piece(self, mat, **kw):
        kw.setdefault('tint', self.color)
        kw.setdefault('tag', self.site[0] if self.site else '')
        p = Piece(self.v, self.f, self.uv, mat, shade=self.tint, **kw).weld()
        if self.kind in ('rod', 'box') or not len(p.f):
            return p
        # The original draws both sides of everything. Unreal does not, so shells face outwards and sheets get a back.
        e = np.sort(np.concatenate([p.f[:, [0, 1]], p.f[:, [1, 2]], p.f[:, [2, 0]]]), 1)
        _, count = np.unique(e, axis=0, return_counts=True)
        q = p.v - p.v.mean(0)
        a, b, c = q[p.f[:, 0]], q[p.f[:, 1]], q[p.f[:, 2]]
        if (count == 1).mean() < 0.02:
            return p.flip() if (a * np.cross(b, c)).sum() < 0 else p
        n = np.zeros_like(p.v)
        for k in range(3):
            np.add.at(n, p.f[:, k], np.cross(b - a, c - a))
        back = p.copy().flip()
        back.v = back.v - unit(n) * 0.0004
        return join([p, back])


# Cars that share the Scara B's data and wear another coat.
LIVERY = {'dacia1300': 0x7bb5ab, 'dacia1300-prize': 0xdf3020, 'militia-cruiser': 0xdedfd2}


class Ref:
    def __init__(self, slug):
        head = json.loads((REF / f'{slug}.json').read_text())
        raw = (REF / f'{slug}.bin').read_bytes()
        self.head = head
        self.slug = slug
        if slug in LIVERY:
            head['spec']['color'] = LIVERY[slug]
        self.meshes = {}
        self.sheets = []
        self.prims = []

        def f32(at, n, w):
            return np.frombuffer(raw, np.float32, n * w, at).reshape(-1, w).astype(float)

        for k, m in enumerate(head['parts']):
            matrix = np.array(m['matrix']).reshape(4, 4).T
            rec = dict(name=m['name'], matrix=matrix, chain=m['chain'], position=m['position'], rotation=m['rotation'], scale=m['scale'], index=k)
            self.meshes.setdefault(m['name'], []).append(rec)
            if m.get('sheet'):
                v = f32(m['p'], m['count'], 3) @ matrix[:3, :3].T + matrix[:3, 3]
                uv = f32(m['t'], m['count'], 2)
                f = np.frombuffer(raw, np.uint32, m['indices'], m['i']).reshape(-1, 3).astype(int)
                self.sheets.append(dict(name=m['name'], sheet=m['sheet'], v=v, uv=uv, f=f, prints=m.get('prints') or []))
            for q in m['prims']:
                p = Prim()
                p.mesh, p.kind, p.color, p.finish = m['name'], q['kind'], q['color'], q['finish']
                p.site = [s for s in q['site'].split(' ') if s != '<']
                p.files = {s.split(':')[0] for s in p.site}
                p.v = f32(q['p'], q['count'], 3) @ matrix[:3, :3].T + matrix[:3, 3]
                p.uv = f32(q['t'], q['count'], 2)
                p.tint = f32(q['k'], q['count'], 1)[:, 0]
                p.f = np.frombuffer(raw, np.uint32, q['indices'], q['i']).reshape(-1, 3).astype(int)
                p.meta, p.matrix = q, matrix
                self.prims.append(p)


# -------------------------------------------------------------------- Blender

def to_blender(part, name, pivot, materials, angle=38, weighted=True):
    """One object per part, origin at its pivot, with per-corner UVs."""
    import bpy
    pieces = [p if p.tag else p.outward() for p in part if len(p.f)]
    counts = np.cumsum([0] + [len(p.v) for p in pieces])
    v = np.concatenate([p.v for p in pieces])
    f = np.concatenate([p.f + k for p, k in zip(pieces, counts)])
    uv = np.concatenate([p.uv for p in pieces])
    tint = np.concatenate([np.concatenate([np.repeat(coded(p.tint)[None], len(p.v), 0), np.clip(p.shade, 0, 1)[:, None]], 1) for p in pieces])
    slots = []
    index = []
    for p in pieces:
        if p.mat not in slots:
            slots.append(p.mat)
        index.append(np.full(len(p.f), slots.index(p.mat)))
    index = np.concatenate(index)
    local = v - np.asarray(pivot, float)
    co = np.stack([local[:, 0], -local[:, 2], local[:, 1]], 1)
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(co))
    me.vertices.foreach_set('co', co.ravel())
    me.loops.add(len(f) * 3)
    me.loops.foreach_set('vertex_index', f.ravel())
    me.polygons.add(len(f))
    me.polygons.foreach_set('loop_start', np.arange(len(f)) * 3)
    me.polygons.foreach_set('loop_total', np.full(len(f), 3))
    me.polygons.foreach_set('material_index', index)
    me.polygons.foreach_set('use_smooth', np.ones(len(f), bool))
    me.update(calc_edges=True)
    a = me.uv_layers.new(name='UV0')
    a.data.foreach_set('uv', uv.reshape(-1, 2).ravel())
    # Position in the whole car, so dirt, rust and dents run across the gaps.
    # Stored flipped: glTF turns v upside down again on the way out.
    corner = v[f.ravel()]
    b = me.uv_layers.new(name='UV1')
    b.data.foreach_set('uv', np.stack([corner[:, 0], 1 - corner[:, 1]], 1).ravel())
    c = me.uv_layers.new(name='UV2')
    c.data.foreach_set('uv', np.stack([corner[:, 2], np.ones(len(corner))], 1).ravel())
    col = me.color_attributes.new('Color', 'FLOAT_COLOR', 'POINT')
    col.data.foreach_set('color', tint.astype(np.float32).ravel())
    me.color_attributes.active_color = col
    for s in slots:
        me.materials.append(materials(s))
    if any(p.normals is not None for p in pieces):
        me.set_sharp_from_angle(angle=np.radians(angle))
        auto = np.empty(len(me.loops) * 3, np.float32)
        me.corner_normals.foreach_get('vector', auto)
        auto = auto.reshape(-1, 3)
        k = 0
        for p in pieces:
            m = len(p.f) * 3
            if p.normals is not None:
                n = p.normals[p.f.ravel()]
                auto[k:k + m] = np.stack([n[:, 0], -n[:, 2], n[:, 1]], 1)
            k += m
        me.normals_split_custom_set(auto)
    else:
        me.set_sharp_from_angle(angle=np.radians(angle))
    ob = bpy.data.objects.new(name, me)
    ob.location = (pivot[0], -pivot[2], pivot[1])
    bpy.context.scene.collection.objects.link(ob)
    return ob
