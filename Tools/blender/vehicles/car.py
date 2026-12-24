"""Assemble one car from the reference primitives and the production modules."""
import json
import math

import numpy as np

import classify
from meshlib import REF, Piece, Ref, unit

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

    def part(self, name, group='body', pivot=(0, 0, 0), **meta):
        if name not in self.parts:
            self.parts[name] = Part(group, pivot, **meta)
        return self.parts[name]

    def describe(self):
        h, s = self.head, self.spec
        parts = []
        for name, p in self.parts.items():
            if not p.pieces:
                continue
            row = dict(name=name, mesh=f'SM_{self.asset}_{name}', group=p.group, pivot=r(p.pivot))
            row.update({k: r(v) for k, v in p.meta.items() if v is not None})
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
    names = [('Left front wheel', 'FL'), ('Right front wheel', 'FR'), ('Left middle wheel', 'ML'), ('Right middle wheel', 'MR'),
             ('Left rear wheel', 'RL'), ('Right rear wheel', 'RR')]
    rows = []
    for mesh, tag in names:
        rec = b.ref.meshes.get(mesh)
        if not rec:
            continue
        pivot = rec[0]['matrix'][:3, 3]
        prims = [p for p in b.ref.prims if p.mesh == mesh]
        part = b.part('Wheel' + tag, 'wheel', pivot)
        reach = max(np.abs(p.v[:, 1:] - pivot[1:]).max() for p in prims)
        for p in prims:
            fam = classify.family(p, -1) or 'Steel'
            rad = np.hypot(p.v[:, 1] - pivot[1], p.v[:, 2] - pivot[2])
            if fam in ('Rubber', 'Plastic') and rad.max() > reach * 0.72:
                fam = 'Tyre'
            part.add(p.piece(fam))
        x = np.concatenate([q.v[:, 0] for q in part.pieces])
        rows.append(dict(name=tag, part='Wheel' + tag, centre=r(pivot), radius=r(pivot[1] - 0.001), width=r(min(x.max() - x.min(), 0.36)),
                         steer=tag[0] == 'F'))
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


def body(b):
    ref, s = b.ref, b.spec
    paint = s.get('color', -1)
    second = classify.VIOLET if ref.slug == 'dacia1300-scarab' else None
    hinge = {}
    for name, tag in [('driver door', 'DoorFL'), ('passenger door', 'DoorFR')]:
        rec = ref.meshes.get(name + ' / steel')
        chain = rec[0]['chain']
        pivot = next(p for _, p in chain if p[2] and p[1] > 0)
        side = -1 if tag.endswith('L') else 1
        b.part(tag, 'door', pivot, axis=[0, 1, 0], open=r(1.152 * side))
        b.part('Glass' + tag, 'glass', pivot, parent=tag, breakable=True)
        hinge[name] = tag
    eave = s.get('eave', 1.4)
    skip = {'Steering wheel', 'Horn badge', 'Speedometer', 'Tachometer', 'Wiper', 'Driver wiper', 'Passenger wiper'}
    for p in ref.prims:
        if p.mesh in skip or p.mesh.endswith('wheel'):
            continue
        if p.meta.get('proxy') or p.finish < -0.4 and not (p.at('mirrors') and p.finish > -0.8):
            continue
        fam = classify.family(p, paint, second)
        door = next((t for n, t in hinge.items() if p.mesh.startswith(n)), None)
        if p.at('mirrors') and p.finish < 0:
            side = 'L' if p.mid[0] < 0 else 'R'
            b.part('MirrorGlass' + side, 'mirror', b.parts['DoorF' + side].pivot, parent='DoorF' + side).add(p.piece('Mirror'))
            continue
        if fam is None:
            continue
        if fam == 'Glass':
            if door:
                b.parts['Glass' + door].add(p.piece('Glass'))
            else:
                w = 'Windscreen' if p.hi[2] < 0.2 and abs(p.mid[0]) < 0.1 else 'RearScreen' if abs(p.mid[0]) < 0.1 else \
                    'GlassSide' + ('L' if p.mid[0] < 0 else 'R')
                b.part(w, 'glass', breakable=True).add(p.piece('Glass'))
            continue
        lens = classify.lens_part(p, fam, eave) if fam.startswith('Lens') else None
        if lens and not door:
            b.part(lens, 'lamp', breakable=True).add(p.piece(fam))
            continue
        piece = p.piece(fam)
        if door:
            b.parts[door].add(piece)
        elif p.mesh in ('Dashboard', 'Truck dashboard', 'Cab trim and switchgear', 'Instrument faces', 'Foaie de parcurs', 'Brad de protocol', 'ARO crest'):
            b.part('Dashboard', 'cabin').add(piece)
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
            b.part('Body', 'body', collision=True).add(piece)
    for q in ref.sheets:
        fam = ('Dial:' if 'fascia' in q['name'] or 'Instrument' in q['name'] else 'Print:') + q['sheet'].split('.')[0]
        import materials
        materials.IMAGES[fam] = REF / q['sheet']
        piece = Piece(q['v'], q['f'], q['uv'], fam, tag='print')
        door = next((t for n, t in hinge.items() if q['name'].startswith(n)), None)
        if door:
            b.parts[door].add(piece)
        elif fam.startswith('Dial') or 'ARO' in q['name'] or 'parcurs' in q['name'] or 'badge' in q['name']:
            b.part('Dashboard', 'cabin').add(piece)
        else:
            b.part('Body', 'body').add(piece)


def layout(b):
    h, s, size = b.head, b.spec, b.head['size']
    d = h['doorSpace']
    seat = [-size['seatX'], size['seatY'], size['seatZ']]
    b.info['seats'] = dict(driver=r(seat), passenger=r([-seat[0], seat[1], seat[2]]),
                           note='origin of the seated character, hip point is 0.52 above it')
    e = h['eye']
    b.info['eye'] = dict(position=r([e['x'], e['y'], e['z']]), pitchDown=e['pitch'], fov=e['fov'])
    doors = []
    for tag, side in (('DoorFL', -1), ('DoorFR', 1)):
        if tag in b.parts:
            p = b.parts[tag]
            doors.append(dict(part=tag, side=side, pivot=r(p.pivot), axis=[0, 1, 0], open=r(1.152 * side), stand=r([side * d['stand'], 0, size['doorZ']])))
    b.info['doors'] = doors
    lamps = []
    groups = dict(LampHead='Headlamps', LampRear='Reverse', LampTail='Brake', LampIndicatorF='Indicator', LampIndicatorR='Indicator', LampReverse='Reverse')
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
        mirrors.append(dict(name='interior', centre=r([g['x'], g['y'], g['z']]), normal=[0, 0, 1], width=g['w'], height=g['h']))
    for side in 'LR':
        p = b.parts.get('MirrorGlass' + side)
        if p and p.pieces:
            q = p.pieces[0]
            n = unit(np.cross(q.v[q.f[:, 1]] - q.v[q.f[:, 0]], q.v[q.f[:, 2]] - q.v[q.f[:, 0]]).sum(0))
            n = n if n[2] > 0 else -n
            mirrors.append(dict(name='left' if side == 'L' else 'right', part='MirrorGlass' + side, centre=r(q.mid), normal=r(n),
                                width=r(q.hi[0] - q.lo[0]), height=r(q.hi[1] - q.lo[1])))
    b.info['mirrors'] = mirrors
    hub = s['hub']
    b.info['damage'] = dict(field='high' if size['heavy'] or 'end' not in s else 'low', halfLength=r(size['d'] / 2), shoulder=r(size['w'] * 0.48))
    b.info['plate'] = dict(campaign=h['plate'], outing1989=h['plate1989'])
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
    body(b)
    wheels(b)
    cabin_controls(b)
    layout(b)
    return b
