#!/usr/bin/env python3
"""Turn course telemetry into plots and tables.

    Tests/drive/report.py <course folder> <output folder>

Reads <course folder>/{30,60,120,keys/60}/*.csv. Writes SVG plots and course.csv with every result, and puts the tables
between the markers in <output folder>/../handling.md. Standard library only.
"""
import csv
import math
import sys
from pathlib import Path

INK, SOFT, GRID, PAPER = '#191919', '#666666', '#e4e4e4', '#ffffff'
CARS = {0: ('Dacia 1300', '#257de0'), 7: ('Daewoo Tico', '#f47230')}
FONT = 'font-family="Helvetica Neue, Helvetica, Arial, sans-serif"'


def load(path):
    if not path.exists():
        return None
    with open(path) as f:
        rows = csv.reader(f)
        names = next(rows)
        columns = list(zip(*[[float(v) for v in row] for row in rows if len(row) == len(names)]))
    return dict(zip(names, columns)) if columns else None


def ticks(low, high, count=5):
    span = (high - low) or 1
    step = 10 ** math.floor(math.log10(span / count))
    for k in (1, 2, 2.5, 5, 10):
        if span / (step * k) <= count:
            step *= k
            break
    at = math.ceil(low / step - 1e-9) * step
    out = []
    while at <= high + step * 1e-6:
        out.append(0.0 if abs(at) < step * 1e-6 else at)
        at += step
    return out


def text(value):
    return f'{value:.3f}'.rstrip('0').rstrip('.') if abs(value) < 10 else f'{value:.0f}'


def panel(x, y, w, h, title, xname, yname, series, marks=(), zero=False):
    """One plot. `series` is a list of (label, colour, dashed, xs, ys)."""
    series = [s for s in series if s[3]]
    if not series:
        return ''
    xs = [v for s in series for v in s[3]]
    ys = [v for s in series for v in s[4]]
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    if zero:
        y0, y1 = min(0, y0), max(0, y1)
    pad = (y1 - y0) * 0.06 or 1
    y0, y1 = (y0 if zero and y0 == 0 else y0 - pad), y1 + pad
    left, top, right, bottom = x + 52, y + 50, x + w - 14, y + h - 40
    px = lambda v: left + (v - x0) / ((x1 - x0) or 1) * (right - left)
    py = lambda v: bottom - (v - y0) / ((y1 - y0) or 1) * (bottom - top)
    o = [f'<text x="{x + 8}" y="{y + 18}" {FONT} font-size="14" font-weight="600" fill="{INK}">{title}</text>']
    # The legend sits under the title, with a sample of each line.
    at = x + 8
    room = (w - 14) / sum(38 + 5.6 * len(s[0]) for s in series)
    for label, colour, dashed, _, _ in series:
        dash = ' stroke-dasharray="5 4"' if dashed else ''
        o.append(f'<line x1="{at}" x2="{at + 20}" y1="{y + 34}" y2="{y + 34}" stroke="{colour}" stroke-width="2"{dash}/>')
        o.append(f'<text x="{at + 24:.1f}" y="{y + 38}" {FONT} font-size="{11 if room >= 1 else 10}" fill="{SOFT}">{label}</text>')
        at += (38 + 5.6 * len(label)) * min(room, 1.08)
    for v in ticks(y0, y1):
        o.append(f'<line x1="{left}" x2="{right}" y1="{py(v):.1f}" y2="{py(v):.1f}" stroke="{GRID if v else SOFT}" stroke-width="1"/>')
        o.append(f'<text x="{left - 7}" y="{py(v) + 4:.1f}" {FONT} font-size="11" fill="{SOFT}" text-anchor="end">{text(v)}</text>')
    for v in ticks(x0, x1, 6):
        o.append(f'<text x="{px(v):.1f}" y="{bottom + 16}" {FONT} font-size="11" fill="{SOFT}" text-anchor="middle">{text(v)}</text>')
    o.append(f'<text x="{(left + right) / 2:.0f}" y="{bottom + 32}" {FONT} font-size="11" fill="{SOFT}" text-anchor="middle">{xname}</text>')
    o.append(f'<text x="{x + 13}" y="{(top + bottom) / 2:.0f}" {FONT} font-size="11" fill="{SOFT}" text-anchor="middle" '
             f'transform="rotate(-90 {x + 13} {(top + bottom) / 2:.0f})">{yname}</text>')
    for at, label in marks:
        if x0 <= at <= x1:
            o.append(f'<line x1="{px(at):.1f}" x2="{px(at):.1f}" y1="{top}" y2="{bottom}" stroke="{SOFT}" stroke-width="1"/>')
            o.append(f'<text x="{px(at) + 5:.1f}" y="{top + 11}" {FONT} font-size="11" fill="{SOFT}">{label}</text>')
    for _, colour, dashed, sx, sy in series:
        step = max(1, len(sx) // 600)
        points = ' '.join(f'{px(a):.1f},{py(b):.1f}' for a, b in list(zip(sx, sy))[::step])
        dash = ' stroke-dasharray="5 4"' if dashed else ''
        o.append(f'<polyline points="{points}" fill="none" stroke="{colour}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"{dash}/>')
    return '\n'.join(o)


def sheet(path, panels, columns=2, w=460, h=280):
    drawn = []
    for draw in panels:
        i = len(drawn)
        body = draw(8 + (i % columns) * w, 8 + (i // columns) * h, w, h)
        if body:
            drawn.append(body)
    if not drawn:
        return
    wide, tall = columns * w + 16, math.ceil(len(drawn) / columns) * h + 16
    body = '\n'.join(drawn)
    path.write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {wide} {tall}" width="{wide}">'
                    f'<rect width="100%" height="100%" fill="{PAPER}"/>\n{body}\n</svg>\n')


class Course:
    def __init__(self, root):
        self.root = root
        self.cache = {}
        self.facts = {}
        self.names = {}
        for name in ('30', '60', '120', 'keys/60'):
            file = root / name / 'summary.csv'
            if not file.exists():
                continue
            with open(file) as f:
                for row in csv.DictReader(f):
                    key = (name, int(row['style']), row['weather'], row['section'])
                    self.names[key] = row['run']
                    self.facts[(*key, row['metric'])] = float(row['value'])

    def fact(self, section, metric, car=0, weather='dry', rate='60'):
        return self.facts.get((rate, car, weather, section, metric))

    def get(self, section, car=0, weather='dry', rate='60'):
        key = (rate, car, weather, section)
        if key not in self.cache:
            self.cache[key] = load(self.root / rate / (self.names[key] + '.csv')) if key in self.names else None
        return self.cache[key]

    def lines(self, section, y, x='t', weathers=('dry',), cars=(0, 7), start=None, end=None):
        out = []
        for car in cars:
            for weather in weathers:
                d = self.get(section, car, weather)
                if not d:
                    continue
                xs = x(d) if callable(x) else list(d[x])
                ys = y(d) if callable(y) else list(d[y])
                keep = [i for i in range(len(xs)) if (start is None or xs[i] >= start) and (end is None or xs[i] <= end)]
                name, colour = CARS[car]
                label = name + (f', {weather}' if len(weathers) > 1 else '')
                out.append((label, colour, weather == 'wet', [xs[i] for i in keep], [ys[i] for i in keep]))
        return out


def travelled(d):
    out, total = [0.0], 0.0
    for i in range(1, len(d['x'])):
        total += math.dist((d['x'][i], d['y'][i]), (d['x'][i - 1], d['y'][i - 1]))
        out.append(total)
    return out


def turned(d):
    out, total = [0.0], 0.0
    for i in range(1, len(d['yaw'])):
        total += (d['yaw'][i] - d['yaw'][i - 1] + 180) % 360 - 180
        out.append(total)
    return out


def pedal(d):
    """Where the hard brake begins."""
    return next((i for i, b in enumerate(d['brake']) if b > 0.5 and d['kmh'][i] > 20), None)


def stop_distance(c, section, car, weather, rate='60'):
    d = c.get(section, car, weather, rate)
    first = pedal(d) if d else None
    if first is None:
        return None
    far = travelled(d)
    last = next((i for i in range(first, len(far)) if d['kmh'][i] < 0.5), len(far) - 1)
    return far[last] - far[first]


def plots(c, out):
    P = lambda *a, **k: (lambda x, y, w, h: panel(x, y, w, h, *a, **k))
    degrees = lambda name: (lambda d: [math.degrees(v) for v in d[name]])

    def braking(section):
        def past(d):
            far = travelled(d)
            first = pedal(d) or 0
            return [v - far[first] for v in far]
        return c.lines(section, 'kmh', past, ('dry', 'wet'), start=-1)

    def hills():
        out = []
        for car in (0, 7):
            for gear, section in (('first', 'hill1'), ('third', 'hill3')):
                d = c.get(section, car)
                if d:
                    out.append((f'{CARS[car][0]}, {gear}', CARS[car][1], gear == 'third', list(d['t']), list(d['kmh'])))
        return out

    sheet(out / 'straight.svg', [
        P('Standing start', 'Seconds', 'km/h', c.lines('launch', 'kmh'), zero=True),
        P('Engine speed through the gears', 'Seconds', 'rpm', c.lines('launch', 'rpm')),
        P('Emergency stop from 50 km/h', 'Metres after the pedal', 'km/h', braking('stop50'), zero=True),
        P('Emergency stop from 90 km/h', 'Metres after the pedal', 'km/h', braking('stop90'), zero=True),
        P('Nose dive in the stop from 90 km/h', 'Seconds', 'Pitch, degrees', c.lines('stop90', 'pitch')),
        P('Wet cobbles from 50 km/h', 'Metres after the pedal', 'km/h', braking('cobbles'), zero=True)])
    sheet(out / 'corners.svg', [
        P('Slalom, 18 m cones: roll', 'Seconds', 'Roll, degrees', c.lines('slalom', 'roll')),
        P('Slalom: yaw rate', 'Seconds', 'Degrees per second', c.lines('slalom', degrees('yaw_rate'))),
        P('Lift-off in a 55 m bend: yaw rate', 'Seconds', 'Degrees per second', c.lines('liftoff', degrees('yaw_rate'))),
        P('Lift-off: load on the inside rear wheel', 'Seconds', 'Newtons', c.lines('liftoff', 'load3'), zero=True),
        P('Handbrake turn: heading', 'Seconds', 'Degrees', c.lines('handbrake', turned, weathers=('dry', 'wet'))),
        P('Handbrake turn: speed', 'Seconds', 'km/h', c.lines('handbrake', 'kmh', weathers=('dry', 'wet')), zero=True)])
    sheet(out / 'rough.svg', [
        P('Kerb at 30 km/h: front left travel', 'Metres along the yard', 'Metres', c.lines('kerb', 'travel0', 'x', start=90, end=112)),
        P('Kerb at 30 km/h: what the driver feels', 'Metres along the yard', 'Up, m/s²', c.lines('kerb', 'az', 'x', start=90, end=112)),
        P('Potholes: front right travel', 'Metres along the yard', 'Metres', c.lines('kerb', 'travel1', 'x', start=154, end=178)),
        P('Hill restart on 18 %', 'Seconds', 'km/h', hills()),
        P('Run at the hill: speed', 'Metres along the yard', 'km/h', c.lines('climb', 'kmh', 'x'), zero=True),
        P('Hairpin descent: speed', 'Seconds', 'km/h', c.lines('hairpin', 'kmh'), zero=True)])
    rates = []
    for section, title in (('slalom', 'Slalom at three frame rates'), ('handbrake', 'Handbrake turn at three frame rates')):
        lines = []
        # A replay runs on after its tape, so all three end with the shortest.
        runs = [d for d in (c.get(section, 0, 'dry', rate) for rate in ('30', '60', '120')) if d]
        end = min((d['t'][-1] for d in runs), default=0)
        for rate, colour in (('30', '#257de0'), ('60', '#f47230'), ('120', '#00b894')):
            d = c.get(section, 0, 'dry', rate)
            if d:
                n = sum(1 for t in d['t'] if t <= end)
                lines.append((f'{rate} fps', colour, False, list(d['t'][:n]), list(d['y'][:n])))
        rates.append(P(title, 'Seconds', 'Place across the yard, m', lines))
    sheet(out / 'frame-rate.svg', rates)


def table(head, rows):
    line = lambda cells: '| ' + ' | '.join('' if v is None else str(v) for v in cells) + ' |'
    return '\n'.join([line(head), line(['---'] * len(head))] + [line(row) for row in rows])


def place(out, marks):
    """Put generated text between <!-- name --> and <!-- /name --> in the page next to the output folder."""
    page = out.parent / 'handling.md'
    if not page.exists():
        page = out / 'numbers.md'
        page.write_text('\n'.join(f'<!-- {name} -->\n<!-- /{name} -->\n' for name in marks))
    s = page.read_text()
    for name, body in marks.items():
        a, b = f'<!-- {name} -->', f'<!-- /{name} -->'
        s = s[:s.index(a) + len(a)] + '\n' + body.strip() + '\n' + s[s.index(b):]
    page.write_text(s)


def lag(d):
    """Seconds between the wheel and the car's answer: the shift that lines up steering and yaw rate best."""
    step = (d['t'][-1] - d['t'][0]) / (len(d['t']) - 1)
    steer, yaw = d['steer'], d['yaw_rate']
    k = [i for i in range(len(steer)) if d['kmh'][i] > 30]
    best = max(range(int(0.6 / step)), key=lambda n: sum(steer[i] * yaw[i + n] for i in k if i + n < len(yaw)))
    return best * step


def badge(c):
    """What tells the two cars apart with the badge covered. A tenth is about what a driver can feel."""
    rows = []

    def row(name, section, make, unit, digits=1):
        a, b = (c.get(section, car) for car in (0, 7))
        if not a or not b:
            return
        x, y = make(a), make(b)
        if x is None or y is None:
            return
        gap = abs(x - y) / max(1e-9, (abs(x) + abs(y)) / 2)
        rows.append([name, f'{x:.{digits}f} {unit}', f'{y:.{digits}f} {unit}', f'{gap * 100:.0f} %', 'yes' if gap > 0.1 else 'no'])

    def at(column, kmh):
        return lambda d: next((d[column][i] for i in range(len(d['t'])) if d['kmh'][i] >= kmh), None)

    span = lambda column: (lambda d: max(d[column]) - min(d[column]))
    changes = lambda d: sum(1 for i in range(1, len(d['gear'])) if d['gear'][i] > d['gear'][i - 1] > 0)
    row('Engine speed at 60 km/h', 'launch', at('rpm', 60), 'rpm', 0)
    row('Gear changes to 95 km/h', 'launch', changes, '', 0)
    row('Time to 50 km/h', 'launch', at('t', 50), 's')
    row('Roll in the slalom, side to side', 'slalom', span('roll'), 'degrees')
    row('Delay from the wheel to the turn', 'slalom', lag, 's', 3)
    row('Nose dive in the stop from 90 km/h', 'stop90', span('pitch'), 'degrees')
    row('Suspension travel over the kerb, front left', 'kerb', span('travel0'), 'm', 3)
    row('Jolt over the kerb and potholes', 'kerb', lambda d: max(d['az']) - 9.81, 'm/s²')
    row('Pitching over the kerb and potholes', 'kerb', span('pitch'), 'degrees')
    return table(['With the badge covered', CARS[0][0], CARS[7][0], 'Apart', 'Felt'], rows)


def numbers(c, out):
    show = lambda v, d=1: None if v is None else f'{v:.{d}f}'
    pair = lambda a, b: f'{a or "?"} / {b or "?"}'
    stop = lambda s, car, w: show(stop_distance(c, s, car, w))

    def first(section, car, kmh):
        d = c.get(section, car)
        i = next((i for i in range(len(d['t'])) if d['kmh'][i] >= kmh), None) if d else None
        return None if i is None else d['t'][i]

    def span(section, car, column):
        d = c.get(section, car)
        return max(d[column]) - min(d[column]) if d else None

    def circle(car):
        d = c.get('turning', car)
        if not d or max(d['t']) < 12:
            return None
        k = [i for i, t in enumerate(d['t']) if t > max(d['t']) - 9]
        return max(max(d[a][i] for i in k) - min(d[a][i] for i in k) for a in 'xy')

    def spun(car, weather):
        d = c.get('handbrake', car, weather)
        return show(max(abs(v) for v in turned(d)), 0) if d else None

    both = lambda section, metric, car, d=1: pair(show(c.fact(section, metric, car), d), show(c.fact(section, metric, car, 'wet'), d))
    rows = [[name, make(0), make(7)] for name, make in (
        ('0 to 50 km/h, s', lambda car: show(first('launch', car, 50))),
        ('0 to 100 km/h, s', lambda car: show(first('launch', car, 99.9))),
        ('Stop from 50 km/h, m, dry / wet', lambda car: pair(stop('stop50', car, 'dry'), stop('stop50', car, 'wet'))),
        ('Stop from 90 km/h, m, dry / wet', lambda car: pair(stop('stop90', car, 'dry'), stop('stop90', car, 'wet'))),
        ('Stop from 50 km/h on wet cobbles, m', lambda car: stop('cobbles', car, 'dry')),
        ('Slalom, s, dry / wet', lambda car: both('slalom', 'time_s', car)),
        ('Roll through the slalom, degrees side to side', lambda car: show(span('slalom', car, 'roll'))),
        ('Peak side force in the slalom, m/s²', lambda car: show(c.fact('slalom', 'peak_side_ms2', car))),
        ('Dive in the stop from 90 km/h, degrees', lambda car: show(span('stop90', car, 'pitch'))),
        ('Turning circle at the middle of the car, m', lambda car: show(circle(car))),
        ('Kerb at 30 km/h, peak up, m/s²', lambda car: show(c.fact('kerb', 'peak_up_ms2', car))),
        ('Handbrake turn, degrees, dry / wet', lambda car: pair(spun(car, 'dry'), spun(car, 'wet'))),
        ('Hill restart in first, km/h after 11 s', lambda car: show(c.fact('hill1', 'end_kmh', car))),
        ('Hill restart in third, km/h after 11 s', lambda car: show(c.fact('hill3', 'end_kmh', car))),
        ('Hairpin descent, s, dry / wet', lambda car: both('hairpin', 'time_s', car)),
        ('Top speed in the high-speed section, km/h', lambda car: show(c.fact('highspeed', 'top_kmh', car))))]
    marks = {'results': table(['Measure', CARS[0][0], CARS[7][0]], rows), 'badge': badge(c)}

    # The same tape at three frame rates: how far apart do the cars get?
    worst = []
    for section in dict.fromkeys(k[3] for k in c.facts if k[0] == '60'):
        for car in (0, 7):
            a = c.get(section, car)
            gaps = []
            for rate in ('30', '120'):
                b = c.get(section, car, 'dry', rate)
                if a and b:
                    n = min(len(a['t']), len(b['t']))
                    gaps.append(show(max(math.dist((a['x'][i], a['y'][i]), (b['x'][i], b['y'][i])) for i in range(0, n, 12)), 2))
            if gaps:
                worst.append([section, CARS[car][0], show(travelled(a)[-1], 0), *gaps])
    marks['rates'] = table(['Section', 'Car', 'Driven, m', 'Largest gap 30 to 60 fps, m', 'Largest gap 120 to 60 fps, m'], worst)
    keys = []
    for section in ('slalom', 'kerb', 'hairpin', 'highspeed'):
        for car in (0, 7):
            pad, key = c.fact(section, 'time_s', car), c.fact(section, 'time_s', car, 'dry', 'keys/60')
            if pad and key:
                keys.append([section, CARS[car][0], show(pad), show(key), show(c.fact(section, 'peak_drift_deg', car, 'dry', 'keys/60'))])
    marks['keys'] = table(['Section', 'Car', 'Pad, s', 'Keyboard, s', 'Largest slide on the keyboard, degrees'], keys)
    place(out, marks)
    with open(out / 'course.csv', 'w') as f:
        f.write('fps,car,weather,section,metric,value\n')
        for (rate, car, weather, section, metric), value in c.facts.items():
            f.write(f'{rate.replace("keys/60", "60 keyboard")},{CARS[car][0]},{weather},{section},{metric},{value:g}\n')


def main():
    root, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    c = Course(root)
    plots(c, out)
    numbers(c, out)
    print(f'{len(c.facts)} numbers, plots in {out}')


if __name__ == '__main__':
    main()
