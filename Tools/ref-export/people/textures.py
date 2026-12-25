"""Finish the cast's textures: python textures.py <studio-out> <SourceArt/People> [--mask] [ids]

Skin gets its stubble or make-up layer painted in, its tint applied and a normal map from the painted pores
and creases. Brows, lashes and beard cards share one atlas per person. Everything else is copied, power of two.
After finish.py, --mask blanks the skin that no visible triangle uses.
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

studio, art = Path(sys.argv[1]), Path(sys.argv[2])
only = [a for a in sys.argv[3:] if not a.startswith('--')]
WOMEN = {'mara', 'anica', 'mama', 'vera', 'ana', 'ema', 'veta', 'mioara'}  # their layer is make-up
source, target = studio / 'textures', art / 'Textures'
target.mkdir(parents=True, exist_ok=True)


def rgb(code):
    return np.array([int(code[i:i + 2], 16) for i in (1, 3, 5)], np.float32) / 255


def linear(c):
    return np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)


def srgb(c):
    return np.where(c <= .0031308, c * 12.92, 1.055 * np.clip(c, 0, None) ** (1 / 2.4) - .055)


def save(array, name, quality=92):
    image = Image.fromarray((np.clip(array, 0, 1) * 255 + .5).astype(np.uint8))
    path = target / name
    image.save(path, **({'quality': quality, 'subsampling': 0} if name.endswith('.jpg') else {'optimize': True}))
    return name


def blur(a, r):
    """Three box passes, close to a Gaussian of radius r."""
    w = max(1, int(r))
    for axis in (0, 1) * 3:
        pad = [(0, 0)] * a.ndim
        pad[axis] = (w + 1, w)
        c = np.cumsum(np.pad(a, pad, 'edge').astype(np.float64), axis)
        hi, lo = [slice(None)] * a.ndim, [slice(None)] * a.ndim
        hi[axis], lo[axis] = slice(2 * w + 1, None), slice(None, -(2 * w + 1))
        a = ((c[tuple(hi)] - c[tuple(lo)]) / (2 * w + 1)).astype(np.float32)
    return a


def skin(person, slot, overlay):
    base = np.asarray(Image.open(source / slot['map']).convert('RGB').resize((2048, 2048), Image.LANCZOS), np.float32) / 255
    colour = linear(base) * linear(rgb(slot['color']))
    if overlay and overlay.get('map'):
        layer = np.asarray(Image.open(source / overlay['map'].replace('/', '_')).convert('RGBA').resize((2048, 2048), Image.LANCZOS), np.float32) / 255
        a = layer[..., 3:]
        # Stubble thins out towards the cheek instead of stopping at a line.
        a = a * np.clip(blur(a, 46) * 1.5 - .42, 0, 1) * .8 if person not in WOMEN else a
        colour = colour * (1 - a) + linear(layer[..., :3]) * a
    # Pores, creases and stubble as relief. The broad shading of the painting stays out of it.
    luma = (srgb(colour) * np.array([.3, .59, .11], np.float32)).sum(2)
    height = (luma - blur(luma, 7)) * .9 + (luma - blur(luma, 2)) * .5
    gy, gx = np.gradient(np.clip(height, -.12, .12))
    n = np.dstack([-gx * 9, gy * 9, np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    return save(srgb(colour), f'{person}_skin.jpg'), save(n * .5 + .5, f'{person}_skin_n.png')


def fuzz(person, slots):
    """Lashes, brows and beard cards. Grey values are tinted by vertex colour."""
    atlas = np.zeros((1024, 1024, 4), np.float32)
    places = {'Eyelashes': (0, 0, 512), 'Eyebrows': (512, 0, 512), 'Beard': (0, 512, 512), 'Buzz': (512, 512, 512)}
    used = {}
    for key, (x, y, size) in places.items():
        slot = next((s for s in slots if s['name'].startswith(key) and s.get('map')), None)
        if not slot:
            continue
        tile = np.asarray(Image.open(source / slot['map'].replace('/', '_')).convert('RGBA').resize((size - 8, size - 8), Image.LANCZOS), np.float32) / 255
        atlas[y + 4:y + size - 4, x + 4:x + size - 4] = tile
        used[key] = [x / 1024 + 4 / 1024, y / 1024 + 4 / 1024, (size - 8) / 1024]
    # Bleed the colour under the transparent texels, so mipmaps don't halo.
    solid = atlas[..., 3] > .1
    mean = atlas[solid][:, :3].mean(0) if solid.any() else np.array([.1, .08, .07])
    atlas[~solid, :3] = mean
    return save(atlas, f'{person}_fuzz.png'), used


IRIS = {'blackbrown': '#3a2a22', 'darkbrown': '#4d3527', 'brown': '#6b4a31', 'brownlight': '#8a6a45',
        'blue': '#5c6d7a', 'bluegreen': '#61736f', 'green': '#616a52', 'grey': '#6f787a'}


def eye(name, out):
    """The studio's irises are either flat or neon. Colour the one with the finest fibres instead."""
    fibres = np.asarray(Image.open(source / 'eyes_grey.png').convert('RGB').resize((1024, 1024), Image.LANCZOS), np.float32) / 255
    y, x = np.mgrid[0:1024, 0:1024].astype(np.float32) / 1024
    lit = linear(fibres).mean(2, keepdims=True)
    for u, v in ((.706, .296), (.293, .7015)):
        r = np.hypot(x - u, y - v)[..., None] / .118
        inside = np.clip((1.02 - r) / .07, 0, 1)
        # A warmer, lighter ring round the pupil and a dark rim.
        tint = linear(rgb(IRIS[name])) * (1 + .55 * np.exp(-((r - .5) / .16) ** 2) * np.array([1.12, 1, .8], np.float32)) * np.clip(1.5 - r ** 6, .45, 1)
        fibres = fibres * (1 - inside) + srgb(np.clip(lit / .34, 0, 1.6) * tint) * inside
    save(fibres, out)


def copy(name, mode='RGB', limit=2048):
    name = name.replace('/', '_')
    out = Path(name).stem + ('.png' if mode == 'RGBA' or '_n.' in name or '_normal' in name else '.jpg')
    if Path(name).stem.removeprefix('eyes_') in IRIS:
        eye(Path(name).stem.removeprefix('eyes_'), out)
    elif not (target / out).exists():
        image = Image.open(source / name).convert(mode)
        size = min(limit, 2 ** round(np.log2(max(image.size))))
        save(np.asarray(image.resize((size, size), Image.LANCZOS), np.float32) / 255, out)
    return out


def mask(pid):
    if pid.split('_')[0] == 'ilie':
        return  # his skin is shared by the whole wardrobe, shorts included
    picture = Image.new('L', (2048, 2048), 0)
    pen = ImageDraw.Draw(picture)
    for tri in np.load(studio / f'{pid}.uv.npy'):
        pen.polygon([(float(u) * 2048, (1 - float(v)) * 2048) for u, v in tri], fill=255)
    used = np.asarray(picture.filter(ImageFilter.MaxFilter(17))) > 0
    for name, blank in ((f'{pid}_skin.jpg', None), (f'{pid}_skin_n.png', (.5, .5, 1))):
        a = np.asarray(Image.open(target / name).convert('RGB'), np.float32) / 255
        a = a.copy()
        a[~used] = blank or a[used].mean(0)
        save(a, name)


if '--mask' in sys.argv:
    for path in sorted(studio.glob('*.uv.npy')):
        if not only or path.name.split('.')[0] in only:
            mask(path.name.split('.')[0])
    sys.exit()

rows = np.zeros((1024, 512, 3), np.float32)
for i, name in enumerate(('bolt', 'flag', 'order')):
    rows[i * 256:i * 256 + 256] = np.asarray(Image.open(source / f'patch_{name}.png').convert('RGB').resize((512, 256), Image.LANCZOS), np.float32) / 255
save(rows, 'patches.jpg')

for path in sorted(studio.glob('*.json')):
    person = json.loads(path.read_text())
    if only and person['id'] not in only:
        continue
    pid, slots = person['id'], person['materials']
    find = lambda n: next((s for s in slots if s['name'] == n), None)
    # Ilie_cojoc is Ilie in another coat.
    colour, normal = skin(pid.split('_')[0], find('Skin'), find('Skin details'))
    atlas, places = fuzz(pid.split('_')[0], slots)
    record = {'skin': colour, 'skin_n': normal, 'fuzz': atlas, 'fuzz_places': places, 'maps': {}}
    for i, s in enumerate(slots):
        if s['name'] in ('Skin', 'Mouth', 'Skin details', 'Eyebrows', 'Eyelashes', 'Tongue') or s['name'].startswith('Beard'):
            continue
        if s['name'].startswith('patch_'):
            s['map'] = s['name'] + '.png'
        if s.get('map'):
            record['maps'][i] = {'map': copy(s['map'], 'RGBA' if s['alpha'] != 'opaque' else 'RGB', 512 if s['name'] == 'Teeth' else 2048)}
        if s.get('normalMap'):
            record['maps'].setdefault(i, {})['normal'] = copy(s['normalMap'])
    (studio / f'{pid}.tex').write_text(json.dumps(record))
    print(pid, places.keys(), len(record['maps']))
