"""Shattered-glass map: R crack lines, GBA facet normals. Run through Blender for its PNG writer."""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
from textures import blur, rng, save, smoothstep


def main():
    n = 1024
    y, x = np.mgrid[0:n, 0:n] / n
    lines = np.zeros((n, n))
    tone = np.zeros((n, n, 3))
    # Three impacts. Radial cracks wander, rings join them.
    for cx, cy, reach in ((0.3, 0.34, 0.5), (0.74, 0.7, 0.42), (0.8, 0.16, 0.26)):
        dx, dy = (x - cx + 0.5) % 1 - 0.5, (y - cy + 0.5) % 1 - 0.5
        r = np.hypot(dx, dy)
        a = np.arctan2(dy, dx) + 0.09 * np.sin(r * 31 + cx * 9) + 0.05 * np.sin(r * 74)
        spokes = np.sort(rng.uniform(-np.pi, np.pi, 19))
        d = np.min([np.abs((a - s + np.pi) % (2 * np.pi) - np.pi) for s in spokes], 0) * r
        fall = smoothstep((reach - r) / reach)
        lines = np.maximum(lines, np.exp(-(d / 0.0011) ** 2) * fall)
        cell = np.searchsorted(spokes, a)
        ringed = r * (1 + 0.16 * np.sin(cell * 7.3) ) * (1 + 0.05 * np.cos(a * 19))
        rings = np.array([0.012, 0.03, 0.055, 0.095, 0.15, 0.23])
        k = np.searchsorted(rings, ringed)
        for q in rings:
            keep = np.sin(cell * 12.9 + q * 311) > -0.35
            lines = np.maximum(lines, np.exp(-((ringed - q) / 0.0012) ** 2) * fall * keep)
        lines = np.maximum(lines, smoothstep((0.014 - r) / 0.01))
        pick = np.stack([np.sin(cell * 3.7 + k * 5.1 + p) for p in (0, 2.1, 4.4)], -1)
        tone += pick * fall[..., None] * (r[..., None] < reach)
    save('cracks', np.concatenate([np.clip(lines * 0.8 + blur(lines, 2.4) * 0.9, 0, 1)[..., None], tone[..., :2] * 0.25 + 0.5], -1), tone[..., 2] * 0.25 + 0.5)


main()
