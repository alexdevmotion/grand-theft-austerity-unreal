"""The pressed shape of each saloon, hatch and estate as smooth functions.

Ported from the original's profile tables so the silhouettes stay the same.
On top of them this module defines an implicit body: the sharp planes meet in
real radii, and every panel samples the same surface and the same normals.
Highlights therefore run straight across the shut lines.
"""
import numpy as np

from meshlib import smoothstep as smooth, unit

(BREAK, CLUB, NOVA, CIELO, LIBERTA, PAPUC, TICO, LASTUN, TRABANT, LOGAN, VOLGA, SPORT, VFTS, R5, W124, M3, TURBO) = (
    1, 2, 3, 4, 5, 6, 7, 11, 12, 13, 14, 16, 17, 18, 19, 20, 21)
(D1100, ESTAFETTE, ARO10, MALUCH, TOURIST, MOSKVICH, SKODA, TX, ACR) = range(22, 31)
VINTAGE = (0, 8, TX, ACR)


def mix(a, b, t):
    return a + (b - a) * t


class Form:
    def __init__(self, spec):
        self.s = spec
        self.style = spec['style']
        for k in ('end', 'wide', 'hub', 'arch', 'sill', 'doorStart', 'doorEnd', 'rearEnd', 'frontGlass', 'roofHalf', 'color', 'radius',
                  'header', 'back', 'eave', 'glass', 'vintage', 'pickup', 'small', 'club', 'taxi', 'modern', 'twoDoor'):
            setattr(self, k, spec[k])
        self.fit, self.classic = spec.get('fit'), spec.get('classic')
        st = self.style
        table = BODY.get(st, BODY[0])
        self.lip, self.cowl, self.quarter, self.tail = table
        self.bump = 0.0
        if self.vintage:
            self.sill, self.arch, self.rearEnd = 0.313, 0.363, 0.84
            self.frontGlass = -0.879
            self.roofHalf = 0.613
        self.round = (self.classic or {}).get('rounding') or (self.fit or {}).get('rounding') or \
            {LASTUN: 0.037, TRABANT: 0.059, VOLGA: 0.078, LOGAN: 0.137, CIELO: 0.174, NOVA: 0.124, PAPUC: 0.11, TICO: 0.074, BREAK: 0.042}.get(st, 0.069)
        # Fillets: across the car, along it, vertical, under the sill.
        self.radii = dict(x=0.034, z=0.05, y=0.028, low=0.03)
        self.radii.update(RADII.get(st, {}))
        self.cab = dict(x=0.046, z=0.05, y=0.04)
        self.ledge = LEDGE.get(st, 0.022)

    # --------------------------------------------------------- lower body
    def belt(self, z):
        z = np.asarray(z, float)
        if self.vintage:
            return 0.856 + 0.019 * z - 0.087 * smooth((-z - 0.934) / 1.32) - 0.106 * smooth((z - 1.024) / 1.119)
        st = self.style
        blend = np.clip((self.frontGlass - z) / (self.end + self.frontGlass), 0, 1)
        if st == TURBO:
            front = self.cowl - 0.039 * blend - 0.117 * smooth((blend - 0.627) / 0.373)
        else:
            e = {LASTUN: 1.13, VOLGA: 2.72, TRABANT: 1.34}.get(st, 1.73 if self.modern else 1.45 if self.club else 2.24)
            front = mix(self.cowl, self.lip, blend ** e)
        if self.pickup:
            back = mix(self.cowl, self.tail, smooth((z + 0.36) / 0.39))
        else:
            mid = mix(self.cowl, self.quarter, (z - self.frontGlass) / (self.glass - self.frontGlass))
            rear = mix(self.quarter, self.tail, smooth((z - self.glass) / (self.end - self.glass)))
            back = np.where(z < self.glass, mid, rear)
        return np.where(z < self.frontGlass, front, back)

    def half(self, z, y):
        z, y = np.asarray(z, float), np.asarray(y, float)
        st = self.style
        if self.vintage:
            t = (y - 0.285) / (self.belt(z) - 0.285)
            return 0.821 - 0.044 * (1 - smooth(t / 0.37)) - 0.062 * smooth((t - 0.59) / 0.434) - 0.079 * smooth((np.abs(z) - 1.81) / 0.26) \
                + 0.005 * np.sin(np.clip(t, 0, 1.1) * 5)
        v = np.clip((y - self.sill) / (self.belt(z) - self.sill), 0, 1)
        az, w, end = np.abs(z), self.wide, self.end
        if self.classic:
            c = self.classic
            shoulder = c['shoulder'] * smooth((v - 0.75) / 0.25)
            rocker = (0.013 if st == ARO10 else 0.063 if st == MOSKVICH else 0.035) * (1 - smooth(v / 0.34))
            corner = smooth((az - end + 0.237) / 0.237)
            ridge = 0.009 * np.exp(-(((y - c['hip']) / 0.019) ** 2))
            return w - shoulder - rocker + ridge - (0.008 if st == ARO10 else 0.034) * corner
        if self.fit:
            t = st == TURBO
            gap = np.minimum(np.abs(z - self.hub['front']), np.abs(z - self.hub['rear']))
            corner = smooth((az - end + 0.292) / 0.292)
            haunch = np.where(z > 0, 1, 0.78) * (1 - smooth((gap - 0.144) / 0.534)) if t else 1 - smooth((gap - 0.321) / (0.159 if st == M3 else 0.241))
            shoulder = smooth((v - (0.51 if t else 0.78)) / (0.49 if t else 0.22))
            sidewall = 1 - smooth(v / (0.48 if t else 0.207))
            square = st in (VFTS, M3)
            flare = self.fit['flare'] * haunch * (1 - (0.35 if t else 0.87) * shoulder)
            crease = 0.01 * np.exp(-((v - 0.734) ** 2) / 0.001) if square else 0
            return w - self.fit['flare'] + flare - (0.017 if square else 0.044) * shoulder - (0.066 if t else 0.022) * sidewall \
                - (0.073 if t else 0.041) * corner + crease
        if st == LASTUN:
            return w - 0.033 * (1 - smooth(v / 0.38)) - 0.035 * smooth((v - 0.8) / 0.2) + 0.012 * np.exp(-((v - 0.416) ** 2) / 0.0011) \
                - 0.025 * smooth((az - end + 0.17) / 0.17)
        if st in (TRABANT, VOLGA):
            corner = smooth((az - end + 0.31) / 0.31)
            taper = 0.047 if st == TRABANT else 0.079
            return w - 0.061 * (1 - smooth(v / 0.56)) - taper * smooth((v - 0.77) / 0.23) + 0.013 * np.exp(-((v - 0.755) ** 2) / 0.00093) - 0.046 * corner
        m = self.modern
        lower = (0.102 if m else 0.056) * (1 - smooth(v / 0.44))
        waist = (0.047 if st == LOGAN else 0.067 if m else 0.031 if self.club else 0.044) * smooth((v - 0.67) / 0.33)
        crease = (-0.008 if self.club else 0.011) * np.exp(-((v - 0.66) ** 2) / 0.0019)
        feather = (0.082 if m else 0.048) * smooth((az - end + 0.26) / 0.26)
        return w - lower - waist - feather + crease

    def lid(self, x, z):
        """Height of the bonnet, scuttle and boot."""
        x, z = np.asarray(x, float), np.asarray(z, float)
        b = self.belt(z)
        w = self.half(z, b)
        k = np.clip(np.abs(x) / w, 0, 1.2)
        nose = z < 0
        a = np.where(nose, self.frontGlass, self.glass)
        v = np.clip((z - a) / (np.where(nose, -self.end, self.end) - a), 0, 1)
        if self.vintage:
            raised = 0.023 + 0.009 * np.sin(v * np.pi)
        else:
            raised = 0.024 + 0.015 * np.sin(v * np.pi)
        inside = (z > self.frontGlass) & (z < self.glass)
        raised = np.where(inside, 0.02, raised)
        y = b + raised * (1 - np.minimum(k, 1) ** 4)
        if self.modern:
            y = y + np.where(nose, 0.014 * np.exp(-((k - 0.707) ** 2) / 0.005), 0) * np.where(inside, 0, 1)
        if self.vintage:
            # Two creases run down the 1300's bonnet and the boot is dished.
            y = y + np.where(nose, 1, 0) * np.where(inside, 0, 1) * 0.006 * np.exp(-((k - 0.6) / 0.05) ** 2) * np.sin(np.clip(v, 0, 1) * np.pi) ** 0.5
            y = y - np.where(nose, 0, 1) * np.where(inside, 0, 1) * 0.012 * np.exp(-(k / 0.62) ** 4) * np.sin(np.clip(v, 0, 1) * np.pi)
        if self.style == TURBO:
            c = self.cowl + 0.024 - 0.261 * v ** 1.43
            ridge = 0.024 + v * 0.117
            bucket = np.exp(-((k - 0.839) ** 2) / 0.032) * smooth((1 - k) / 0.151)
            deck = mix(c, b, smooth((k - 0.51) / 0.277)) + bucket * ridge * smooth(v / 0.593)
            y = np.where(nose & ~inside, deck, y)
        return y

    def low_field(self, P):
        x, y, z = np.abs(P[..., 0]), P[..., 1], P[..., 2]
        r = self.radii
        a = (x - self.half(z, y)) / r['x']
        b = (np.abs(z) - self.end) / r['z']
        c = (y - self.lid(x, z)) / r['y']
        d = (self.under(z) - y) / r['low']
        q = np.stack([a, b, c, d], -1) + 1
        return (np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(-1), 0) - 1) * min(r['x'], r['y'])

    def under(self, z):
        return np.full(np.shape(z), self.sill - 0.075)

    # --------------------------------------------------------- greenhouse
    def base(self, z):
        """Half width at the bottom of the side glass."""
        z = np.asarray(z, float)
        w = self.half(np.clip(z, -self.end, self.end), self.belt(z)) - self.ledge
        if self.vintage:
            w = w - 0.088 * smooth((z - 0.834) / 0.46)
        return w

    def foot(self):
        return 0.004

    def level(self, z, y):
        yb = self.belt(np.clip(z, self.frontGlass, self.glass)) + self.foot()
        return (y - yb) / (self.eave - yb)

    def side_half(self, z, y):
        v = np.clip(self.level(z, y), -0.3, 1.25)
        top = self.roofHalf + 0.012
        if self.vintage:
            top = top - 0.04 * smooth((np.asarray(z) - 0.55) / 0.5)
        # Sheet metal and glass are both slightly barrelled.
        return mix(self.base(z), top, v) + 0.011 * np.sin(np.clip(v, 0, 1) * np.pi)

    def screen(self, x, y, nose):
        """z of the windscreen or rear window plane."""
        a, b = (self.frontGlass, self.header) if nose else (self.glass, self.back)
        yb = self.belt(a) + 0.01
        v = np.clip((y - yb) / (self.eave - yb), -0.35, 1.3)
        s = -1 if nose else 1
        w = mix(self.base(a), self.roofHalf, np.clip(v, 0, 1))
        k = np.clip(np.abs(x) / w, 0, 1.15)
        bulge = 1 - k * k
        amount = (0.05 if nose else 0.038) if self.vintage else 0.029
        return mix(a, b, v) + s * bulge * (amount + 0.019 * np.sin(np.clip(v, 0, 1) * np.pi))

    def roof(self, x, z):
        k = np.clip(np.abs(x) / (self.roofHalf + 0.012), 0, 1.3)
        t = np.clip((z - self.header) / (self.back - self.header), -0.2, 1.2) * 2 - 1
        e = self.eave
        if self.style == TRABANT:
            c = np.sqrt(np.maximum(0, 1 - np.minimum(k, 1) ** 4))
            return e + 0.015 + (0.051 + 0.027 * (1 - t * t)) * c
        if self.style == LASTUN:
            return e + 0.02 + 0.031 * (1 - k ** 4) + 0.009 * (1 - t * t)
        if self.vintage:
            return e + 0.067 - 0.043 * k ** 4 - 0.02 * np.abs(t) ** 4
        r = 1 - k ** 4
        return e + 0.021 + 0.041 * r + 0.009 * (1 - t ** 4) + 0.007 * (1 - t * t) * r

    def cab_field(self, P):
        x, y, z = np.abs(P[..., 0]), P[..., 1], P[..., 2]
        r = self.cab
        fa, fb = self.header - self.frontGlass, self.glass - self.back
        h = self.eave - self.belt(self.frontGlass)
        a = (x - self.side_half(z, y)) / r['x']
        b1 = (self.screen(x, y, True) - z) * (h / np.hypot(h, fa)) / r['z']
        b2 = (z - self.screen(x, y, False)) * (h / np.hypot(h, max(fb, 0))) / r['z']
        c = (y - self.roof(x, z)) / r['y']
        q = np.stack([a, b1, b2, c], -1) + 1
        return (np.linalg.norm(np.maximum(q, 0), axis=-1) + np.minimum(q.max(-1), 0) - 1) * min(r['x'], r['y'])

    def field(self, P, which):
        if which == 'low':
            return self.low_field(P)
        if which == 'cab':
            return self.cab_field(P)
        # Pillars flow into the wings and the scuttle.
        a, b = self.low_field(P), self.cab_field(P)
        k = 0.055
        h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
        return mix(b, a, h) - k * h * (1 - h)

    def project(self, P, which='low', steps=7):
        """Drop points of the sharp shape onto the rounded one."""
        P = np.array(P, float)
        e = 1e-5
        g = None
        for _ in range(steps):
            f = self.field(P, which)
            g = np.stack([(self.field(P + d, which) - self.field(P - d, which)) / (2 * e) for d in np.eye(3) * e], -1)
            P = P - (f / np.maximum((g * g).sum(-1), 0.05))[..., None] * g
        g = np.stack([(self.field(P + d, which) - self.field(P - d, which)) / (2 * e) for d in np.eye(3) * e], -1)
        return P, unit(g)

    # -------------------------------------------------------------- press
    def contour(self, x, y, z):
        if self.vintage:
            return z
        over = np.abs(z) - self.end + 0.47
        cap = smooth(np.clip(over, 0, None) / 0.47)
        arc = np.minimum(1, np.abs(x) / self.wide)
        curve = self.round * np.where(self.pickup & (z > 0), 0.39, 1)
        bevel = (0.038 + 0.026 * arc) * smooth((y - np.where(z < 0, self.lip, self.tail) + 0.09) / 0.126)
        return z - np.sign(z) * cap * (curve * (0.47 * arc ** 2 + 0.53 * arc ** 5) + bevel * (0.74 if self.modern else 0.238))

    def press(self, P):
        if self.vintage:
            return P
        st = self.style
        x, y, z = P[..., 0], P[..., 1], P[..., 2]
        e, h, bk = self.eave, self.header, self.back
        free = (np.abs(z) < self.end - 0.47) & (y < e - (0.39 if st > LASTUN else 0.19))
        ends = smooth((h + 0.19 - z) / 0.2) + smooth((z - bk + 0.2) / 0.22)
        corner = np.minimum(1, np.abs(x) / self.roofHalf)
        crown = (0.007 if st == TRABANT else 0.016 if st == LOGAN else 0.041 if self.modern else 0.022) * ends * smooth((y - e + 0.19) / 0.19) \
            * (0.56 + 0.44 * corner * corner)
        nx, ny, nz = x, y - crown, self.contour(x, y, z)
        if st in (TRABANT, LOGAN, VOLGA) or self.fit or self.classic:
            up = y > e - 0.39
            edge = np.minimum(1, np.abs((2 * z - h - bk) / (bk - h)))
            amount = (self.classic or {}).get('crown') or {TURBO: 0.113, VFTS: 0.018, TRABANT: 0.089, LOGAN: 0.063}.get(st, 0.043)
            pinch = (edge ** 2 * 0.65 + edge ** 6 * 0.35) * smooth((y - e + 0.39) / 0.415)
            drop = amount * pinch * (0.26 + 0.74 * corner ** 2)
            taper = 0.044 if st in (D1100, MOSKVICH) else 0.012 if st in (ARO10, TOURIST) else 0.029
            narrow = (0.069 if st == TURBO else 0.041 if st == TRABANT else taper) * corner ** 3 * pinch
            nx = np.where(up, x - np.sign(x) * narrow, nx)
            ny = np.where(up, y - crown - drop, ny)
            nz = np.where(up, self.contour(x, y, z) if self.classic else z, nz)
        return np.stack([np.where(free, x, nx), np.where(free, y, ny), np.where(free, z, nz)], -1)

    def surface(self, P, which='low'):
        """Sharp points -> finished points and normals."""
        shape = np.shape(P)
        Q, n = self.project(np.reshape(P, (-1, 3)), which)
        if not self.vintage:
            h = np.where(np.abs(n[:, 1:2]) < 0.9, 1.0, 0.0) * np.array([[0, 1.0, 0]]) + np.where(np.abs(n[:, 1:2]) < 0.9, 0.0, 1.0) * np.array([[1.0, 0, 0]])
            t = unit(np.cross(n, h))
            b = np.cross(n, t)
            e = 5e-4
            m = np.cross(self.press(Q + t * e) - self.press(Q - t * e), self.press(Q + b * e) - self.press(Q - b * e))
            Q, n = self.press(Q), unit(m)
        return Q.reshape(shape), n.reshape(shape)

    def arch_line(self, axle, a):
        """Wheel opening: angle 0 at the front foot, pi at the back."""
        a = np.asarray(a, float)
        if self.vintage:
            return axle - 0.363 * np.cos(a), 0.295 + 0.373 * np.sin(a)
        st = self.style
        hard = st in (CLUB, NOVA, TICO, LASTUN, TRABANT, VFTS, R5, M3, ARO10, MALUCH)
        e = 0.39 if st == TRABANT else 0.29 if st == LASTUN and axle > 0 else 0.36 if st == ARO10 else 0.68 if hard else 1
        return axle - self.arch * np.cos(a), self.sill + (self.radius * 2 + (0.037 if self.fit else 0.064) - self.sill) * np.maximum(0, np.sin(a)) ** e


# lip, cowl, quarter, tail heights
BODY = {
    0: (0.755, 0.841, 0.878, 0.79), 1: (0.747, 0.838, 0.869, 0.817), 2: (0.641, 0.836, 0.89, 0.803), 3: (0.662, 0.836, 0.909, 0.855),
    4: (0.679, 0.85, 0.922, 0.866), 5: (0.739, 0.837, 0.878, 0.816), 6: (0.784, 0.903, 0.992, 0.992), 7: (0.639, 0.827, 0.858, 0.791),
    11: (0.629, 0.804, 0.859, 0.843), 12: (0.725, 0.827, 0.835, 0.811), 13: (0.748, 0.894, 0.995, 0.977), 14: (0.777, 0.882, 0.897, 0.874),
    16: (0.721, 0.806, 0.842, 0.754), 17: (0.767, 0.838, 0.876, 0.857), 18: (0.638, 0.801, 0.85, 0.829), 19: (0.767, 0.865, 0.918, 0.869),
    20: (0.705, 0.816, 0.887, 0.868), 21: (0.493, 0.754, 0.766, 0.645), 22: (0.736, 0.806, 0.822, 0.729), 23: (1.021, 1.137, 1.146, 1.121),
    24: (0.897, 0.972, 0.992, 0.975), 25: (0.629, 0.754, 0.763, 0.682), 26: (0.736, 0.826, 0.814, 0.806), 27: (0.793, 0.853, 0.818, 0.761),
    28: (0.731, 0.833, 0.858, 0.786),
}
RADII = {
    CLUB: dict(x=0.022, y=0.018), TRABANT: dict(x=0.045, y=0.035), VOLGA: dict(x=0.05, y=0.04), TURBO: dict(x=0.075, y=0.05, z=0.09),
    LOGAN: dict(x=0.03, y=0.025), CIELO: dict(x=0.028, y=0.022), NOVA: dict(x=0.024, y=0.02), W124: dict(x=0.032, y=0.026), M3: dict(x=0.02, y=0.016),
    VFTS: dict(x=0.02, y=0.016), D1100: dict(x=0.04, y=0.032), MALUCH: dict(x=0.026, y=0.02), ARO10: dict(x=0.018, y=0.015), TICO: dict(x=0.028, y=0.022),
}
LEDGE = {TURBO: 0.03, CIELO: 0.012, NOVA: 0.012, LOGAN: 0.012, TICO: 0.014, W124: 0.016}
