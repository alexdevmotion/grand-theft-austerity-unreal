"""Pressed body panels for every car that follows `form.Form`.

Each panel is a patch on one continuous surface, cut at the shut lines, with a rolled hem along every edge. Openings for
the glass come from the reference's own panes, so the pillars stay where they were.
"""
import numpy as np

from form import (ACR, ARO10, BREAK, CIELO, CLUB, D1100, LASTUN, LOGAN, MALUCH, MOSKVICH, NOVA, PAPUC, R5, SKODA, TICO, TOURIST, TRABANT, TURBO, TX,
                  VFTS, VOLGA, W124, M3, Form, mix)
from meshlib import Piece, grid_faces, join, sheet, smoothstep, sweep, tube, unit

GAP = 0.0042
HATCH = (CLUB, NOVA, TICO, R5, MALUCH, ARO10, BREAK, LASTUN)

# Sites whose surfaces this module draws again.
REPLACED = ('saloon:91', 'saloon:134', 'saloon:192', 'saloon:194', 'saloon:245', 'saloon:256', 'saloon:257', 'saloon:335', 'saloon:345', 'saloon:353',
            'saloon:354', 'saloon:386', 'saloon:389', 'saloon:408', 'saloon:417', 'saloon:461',
            'bodyPanels:73', 'bodyPanels:111', 'bodyPanels:328', 'bodyPanels:331', 'bodyPanels:332', 'bodyPanels:455', 'bodyPanels:487', 'bodyPanels:495',
            'bodyPanels:553', 'bodyPanels:561', 'bodyPanels:569', 'bodyPanels:572', 'bodyPanels:595',
            'fascias:492', 'saloon:515', 'coachwork:255', 'coachwork:259', 'coachwork:268', 'coachwork:329', 'coachwork:347', 'coachwork:376', 'coachwork:435')


def stops(length, near, count, bias=2.2):
    """Positions 0..1 that crowd towards both ends, for fillets and hems."""
    t = np.linspace(0, 1, count + 1)
    s = 0.5 * np.sign(t - 0.5) * np.abs(2 * t - 1) ** (1 / bias) + 0.5
    return mix(t, s, near)


def hem(P, N, B, axis, last, r=0.0022, depth=0.011, steps=3):
    """Roll one edge of a patch over and turn it inwards."""
    P, N, B = (np.moveaxis(a, axis, 0) for a in (P, N, B))
    if last:
        P, N, B = P[::-1], N[::-1], B[::-1]
    p, b = P[0], B[0]
    t = unit(p - P[1])
    t = unit(t - (t * b).sum(-1, keepdims=True) * b)
    rows, norms = [], []
    for k in range(1, steps + 1):
        a = k / steps * np.pi / 2
        rows.append(p + t * r * np.sin(a) - b * r * (1 - np.cos(a)))
        norms.append(b * np.cos(a) + t * np.sin(a))
    rows.append(p + t * r - b * (r + depth))
    norms.append(t)
    P = np.concatenate([np.array(rows)[::-1], P])
    N = np.concatenate([np.array(norms)[::-1], N])
    B = np.concatenate([np.repeat(b[None], len(rows), 0), B])
    if last:
        P, N, B = P[::-1], N[::-1], B[::-1]
    return tuple(np.moveaxis(a, 0, axis) for a in (P, N, B))


def patch(P, N, mat, tint, hems='', shade=None, **kw):
    """A finished grid (rows, columns). `hems` names edges: t(op row 0) b(ottom) l r, upper case for a deep flange."""
    B = N
    grow = [0, 0, 0, 0]
    for k, (low, axis, last) in enumerate((('t', 0, False), ('b', 0, True), ('l', 1, False), ('r', 1, True))):
        if low in hems or low.upper() in hems:
            deep = low.upper() in hems
            P, N, B = hem(P, N, B, axis, last, 0.0045 if deep else 0.0022, 0.03 if deep else 0.011)
            grow[k] = 4
    s = np.ones(P.shape[:2])
    if grow[0]:
        s[:grow[0]] = 0.35
    if grow[1]:
        s[-grow[1]:] = 0.35
    if grow[2]:
        s[:, :grow[2]] = 0.35
    if grow[3]:
        s[:, -grow[3]:] = 0.35
    piece = sheet(P, mat=mat, tint=tint, shade=s.ravel(), **kw)
    piece.normals = unit(N).reshape(-1, 3)
    # Wind the faces to agree with the normals.
    f = piece.f
    face = np.cross(piece.v[f[:, 1]] - piece.v[f[:, 0]], piece.v[f[:, 2]] - piece.v[f[:, 0]])
    if (face * piece.normals[f].mean(1)).sum() < 0:
        n = piece.normals
        piece.flip()
        piece.normals = n
    return piece


# Rows of a wing beyond its edge, towards the bonnet.
TOP = np.array([0.06, 0.13, 0.22, 0.34, 0.5, 0.72, 1.0])


class Shell:
    def __init__(self, ref):
        self.ref = ref
        self.form = Form(ref.head['spec'])
        self.panes = self._panes()
        self.anchors = {}

    # ------------------------------------------------------------ openings
    def _unpress(self, P):
        P = np.asarray(P, float)
        Q = P.copy()
        for _ in range(8):
            Q = Q - (self.form.press(Q) - P)
        return Q

    def _panes(self):
        """Corner points of every pane before pressing, right side only."""
        out = dict(side=[], front=None, rear=None)
        for p in self.ref.prims:
            if not p.at('saloon:245', 'bodyPanels:328', 'saloon:408', 'coachwork:329') or not 0.69 < p.finish < 0.95:
                continue
            nu = p.meta['size'][0]
            c = self._unpress(p.v[[0, nu, len(p.v) - nu - 1, len(p.v) - 1]])
            if p.at('saloon:408', 'coachwork:329'):
                out['front' if c[0][2] < 0 and out['front'] is None else 'rear'] = c
            elif c[0][0] > 0:
                door = p.mesh.startswith('passenger door')
                out['side'].append(dict(bottom=(c[0][2], c[1][2]), top=(c[2][2], c[3][2]), door=door, y=(c[0][1], c[2][1])))
        out['side'].sort(key=lambda q: q['bottom'][0])
        return out

    # ------------------------------------------------------------ helpers
    def surf(self, P, which='low'):
        return self.form.surface(P, which)

    def skin(self, z, s):
        """Sharp section of the lower body on the right: s 0..1 up the side, 1..2 across the top."""
        F = self.form
        z, s = np.broadcast_arrays(np.asarray(z, float), np.asarray(s, float))
        b = F.belt(z)
        low = F.sill
        y = mix(low, b, np.minimum(s, 1))
        edge = F.half(z, b)
        x = np.where(s <= 1, F.half(z, y), edge * (2 - s))
        y = np.where(s <= 1, y, F.lid(edge * (2 - np.maximum(s, 1)), z))
        return np.stack([x, y, z], -1)

    def level(self, z, y):
        F = self.form
        return (y - F.sill) / (F.belt(z) - F.sill)

    def arch_columns(self, axle, n=30):
        F = self.form
        a = np.linspace(0, np.pi, n + 1)
        z, y = F.arch_line(axle, a)
        return z, np.maximum(y, F.sill)

    def side_panel(self, z0, z1, high, axle=None, low=None, step=0.045):
        """Grid of sharp points between two shut lines, over an optional wheel arch."""
        F = self.form
        zs, ys = [], []

        def run(a, b):
            n = max(1, int(np.ceil(abs(b - a) / step)))
            return list(np.linspace(a, b, n + 1))
        if axle is None:
            zs = run(z0, z1)
            ys = [F.sill if low is None else low] * len(zs)
        else:
            az, ay = self.arch_columns(axle)
            a, b = run(z0, az[0]), run(az[-1], z1)
            zs = a[:-1] + list(az) + b[1:]
            ys = [F.sill] * (len(a) - 1) + list(ay) + [F.sill] * (len(b) - 1)
        zs, ys = np.array(zs), np.array(ys)
        start = self.level(zs, ys)
        side = stops(1, 0.75, 15)
        hi = high(zs) if callable(high) else np.full(len(zs), high)
        rows = []
        for t in side:
            rows.append(mix(start, np.minimum(1, hi), t))
        if hi.max() > 1:
            for t in TOP:
                rows.append(mix(1.0, np.maximum(hi, 1), t))
        S = np.array(rows)
        return self.skin(np.repeat(zs[None], len(S), 0), S)

    # -------------------------------------------------------------- panels
    def lower(self):
        """Wings, doors, quarters, sills, bonnet, boot and scuttle. Returns the right side and the centre, by part."""
        F = self.form
        g = GAP / 2
        self.edge_f = {TURBO: 0.985, D1100: 0.9, LASTUN: 0.93, ARO10: 0.93, LOGAN: 0.9}.get(F.style, 0.9)
        self.edge_r = {D1100: 0.86, VOLGA: 0.86}.get(F.style, 0.86 if F.vintage else 0.88)
        cowl = F.frontGlass - 0.034
        out = {'Body': [], 'DoorFR': [], 'DoorRR': []}
        mid = {'Body': [], 'Bonnet': [], 'Boot': []}
        put = lambda name, P, hems, which='low', into=out: into[name].append(self._panel(P, hems, which))
        k_front = 2 - self.edge_f
        # Front wing: nose to door, sill to bonnet edge, then to the pillar foot behind the scuttle line.
        foot = lambda z: 2 - F.base(z) / F.half(z, F.belt(z))
        nose = -F.end + 0.0
        wing_high = lambda z: np.where(z < cowl, k_front, np.maximum(foot(z), 1.02)) - 0.0
        P = self.side_panel(nose, F.doorStart - g, lambda z: mix(k_front - 0.004, np.maximum(foot(z) + 0.05, 1.02), smoothstep((z - cowl + 0.05) / 0.05)), F.hub['front'])
        put('Body', P, 'tr', 'both')
        self.wing_edge = k_front
        doors = [('DoorFR', F.doorStart, F.doorEnd)]
        if not F.twoDoor and not F.pickup:
            doors.append(('DoorRR', F.doorEnd, F.rearEnd))
        for name, a, b in doors:
            P = self.side_panel(a + g, b - g, lambda z: np.maximum(foot(z), 1.004) + 0.012, low=F.sill + 0.004)
            put(name, P, 'tblr')
        last = doors[-1][2]
        # Rear quarter, up to the boot line and round to the tail.
        k_rear = 2 - self.edge_r
        deck = F.glass + 0.03
        top = lambda z: mix(np.maximum(foot(np.minimum(z, F.glass)), 1.02) + 0.05, k_rear - 0.004, smoothstep((z - F.glass + 0.03) / 0.05)) if not F.pickup else np.full(len(z), 1.12)
        P = self.side_panel(last + g, F.end, top, F.hub['rear'])
        put('Body', P, 'l' + ('' if F.pickup else 'b'), 'low' if F.pickup else 'both')
        # Sill below the doors.
        zs = np.linspace(F.doorStart - 0.02, last + 0.02, 40)
        rows = []
        for y in (F.sill, F.sill - 0.012, F.sill - 0.03, F.sill - 0.05, F.sill - 0.062, F.sill - 0.066):
            t = (F.sill - y) / 0.066
            rows.append(np.stack([F.half(zs, F.sill) - 0.004 - 0.05 * t ** 2.2, np.full(len(zs), y), zs], -1))
        P = np.array(rows)
        Q = F.press(P)
        n = self._numeric(Q, (1, 0.2, 0))
        out['Body'].append(patch(Q, n, 'Paint', F.color, 't'))
        # Bonnet, scuttle and boot.
        self.cowl = cowl
        u = np.linspace(-1, 1, 41)
        lead = {TURBO: 0.0}.get(F.style, 0.0)
        mid['Bonnet'].append(self._deck(-F.end + lead, cowl - g, self.edge_f - g / F.wide, u, 'blr'))
        P = self._deck_points(cowl + g, F.frontGlass + 0.05, 0.93, u, 6)
        put('Body', P, 't', 'both', mid)
        self.has_boot = not F.pickup and F.end - F.glass > 0.24
        if not F.pickup:
            if self.has_boot:
                P = self._deck_points(F.glass - 0.05, deck - g, 0.93, u, 6)
                put('Body', P, 'b', 'both', mid)
                mid['Boot'].append(self._deck(deck + g, F.end, self.edge_r - g / F.wide, u, 'tlr'))
            else:
                put('Body', self._deck_points(F.glass - 0.05, F.end, 0.98, u, 8), '', 'both', mid)
        self.deck = deck
        out['Body'] += self.jambs(doors)
        mid['Body'] += [self.face(sign) for sign in (-1, 1)]
        self.doors = doors
        return out, mid

    def _numeric(self, P, towards):
        du = np.gradient(P, axis=1)
        dv = np.gradient(P, axis=0)
        n = unit(np.cross(du, dv))
        s = np.sign((n * np.asarray(towards, float)).sum(-1, keepdims=True))
        return n * np.where(s == 0, 1, s)

    def _panel(self, P, hems, which, tint=None, mat='Paint'):
        Q, n = self.surf(P, which)
        return patch(Q, n, mat, self.form.color if tint is None else tint, hems)

    def _deck_points(self, z0, z1, k, u, n):
        F = self.form
        zs = np.linspace(z0, z1, n + 1)
        rows = []
        for z in zs:
            x = u * k * F.half(z, F.belt(z))
            rows.append(np.stack([x, F.lid(np.abs(x), z), np.full(len(u), z)], -1))
        return np.array(rows)

    def _deck(self, z0, z1, k, u, hems):
        P = self._deck_points(z0, z1, k, u, 26)
        # Crowd rows towards the lip where the surface turns down.
        return self._panel(P, hems, 'low')

    def jambs(self, doors):
        """Dark returns behind the shut lines, so a gap never shows daylight."""
        F = self.form
        out = []

        def strip(P, width_dir, which='low'):
            Q, n = self.surf(P, which)
            w = np.asarray(width_dir, float)
            rows = np.array([Q - n * 0.0115 + w * a for a in (-0.016, -0.005, 0.005, 0.016)])
            N = np.repeat(n[None], 4, 0)
            p = patch(rows, N, 'Paint', F.color)
            p.shade = np.full(len(p.v), 0.12)
            out.append(p)
        cuts = [doors[0][1]] + [d[2] for d in doors]
        for z in cuts:
            s = np.linspace(0.0, 1.04, 24)
            strip(self.skin(np.full(24, z), s), (0, 0, 1))
        zs = np.linspace(doors[0][1], doors[-1][2], 30)
        strip(self.skin(zs, np.full(30, 0.004)), (0, 1, 0))
        zs = np.linspace(-F.end + 0.02, self.cowl, 40)
        strip(self.skin(zs, np.full(40, self.wing_edge - 0.002)), (1, 0, 0))
        if self.has_boot:
            zs = np.linspace(F.glass + 0.03, F.end - 0.01, 30)
            strip(self.skin(zs, np.full(30, 2 - self.edge_r)), (1, 0, 0))
        return out

    def face(self, sign):
        """The sheet that closes the nose or the tail, out to the middle of the rounded corners where the wings end."""
        F = self.form
        # The same stations as the wings and the lids, so the seams share their points.
        k = (self.edge_f if sign < 0 else self.edge_r) - GAP / 2 / F.wide
        high = 0.12 if F.pickup and sign > 0 else 1 - (self.edge_f if sign < 0 else self.edge_r) - 0.004
        lid = np.linspace(0, 1, 21) * k
        u = np.unique(np.round(np.concatenate([lid, 1 - high * TOP, [1.0]]), 6))
        u = np.concatenate([-u[:0:-1], u])
        v = stops(1, 0.75, 15)
        U, V = np.meshgrid(u, v)
        z = np.full(U.shape, sign * F.end)
        top = F.lid(np.abs(U) * F.half(z, F.belt(z)), z)
        Y = mix(F.sill, top, V)
        Q, n = self.surf(np.stack([U * F.half(z, Y), Y, z], -1), 'low')
        p = patch(Q, n, 'Paint', F.color)
        p.shade = (0.57 + 0.43 * smoothstep(V / 0.72)).ravel()
        p.role = 'face'
        return p

    # --------------------------------------------------------- greenhouse
    def side_point(self, z, y):
        return np.stack([self.form.side_half(z, y), y, z], -1)

    def opening(self, corners, r, n=7):
        """Rounded quadrilateral through (a, b) corners, counted from the bottom front, clockwise."""
        c = np.asarray(corners, float)
        pts, tag = [], []
        for i in range(4):
            p, q, s = c[i], c[i - 1], c[(i + 1) % 4]
            a, b = unit(q - p), unit(s - p)
            half = np.arccos(np.clip(a @ b, -1, 1)) / 2
            d = min(r / np.tan(half), 0.45 * np.linalg.norm(q - p), 0.45 * np.linalg.norm(s - p))
            p0, p1 = p + a * d, p + b * d
            t = np.linspace(0, 1, n + 1)[:, None]
            w = np.cos(np.pi / 2 - half)
            pts.append(((1 - t) ** 2 * p0 + 2 * w * t * (1 - t) * p + t ** 2 * p1) / ((1 - t) ** 2 + 2 * w * t * (1 - t) + t ** 2))
            tag += [i] * (n + 1)
        return np.concatenate(pts), np.array(tag)

    def loop(self, corners, r, edge=12):
        """Closed loop with points along the straights too, and the matching points on the sharp outline."""
        arcs, tag = self.opening(corners, r)
        n = len(arcs) // 4
        inner, frac = [], []
        for i in range(4):
            a = arcs[i * n:(i + 1) * n]
            inner.append(a)
            frac.append(np.stack([np.full(n, i), np.linspace(-0.12, 0.12, n)], 1))
            nxt = arcs[((i + 1) % 4) * n]
            t = np.linspace(0, 1, edge + 2)[1:-1, None]
            inner.append(mix(a[-1], nxt, t))
            frac.append(np.stack([np.full(edge, i), mix(0.12, 0.88, t[:, 0])], 1))
        return np.concatenate(inner), np.concatenate(frac)

    def outline(self, corners, frac):
        """Points on a sharp quadrilateral that answer the loop's points."""
        c = np.asarray(corners, float)
        i = frac[:, 0].astype(int)
        t = frac[:, 1]
        before = t < 0
        a = c[i]
        b = np.where(before[:, None], c[i - 1], c[(i + 1) % 4])
        return a + (b - a) * np.abs(t)[:, None]

    def cell(self, opening, outer, lift, hems='', which='both', rows=9, tint=None, r=0.03):
        """Ring of sheet metal between a window opening and the panel outline. `lift` maps plane points to space."""
        inner, frac = self.loop(opening, r)
        outer = self.outline(outer, frac)
        t = stops(1, 0.6, rows)
        P = np.array([lift(mix(inner, outer, a)) for a in t])
        P = np.concatenate([P, P[:, :1]], 1)
        Q, n = self.surf(P, which)
        return patch(Q, n, 'Paint', self.form.color if tint is None else tint, hems), inner

    def ring(self, path_plane, lift, which, section, mat, tint, closed=True, out=0.0):
        """Sweep a section along a curve on the body, with its up vector on the surface normal."""
        P, n = self.surf(lift(path_plane), which)
        t = unit(np.roll(P, -1, 0) - np.roll(P, 1, 0)) if closed else unit(np.gradient(P, axis=0))
        side = unit(np.cross(n, t))
        S = np.asarray(section, float)
        S = np.concatenate([S, S[:1]])
        rows = P[:, None] + S[None, :, :1] * side[:, None] + (S[None, :, 1:] + out) * n[:, None]
        if closed:
            rows = np.concatenate([rows, rows[:1]])
        q = sheet(rows, mat=mat, tint=tint)
        f = q.f
        face = np.cross(q.v[f[:, 1]] - q.v[f[:, 0]], q.v[f[:, 2]] - q.v[f[:, 0]])
        mid = np.repeat(rows.mean(1)[:, None], rows.shape[1], 1).reshape(-1, 3)
        if (face * (q.v[f].mean(1) - mid[f].mean(1))).sum() < 0:
            q.flip()
        return q.weld()

    def pane(self, corners, lift, which, inset=0.004, r=0.03, thick=0.0038, n=14):
        """Curved glass with thickness, tucked under the seal."""
        c = np.asarray(corners, float)
        u, v = np.linspace(0, 1, n + 1), np.linspace(0, 1, 9)
        U, V = np.meshgrid(u, v)
        A = (c[0] * ((1 - U) * (1 - V))[..., None] + c[1] * ((1 - U) * V)[..., None] + c[2] * (U * V)[..., None] + c[3] * (U * (1 - V))[..., None])
        Q, N = self.surf(lift(A.reshape(-1, 2)).reshape(9, n + 1, 3), which)
        edge = np.minimum(np.minimum(U, 1 - U) * 6, np.minimum(V, 1 - V) * 4)
        shade = 0.35 + 0.65 * np.clip(edge, 0, 1)
        outer = patch(Q - N * inset, N, 'Glass', 0xffffff)
        inner = patch(Q - N * (inset + thick), -N, 'Glass', 0xffffff)
        outer.shade = inner.shade = shade.ravel()
        return [outer, inner]

    def tones(self):
        F = self.form
        return {TRABANT: 0xe9e2cf, ARO10: 0xe6dfcd}.get(F.style, F.color)

    def upper(self):
        """Pillars, frames, roof, glass and seals. Right side pieces are mirrored by the caller."""
        F = self.form
        roof = self.roof_tint()
        side = dict(Body=[], DoorFR=[], DoorRR=[], GlassDoorFR=[], GlassDoorRR=[], GlassSideR=[])
        mid = dict(Body=[], Windscreen=[], RearScreen=[])
        lift = lambda a: self.side_point(a[..., 0], a[..., 1])
        top = F.eave + 0.0
        belt = lambda z: float(F.belt(np.clip(z, F.frontGlass, F.glass)))
        sill = lambda z: belt(z) + 0.0

        def front(y):
            """z where the side plane meets the windscreen."""
            z = 0.0
            for _ in range(3):
                x = F.side_half(z, y)
                z = float(F.screen(x, y, True))
            return z

        def rear(y):
            z = 0.0
            for _ in range(3):
                x = F.side_half(z, y)
                z = float(F.screen(x, y, False))
            return z
        ytop = top + 0.012
        # Window lines from the reference, widened to leave room for a frame.
        wins = self.panes['side']
        posts = []
        rail = top - 0.024
        for k, w in enumerate(wins):
            (b0, b1), (t0, t1) = w['bottom'], w['top']
            y0 = max(belt((b0 + b1) / 2), min(w['y'])) + 0.004
            slope0, slope1 = (t0 - b0) / (w['y'][1] - w['y'][0]), (t1 - b1) / (w['y'][1] - w['y'][0])
            at = lambda b, m, y: b + m * (y - w['y'][0])
            w['open'] = [(at(b0, slope0, y0) + 0.012, y0), (at(b0, slope0, rail) + 0.012, rail), (at(b1, slope1, rail) - 0.012, rail), (at(b1, slope1, y0) - 0.012, y0)]
            w['line'] = lambda y, b0=b0, b1=b1, s0=slope0, s1=slope1, w=w: (b0 + s0 * (y - w['y'][0]), b1 + s1 * (y - w['y'][0]))
        g = GAP / 2
        frame = 0.021
        low = lambda z: belt(z) - 0.012
        count = len(wins)
        self.windows = []
        for k, w in enumerate(wins):
            rear_door = not w['door'] and k == 1 and not F.twoDoor and not F.pickup
            name = 'DoorFR' if w['door'] else 'DoorRR' if rear_door else 'Body'
            lead = lambda y, w=w: w['line'](y)[0] - frame
            trail = lambda y, w=w: w['line'](y)[1] + frame
            moving = name != 'Body'
            # Doors meet in the middle of the pillar.
            if k + 1 < count and moving:
                nxt = wins[k + 1]
                trail = lambda y, w=w, nxt=nxt: 0.5 * (w['line'](y)[1] + nxt['line'](y)[0]) - g
            if k and wins[k - 1]['door']:
                prev = wins[k - 1]
                lead = lambda y, w=w, prev=prev: 0.5 * (prev['line'](y)[1] + w['line'](y)[0]) + g
            if k and not wins[k - 1]['door']:
                prev = wins[k - 1]
                lead = lambda y, w=w, prev=prev, k=k: 0.5 * (prev['line'](y)[1] + w['line'](y)[0]) + (g if count > 2 and k == 2 else 0)
            y0, y1 = low((w['bottom'][0] + w['bottom'][1]) / 2), ytop if not moving else top - 0.004
            outer = [(lead(y0), y0), (lead(y1), y1), (trail(y1), y1), (trail(y0), y0)]
            piece, loop = self.cell(w['open'], outer, lift, 'tb' if moving else 't', 'both' if not moving else 'cab', r=0.034 if F.style not in (TRABANT, D1100, VOLGA) else 0.05,
                                    tint=F.color if moving else roof)
            side[name].append(piece)
            glass = 'GlassDoorFR' if w['door'] else 'GlassDoorRR' if rear_door else 'GlassSideR'
            grown = [(a + da, y + dy) for (a, y), (da, dy) in zip(w['open'], [(-0.008, -0.02), (-0.008, 0.008), (0.008, 0.008), (0.008, -0.02)])]
            side[glass] += self.pane(grown, lift, 'cab')
            which = 'cab'
            seal = [(-0.006, -0.006), (0.008, -0.006), (0.0085, 0.0005), (0.006, 0.0032), (0.0, 0.0038), (-0.0045, 0.002)]
            side[name].append(self.ring(loop, lift, which, seal, 'Rubber', 0x17181a))
            if F.style in (0, 8, 1, 5, TX, VOLGA, TRABANT, D1100, TOURIST, MOSKVICH, SKODA):
                bright = [(-0.0095, 0.0), (-0.0085, 0.0034), (-0.006, 0.0046), (-0.0035, 0.0036), (-0.003, 0.0)]
                side[name].append(self.ring(loop, lift, which, bright, 'Chrome', 0xc8c9c4))
            self.windows.append(dict(part=name, loop=loop, lead=lead, trail=trail))
            w['outer'] = outer
            w['name'] = name
        # Pillars at either end, up to the edges of the screens.
        def post(a, b, y0, y1, hems, n=9):
            ys = np.linspace(y0, y1, 19)
            rows = []
            for y in ys:
                za, zb = a(y), b(y)
                rows.append(self.side_point(mix(za, zb, stops(1, 0.7, n)), np.full(n + 1, y)))
            Q, N = self.surf(np.array(rows), 'both')
            return patch(Q, N, 'Paint', roof, hems)
        first, final = wins[0], wins[-1]
        lead0 = self.windows[0]['lead']
        side['Body'].append(post(front, lambda y: lead0(y) - 2 * g, low(F.frontGlass), ytop, 'r'))
        trail1 = self.windows[-1]['trail']
        moving = final['name'] != 'Body'
        side['Body'].append(post(lambda y: trail1(y) + (2 * g if moving else 0), rear, low(F.glass), ytop, 'l' if moving else '', 12))
        # Rail over the doors.
        doors = [w for w in wins if w['name'] != 'Body']
        ya, yb = top - 0.004 + 2 * g, ytop
        za, zb = doors[0]['outer'][1][0] - 0.004, doors[-1]['outer'][2][0] + 0.004
        zs = np.linspace(za, zb, 30)
        P = np.array([self.side_point(zs, np.full(30, y)) for y in np.linspace(ya, yb, 5)])
        Q, N = self.surf(P, 'cab')
        side['Body'].append(patch(Q, N, 'Paint', roof, 't'))
        # Roof.
        ks = np.concatenate([[-1.0, -0.985, -0.965, -0.94, -0.9], np.linspace(-0.84, 0.84, 23), [0.9, 0.94, 0.965, 0.985, 1.0]])
        ts = stops(1, 0.75, 30)
        rows = []
        for t in ts:
            row = []
            for k in ks:
                z = 0.0
                for _ in range(3):
                    x = k * F.side_half(z, ytop)
                    y = F.roof(x, z)
                    z = mix(F.screen(x, y, True), F.screen(x, y, False), t)
                row.append((x, F.roof(x, z), z))
            rows.append(row)
        Q, N = self.surf(np.array(rows, float), 'cab')
        mid['Body'].append(patch(Q, N, 'Paint', roof))
        self.roof_grid = Q, N
        # Side rail between the frames' top line and the roof edge: closed by the shared sharp edge at `ytop`.
        ys = [ytop, None]
        zs = np.linspace(front(ytop), rear(ytop), 41)
        a = self.side_point(zs, np.full(41, ytop))
        b = np.array([[F.side_half(z, ytop), F.roof(F.side_half(z, ytop), z), z] for z in zs])
        P = np.array([mix(a, b, t) for t in np.linspace(0, 1, 5)])
        Q, N = self.surf(P, 'cab')
        side['Body'].append(patch(Q, N, 'Paint', roof))
        if F.style not in (LOGAN, W124, TICO, CIELO, NOVA):
            # Drip rail along the roof edge and down the windscreen pillar.
            edge = [self.side_point(np.array([front(y)]), np.array([y]))[0] for y in np.linspace(low(F.frontGlass) + 0.05, ytop, 14)]
            line = np.concatenate([np.array(edge)[:-1], b[1:]])
            sec = [(-0.007, -0.004), (-0.0075, 0.006), (-0.005, 0.0085), (-0.002, 0.007), (0.0015, 0.0045), (0.0055, 0.0065), (0.0075, 0.005), (0.007, -0.004)]
            side['Body'].append(self.ring(line, lambda p: p, 'cab', sec, 'Paint', roof, closed=False))
            if F.style in (0, 8, BREAK, TRABANT, VOLGA, TX, D1100, TOURIST, MOSKVICH):
                lip = [(-0.0085, 0.004), (-0.0092, 0.0085), (-0.006, 0.0105), (-0.0045, 0.0088)]
                side['Body'].append(self.ring(line, lambda p: p, 'cab', lip, 'Chrome', 0xc8c9c4, closed=False))
        # Screens.
        for nose in (True, False):
            lift2 = self.screen_lift(nose)
            v0 = 0.075 if nose else 0.085
            m = 0.052 if nose else 0.06
            hole = [(-1 + m, v0), (-1 + m * 0.9, 0.925), (1 - m * 0.9, 0.925), (1 - m, v0)]
            sharp = [(-1, -0.01), (-1, 1.0), (1, 1.0), (1, -0.01)]
            piece, loop = self.cell(hole, sharp, lift2, 't', 'both', 8, tint=roof, r=0.075)
            mid['Body'].append(piece)
            grown = [(a * 1.012, y + d) for (a, y), d in zip(hole, (-0.02, 0.015, 0.015, -0.02))]
            mid['Windscreen' if nose else 'RearScreen'] += self.pane(grown, lift2, 'cab', n=26)
            seal = [(-0.013, -0.006), (0.012, -0.006), (0.0125, 0.001), (0.009, 0.0062), (0.002, 0.0078), (-0.006, 0.0074), (-0.0115, 0.0045), (-0.013, 0.0)]
            mid['Body'].append(self.ring(loop, lift2, 'cab', seal, 'Rubber', 0x141517))
            if F.style in (0, 8, TX, VOLGA, D1100, TOURIST, MOSKVICH, TRABANT):
                insert = [(-0.0035, 0.006), (-0.003, 0.0088), (0.0, 0.0098), (0.003, 0.0088), (0.0035, 0.006)]
                mid['Body'].append(self.ring(loop, lift2, 'cab', insert, 'Chrome', 0xc8c9c4))
            self.anchors['screen' + ('F' if nose else 'R')] = (lift2, hole)
        return side, mid

    def roof_tint(self):
        for p in self.ref.prims:
            if p.at('saloon:386', 'coachwork:255'):
                return p.color
        return self.form.color

    def screen_lift(self, nose):
        F = self.form
        yb = float(F.belt(F.frontGlass if nose else F.glass)) + 0.0

        def lift(a):
            k, v = a[..., 0], a[..., 1]
            z = np.zeros(np.shape(k))
            y = np.zeros(np.shape(k))
            x = np.zeros(np.shape(k))
            for _ in range(4):
                yt = F.roof(x, z)
                y = mix(yb, yt, v)
                x = k * F.side_half(z, y)
                z = F.screen(x, y, nose)
            return np.stack([x, y, z], -1)
        return lift

    # ------------------------------------------------------------- wheels
    def arches(self):
        """Rolled lips and the wells behind them, right side."""
        F = self.form
        out = []
        for axle in (F.hub['front'], F.hub['rear']):
            z, y = self.arch_columns(axle, 44)
            s = self.level(z, y)
            P = self.skin(z, s)
            Q, n = self.surf(P, 'low')
            centre = np.array([0, F.radius, axle])
            inward = unit((centre - Q) * [0, 1, 1])
            # Lip: over the edge, 14 mm flange towards the tyre, then a return inside.
            sec = [(0.0, 0.0, n), (0.0025, -0.0008, None), (0.004, -0.004, None), (0.0045, -0.012, None), (0.001, -0.024, None), (-0.006, -0.028, None)]
            rows = [Q + inward * a + n * b for a, b, _ in sec]
            N = self._numeric(np.array(rows), (0, 0, 0))
            N = np.where(((N * inward).sum(-1, keepdims=True)) < 0, -N, N)
            N[0] = n
            out.append(patch(np.array(rows), N, 'Paint', F.color))
            # Well: a drum from the wing to the inner wheelhouse.
            r = np.hypot(z - axle, y - F.radius) + 0.012
            ang = np.arctan2(y - F.radius, z - axle)
            deep = max(0.42, F.hub['x'] - 0.2)
            rows = []
            for x in np.linspace(0, 1, 7):
                q = np.stack([mix(Q[:, 0] - 0.02, np.full(len(Q), deep), x), F.radius + np.sin(ang) * r, axle + np.cos(ang) * r], -1)
                q[:, 1] = np.minimum(q[:, 1], y + 0.02)
                rows.append(q)
            P = np.array(rows)
            p = patch(P, self._numeric(P, (0, -1, 0)), 'Under', 0x1c1a17)
            p.shade = np.repeat(mix(0.5, 0.12, np.linspace(0, 1, 7)), len(Q))
            out.append(p)
            wall = np.array([np.stack([np.full(len(Q), deep), mix(rows[-1][:, 1], F.sill - 0.05, t), rows[-1][:, 2]], -1) for t in np.linspace(0, 1, 4)])
            p = patch(wall, np.tile([1.0, 0, 0], (4, len(Q), 1)), 'Under', 0x1c1a17)
            p.shade = np.full(len(p.v), 0.15)
            out.append(p)
        return out

    # --------------------------------------------------------- old details
    def adhere(self, P):
        """Carry reference points along with the skin where the corners became round. Fades out 12 cm from the body."""
        F = self.form
        P = np.asarray(P, float)
        U = self._unpress(P) if not F.vintage else P
        fields = [F.low_field(U), F.cab_field(U)]
        which = np.where(fields[0] < fields[1] + 0.01, 0, 1)
        sharp = np.stack([self._sharp(U, k) for k in (0, 1)], -1)
        moved = P.copy()
        for k, name in enumerate(('low', 'cab')):
            fs, f = sharp[:, k], fields[k]
            m = (which == k) & (f - np.maximum(fs, 0) > 0.0012) & (fs > -0.02) & (fs < 0.12)
            if not m.any():
                continue
            _, n = F.surface(U[m], name)
            fade = 1 - smoothstep(np.maximum(fs[m], 0) / 0.12)
            # Straight down by what the corner lost. Going to the nearest point instead would slide layers through each other.
            moved[m] = P[m] - n * ((f[m] - np.maximum(fs[m], 0)) * fade)[:, None]
        return moved

    def _sharp(self, P, k):
        F = self.form
        x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
        if k == 0:
            return np.maximum.reduce([x - F.half(z, y), np.abs(z) - F.end, y - F.lid(x, z)])
        h = F.eave - F.belt(F.frontGlass)
        a = F.header - F.frontGlass
        b = max(F.glass - F.back, 0)
        return np.maximum.reduce([x - F.side_half(z, y), (F.screen(x, y, True) - z) * h / np.hypot(h, a), (z - F.screen(x, y, False)) * h / np.hypot(h, b), y - F.roof(x, z)])


def fits(ref):
    s = ref.head['spec']
    return 'end' in s and s.get('style') != 23
