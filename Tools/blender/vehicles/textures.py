"""Tileable detail maps shared by every car material. All of them are computed here.

    blender --background --python-exit-code 1 --python Tools/blender/vehicles/textures.py

grime    R soft clouds, G streaks that run down, B fine speckle, A scratches
rust     R blotches, G pitting, B chips, A orange peel height
drops    rgb normal of beads and runs, A coverage
weave    rgb normal of the seat cloth, A thread mask
grain    rgb normal of vinyl leathercloth, A crease mask
prism    rgb normal of a pressed lens, A cell shade
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from meshlib import ROOT, smoothstep

OUT = ROOT / 'SourceArt/Vehicles/shared'
rng = np.random.default_rng(1989)


def noise(n, beta, lo=0, hi=1e9, squash=(1, 1)):
    """Tileable noise with a power-law spectrum, scaled to 0..1."""
    f = np.fft.fft2(rng.normal(size=(n, n)))
    k = np.fft.fftfreq(n) * n
    r = np.hypot(k[None] * squash[0], k[:, None] * squash[1])
    r[0, 0] = 1
    amp = r ** (-beta / 2) * (r >= lo) * (r <= hi)
    amp[0, 0] = 0
    a = np.fft.ifft2(f * amp).real
    a = a / a.std()
    return np.clip(a * 0.18 + 0.5, 0, 1)


def blur(a, s):
    n = a.shape[0]
    k = np.fft.fftfreq(n) * n
    g = np.exp(-2 * (np.pi * s / n) ** 2 * (k[None] ** 2 + k[:, None] ** 2))
    return np.fft.ifft2(np.fft.fft2(a) * g).real


def normal(h, strength):
    """DirectX normals (green points down the image) from a tileable height."""
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.stack([-dx, -dy, np.ones_like(h)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True) * 0.5 + 0.5


def scratches(n, count, length, width):
    a = np.zeros((n, n))
    for _ in range(count):
        x, y = rng.random(2) * n
        t = rng.normal(0.2, 0.5)
        L = int(rng.gamma(2, length / 2)) + 8
        bend = rng.normal(0, 0.002)
        s = np.arange(L)
        px = x + np.cumsum(np.cos(t + bend * s))
        py = y + np.cumsum(np.sin(t + bend * s))
        fade = np.sin(np.linspace(0, np.pi, L)) * rng.uniform(0.25, 1)
        np.maximum.at(a, (py.astype(int) % n, px.astype(int) % n), fade)
    return np.clip(blur(a, width) * (width * 2.6 + 1), 0, 1)


def beads(n, count, small, big, run=0.0):
    """Height of standing drops: spherical caps with an occasional tail."""
    h = np.zeros((n, n))
    gy, gx = np.mgrid[0:n, 0:n]
    for _ in range(count):
        cx, cy = rng.random(2) * n
        r = small + (big - small) * rng.random() ** 3
        R = int(r * 1.6 + 3)
        xs, ys = np.arange(int(cx) - R, int(cx) + R + 1), np.arange(int(cy) - R, int(cy) + R + 1)
        X, Y = np.meshgrid(xs - cx, ys - cy)
        a = rng.uniform(0, np.pi)
        d = np.hypot(X, Y) * (1 + 0.12 * np.cos(2 * np.arctan2(Y, X) + a)) / r
        cap = np.sqrt(np.clip(1 - d * d, 0, 1)) * r
        iy, ix = np.ix_(ys % n, xs % n)
        h[iy, ix] = np.maximum(h[iy, ix], cap)
    return h


def save(name, rgb, alpha=None):
    import bpy
    n = rgb.shape[0]
    im = bpy.data.images.new(name, n, n, alpha=True, float_buffer=False)
    im.colorspace_settings.name = 'Non-Color'
    im.alpha_mode = 'CHANNEL_PACKED'
    px = np.ones((n, n, 4), np.float32)
    px[..., :3] = np.clip(rgb, 0, 1)
    if alpha is not None:
        px[..., 3] = np.clip(alpha, 0, 1)
    im.pixels.foreach_set(px[::-1].ravel())
    im.filepath_raw = str(OUT / f'{name}.png')
    im.file_format = 'PNG'
    im.save()
    print('wrote', im.filepath_raw)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    n = 1024
    clouds = smoothstep((noise(n, 2.6, 1) - 0.18) / 0.64)
    streak = noise(n, 1.9, 2, squash=(1, 9))
    streak = smoothstep((streak * 0.75 + noise(n, 1.2, 8, squash=(1, 14)) * 0.25 - 0.4) / 0.4)
    speck = smoothstep((noise(n, 0.6, 20) - 0.55) / 0.3)
    cut = np.maximum(scratches(n, 160, 190, 0.8), scratches(n, 900, 40, 0.6) * 0.55)
    save('grime', np.stack([clouds, streak, speck], -1), cut)

    base = noise(n, 2.3, 2)
    blotch = smoothstep((base + (noise(n, 1.4, 10) - 0.5) * 0.45 - 0.5) / 0.25)
    pits = smoothstep((noise(n, 0.9, 30) - 0.42) / 0.35)
    chips = np.clip(sum(smoothstep((beads(n, c, a, b) - 0.3) / 1.2) for c, a, b in ((420, 1.2, 4), (40, 3, 9))), 0, 1)
    chips = chips * smoothstep((noise(n, 1.0, 25) - 0.3) / 0.2)
    peel = noise(n, 1.0, 24, 90)
    save('rust', np.stack([blotch, pits, chips], -1), peel)

    h = beads(n, 5200, 1.6, 7.5)
    h = np.maximum(h, beads(n, 170, 7, 17) * 0.8)
    save('drops', normal(blur(h, 0.7), 0.85), smoothstep(h / 2.2))

    m = 512
    y, x = np.mgrid[0:m, 0:m] / m
    # Plain weave with a slub: warp over weft, 32 threads per tile.
    k = 32
    u, v = x * k, y * k
    over = (np.floor(u) + np.floor(v)) % 2
    a = np.abs(np.sin(np.pi * u)) ** 0.6 * (0.55 + 0.45 * np.cos((v % 1 - 0.5) * np.pi))
    b = np.abs(np.sin(np.pi * v)) ** 0.6 * (0.55 + 0.45 * np.cos((u % 1 - 0.5) * np.pi))
    hgt = np.where(over > 0, a, b)
    hgt = hgt + (noise(m, 0.7, 30) - 0.5) * 0.35 + (noise(m, 1.4, 2, squash=(1, 6)) - 0.5) * 0.3
    save('weave', normal(hgt, 1.5), over * 0.35 + hgt * 0.5)

    pts = rng.random((700, 2))
    d1, d2 = np.full((m, m), 9.0), np.full((m, m), 9.0)
    for px, py in pts:
        dx, dy = np.abs(x - px), np.abs(y - py)
        d = np.hypot(np.minimum(dx, 1 - dx), np.minimum(dy, 1 - dy))
        d2 = np.where(d < d1, d1, np.minimum(d2, d))
        d1 = np.minimum(d1, d)
    crease = smoothstep((d2 - d1) * 42)
    hgt = crease * 0.8 + (noise(m, 0.8, 40) - 0.5) * 0.25
    save('grain', normal(hgt, 1.3), crease)

    # Flutes above, square prisms below, as on pressed glass lamp lenses.
    k = 16
    u, v = x * k % 1 - 0.5, y * k % 1 - 0.5
    hgt = (np.maximum(np.abs(u), np.abs(v)) * -2 + 1) * 6 + np.sqrt(np.clip(0.27 - u * u - v * v, 0, 1)) * 9
    save('prism', normal(blur(hgt, 0.8), 0.7), smoothstep((0.5 - np.maximum(np.abs(u), np.abs(v))) * 14))


if __name__ == '__main__':
    main()
