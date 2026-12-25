#!/usr/bin/env python3
"""Compare our car with a stock Chaos vehicle that has the same mass, engine, gears, springs and brakes.

    Tools/ue game "/Engine/Maps/Entry?game=/Script/Engine.GameModeBase" -nullrhi -NoSound -UseFixedTimeStep -FPS=60 -StockTrial=Saved/Stock
    Tests/drive/stock.py Saved/Stock docs/handling
"""
import sys
from pathlib import Path

from report import load, panel, pedal, sheet, table, travelled

KINDS = (('ours', 'Ours', '#257de0'), ('stock', 'Stock Chaos', '#f47230'))


def smooth(values, n=9):
    half = n // 2
    return [sum(values[max(0, i - half):i + half + 1]) / len(values[max(0, i - half):i + half + 1]) for i in range(len(values))]


def main():
    root, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    runs = {(test, kind): load(root / f'{test}_{kind}.csv') for test in ('stop', 'bend', 'kerb', 'cobbles') for kind, _, _ in KINDS}

    def lines(test, x, y, keep=lambda d, i: True):
        out = []
        for kind, name, colour in KINDS:
            d = runs[test, kind]
            if d:
                xs, ys = x(d), y(d)
                k = [i for i in range(len(xs)) if keep(d, i)]
                out.append((name, colour, False, [xs[i] for i in k], [ys[i] for i in k]))
        return out

    past = lambda d: [v - travelled(d)[pedal(d) or 0] for v in travelled(d)]
    turning = lambda d, i: d['steer'][i] > 0
    P = lambda *a, **k: (lambda x, y, w, h: panel(x, y, w, h, *a, **k))
    along = lambda d: [v - d['x'][0] for v in d['x']]
    sheet(out / 'stock.svg', [
        P('Stop from 50 km/h: speed', 'Seconds after the pedal', 'km/h',
          lines('stop', lambda d: [t - d['t'][pedal(d) or 0] for t in d['t']], lambda d: list(d['kmh']), lambda d, i: d['t'][i] > d['t'][pedal(d) or 0] - 0.5), zero=True),
        P('Stop from 50 km/h: nose dive', 'Seconds after the pedal', 'Pitch, degrees',
          lines('stop', lambda d: [t - d['t'][pedal(d) or 0] for t in d['t']], lambda d: list(d['pitch']), lambda d, i: d['t'][i] > d['t'][pedal(d) or 0] - 0.5)),
        P('Wheel turned slowly to full lock at 60 km/h', 'Steering, share of full lock', 'Side force, m/s²',
          lines('bend', lambda d: list(d['steer']), lambda d: smooth([abs(v) for v in d['side']], 21), lambda d, i: 0 < d['steer'][i] < 0.999), zero=True),
        P('The same: roll', 'Steering, share of full lock', 'Roll, degrees',
          lines('bend', lambda d: list(d['steer']), lambda d: [abs(v) for v in d['roll']], lambda d, i: 0 < d['steer'][i] < 0.999), zero=True),
        P('Kerb strike at 30 km/h: height of the car', 'Metres along the yard', 'Metres',
          lines('kerb', along, lambda d: list(d['z']), lambda d, i: d['t'][i] > 3)),
        P('Kerb strike at 30 km/h: pitch', 'Metres along the yard', 'Degrees',
          lines('kerb', along, lambda d: list(d['pitch']), lambda d, i: d['t'][i] > 3))])

    def stop(d):
        first, far = pedal(d), travelled(d)
        last = next((i for i in range(first, len(far)) if d['kmh'][i] < 0.5), len(far) - 1)
        return far[last] - far[first]

    def bend(d):
        k = [i for i in range(len(d['t'])) if d['steer'][i] > 0]
        side = smooth([abs(d['side'][i]) for i in k], 21)
        peak = max(side)
        at = side.index(peak)
        # How much of the wheel's travel lies between "nearly all the grip" and the peak: the driver's warning.
        near = next(i for i, v in enumerate(side) if v > 0.8 * peak)
        return peak, d['steer'][k[at]], d['steer'][k[at]] - d['steer'][k[near]], side[-1] / peak

    def rough(d):
        k = [i for i in range(len(d['t'])) if d['t'][i] > 3]
        vz = [(d['z'][i + 1] - d['z'][i]) / (d['t'][i + 1] - d['t'][i]) for i in k[:-1]]
        jolt = [abs(vz[i + 1] - vz[i]) / (d['t'][k[i + 1]] - d['t'][k[i]]) for i in range(len(vz) - 1)]
        return max(d['pitch'][i] for i in k) - min(d['pitch'][i] for i in k), max(jolt), min(d['kmh'][i] for i in k[len(k) // 4:])

    show = lambda v, n=1: f'{v:.{n}f}'
    rows = []

    def row(name, test, make):
        rows.append([name] + [make(runs[test, kind]) if runs[test, kind] else None for kind, _, _ in KINDS])

    row('Stop from 50 km/h, m', 'stop', lambda d: show(stop(d)))
    row('Dive in that stop, degrees', 'stop', lambda d: show(max(d['pitch']) - min(d['pitch'])))
    row('Stop from 50 km/h on wet cobbles, m', 'cobbles', lambda d: show(stop(d)))
    row('Most side force at 60 km/h, m/s²', 'bend', lambda d: show(bend(d)[0]))
    row('Lock where it peaks, share of full', 'bend', lambda d: show(bend(d)[1], 2))
    row('Lock between 80 % of the peak and the peak', 'bend', lambda d: show(bend(d)[2], 2))
    row('Side force left at full lock, share of the peak', 'bend', lambda d: show(bend(d)[3], 2))
    row('Pitch over the kerb and potholes, degrees', 'kerb', lambda d: show(rough(d)[0]))
    row('Sharpest vertical jolt there, m/s²', 'kerb', lambda d: show(rough(d)[1], 0))
    row('Slowest speed there, km/h', 'kerb', lambda d: show(rough(d)[2]))
    (out / 'stock.md').write_text('Written by `Tests/drive/stock.py`. Do not edit.\n\n' + table(['Measure', 'Ours', 'Stock Chaos'], rows) + '\n')
    print((out / 'stock.md').read_text())


main()
