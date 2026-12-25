#!/usr/bin/env python3
"""play_campaign.py APP SCRIPT OUT : play a keyed campaign (campaign.py) in a packaged game. A leg that fails is photographed; the campaign then goes on
from its last checkpoint, a failed drive with only its last 45 m. report.txt says which legs were driven and which were skipped."""
import json, math, os, re, shutil, subprocess, sys, time
APP, SRC, OUT = sys.argv[1:4]
UNTIL = next((a[8:] for a in sys.argv if a.startswith('--until=')), '')
data = json.load(open(SRC)); steps = data['steps']; B = (-286, 226)
drives = [i for i, s in enumerate(steps) if 'drive' in s]
marks = [(i, s['expect']['objective']) for i, s in enumerate(steps) if 'objective' in s.get('expect', {}) and 'panel' not in s['expect']]
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT)
report = []; say = lambda t: (report.append(t), print(time.strftime('%H:%M:%S'), t, flush=True), open(OUT + '/report.txt', 'a').write(time.strftime('%H:%M:%S ') + t + '\n'))

def jump(a, b):
    n = math.dist(a, b) or 1; fx, fz = (b[0] - a[0]) / n, (b[1] - a[1]) / n
    t = {'teleport': {'anchor': 'sites.brief', 'dx': round(a[0] - B[0], 2), 'dz': round(a[1] - B[1], 2), 'yaw': round(math.atan2(-fx, -fz), 4)}}
    return [t, {'wait': 4}, dict(t), {'wait': 1.5}]

def end_of(i, metres=45):
    p = steps[i]['drive']['path']; tail = [p[-1]]; far = 0
    for a in reversed(p[:-1]):
        q = tail[0]; d = math.dist(a, q)
        if far + d >= metres:
            t = (metres - far) / d; tail.insert(0, [q[0] + (a[0] - q[0]) * t, q[1] + (a[1] - q[1]) * t]); break
        tail.insert(0, a); far += d
    s = json.loads(json.dumps(steps[i])); s['drive']['path'] = [[round(x, 1), round(z, 1)] for x, z in tail]; s['drive']['speed'] = min(45, s['drive']['speed'])
    return jump(tail[0], tail[1]) + [s]

def stage_of(folder):
    try: return json.loads(open(folder + '/campaign.save', 'rb').read().split(b'\n', 1)[1])['sections']['campaign']['rules']['stage'].lower()
    except Exception: return None  # not there, or being written

def play(run, first, skipped, seed, calm):
    """Returns (index of the failed step or None, reason, last objective index passed)."""
    out = f'{OUT}/{run}'; os.makedirs(out)
    list_, origin = [], []
    def add(s, i): list_.append(s); origin.append(i)
    if first:
        add({'wait': 3}, first)
        if first <= calm: add({'stars': 0}, first); add({'wait': 3}, first)
        # Two chapters begin while the car is still moving. Then it starts where the drive would have ended.
        stage = dict(marks).get(first - 1)
        if stage in ('alex', 'petition'):
            before = max(d for d in drives if d < first); p = steps[before]['drive']['path']
            n = math.dist(p[-2], p[-1]); q = [p[-1][k] - (p[-1][k] - p[-2][k]) / n * 2.5 for k in (0, 1)]
            for s in jump(q, p[-1]): add(s, first)
            say(f'  {run}: the car is brought to the end of the drive before "{stage}"')
    for i in range(first, len(steps)):
        if i <= calm and steps[i].get('keys') == ['F']: add({'stars': 0}, i)
        if SEAT and steps[i].get('expect', {}).get('vehicle') is True: add({'take': 0}, i); add({'wait': 1}, i)
        # Drives that follow each other are one drive at several speeds.
        for s in (end_of(i) if i in skipped and 'drive' not in steps[i - 1] else [steps[i]]): add(s, i)
        if 'drive' in steps[i] and 'drive' not in steps[i + 1]:
            # Going round in circles is not driving: every drive has its time, and has to end where it should.
            p = steps[i]['drive']['path']; list_[-1] = {**list_[-1], 'seconds': 60 + round(sum(math.dist(a, b) for a, b in zip(p, p[1:])) / 5)}
            add({'shot': f'arrive-{i}'}, i); add({'expect': {'near': {'x': p[-1][0], 'z': p[-1][1], 'radius': 15}}, 'within': 1, 'because': 'the car is where the drive ends'}, i)
    json.dump({'about': data['about'], 'limit': data['limit'], 'steps': list_}, open(out + '/script.json', 'w'), ensure_ascii=False)
    log = out + '/unreal.log'
    game = subprocess.Popen([APP + '/Contents/MacOS/Austerity', f"/Game/Maps/Romania?Start={'continue' if first else 'story'}", '-NSAppSleepDisabled', 'YES', '-unattended', '-nosplash', '-RenderOffscreen',
        '-windowed', '-ForceRes', '-ResX=1280', '-ResY=720', '-NoSound', f'-AusterityPlay={out}/script.json', f'-AusterityOut={out}', f'-abslog={log}', '-stdout', '-FullStdOutLogOutput'],
        stdout=open(out + '/game.log', 'w'), stderr=subprocess.STDOUT)
    seeded, seen, failed, passed, late, began, last = not seed, 0, None, first - 1, None, time.time(), ''
    while game.poll() is None:
        time.sleep(0.05 if not seeded else 0.4)
        text = open(log, errors='replace').read() if os.path.exists(log) else ''
        if not seeded and 'LoadMap: /Game/Maps/Romania' in text:
            # A scripted run empties its save folder when the engine starts. The campaign is read when the city has loaded.
            os.makedirs(out + '/ScriptProgress', exist_ok=True)
            for f in os.listdir(seed): shutil.copy(f'{seed}/{f}', out + '/ScriptProgress')
            seeded = True
        lines = [l for l in text.splitlines() if '[harness]' in l]
        for l in lines[seen:]:
            m = re.search(r'FAILED step (\d+): (.*)', l)
            at = origin[min(int(m[1]), len(origin) - 1)] if m else 0
            # The walk to the driver's side is only a help. The next steps say whether he gets in.
            if m and steps[min(at + 1, len(steps) - 1)].get('walk', {}).get('to') == 'car': say(f'  {run}: did not reach the driver\'s side, tries from there ({m[2]})'); m = None
            if m and failed is None: failed = (at, m[2]); late = time.time() + 6
            if 'the game says: Detained' in l and last in ('Ilie gets in', 'Ilie is at the wheel') and failed is None:
                failed = (min(d for d in drives if d > passed), 'arrested on the way'); late = time.time() + 4
            m = re.search(r'ok: (.*)', l)
            if m: last = m[1].strip()
            if m and failed is None:
                for i, _ in marks:
                    if i > passed and steps[i].get('because') == m[1].strip(): passed = i; break
        seen = len(lines)
        # The first checkpoint of every stage is kept. After an arrest the game writes a new one, wherever that was.
        name = dict(marks).get(passed); kept = f'{OUT}/stage-{passed}'
        if name and passed >= first and not os.path.exists(kept) and stage_of(out + '/ScriptProgress') == name: shutil.copytree(out + '/ScriptProgress', kept)
        if UNTIL and time.strftime('%H:%M') >= UNTIL and failed is None: failed = (None, 'paused'); late = 0.1
        if late and time.time() > late or time.time() - began > data['limit'] + 200: 
            game.terminate()
            try: game.wait(30)
            except subprocess.TimeoutExpired: game.kill(); game.wait()
    text = open(log, errors='replace').read() if os.path.exists(log) else ''
    if failed is None and '[harness] PASSED' not in text: failed = (None, 'the game ended before the script')
    return failed, passed, out

# "--until=07:48" hands the place back at that time; the campaign goes on later from the seed and the step in the report.
# The stars are cleared up to the step "calm".
first, skipped, seed, tried, run, calm = 0, set(), None, {}, 1, -1
# A fourth argument is the save folder of an earlier attempt, a fifth its stage or the number of the step to go on with. "--short" plays only the last 45 m of every drive,
# "--calm" clears the stars whenever he gets in or out.
rest = [a for a in sys.argv[4:] if not a.startswith('--')]
if '--short' in sys.argv: skipped = set(drives)
if '--calm' in sys.argv: calm = len(steps)
SEAT = '--seat' in sys.argv  # Only for a run that starts far from the car: he is put into the Dacia whenever he should get in.
if len(rest) == 2: seed, first = rest[0], int(rest[1]) if rest[1].isdigit() else next(i for i, name in marks if name == rest[1]) + 1
cleared = ["from the start"] if '--calm' in sys.argv else []
while run < 16:
    if UNTIL and time.strftime('%H:%M') >= UNTIL: say(f'paused. Go on with {seed} {first}'); failed, step = (None, 'paused'), None; break
    say(f'run {run} from step {first}' + (f' ("{dict(marks).get(first - 1)}")' if first else ''))
    failed, passed, out = play(run, first, skipped, seed, calm)
    if failed is None: say('reached the end'); break
    step, why = failed
    say(f'  failed at step {step}: {why}' + (f' | {json.dumps(steps[step], ensure_ascii=False)[:160]}' if step is not None else ''))
    log = out + '/unreal.log'
    where = [re.sub(r'.*Story: at ', '', l) for l in open(log, errors='replace') if 'Story: at ' in l] if os.path.exists(log) else []
    if where: open(f'{OUT}/positions-{run}.txt', 'w').writelines(where[-44:])
    if why == 'paused':
        seed = f'{OUT}/seed-{run}'; shutil.copytree(out + '/ScriptProgress', seed); say(f'paused. Go on with {seed} {passed + 1}'); break
    if step is None or passed < 0 or passed < first - 1 and run > 1: break
    tried[step] = tried.get(step, 0) + 1
    goal = next((i for i, _ in marks if i > step), len(steps))
    if step in drives and (why != 'arrested on the way' or tried[step] > 2): skipped.add(step)
    elif tried[step] > 2: say('  failed three times, stops here'); break
    elif (tried[step] > 1 or step in drives) and calm < goal: calm = goal; cleared.append(step); say(f'  from here to step {goal} the stars are cleared whenever he gets in or out')
    kept = f'{OUT}/stage-{passed}'
    if os.path.exists(kept): seed = kept
    elif not seed or passed >= first: seed = f'{OUT}/seed-{run}'; shutil.copytree(out + '/ScriptProgress', seed)
    first = passed + 1; run += 1
total = sum(sum(math.dist(a, b) for a, b in zip(steps[i]['drive']['path'], steps[i]['drive']['path'][1:])) for i in drives)
for i in drives:
    p = steps[i]['drive']['path']; say(f"drive {i} from {p[0]} to {p[-1]}: " + ('skipped but for its last 45 m' if i in skipped else 'by keys' if failed is None or (step is not None and i < step) else 'not reached'))
say('PASSED by keys, whole' if failed is None and not skipped and not cleared and run == 1 else 'NOT passed whole' + (f'. Stars cleared at: {cleared}' if cleared else ''))
