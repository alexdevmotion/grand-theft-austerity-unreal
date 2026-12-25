"""Plans both endings of the campaign on the keyboard: every walk is walked, every road is driven.

  python3 Tests/story/campaign.py     writes campaign-city.json and campaign-block.json next to this file

Play one with `Tools/ue game "/Game/Maps/Romania?Start=story" -AusterityPlay=Tests/story/campaign-city.json`. Run it again when the world's
anchors, roads or collision boxes change.
"""
import sys, json, math, os
OUT = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(OUT))
sys.path.insert(0, OUT)
from routes import World
w = World(ROOT); A = w.anchors
# Packages before 25 December 07:15 do not know where the car came to rest: `campaign.py --blind` plans for them and stops on the inner lane.
BLIND = '--blind' in sys.argv
site = {k: (v['x'], v['z']) for k, v in A['sites'].items()}
pt = lambda p: [round(p[0], 1), round(p[1], 1)]
# At sixty the damaged Dacia leaves its lane in the bends of the wet city and hits what stands there.
TOWN = 40
LOT, LANDING, ANICA = (618, 17), *((A['stations'][k]['x'], A['stations'][k]['z']) for k in ('landing', 'neighbour'))

def inward(way, start, end, by=3.6):
    """Moves a drive from the outer lane to the inner one: the car can then go round others without touching the kerb, its trees or its barriers."""
    dense = [way[0]]
    for p in way[1:]:
        q = dense[-1]; n = max(1, int(math.dist(p, q) / 5)) if math.dist(p, q) > 12 else 1
        dense += [(q[0] + (p[0] - q[0]) * k / n, q[1] + (p[1] - q[1]) * k / n) for k in range(1, n + 1)]
    run = [0]
    for q, p in zip(dense, dense[1:]): run.append(run[-1] + math.dist(q, p))
    out = []
    for i, p in enumerate(dense):
        q, n = dense[max(0, i - 1)], dense[min(len(dense) - 1, i + 1)]
        d = math.dist(q, n) or 1; ease = lambda s: max(0, min(1, s / 18)) ** 2 * (3 - 2 * max(0, min(1, s / 18)))
        aside = by * (ease(run[i]) if start else 1) * (ease(run[-1] - run[i]) if end else 1)
        out.append((p[0] + (n[1] - q[1]) / d * aside, p[1] - (n[0] - q[0]) / d * aside))
    return out

class Play:
    def __init__(self, about, limit):
        self.head, self.steps, self.at, self.facing, self.car, self.miss = {'about': about, 'limit': limit}, [], (A['story']['hero']['x'], A['story']['hero']['z']), (0, -1), (A['story']['dacia']['x'], A['story']['dacia']['z']), []
        self.parked, self.first, self.road = False, True, self.car
    def do(self, **step): self.steps.append(step); return self
    def keys(self, *k, hold=None, wait=0.8):
        # A person lets go of W and sees the prompt before pressing anything.
        if self.steps and 'walk' in self.steps[-1] or len(self.steps) > 1 and 'shot' in self.steps[-1] and 'walk' in self.steps[-2]: self.do(wait=1.2)
        self.do(keys=list(k), **({'hold': hold} if hold else {})); return self.do(wait=wait)
    def shot(self, name): return self.do(shot=name)
    def expect(self, within, because, **what): return self.do(expect=what, within=within, because=because)
    def opens(self, panel, because): return self.expect(8, because, panel=panel).do(**{**self.steps.pop(), 'again': {'keys': ['E'], 'every': 2.5}})
    def walk(self, goal, radius=1.6, run=False, floor=0.0, near=None, margin=30):
        # The parked car stands in the way like everything else, with room for not stopping on the mark.
        (x, z), (fx, fz) = self.car, self.facing
        if self.parked and BLIND: w.boxes.append([x + 1.2 * fx, 0, z + 1.2 * fz, 2.3, 1.5, 7.4, math.atan2(fx, fz)])
        way = w.walk(self.at, goal, floor, near=near or radius * 0.8, margin=margin)
        if self.parked and BLIND: w.boxes.pop()
        if way is None: self.miss.append(('walk', self.at, goal)); way = [goal]
        way = way[:-1] + [goal]
        seconds = round(25 + sum(math.dist(p, q) for p, q in zip([self.at] + way, way)))
        self.at = goal
        base = site['brief']; stops = [pt(p) for p in way[:-1]]
        return self.do(walk={**({'path': stops} if stops else {}), 'to': 'sites.brief', 'dx': round(goal[0] - base[0], 1), 'dz': round(goal[1] - base[1], 1), 'radius': radius}, seconds=seconds, **({'run': True} if run else {}))
    def drive(self, goals, speed=50, tail=(), seconds=None):
        way, a, heading = [], self.road, self.facing
        for g in goals:
            leg = w.drive(a, g, heading)
            if leg is None: self.miss.append(('drive', a, g)); continue
            way += leg if not way else leg[1:]
            a, heading = way[-1], (way[-1][0] - way[-2][0], way[-1][1] - way[-2][1])
        self.road = way[-1]
        way = inward(way, not BLIND or self.first, not BLIND or tail) + list(tail)
        self.first = False
        out = [way[0]]
        for i, p in enumerate(way[1:-1], 1):           # straight runs need no points in between
            q, n = out[-1], way[i + 1]
            bend = abs(math.remainder(math.atan2(p[1] - q[1], p[0] - q[0]) - math.atan2(n[1] - p[1], n[0] - p[0]), 2 * math.pi))
            if bend > 0.02 or math.dist(p, q) > 60: out.append(p)
        out.append(way[-1])
        self.car = self.at = way[-1]
        n = math.hypot(way[-1][0] - way[-2][0], way[-1][1] - way[-2][1]); self.facing = ((way[-1][0] - way[-2][0]) / n, (way[-1][1] - way[-2][1]) / n)
        # The driver lets go five metres before the end of its path and rolls on for two or three.
        if not tail: out[-1] = (out[-1][0] + self.facing[0] * 2.5, out[-1][1] + self.facing[1] * 2.5)
        return self.do(drive={'path': [pt(p) for p in out], 'speed': speed, 'patience': 60, **({} if tail else {'halt': True})}, **({'seconds': seconds} if seconds else {}))
    def enter(self): 
        # Beside the nearer front door, so that a metre more or less along the kerb does not matter.
        (x, z), (fx, fz) = self.car, self.facing
        if BLIND: self.walk(min(((x + d * fz, z - d * fx) for d in (2.1, -2.1)), key=lambda q: math.dist(q, self.at)), 1.0, near=0.7, run=True)
        else:
            # To the driver's side first, behind the door: the way round the parked car otherwise ends at its nose, where nobody can get in.
            w.boxes.append([x, 0, z, 2.3, 1.5, 5.4, math.atan2(fx, fz)])
            self.walk((x + 2.3 * fz - 1.0 * fx, z - 2.3 * fx - 1.0 * fz), 0.8, near=0.6, run=True); w.boxes.pop()
            self.walk(self.car, 0.9, near=2.6); self.steps[-1]['walk'] = {**({'path': self.steps[-1]['walk']['path']} if 'path' in self.steps[-1]['walk'] else {}), 'to': 'car', 'radius': 0.9}
        self.keys('F'); self.expect(40, 'Ilie gets in', vehicle=True).steps[-1]['again'] = {'keys': ['F'], 'every': 6}; self.parked = False; return self.do(wait=1)
    def leave(self): 
        self.do(wait=1.5).keys('F'); self.expect(20, 'Ilie gets out', vehicle=False).steps[-1]['again'] = {'keys': ['F'], 'every': 6}
        # Out on the driver's side.
        self.at, self.parked = (self.car[0] + 2.1 * self.facing[1], self.car[1] - 2.1 * self.facing[0]), True
        return self.do(wait=0.6)

def campaign(block):
    p = Play('The whole campaign on the keyboard, ' + ('Scara B gets the water' if block else 'all of Bucharest gets the water') + ': every walk is walked and every road is driven.', 1800)
    p.expect(30, 'the story starts at the bill', objective='brief').do(wait=1).shot('01-start')
    p.walk(site['brief'], 2.2).keys('E').opens('bill', 'Mara hands over the bill').do(wait=1).shot('02-bill')
    p.keys('One').expect(4, 'the bill sends Ilie to the meter', objective='meter')
    p.at = (-287.6, 227.2); p.walk(site['meter'], 2.0).shot('03-meter').keys('E', hold=1.5)
    p.expect(6, 'the seal breaks and the meter comes loose', objective='load').shot('04-load')
    p.at = (-287.4, 218); p.walk((p.car[0] + 2.3, p.car[1] + 0.8), 0.7).keys('E').expect(14, 'the meter is in the car', objective='escape')
    p.expect(12, 'Ilie is at the wheel', vehicle=True).do(wait=1.5).shot('05-wheel')
    p.drive([site['alex']], 50).expect(5, '180 m from the Ministry the escape is over', objective='alex').shot('06-victoriei')
    p.leave().walk(site['alex'], 1.8, run=True).shot('07-alex').keys('E').opens('meter_register', 'the register opens').do(wait=1).shot('08-register')
    p.keys('One').expect(2, 'the kitchen is the wrong serial', panel='meter_register', objective='alex').do(wait=1).keys('Two')
    p.expect(5, 'the pool is on the register', objective='nicu').enter()
    p.drive([site['nicu']], TOWN).leave().walk(site['nicu'], 1.8, run=True).shot('09-nicu').keys('E')
    p.expect(6, 'Nicu has the invoice', objective='evade').shot('10-evade').enter()
    p.drive([(200, 100), (200, 300), LOT, (400, 200), LOT], 75).shot('11-away')
    p.expect(60, 'the Milicia loses the car', objective='petition')
    p.leave().walk((LANDING[0] + 1, LANDING[1]), 1.5, run=True).walk(ANICA, 1.4).shot('12-pipe').keys('E').opens('pipes', 'the pipe console opens').do(wait=1).shot('13-pipes')
    for k in 'AD' 'DDA' 'AADA': p.keys(k, wait=0.7)
    p.expect(6, 'three floors have signed', objective='tower').shot('14-signed').enter()
    p.drive([site['tower']], TOWN).leave().walk(site['tower'], 1.8, run=True).shot('15-tower').keys('E').opens('tuner', 'the monitor opens').do(wait=1).shot('16-tuner')
    for i in range(70): p.do(keys=['SpaceBar']).do(wait=0.31)
    p.expect(5, 'all three feeds are locked', objective='hold').shot('17-on-air')
    # Nobody stands still at four stars. The signal holds within 55 m.
    for k in (3, 4, 5, 6, 7, 6, 5, 4, 3): p.walk((site['tower'][0] + 24 * math.cos(k * math.pi / 4), site['tower'][1] + 24 * math.sin(k * math.pi / 4)), 2.5, run=True)
    p.expect(60, 'twenty-five seconds on air', objective='gate').shot('18-gate')
    # Off the southbound lanes, seventy degrees of turn at walking pace, then the last twelve metres straight at the shutter with full throttle.
    # A quick turn slides past it on the wet road.
    p.enter()
    if block: p.drive([(-294.4, 232)], TOWN)
    else:
        a = math.radians(70); arc = lambda t: (-305.6 + 12.6 * (1 - math.cos(t)), 208.3 + 12.6 * math.sin(t))
        p.drive([(-305.6, 160)], TOWN, tail=[(-305.6, 178), (-305.6, 190), (-305.6, 203)])
        # The car runs two metres wide of the plan, which is why this one ends two metres north of the shutter.
        p.do(drive={'path': [pt(q) for q in [(-305.6, 203), *(arc(a * i / 8) for i in range(9)), (-291, 222.4)]], 'speed': 21, 'patience': 30})
        p.do(drive={'path': [pt(q) for q in [arc(a * 0.75), arc(a), (-286.6, 224), (-277.2, 227.4)]], 'speed': 60, 'patience': 20})
        p.car = p.at = p.road = (-278, 226); p.facing = (1, 0)
    if block: p.leave().walk((-286.6, 226), 1.8).shot('19-seal').keys('E', hold=1.5)
    p.expect(5, 'the seal is off the Ministry', objective='lift').shot('20-open')
    if not block: p.leave()
    p.walk(site['lift'], 1.8).shot('21-lift').keys('E').expect(14, 'he is upstairs', objective='desk').do(wait=1.5).shot('22-dispatch')
    p.at = site['down']; p.walk(site['desk'], 1.6, floor=5.1).keys('E').opens('valves', 'the valves').do(wait=1).shot('23-valves')
    p.keys('Two' if block else 'One').expect(6, 'the water is on', objective='free').expect(30, 'the annual accounts arrive', panel='accounting').do(wait=1).shot('24-accounts')
    p.keys('One').expect(4, 'the notice is put away', panel='')
    p.walk(site['down'], 1.6, floor=5.1).keys('E').do(wait=2).shot('25-street')
    p.at = site['lift']
    p.enter()
    # Out of the lobby backwards, to the middle of the road.
    if not block: p.keys('S', hold=5.2, wait=0).keys('SpaceBar', hold=0.8, wait=0.2).shot('25-back-out'); p.car = p.road = (-294.4, 230); p.facing = (0, -1)
    p.drive([LOT], TOWN).do(wait=2).shot('26-home').leave()
    # Four and a half quiet seconds, then the third floor. The first floor answers seven seconds later at the latest, on the way to the door.
    p.do(wait=3.9).shot('27-water')
    door = (LANDING[0] + 2.2, LANDING[1]); part = 9 / math.dist(p.at, door)
    p.walk((p.at[0] + (door[0] - p.at[0]) * part, p.at[1] + (door[1] - p.at[1]) * part), 1.2)
    p.expect(12, 'the last shout has been heard and the end is on disk', saved={'slot': 'campaign', 'section': 'campaign', 'field': 'coda', 'equals': True}).shot('28-shut')
    p.walk(door, 1.2).do(wait=2).shot('29-end')
    return p

for block in (False, True):
    p = campaign(block); name = ('blind-' if BLIND else 'campaign-') + ('block' if block else 'city')
    print(name, len(p.steps), 'steps', p.miss)
    lines = ',\n  '.join(json.dumps(s, ensure_ascii=False) for s in p.steps)
    open(os.path.join('/tmp' if BLIND else OUT, name + '.json'), 'w').write('{\n "about": %s,\n "limit": %d,\n "strict": true,\n "steps": [\n  %s\n ]\n}\n' % (json.dumps(p.head['about'], ensure_ascii=False), p.head['limit'], lines))
