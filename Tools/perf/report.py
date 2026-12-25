#!/usr/bin/env python3
"""Summarise measured runs.

report.py RUN [RUN ...]                      print a table and write RUN/summary.json and RUN/frames.svg
report.py --docs docs/performance.md RUN ... also put the table and the plots into the document, between its markers

1% low is the frame rate of the average of the slowest 1% of frames. A hitch is a frame over 33.3 ms.
"""
import csv, json, math, re, shutil, statistics, sys
from html import escape
from pathlib import Path

BUDGET = 1000 / 60
SWAPPING_MB = 32  # More swap traffic than this during a segment, and its numbers do not count.
DRIVEN = 1 / 3  # A segment that covers less of the distance it asks for did not measure what its name says.


def read(run):
    run = Path(run)
    frames = {}
    with open(run / 'frames.csv') as file:
        for row in csv.DictReader(file):
            frames.setdefault(row['segment'], []).append({k: float(v) for k, v in row.items() if k != 'segment'})
    result = json.loads((run / 'result.json').read_text())
    machine = json.loads((run / 'machine.json').read_text()) if (run / 'machine.json').exists() else {}
    load = list(csv.DictReader(open(run / 'machine.csv'))) if (run / 'machine.csv').exists() else []
    return run, frames, result, machine, load


def driven(run, name):
    """Metres driven and metres asked for, by segment: the harness logs one line for every drive of the script, in order."""
    script = Path(__file__).parents[2] / 'Tests/perf' / f'{name}.json'
    if not script.exists() or not (run / 'log.txt').exists():
        return {}
    steps = [step for step in json.loads(script.read_text())['steps'] if 'drive' in step]
    lines = re.findall(r'drove (-?[\d.]+) of ([\d.]+) m in ([\d.]+) s', (run / 'log.txt').read_text())
    return {step['segment']: (float(went), min(float(route), step['drive'].get('speed', 50) / 3.6 * float(seconds)))
            for step, (went, route, seconds) in zip(steps, lines) if 'segment' in step}


def summarise(rows, width, height, drive=None):
    times = sorted(row['frame_ms'] for row in rows)
    worst = times[-max(1, math.ceil(len(times) / 100)):]
    mean = lambda key: statistics.fmean(row[key] for row in rows)
    fractions = [row['screen_fraction'] for row in rows]
    low = 1000 / statistics.fmean(worst)
    swap_io = round(rows[-1].get('mac_swap_io_mb', 0) - rows[0].get('mac_swap_io_mb', 0))
    played = not drive or drive[0] >= drive[1] * DRIVEN
    valid = played and swap_io <= SWAPPING_MB
    return {
        'frames': len(rows), 'seconds': round(sum(times) / 1000, 1),
        'fps': round(1000 / statistics.fmean(times), 1), 'median_fps': round(1000 / statistics.median(times), 1),
        'low_1_percent_fps': round(low, 1), 'worst_ms': round(times[-1], 1), 'hitches': sum(t > 33.3 for t in times),
        'over_budget_percent': round(100 * sum(t > BUDGET + 0.35 for t in times) / len(times), 1),
        'game_ms': round(mean('game_ms'), 2), 'render_ms': round(mean('render_ms'), 2), 'rhi_ms': round(mean('rhi_ms'), 2),
        'gpu_ms': round(mean('gpu_ms'), 2), 'memory_mb': round(max(row['memory_mb'] for row in rows)),
        'draws': round(mean('draws')), 'top_speed_kmh': round(max(row['speed_kmh'] for row in rows)),
        'internal': f'{round(width * min(fractions))}x{round(height * min(fractions))} to {round(width * max(fractions))}x{round(height * max(fractions))}',
        'mac_free_mb': round(min(row.get('mac_free_mb', 0) for row in rows)), 'mac_swap_mb': round(max(row.get('mac_swap_mb', 0) for row in rows)),
        'mac_swap_io_mb': swap_io, 'driven_m': drive and round(drive[0]), 'asked_m': drive and round(drive[1]),
        'played': played, 'valid': valid, 'pass': low >= 59.5 and valid,
    }


def plot(frames, title, summary):
    """Small multiples of frame time over time, one panel per segment, on one shared scale."""
    ink, muted, grid, blue, paper = '#191919', '#666666', '#e6e6e6', '#257de0', '#ffffff'
    top = max(20, min(50, max(sorted(r['frame_ms'] for r in rows)[int(len(rows) * .995)] for rows in frames.values()) * 1.15))
    step = 5 if top <= 30 else 10
    columns, wide, tall = (2 if len(frames) > 1 else 1), 430, 170
    count = len(frames)
    width, height = columns * wide + 20, 64 + math.ceil(count / columns) * tall + 10
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}" '
           f'font-family="-apple-system, Helvetica, Arial, sans-serif" font-size="11">',
           f'<title>{escape(title)}</title>', f'<rect width="{width}" height="{height}" fill="{paper}"/>',
           f'<text x="16" y="24" font-size="14" font-weight="600" fill="{ink}">{escape(title)}</text>',
           f'<text x="16" y="42" fill="{muted}">Frame time in milliseconds over the seconds of each segment. Lower is better. '
           f'Frames above the scale are drawn at its top.</text>']
    for at, (name, rows) in enumerate(frames.items()):
        left, up = 16 + 30 + (at % columns) * wide, 64 + 26 + (at // columns) * tall
        w, h = wide - 30 - 76, tall - 26 - 30
        start, span = rows[0]['time_s'], max(rows[-1]['time_s'] - rows[0]['time_s'], .1)
        y = lambda ms: up + h - min(ms, top) / top * h
        svg.append(f'<text x="{left - 30}" y="{up - 10}" font-weight="600" fill="{ink}">{escape(name.replace("_", " "))}'
                   f'{"" if summary[name]["valid"] else " · not a result"}</text>')
        tick = 0
        while tick <= top:
            svg.append(f'<line x1="{left}" x2="{left + w}" y1="{y(tick):.1f}" y2="{y(tick):.1f}" stroke="{grid}"/>'
                       f'<text x="{left - 6}" y="{y(tick) + 4:.1f}" text-anchor="end" fill="{muted}">{tick}</text>')
            tick += step
        # Keep the worst frame of every pixel column, so no spike is hidden.
        columns_ms = {}
        for row in rows:
            x = int((row['time_s'] - start) / span * w)
            columns_ms[x] = max(columns_ms.get(x, 0), row['frame_ms'])
        points = ' '.join(f'{left + x},{y(ms):.1f}' for x, ms in sorted(columns_ms.items()))
        svg.append(f'<line x1="{left}" x2="{left + w}" y1="{y(BUDGET):.1f}" y2="{y(BUDGET):.1f}" stroke="{muted}" stroke-width="1.5" stroke-dasharray="6 4"/>'
                   f'<text x="{left + w + 6}" y="{y(BUDGET) + 4:.1f}" fill="{muted}">60 fps, 16.7</text>'
                   f'<polyline points="{points}" fill="none" stroke="{blue}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"/>'
                   f'<text x="{left}" y="{up + h + 15}" fill="{muted}">0 s</text>'
                   f'<text x="{left + w}" y="{up + h + 15}" text-anchor="end" fill="{muted}">{span:.0f} s</text>')
    svg.append('</svg>')
    return '\n'.join(svg)


def table(run, summary, result, machine, load):
    place = 'offscreen, not on the display' if result['offscreen'] else 'on the built-in display'
    build = f"{'packaged' if result['packaged'] else 'EDITOR, not a measurement'} {result['configuration']}"
    lines = [f"### {result['name']} · {machine.get('when', '')} · {place}", '',
             f"{build} build, output {result['width']}x{result['height']}, power: {machine.get('power', '?')} ({machine.get('power_mode', '?')} mode), "
             f"screen {({True: 'locked', False: 'unlocked'}).get(machine.get('locked'), 'state unknown')}.", '']
    if load:
        mean = lambda key: statistics.fmean(float(row[key]) for row in load)
        lines += [f"Other load during the run, in percent of one core (this Mac has {machine.get('cores', '?')}): Defender {mean('defender_cpu'):.0f}, "
                  f"builds {mean('build_cpu'):.0f}, everything else {mean('other_cpu'):.0f}. Load average {mean('load'):.0f}. "
                  f"Lowest free memory {min(float(r['memory_free_percent']) for r in load):.0f}%, swap up to {max(float(r['swap_mb']) for r in load):.0f} MB.", '']
    lines += ['| Segment | Driven | Average | Median | 1% low | Worst frame | Hitches | Game | Render | GPU | Internal resolution | Memory | Mac free | Mac swap | 60 fps |',
              '| --- | --: | --: | --: | --: | --: | --: | --: | --: | --: | --- | --: | --: | --: | --- |']
    for name, s in summary.items():
        drove = f"{s['driven_m']} of {s['asked_m']} m" if s['asked_m'] else 'camera'
        lines.append(f"| {name.replace('_', ' ')} | {drove} | {s['fps']} | {s['median_fps']} | **{s['low_1_percent_fps']}** | {s['worst_ms']} ms | {s['hitches']} | "
                     f"{s['game_ms']} ms | {s['render_ms']} ms | {s['gpu_ms']} ms | {s['internal']} | {s['memory_mb'] / 1024:.1f} GB | "
                     f"{s['mac_free_mb'] / 1024:.1f} GB | {s['mac_swap_mb'] / 1024:.1f} GB, {s['mac_swap_io_mb']} MB moved | "
                     f"{'yes' if s['pass'] else 'NO' if s['valid'] else 'not a result'} |")
    named = lambda bad: ', '.join(name.replace('_', ' ') for name, s in summary.items() if bad(s))
    if named(lambda s: not s['played']):
        lines += ['', f"Not a result, because the car covered less than a third of the distance the route asks for: {named(lambda s: not s['played'])}. "
                  'The frame times are what the game needed where the car stood, not what the name of the segment promises.']
    if named(lambda s: s['mac_swap_io_mb'] > SWAPPING_MB):
        lines += ['', f"Not a result, because the Mac moved more than {SWAPPING_MB} MB to or from swap: {named(lambda s: s['mac_swap_io_mb'] > SWAPPING_MB)}."]
    if result['failures']:
        lines += ['', 'Problems on the way: ' + '; '.join(result['failures'])]
    return lines


def main():
    args = sys.argv[1:]
    docs = None
    if args and args[0] == '--docs':
        docs, args = Path(args[1]), args[2:]
    text = []
    for item in args:
        run, frames, result, machine, load = read(item)
        drives = driven(run, result['name'])
        summary = {name: summarise(rows, result['width'], result['height'], drives.get(name)) for name, rows in frames.items()}
        (run / 'summary.json').write_text(json.dumps({'result': result, 'machine': machine, 'segments': summary}, indent=1))
        (run / 'frames.svg').write_text(plot(frames, f"{result['name'].replace('_', ' ')}: frame time by segment", summary))
        lines = table(run, summary, result, machine, load)
        print('\n'.join(lines) + '\n')
        if docs:
            folder = docs.parent / 'performance'
            folder.mkdir(exist_ok=True)
            shutil.copy(run / 'frames.svg', folder / f'{run.name}.svg')
            shutil.copy(run / 'summary.json', folder / f'{run.name}.json')
            text += lines + ['', f'![Frame time by segment](performance/{run.name}.svg)', '']
    if docs:
        begin, end = '<!-- measurements: written by Tools/perf/report.py -->', '<!-- end of measurements -->'
        page = docs.read_text()
        before, after = page.split(begin)[0], page.split(end)[1]
        docs.write_text(before + begin + '\n\n' + '\n'.join(text) + '\n' + end + after)


main()
