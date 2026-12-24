#!/usr/bin/env python3
"""Describe this Mac, or sample what else is running during a measurement.

machine.py describe OUT.json          one description: model, power, display, lock state
machine.py sample OUT.csv [seconds]   a row every few seconds until killed
"""
import json, plistlib, re, subprocess, sys, time

DEFENDER = re.compile(r'wdav|mdatp|Microsoft Defender|telemetryd|epsext|netext', re.I)
BUILDERS = re.compile(r'clang|ld$|dotnet|UnrealBuild|ShaderCompile|UnrealEditor|UbaAgent|MTLCompiler|metal|Blender|blender|cook|node|ffmpeg|swift|blood', re.I)


def out(*cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors='replace').stdout


def locked():
    """True, False or None when the session does not say."""
    data = subprocess.run(['ioreg', '-n', 'Root', '-d1', '-a'], capture_output=True).stdout
    try:
        for user in plistlib.loads(data).get('IOConsoleUsers', []):
            return bool(user.get('CGSSessionScreenIsLocked', False))
    except Exception:
        pass
    return None


def low_power():
    # "powermode" 1 is Low Power, 2 is High Power, 0 is Automatic.
    found = dict(re.findall(r'^\s*(powermode|lowpowermode)\s+(\d)', out('pmset', '-g'), re.M))
    mode = found.get('powermode', found.get('lowpowermode'))
    return {None: 'unknown', '0': 'automatic', '1': 'low power', '2': 'high power'}.get(mode, mode)


def describe():
    battery = out('pmset', '-g', 'batt')
    display = out('system_profiler', 'SPDisplaysDataType')
    find = lambda pattern, text: (re.search(pattern, text) or [None, None])[1]
    return {
        'model': out('sysctl', '-n', 'hw.model').strip(),
        'chip': out('sysctl', '-n', 'machdep.cpu.brand_string').strip(),
        'cores': int(out('sysctl', '-n', 'hw.ncpu') or 0),
        'gpu_cores': find(r'Total Number of Cores: (\d+)', display),
        'memory_gb': int(out('sysctl', '-n', 'hw.memsize') or 0) >> 30,
        'macos': out('sw_vers', '-productVersion').strip(),
        'display': find(r'Display Type: (.+)', display),
        'resolution': find(r'Resolution: (.+)', display),
        'power': 'mains' if 'AC Power' in battery else 'battery',
        'battery': find(r'(\d+%)', battery),
        'power_mode': low_power(),
        'thermal': ' '.join(out('pmset', '-g', 'therm').split())[:200],
        'locked': locked(),
        'when': time.strftime('%Y-%m-%d %H:%M'),
    }


def sample(path, every):
    with open(path, 'w') as file:
        file.write('time,load,defender_cpu,build_cpu,other_cpu,memory_free_percent,swap_mb,busiest\n')
        while True:
            # The second pass is the real reading. The first counts since boot.
            text = out('top', '-l', '2', '-s', '1', '-n', '80', '-o', 'cpu', '-stats', 'cpu,command').split('Processes:')[-1]
            defender = build = other = 0.0
            top = ('', 0.0)
            for line in text.splitlines():
                match = re.match(r'\s*(\d+\.\d+)\s+(.+?)\s*$', line)
                if not match:
                    continue
                cpu, name = float(match[1]), match[2]
                if name.startswith(('Austerity', 'top', 'kernel_task')):
                    continue
                if DEFENDER.search(name): defender += cpu
                elif BUILDERS.search(name): build += cpu
                else: other += cpu
                if cpu > top[1]: top = (name, cpu)
            load = out('sysctl', '-n', 'vm.loadavg').split()[1]
            free = (re.search(r'free percentage: (\d+)', out('memory_pressure', '-Q')) or [0, 0])[1]
            swap = (re.search(r'used = ([\d.]+)M', out('sysctl', '-n', 'vm.swapusage')) or [0, 0])[1]
            file.write(f'{time.strftime("%H:%M:%S")},{load},{defender:.0f},{build:.0f},{other:.0f},{free},{swap},{top[0].replace(",", " ")} {top[1]:.0f}%\n')
            file.flush()
            time.sleep(every)


if __name__ == '__main__':
    if sys.argv[1] == 'describe':
        json.dump(describe(), open(sys.argv[2], 'w'), indent=1)
    elif sys.argv[1] == 'locked':
        sys.exit(0 if locked() else 1)
    else:
        sample(sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 4)
