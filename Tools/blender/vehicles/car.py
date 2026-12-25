"""Assemble one car from the reference primitives and the production modules."""
import json
import math

import numpy as np

import cabin
import classify
import detail
import haul
import prints
from form import Form
from meshlib import Piece, Ref, box, grid_faces, join, rod, rounded_rect, srgb, unit
from shell import REPLACED, Shell, fits

FL, FR = 'FL', 'FR'


def r(x, n=4):
    if isinstance(x, (list, tuple, np.ndarray)):
        return [r(a, n) for a in x]
    if isinstance(x, (float, np.floating)):
        return round(float(x), n) + 0.0
    if isinstance(x, np.integer):
        return int(x)
    return x


def dumps(o, depth=0, limit=150):
    """Readable JSON: short objects stay on one line."""
    flat = json.dumps(o, ensure_ascii=False)
    if len(flat) + depth * 2 <= limit or not isinstance(o, (dict, list)) or not o:
        return flat
    pad = '  ' * (depth + 1)
    if isinstance(o, dict):
        body = ',\n'.join(f'{pad}{json.dumps(k, ensure_ascii=False)}: {dumps(v, depth + 1)}' for k, v in o.items())
        return '{\n' + body + '\n' + '  ' * depth + '}'
    return '[\n' + ',\n'.join(pad + dumps(v, depth + 1) for v in o) + '\n' + '  ' * depth + ']'


class Part:
    def __init__(self, group, pivot=(0, 0, 0), **meta):
        self.group, self.pivot, self.meta, self.pieces = group, [float(x) for x in pivot], meta, []

    def add(self, *pieces):
        for p in pieces:
            if isinstance(p, (list, tuple)):
                self.add(*p)
            elif p is not None and len(p.f):
                self.pieces.append(p)
        return self


class Built:
    def __init__(self, ref):
        self.ref, self.head, self.spec = ref, ref.head, ref.head['spec']
        self.slug = ref.slug
        self.asset = ref.slug.replace('-', '_')
        self.parts = {}
        self.info = {}
        self.lettering, self.stickers, self.tape = [], [], []
        self.rig = haul.Rig(self) if self.slug in haul.PLANS else None

    def part(self, name, group='body', pivot=(0, 0, 0), **meta):
        if name not in self.parts:
            self.parts[name] = Part(group, pivot, **meta)
        return self.parts[name]

    def at(self, name):
        return self.parts[name]

    def describe(self):
        h, s = self.head, self.spec
        parts = []
        for name, p in self.parts.items():
            if not p.pieces:
                continue
            row = dict(name=name, mesh=p.meta.get('mesh') or f'SM_{self.asset}_{name}', group=p.group, pivot=r(p.pivot))
            row.update({k: r(v) for k, v in p.meta.items() if v is not None and k != 'mesh'})
            lo = np.min([q.lo for q in p.pieces], 0) - p.pivot
            hi = np.max([q.hi for q in p.pieces], 0) - p.pivot
            row['bounds'] = r([lo, hi], 3)
            parts.append(row)
        out = dict(slug=self.slug, style=h['style'], edition=h.get('edition'), name=h['size']['name'],
                   folder=f'/Game/Vehicles/{self.asset}', size=h['size'])
        out.update(self.info)
        out['parts'] = parts
        return {k: v for k, v in out.items() if v is not None}


def rotate(v, axis, angle, pivot):
    axis = unit(axis)
    p = v - pivot
    c, s = math.cos(angle), math.sin(angle)
    return pivot + p * c + np.cross(axis, p) * s + np.outer(p @ axis, axis) * (1 - c)


def wheels(b):
    """Rim and tyre as two parts per corner. Corners that are alike share a mesh."""
    names = [('Left front wheel', 'FL'), ('Right front wheel', 'FR'), ('Left middle wheel', 'ML'), ('Right middle wheel', 'MR'),
             ('Left rear wheel', 'RL'), ('Right rear wheel', 'RR')]
    rows, made = [], {}
    kind = detail.tyre_kind(b)
    for mesh, tag in names:
        rec = b.ref.meshes.get(mesh)
        if not rec:
            continue
        pivot = rec[0]['matrix'][:3, 3]
        prims = [p for p in b.ref.prims if p.mesh == mesh]
        reach = max(np.hypot(p.v[:, 1] - pivot[1], p.v[:, 2] - pivot[2]).max() for p in prims)
        keep, black, bright = [], [], []
        for p in prims:
            fam = classify.family(p, -1) or 'Steel'
            rad = np.hypot(p.v[:, 1] - pivot[1], p.v[:, 2] - pivot[2])
            if fam in ('Rubber', 'Plastic', 'Vinyl') and rad.max() > reach * 0.72:
                if classify.lum(p.color) > 0.45:
                    bright.append(p)
                else:
                    black.append(p)
                continue
            keep.append((p, 'Plastic' if fam == 'Vinyl' else fam, rad.max()))
        side = -1 if pivot[0] < 0 else 1
        rim = max((r for _, _, r in keep), default=reach * 0.62) + 0.002
        # Lorries carry two tyres side by side at the back.
        bands = []
        for p in sorted((p for p in black if np.hypot(p.v[:, 1] - pivot[1], p.v[:, 2] - pivot[2]).max() > reach * 0.94), key=lambda p: p.lo[0]):
            lo, hi = p.lo[0] - pivot[0], p.hi[0] - pivot[0]
            if bands and lo < bands[-1][1] - 0.02:
                bands[-1][1] = max(bands[-1][1], hi)
            else:
                bands.append([lo, hi])
        bands.sort(key=lambda q: side * (q[0] + q[1]), reverse=True)
        half = min((bands[0][1] - bands[0][0]) / 2, 0.17)
        off = (bands[0][1] + bands[0][0]) / 2
        inner = [(q[0] + q[1]) / 2 for q in bands[1:]]
        key = (side, round(reach, 3), round(rim, 3), round(half, 3), round(off, 3), len(keep), len(bands))
        width = r(max(q[1] for q in bands) - min(q[0] for q in bands), 3)
        rows.append(dict(name=tag, part='Wheel' + tag, tyre='Tyre' + tag, centre=r(pivot), radius=r(pivot[1] - 0.001), width=width, steer=tag[0] == 'F'))
        shared = made.get(key)
        w = b.part('Wheel' + tag, 'wheel', pivot, mesh=shared and f'SM_{b.asset}_Wheel{shared}')
        t = b.part('Tyre' + tag, 'wheel', pivot, parent='Wheel' + tag, mesh=shared and f'SM_{b.asset}_Tyre{shared}')
        made.setdefault(key, tag)
        put = lambda q: q.moved(lambda v: v + pivot + [off, 0, 0])
        for p, fam, _ in keep:
            w.add(p.piece(fam))
        w.add([put(q) for q in detail.hub_parts(rim - 0.004, half, side, kind)])
        t.add([put(q) for q in detail.tyre(min(reach, pivot[1]), rim - 0.004, half, kind, side)])
        for x in inner:
            t.add([q.moved(lambda v: v + pivot + [x, 0, 0]) for q in detail.tyre(min(reach, pivot[1]), rim - 0.004, half, kind, side)])
        for p in bright:
            q = p.piece('Tyre')
            q.v[:, 0] += side * 0.003
            t.add(q)
        if not bright:
            b.lettering.append((t, [put(q) for q in detail.lettering(min(reach, pivot[1]), rim - 0.004, half, side)], kind))
    b.info['wheels'] = rows


def cabin_controls(b):
    ref = b.ref
    rec = ref.meshes['Steering wheel'][0]
    m = rec['matrix']
    pivot, axis = m[:3, 3], unit(m[:3, 2])
    part = b.part('SteeringWheel', 'cabin', pivot, axis=axis)
    for p in ref.prims:
        if p.mesh == 'Steering wheel' or p.mesh == 'Horn badge':
            part.add(p.piece(classify.family(p, -1) or 'Plastic'))
    b.info['steeringWheel'] = dict(part='SteeringWheel', pivot=r(pivot), axis=r(axis), radius=0.163 * rec['scale'][0])
    dials = ref.head['dials']
    needles = {}
    for mesh, key, top in [('Speedometer', 'speed', dials['maxKmh']), ('Tachometer', 'tach', dials['maxRpm'])]:
        if mesh not in ref.meshes:
            continue
        rec = ref.meshes[mesh][0]
        m = rec['matrix']
        pivot, axis = m[:3, 3], unit(m[:3, 2])
        back = dials['from'] - rec['rotation'][2]
        name = 'Needle' + key.capitalize()
        part = b.part(name, 'cabin', pivot, axis=axis)
        for p in ref.prims:
            if p.mesh == mesh:
                q = p.piece('Bulb' if classify.lum(p.color) > 0.3 else 'Plastic')
                q.v = rotate(q.v, axis, back, pivot)
                part.add(q)
        needles[key] = dict(part=name, pivot=r(pivot), axis=r(axis), sweep=r(dials['to'] - dials['from']), max=top,
                            unit='km/h' if key == 'speed' else 'rpm')
    b.info['needles'] = needles
    rows = []
    k = 0
    for mesh in ('Driver wiper', 'Passenger wiper', 'Wiper'):
        for rec in ref.meshes.get(mesh, []):
            m = rec['matrix']
            pivot, axis = m[:3, 3], unit(m[:3, 2])
            name = 'Wiper' + 'LR'[min(k, 1)]
            part = b.part(name, 'body', pivot, axis=axis)
            for p in ref.prims:
                if p.mesh == mesh and np.allclose(p.matrix, m):
                    part.add(p.piece(classify.family(p, -1) or 'Plastic'))
            rows.append(dict(part=name, pivot=r(pivot), axis=r(axis), sweep=1.45))
            k += 1
    b.info['wipers'] = rows


ROOF = {'expedition', 'holiday'}
MIRROR = {'DoorFR': 'DoorFL', 'DoorRR': 'DoorRL', 'GlassDoorFR': 'GlassDoorFL', 'GlassDoorRR': 'GlassDoorRL', 'GlassSideR': 'GlassSideL'}
CABIN = ('Dashboard', 'Truck dashboard', 'Cab trim and switchgear', 'Instrument faces', 'Foaie de parcurs', 'Brad de protocol', 'ARO crest')
OPEN = 1.152


# The second colour of a two-tone car.
SECOND = {'dacia1300-scarab': classify.VIOLET, 'militia-cruiser': 0x164889}


def waistline(b):
    """The patrol car is blue below the waistline. The press itself is cut there, so the line stays sharp."""
    line = lambda v: v[:, 1] - 0.661 + 0.072 * np.maximum(0, np.abs(v[:, 2]) - 1.47)
    for name in ('Body', 'DoorFL', 'DoorFR', 'DoorRL', 'DoorRR'):
        part = b.parts[name]
        rows = []
        for p in part.pieces:
            if p.mat != 'Paint':
                rows.append(p)
                continue
            white, blue = p.split(line) if getattr(p, 'role', '') != 'face' else (None, p)
            if blue is not None:
                blue.mat, blue.tint = 'PaintB', srgb(SECOND[b.slug])
            rows += [q for q in (white, blue) if q is not None]
        part.pieces[:] = rows


def pressed(b):
    """The new body shell, both sides."""
    sh = Shell(b.ref)
    F = sh.form
    b.shell = sh
    side, mid = sh.lower()
    upper, top = sh.upper()
    for k, v in list(side.items()) + list(upper.items()):
        for p in v:
            b.at(k).add(p)
            b.at(MIRROR.get(k, k)).add(p.mirrored())
    for k, v in list(mid.items()) + list(top.items()):
        if v:
            b.at(k).add(v)
    for p in sh.arches():
        b.at('Body').add(p, p.mirrored())
    look = cabin.LOOKS.get(F.style, cabin.LOOKS[0])
    for k, rows in cabin.linings(upper, top, look, F.style in cabin.MODERN, F.color).items():
        for p, both in rows:
            b.at(k).add(p)
            if both:
                b.at(MIRROR.get(k, k)).add(p.mirrored())


def frames(b):
    """Every moving panel with its hinge, before anything is put on it."""
    ref, s = b.ref, b.spec
    b.part('Body', 'body', collision=True)
    for name, tag in [('driver door', 'DoorFL'), ('passenger door', 'DoorFR')]:
        chain = ref.meshes[name + ' / steel'][0]['chain']
        pivot = next(p for _, p in chain if p[2] and p[1] > 0)
        side = -1 if tag.endswith('L') else 1
        b.part(tag, 'door', pivot, axis=[0, 1, 0], open=OPEN * side)
        b.part('Glass' + tag, 'glass', pivot, parent=tag, breakable=True)
    if fits(ref):
        F = Form(s)
        if not F.twoDoor and not F.pickup:
            for side, tag in ((-1, 'DoorRL'), (1, 'DoorRR')):
                z = F.doorEnd + 0.012
                pivot = [side * (float(F.half(z, 0.55)) - 0.03), 0.55, z]
                b.part(tag, 'door', pivot, axis=[0, 1, 0], open=OPEN * 0.95 * side)
                b.part('Glass' + tag, 'glass', pivot, parent=tag, breakable=True)
        cowl = F.frontGlass - 0.034
        b.part('Bonnet', 'panel', [0, float(F.belt(cowl)) + 0.01, cowl - 0.01], axis=[1, 0, 0], open=0.95)
        if not F.pickup and F.end - F.glass > 0.24:
            b.part('Boot', 'panel', [0, float(F.belt(F.glass)) + 0.015, F.glass + 0.045], axis=[1, 0, 0], open=-1.15)
    b.part('Windscreen', 'glass', breakable=True)
    b.part('RearScreen', 'glass', breakable=True)
    b.part('GlassSideL', 'glass', breakable=True)
    b.part('GlassSideR', 'glass', breakable=True)


AGE = {
    # fade, rust, dirt, flake
    0: (0.3, 0.3, 0.2, 0.0), 1: (0.4, 0.3, 0.3, 0.0), 2: (0.35, 0.3, 0.25, 0.0), 3: (0.2, 0.15, 0.2, 0.5), 4: (0.15, 0.08, 0.2, 0.0), 5: (0.3, 0.2, 0.25, 0.3),
    6: (0.3, 0.25, 0.4, 0.0), 7: (0.2, 0.12, 0.2, 0.5), 8: (0.25, 0.18, 0.15, 0.0), 9: (0.5, 0.45, 0.6, 0.0), 10: (0.4, 0.35, 0.45, 0.0), 11: (0.45, 0.35, 0.25, 0.0),
    12: (0.5, 0.05, 0.25, 0.0), 13: (0.1, 0.05, 0.2, 0.6), 14: (0.3, 0.3, 0.2, 0.0), 15: (0.45, 0.35, 0.6, 0.0), 16: (0.2, 0.15, 0.15, 0.0), 17: (0.1, 0.05, 0.2, 0.0),
    18: (0.05, 0.02, 0.1, 0.0), 19: (0.05, 0.02, 0.1, 0.8), 20: (0.05, 0.02, 0.1, 0.0), 21: (0.05, 0.02, 0.1, 0.3), 22: (0.4, 0.3, 0.2, 0.0), 23: (0.45, 0.4, 0.4, 0.0),
    24: (0.4, 0.3, 0.5, 0.0), 25: (0.4, 0.35, 0.2, 0.0), 26: (0.4, 0.25, 0.25, 0.0), 27: (0.4, 0.35, 0.25, 0.0), 28: (0.35, 0.3, 0.2, 0.0), 29: (0.25, 0.2, 0.15, 0.0),
    30: (0.1, 0.05, 0.2, 0.0), 31: (0.25, 0.2, 0.25, 0.0),
}


def wide_plates(b, zones):
    """Ends that carry a black plate from wing to wing. Lamps stand on it, so nothing there follows the round corners."""
    out = set()
    if not hasattr(b, 'shell'):
        return out
    end = b.shell.form.end
    for p in b.ref.prims:
        d = p.dims
        if p.mesh == 'dacia / steel' and d[0] > 1.2 and 0.12 < d[1] < 0.5 and d[2] < 0.12 and abs(p.mid[2]) > end - 0.03 and p.finish > -0.4 and not owner(b, p, zones).startswith('Bumper'):
            out.add(1 if p.mid[2] > 0 else -1)
    return out


def bumper_zone(ref):
    """Bounds of the front and rear bumpers, from the widest bar at each end."""
    s = ref.head['spec']
    if 'end' not in s:
        return {}
    out = {}
    for sign in (-1, 1):
        lo, hi = np.full(3, 9.0), np.full(3, -9.0)
        for p in ref.prims:
            if p.mesh != 'dacia / steel' or p.finish < -0.4 or classify.family(p, -1) in ('Glass', None):
                continue
            a, c = p.lo, p.hi
            # Bars exist twice in one primitive list: look at each half on its own.
            if a[0] > -0.55 or c[0] < 0.55 or c[1] > 0.62 or c[1] - a[1] > 0.32 or a[1] < 0.2:
                continue
            tip = c[2] if sign > 0 else -a[2]
            other = -a[2] if sign > 0 else c[2]
            if tip < s['end'] + 0.03 or (sign * p.mid[2]) < 0.6 * s['end']:
                continue
            lo, hi = np.minimum(lo, a), np.maximum(hi, c)
        if hi[0] > lo[0]:
            out['BumperF' if sign < 0 else 'BumperR'] = (lo, hi)
    return out


def owner(b, p, zones):
    """The moving panel a loose detail belongs to."""
    sh = getattr(b, 'shell', None)
    if sh is None:
        return b.rig.owner(p) if b.rig else 'Body'
    F = sh.form
    lo, hi, mid = p.lo, p.hi, p.mid
    for name, (a, c) in zones.items():
        sign = -1 if name.endswith('F') else 1
        if sign * mid[2] > 0 and lo[1] > a[1] - 0.03 and hi[1] < c[1] + 0.03 and min(sign * lo[2], sign * hi[2]) > (min(abs(a[2]), abs(c[2])) - 0.01 if hi[0] - lo[0] > 1.2 else F.end):
            return name
    side = 'L' if mid[0] < 0 else 'R'
    if 'DoorR' + side in b.parts and not getattr(p, 'files', set()) & {'runningGear'} and abs(mid[0]) > 0.5 and hi[0] * lo[0] > 0:
        if lo[2] > F.doorEnd - 0.05 and hi[2] < F.rearEnd + 0.06 and hi[1] < F.eave + 0.02 and lo[1] > F.sill - 0.02 and hi[1] - lo[1] < 0.75:
            return 'DoorR' + side
    if max(abs(lo[0]), abs(hi[0])) < 0.93 * F.wide and lo[1] > 0.3:
        for name, z0, z1 in (('Bonnet', -F.end - 0.02, sh.cowl), ('Boot', sh.deck, F.end + 0.03)):
            if name in b.parts and lo[2] > z0 and hi[2] < z1:
                up = p.v[:, 1] - F.lid(np.abs(p.v[:, 0]), np.clip(p.v[:, 2], -F.end, F.end))
                if up.min() > -0.03 and up.max() < 0.35:
                    return name
    return 'Body'


def body(b):
    ref, s = b.ref, b.spec
    rig = b.rig
    paint = rig.paint if rig else s.get('color', -1)
    second = SECOND.get(ref.slug)
    frames(b)
    new = fits(ref)
    if new:
        pressed(b)
        if b.slug == 'militia-cruiser':
            waistline(b)
    zones = bumper_zone(ref) if new else rig.zones if rig else {}
    plates = wide_plates(b, zones)
    for name, (lo, hi) in zones.items():
        b.part(name, 'bumper', [0, (lo[1] + hi[1]) / 2, lo[2] if lo[2] > 0 else hi[2]], detach=True)
    hinge = {'driver door': 'DoorFL', 'passenger door': 'DoorFR'}
    eave = s.get('eave', 1.4)
    skip = {'Steering wheel', 'Horn badge', 'Speedometer', 'Tachometer', 'Wiper', 'Driver wiper', 'Passenger wiper'}
    outside = [p for p in ref.prims if p.mesh == 'dacia / steel' and not p.meta.get('proxy') and p.finish > -0.4]
    b.flat = flat_panels(b, outside, zones) if new else []
    bend = (lambda q: bow(b.shell.form, q, b.flat)) if b.flat else (lambda q: q)
    gone = detail.headlamps(b, outside, lambda p: owner(b, p, zones), bend)
    if new:
        detail.underside(b)
        cabin.fit_out(b)
        gone |= {id(p) for p in ref.prims if p.at('saloon:94', 'coachwork:90', 'coachwork:91') and p.mid[1] < 0.35}
    if rig:
        haul.fit_out(b, rig)
        gone |= {id(p) for p in ref.prims if rig.dropped(p)}
    for p in ref.prims:
        if p.mesh in skip or p.mesh.endswith('wheel') or id(p) in gone:
            continue
        if p.meta.get('proxy') or p.finish < -0.4 and not (p.at('mirrors') and p.finish > -0.8):
            continue
        if new and (p.site and (p.site[0] in REPLACED or p.site[0] == 'cruiser:29') or cabin.replaced(p)):
            continue
        fam = classify.family(p, paint, second)
        door = next((t for n, t in hinge.items() if p.mesh.startswith(n)), None)
        if p.at('mirrors') and p.finish < 0:
            side = 'L' if p.mid[0] < 0 else 'R'
            b.part('MirrorGlass' + side, 'mirror', b.parts['DoorF' + side].pivot, parent='DoorF' + side).add(p.piece('Mirror'))
            continue
        if fam is None or p.at('cockpit:242', 'aro-cab:290'):
            continue
        if fam == 'LensFog' and p.mid[2] > 0:
            fam = 'LensTail'
        if fam == 'Chrome' and p.at('truck-cab:315'):
            side = 'L' if p.mid[0] < 0 else 'R'
            b.part('MirrorGlass' + side, 'mirror', b.parts['DoorF' + side].pivot).add(p.piece('Mirror'))
            continue
        inside = p.files & classify.CABIN or p.mesh in CABIN
        if fam == 'Glass':
            if door:
                b.parts['Glass' + door].add(haul.pane(p))
            else:
                w = 'Windscreen' if p.hi[2] < 0.2 and abs(p.mid[0]) < 0.1 else 'RearScreen' if abs(p.mid[0]) < 0.1 else \
                    'GlassSide' + ('L' if p.mid[0] < 0 else 'R')
                b.parts[w].add(haul.pane(p))
            continue
        lens = classify.lens_part(p, fam, eave) if fam.startswith('Lens') else None
        piece = p.piece(fam)
        if not owner(b, p, zones).startswith('Bumper'):
            piece = bend(piece)
        fixed = new and (1 if p.mid[2] > 0 else -1) in plates and max(abs(p.lo[2]), abs(p.hi[2])) > b.shell.form.end + 0.004 and p.dims[2] < 0.2
        if new and not inside and not fixed and not owner(b, p, zones).startswith('Bumper'):
            piece = clothe(b.shell, piece)
        if b.slug == 'trabant601' and p.at('period:279', 'period:280', 'period:309') and p.mid[2] > 0:
            piece = piece.moved(lambda v: tailfin(b.shell.form, v))
        if lens and not door:
            b.part(lens, 'lamp', breakable=True).add(piece)
            if rig and rig.truck and rig.owner(p).startswith('Bumper'):
                b.parts[lens].meta['parent'] = rig.owner(p)
        elif door:
            b.parts[door].add(piece)
        elif p.mesh in CABIN:
            b.part('Dashboard', 'cabin').add(haul.behind_glass(piece) if b.slug == haul.POST else piece)
        elif p.mesh in ('Ribbon', 'CEC', 'Lifebuoy'):
            m = ref.meshes[p.mesh][0]['matrix']
            b.part('Pendant', 'cabin', m[:3, 3], swing=True).add(piece)
        elif p.mesh.startswith('Stopwatch'):
            m = ref.meshes[p.mesh][0]['matrix']
            b.part(p.mesh.replace(' ', ''), 'cabin', m[:3, 3], axis=unit(m[:3, 2])).add(piece)
        elif p.files & ROOF and p.mid[1] > eave:
            b.part('RoofLoad', 'load').add(piece)
        elif p.files & {'runningGear'}:
            b.part('Interior', 'cabin').add(piece)
        else:
            for q in lids(b, piece) if new else [piece]:
                b.at(owner(b, q if q is not piece else p, zones)).add(q)
    if rig:
        haul.weatherstrips(b)
    interior_mirror(b)
    printed(b, hinge, zones)


def clothe(shell, piece):
    """Lay a detail on the new body. What has to bend for it is cut fine first, or its corners would dip into what is under it."""
    moved = shell.adhere(piece.v)
    if np.abs(moved - piece.v).max(initial=0) > 0.002:
        piece = piece.dice(0.035)
        moved = shell.adhere(piece.v)
    piece.v = moved
    return piece


def lids(b, piece):
    """Stripes that run over the bonnet or the boot lid and on: cut them at the shut line, so the lid takes its share along."""
    F, sh = b.shell.form, b.shell
    lo, hi, mid = piece.lo, piece.hi, piece.mid
    if hi[0] - lo[0] > 1.2 or hi[1] - lo[1] > 0.4 or np.abs(piece.v[:, 1] - F.lid(np.abs(piece.v[:, 0]), np.clip(piece.v[:, 2], -F.end, F.end))).max() > 0.05:
        return [piece]
    rows = [piece]
    for name, z in (('Bonnet', sh.cowl - 0.004), ('Boot', sh.deck + 0.004)):
        if name in b.parts and lo[2] < z - 0.02 and hi[2] > z + 0.02:
            rows = [q for p in rows for q in p.split(lambda v: v[:, 2] - z) if q is not None]
    return rows


def on_end(F, p):
    return abs(p.mid[2]) > F.end - 0.12


def coarse(v):
    return np.diff(np.unique(np.round(v[:, 0], 4))).max(initial=0) > 0.1


def flat_panels(b, prims, zones):
    """Bounds of the grilles, plates and lamp bands across the nose and tail, widest first. They only had corners at
    their ends, so the curved body showed through the middle."""
    F = b.shell.form
    if F.vintage:
        return []
    prims = [p for p in prims if on_end(F, p) and p.kind in ('bezel', 'box', 'rod') and p.dims[0] > 0.25 and coarse(p.v) and not owner(b, p, zones).startswith('Bumper')]
    return [(p.lo, p.hi) for p in sorted(prims, key=lambda p: -p.dims[0])]


def lift(F, flat, piece, v=None):
    """How far the panel under a piece comes forward at the points v. What is larger than the panel is not fixed to it."""
    v = piece.v if v is None else v
    c, d = piece.mid, piece.hi - piece.lo
    s = np.sign(c[2])
    for lo, hi in flat:
        if lo[2] * s > 0 and np.all(d[:2] < hi[:2] - lo[:2] + 0.03) and np.all(lo[:2] - 0.012 < c[:2]) and np.all(c[:2] < hi[:2] + 0.012):
            body = lambda x: np.abs(F.contour(x, v[:, 1], np.full(len(v), s * F.end)))
            t = (v[:, 0] - lo[0]) / (hi[0] - lo[0])
            return s * (body(v[:, 0]) - (1 - t) * body(np.full(len(v), lo[0])) - t * body(np.full(len(v), hi[0])))


def bow(F, piece, flat):
    """Lay a panel, or anything that is fixed to one, on the curve."""
    if not on_end(F, piece) or lift(F, flat, piece) is None:
        return piece
    rows = [piece.copy()]
    if coarse(piece.v):
        rows[0].normals = None
        for at in np.arange(np.ceil(piece.lo[0] / 0.045 + 0.1), np.floor(piece.hi[0] / 0.045 - 0.1) + 1) * 0.045:
            rows = [q for p in rows for q in (p.split(lambda v: v[:, 0] - at, smooth=False) if p.lo[0] < at < p.hi[0] else [p]) if q is not None]
    out = join(rows)
    out.v[:, 2] += lift(F, flat, piece, out.v)
    return out.weld()


def tailfin(F, v):
    """The Trabant's fin rises over its lamp and falls away towards the boot lid."""
    x = np.abs(v[:, 0])
    w = np.clip((x - 0.44) / 0.12, 0, 1)
    w = w * w * (3 - 2 * w)
    base = F.lid(x, np.clip(v[:, 2], -F.end, F.end))
    y = np.where(v[:, 1] > base, base + (v[:, 1] - base) * (0.02 + 0.98 * w) - 0.012 * (1 - w), v[:, 1])
    return np.stack([v[:, 0], y, v[:, 2] - 0.09 * (1 - w) * np.clip((v[:, 2] - F.end + 0.12) / 0.12, 0, 1)], 1)


def interior_mirror(b):
    """The glass of the mirror over the dashboard. Its texture coordinates run once across it, for a rendered picture."""
    g = b.ref.head.get('rearGlass')
    if not g:
        return
    c = np.array([g['x'], g['y'], g['z']])
    frame = [p.hi[2] for p in b.ref.prims if p.mesh == 'Dashboard' and np.abs(p.mid - c).max() < 0.03 and p.dims[0] > g['w'] and p.finish > -0.4]
    c[2] = max([c[2]] + frame) + 0.0006
    w, h = g['w'] - 0.006, g['h'] - 0.006
    q = rounded_rect(w, h, 0.012, 5)
    v = np.concatenate([np.column_stack([q, np.zeros(len(q))]), [[0, 0, 0]]]) + c
    n = len(q)
    uv = np.concatenate([q, [[0, 0]]]) / [w, h] + 0.5
    b.part('MirrorGlassI', 'mirror', c).add(Piece(v, np.stack([np.full(n, n), np.arange(n), (np.arange(n) + 1) % n], 1), uv, 'Mirror', 0xffffff))


def is_plate(ref, label, piece):
    d = piece.hi - piece.lo
    end = abs(piece.mid[2]) > 0.4 * ref.head['size']['d']
    return end and 0.35 < d[0] < 0.62 and 0.07 < d[1] < 0.17 and abs(piece.mid[0]) < 0.6 and \
        (label == str(ref.head['style']) or label in (str(ref.head['plate']), str(ref.head['plate1989'])) or label.replace(' ', '').isdigit())


def plate(b, piece, zones):
    """A pressed aluminium plate with a rolled edge, on its own part so the number can change with the year."""
    c, d = piece.mid, piece.hi - piece.lo
    s = -1 if c[2] < 0 else 1
    w, h = max(d[0], 0.5) / 2, max(d[1], 0.112) / 2
    name = 'PlateF' if s < 0 else 'PlateR'
    zone = 'BumperF' if s < 0 else 'BumperR'
    part = b.part(name, 'plate', c, parent=zone if zone in b.parts and owner(b, piece, zones) == zone else None)
    z = c[2] + s * 0.002
    k = np.array([-1, -0.985, -0.97, -0.9, -0.5, 0, 0.5, 0.9, 0.97, 0.985, 1.0])
    U, V = np.meshgrid(k, k)
    edge = np.maximum(np.abs(U), np.abs(V))
    lift = 0.0016 * (np.clip((edge - 0.965) / 0.015, 0, 1) - np.clip((edge - 0.985) / 0.015, 0, 1) * 2.2)
    P = np.stack([c[0] + U * w, c[1] + V * h, z + s * lift], -1)
    u = 0.5 + 0.5 * U * s
    q = Piece(P.reshape(-1, 3), grid_faces(10, 10), np.stack([u, 0.5 + 0.5 * V], -1).reshape(-1, 2), 'Print:plate', 0xffffff)
    n = np.cross(q.v[q.f[:, 1]] - q.v[q.f[:, 0]], q.v[q.f[:, 2]] - q.v[q.f[:, 0]]).sum(0)
    if n[2] * s < 0:
        q.flip()
    part.add(q, box((c[0], c[1], z - s * 0.004), (2 * w + 0.004, 2 * h + 0.004, 0.005), 0.002, mat='Steel', tint=0x8f8f8a))
    for x in (-0.66, 0.66):
        part.add(rod((c[0] + x * w, c[1] + 0.3 * h, z), (c[0] + x * w, c[1] + 0.3 * h, z + s * 0.004), 0.0065, mat='Steel', tint=0xb0aea6))


def printed(b, hinge, zones):
    """Lettering, stripes and dial faces on small sheets cut from the reference's atlas."""
    ref = b.ref
    cut = {'Print': prints.Sheet(ref.slug, 'print'), 'Dial': prints.Sheet(ref.slug, 'dial')}
    todo = []
    for when in ('plate', 'plate1989'):
        prints.write(prints.ART / ref.slug / f'{when}.png', prints.picture(f'{ref.slug}-{when}'))
    import materials
    materials.IMAGES['Print:plate'] = prints.ART / ref.slug / 'plate.png'
    for q in ref.sheets:
        fam = 'Dial' if 'fascia' in q['name'] or 'Instrument' in q['name'] else 'Print'
        door = next((t for n, t in hinge.items() if q['name'].startswith(n)), None)
        rows = [(r['start'], r['count'], r['label'], r['site']) for r in q['prints']] or [(0, len(q['v']), '', '')]
        for start, count, label, site in rows:
            keep = np.all((q['f'] >= start) & (q['f'] < start + count), 1)
            if not keep.any():
                continue
            f = q['f'][keep] - start
            piece = Piece(q['v'][start:start + count], f, q['uv'][start:start + count], fam, tag='print')
            if is_plate(ref, label, piece):
                if b.flat and (up := lift(b.shell.form, b.flat, piece, piece.mid[None])) is not None:
                    piece.v[:, 2] += up[0]
                plate(b, piece, zones)
                continue
            if b.flat:
                piece = bow(b.shell.form, piece, b.flat)
            box = cut[fam].add(q['sheet'], piece)
            cabin = fam == 'Dial' or 'ARO' in q['name'] or 'parcurs' in q['name'] or 'badge' in q['name']
            todo.append((piece, fam, box, 'Dashboard' if cabin else door, label, site))
    rings = {}
    for part, strips, kind in b.lettering:
        if kind not in rings:
            rings[kind] = cut['Print'].custom(prints.picture(f'tyre-{kind}'))
        for q in strips:
            todo.append((q, 'Print', rings[kind], part, '', ''))
    drawn = {}
    for part, q, name in b.stickers:
        if name not in drawn:
            drawn[name] = cut['Print'].custom(prints.picture(name))
        todo.append((q, 'Print', drawn[name], part, '', ''))
    for s in cut.values():
        s.pack()
    for piece, fam, box, where, label, site in todo:
        cut[fam].place(piece, box)
        piece.mat = f'{fam}:{cut[fam].name}'
        if where is None:
            if hasattr(b, 'shell'):
                piece = clothe(b.shell, piece)
            where = 'RoofLoad' if any(k in site for k in ROOF) and 'RoofLoad' in b.parts else owner(b, piece, zones)
        if where == 'Dashboard':
            b.part('Dashboard', 'cabin')
        (where if isinstance(where, Part) else b.parts[where]).add(piece)


def layout(b):
    h, s, size = b.head, b.spec, b.head['size']
    d = h['doorSpace']
    seat = [-size['seatX'], size['seatY'], size['seatZ']]
    b.info['seats'] = dict(driver=r(seat), passenger=r([-seat[0], seat[1], seat[2]]),
                           note='origin of the seated character, hip point is 0.52 above it')
    e = h['eye']
    b.info['eye'] = dict(position=r([e['x'], e['y'], e['z']]), pitchDown=e['pitch'], fov=e['fov'])
    doors, back = [], []
    for tag, side in (('DoorFL', -1), ('DoorFR', 1), ('DoorRL', -1), ('DoorRR', 1)):
        if tag in b.parts:
            p = b.parts[tag]
            z = size['doorZ'] if tag[4] == 'F' else size['doorZ'] + p.pivot[2] - b.parts['DoorF' + tag[5]].pivot[2]
            (doors if tag[4] == 'F' else back).append(dict(part=tag, side=side, pivot=r(p.pivot), axis=[0, 1, 0], open=r(p.meta['open']), stand=r([side * d['stand'], 0, z])))
    b.info['doors'] = doors
    b.info['rearDoors'] = back or None
    lamps = []
    groups = dict(LampHead='Headlamps', LampRear='Reverse', LampTail='Brake', LampIndicatorF='Indicator', LampIndicatorR='Indicator', LampReverse='Reverse', LampFog='Headlamps')
    for name, p in b.parts.items():
        if p.group != 'lamp' or not p.pieces:
            continue
        mid = (np.min([q.lo for q in p.pieces], 0) + np.max([q.hi for q in p.pieces], 0)) / 2
        front = mid[2] < 0
        lamps.append(dict(part=name, position=r(mid), direction=[0, 0, -1 if front else 1], parameter=groups[name[:-1]]))
    b.info['lamps'] = lamps
    g = h.get('rearGlass')
    mirrors = []
    if g:
        mirrors.append(dict(name='interior', part='MirrorGlassI', centre=r([g['x'], g['y'], g['z']]), normal=[0, 0, 1], width=g['w'], height=g['h']))
    for side in 'LR':
        p = b.parts.get('MirrorGlass' + side)
        if p and p.pieces:
            q = p.pieces[0]
            n = unit(np.cross(q.v[q.f[:, 1]] - q.v[q.f[:, 0]], q.v[q.f[:, 2]] - q.v[q.f[:, 0]]).sum(0))
            n = n if n[2] > 0 else -n
            mirrors.append(dict(name='left' if side == 'L' else 'right', part='MirrorGlass' + side, centre=r(q.mid), normal=r(n),
                                width=r(q.hi[0] - q.lo[0]), height=r(q.hi[1] - q.lo[1])))
    b.info['mirrors'] = mirrors
    fade, rust, dirt, flake = AGE[h['style']]
    second = SECOND.get(b.slug)
    b.info['look'] = {k: v for k, v in dict(paintA=b.rig.paint if b.rig else s.get('color'), paintB=second, fade=fade, rust=rust, dirt=dirt, salt=0.0, flake=flake).items() if v is not None}
    hub = s['hub']
    b.info['damage'] = dict(field='high' if size['heavy'] or 'end' not in s else 'low', halfLength=r(size['d'] / 2), shoulder=r(size['w'] * 0.48))
    b.info['plate'] = dict(campaign=h['plate'], outing1989=h['plate1989'], sheet='plate', sheet1989='plate1989')
    b.info['collision'] = dict(hulls=r(hulls(b), 3))
    b.info['trackHalf'] = r(hub['x'])


def hulls(b):
    """Two convex hulls: the lower body and the greenhouse."""
    s, size = b.spec, b.head['size']
    w, d = size['w'] / 2, size['d'] / 2
    if 'eave' in s and not s.get('pickup'):
        belt = s.get('beltFront', 0.85)
        body = [[x * w * k, y, z] for x in (-1, 1) for y, z, k in
                [(0.24, -d + 0.12, 0.86), (0.24, d - 0.12, 0.86), (0.5, -d, 0.9), (0.5, d, 0.9), (belt - 0.12, -d + 0.05, 0.9), (belt, s['frontGlass'], 0.97),
                 (belt, s['glass'], 0.95), (belt - 0.05, d - 0.06, 0.9), (0.3, 0, 1.0), (0.7, 0, 1.0)]]
        cab = [[x * k, y, z] for x in (-1, 1) for y, z, k in
               [(belt, s['frontGlass'], w * 0.92), (belt, s['glass'], w * 0.92), (s['eave'], s['header'], s['roofHalf']), (s['eave'], s['back'], s['roofHalf']),
                (s['eave'] + 0.06, (s['header'] + s['back']) / 2, s['roofHalf'] * 0.7)]]
        return [body, cab]
    pts = np.concatenate([q.v for n in ('Body', 'DoorFL', 'DoorFR') if n in b.parts for q in b.parts[n].pieces])
    split = size['height'] * 0.5
    out = []
    for lo, hi in ((0.25, split), (split, 9)):
        q = pts[(pts[:, 1] > lo) & (pts[:, 1] <= hi)]
        if len(q):
            a, c = q.min(0), q.max(0)
            out.append([[x, y, z] for x in (a[0], c[0]) for y in (a[1], c[1]) for z in (a[2], c[2])])
    return out


def assemble(slug):
    b = Built(Ref(slug))
    wheels(b)
    body(b)
    cabin_controls(b)
    layout(b)
    return b
