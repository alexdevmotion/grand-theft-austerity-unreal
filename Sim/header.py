#!/usr/bin/env python3
"""Write austerity_sim.h and zero.blood from abi.blood and exports.blood.

usage: header.py HEADER ZERO            write both
       header.py --check HEADER ZERO GENERATED
           fail if either file is stale, or if the header's layouts and functions differ
           from the ones the compiler generated (blood build --emit-header)
"""
import re, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CTYPE = {'u8': 'uint8_t', 'i32': 'int32_t', 'u32': 'uint32_t', 'u64': 'uint64_t', 'i64': 'int64_t', 'f64': 'double'}

INTRO = '''/* Gameplay rules of Grand Theft Austerity, written in Blood behind a C ABI.
 *
 * Generated from Sim/abi.blood and Sim/exports.blood by Tools/build-sim.sh. Do not edit.
 * v1 is frozen: existing structs, fields, constants and functions keep their meaning.
 * New ones are appended and raise AUS_ABI_MINOR.
 *
 * Contract
 * - The caller owns every struct. Nothing keeps a pointer after a call returns.
 * - There are no globals. The same state, input and dt always give the same result, so
 *   different cars can step on different threads. Never share one state between threads.
 * - Call aus_*_init on a struct before its first use. It fills in size and version.
 * - Step at the fixed rates below, whatever the frame rate. Keep an accumulator in the
 *   caller and run as many steps as fit. One step is 1.0 / AUS_VEHICLE_HZ or
 *   1.0 / AUS_RULES_HZ. Key edges go into the first of the steps only.
 * - Step functions do not allocate, lock, log or read a clock.
 * - Units are SI with radians, unless a comment says otherwise. Positions over the ground
 *   are metres in any consistent axes. Vehicle frames are x forward, y right, z up:
 *   Unreal's vehicle frame divided by 100. 1 N is 100 kg cm/s2.
 *
 * Results
 * - Functions that return int32_t give AUS_OK (1) or an error. Test for == AUS_OK, not for
 *   zero: 0 means the call trapped inside Blood (a bug, NULL, or overlapping pointers).
 *   Nothing was written. aus_rt_last_trap_code() and aus_rt_last_trap_msg() on the same
 *   thread say why, until the next call. The library stays usable.
 * - Functions that return double give 0 on a trap.
 *
 * Link with Source/ThirdParty/AusteritySim/lib/libausterity_sim.a. It needs macOS 15.
 */
'''


def parse():
    items, doc = [], []
    for name in ('abi.blood', 'exports.blood'):
        text = (HERE / name).read_text()
        lines = text.split('\n')
        i = 0
        while i < len(lines):
            s = lines[i].strip()
            if s.startswith('//# '):
                items.append(('section', s[4:], None))
                doc = []
            elif s.startswith('///'):
                doc.append(s[3:].strip())
            elif m := re.match(r'pub const (AUS_\w+): (\w+) = (.+)$', s):
                items.append(('const', (m[1], m[2], m[3]), doc))
                doc = []
            elif m := re.match(r'pub struct (Aus\w+) \{$', s):
                fields, fdoc = [], []
                i += 1
                while (s := lines[i].strip()) != '}':
                    if s.startswith('///'):
                        fdoc.append(s[3:].strip())
                    elif s:
                        f = re.match(r'pub (\w+): (?:\[(\w+); (\d+)\]|(\w+))$', s)
                        if not f:
                            sys.exit(f'{name}:{i + 1}: cannot read field: {s}')
                        fields.append((f[1], f[2] or f[4], f[3] and int(f[3]), fdoc))
                        fdoc = []
                    i += 1
                items.append(('struct', (m[1], fields), doc))
                doc = []
            elif m := re.match(r'@export\("(\w+)"\) pub fn (\w+)\(', s):
                sig = s
                while not re.search(r'\) -> (\w+) (?:\{|needs)', sig):
                    i += 1
                    sig += ' ' + lines[i].strip()
                body = re.search(r'pub fn \w+\((.*?)\) -> (\w+) (?:\{|needs)', sig)
                args = []
                for a in filter(None, (x.strip() for x in body[1].split(','))):
                    f = re.match(r'(mut )?(\w+): (\[?)(\w+)\]?$', a)
                    if not f:
                        sys.exit(f'{name}:{i + 1}: cannot read parameter: {a}')
                    args.append((f[2], f[4], bool(f[1]), bool(f[3])))
                items.append(('fn', (m[1], args, body[2]), doc))
                doc = []
            elif not s.startswith('@repr'):
                doc = []
            i += 1
    return items


def comment(doc, indent=''):
    if not doc:
        return ''
    if len(doc) == 1:
        return f'{indent}/* {doc[0]} */\n'
    return f'{indent}/* ' + f'\n{indent} * '.join(doc) + ' */\n'


def prototype(fn):
    name, args, ret = fn
    out = []
    for arg, kind, mut, is_slice in args:
        c = CTYPE.get(kind, kind)
        if is_slice:
            out += [f'{"" if mut else "const "}{c} *{arg}', f'size_t {arg}_len']
        elif kind in CTYPE and not mut:
            out.append(f'{c} {arg}')
        else:
            out.append(f'{"" if mut else "const "}{c} *{arg}')
    return f'{CTYPE[ret]} {name}({", ".join(out) or "void"});'


def layout(structs):
    sizes = {'u8': (1, 1), 'i32': (4, 4), 'u32': (4, 4), 'u64': (8, 8), 'i64': (8, 8), 'f64': (8, 8)}
    for name, fields in structs:
        at, align = 0, 1
        for _, kind, count, _ in fields:
            size, a = sizes[kind]
            if at % a:
                sys.exit(f'{name} has hidden padding. Add a reserved field.')
            at += size * (count or 1)
            align = max(align, a)
        if at % align:
            sys.exit(f'{name} has hidden padding at its end. Add a reserved field.')
        sizes[name] = (at, align)
    return sizes


def header(items):
    structs = [x for k, x, _ in items if k == 'struct']
    sizes = layout(structs)
    out = [INTRO, '#ifndef AUSTERITY_SIM_H\n#define AUSTERITY_SIM_H\n\n#include <stddef.h>\n#include <stdint.h>\n\n'
           '#ifdef __cplusplus\nextern "C" {\n#define AUS_CHECK(x, m) static_assert(x, m)\n#else\n'
           '#define AUS_CHECK(x, m) _Static_assert(x, m)\n#endif\n']
    before = None
    for kind, x, doc in items:
        if kind == 'section':
            out.append(f'\n/* ---- {x} ---- */\n\n')
        elif kind == 'const':
            name, t, value = x
            value += {'u32': 'u', 'i32': '', 'f64': ''}[t]
            if value.startswith('-'):
                value = f'({value})'
            gap = '' if before != 'struct' else '\n'
            out.append(f'{gap}{comment(doc)}#define {name} {value}\n')
        elif kind == 'struct':
            name, fields = x
            out.append(f'\n{comment(doc)}typedef struct {name} {{\n')
            for f, t, count, fdoc in fields:
                out.append(f'{comment(fdoc, "    ")}    {CTYPE.get(t, t)} {f}{f"[{count}]" if count else ""};\n')
            out.append(f'}} {name};\nAUS_CHECK(sizeof({name}) == {sizes[name][0]}, "{name} layout");\n')
        else:
            out.append(f'{comment(doc)}{prototype(x)}\n')
        before = kind
    out.append('\n/* ---- Blood runtime ---- */\n\n'
               '/* Why the last aus_* call on this thread returned AUS_TRAPPED. 0 if it did not trap. */\n'
               'int32_t aus_rt_last_trap_code(void);\nconst char *aus_rt_last_trap_msg(void);\n'
               '/* Only for threads that call aus_fleet_load, the one function that allocates: leave\n'
               ' * returns the thread\'s arena before the thread ends. */\n'
               'int32_t aus_rt_thread_enter(void);\nvoid aus_rt_thread_leave(void);\n'
               '\n#undef AUS_CHECK\n#ifdef __cplusplus\n}\n#endif\n#endif\n')
    return re.sub(r'\n{3,}', '\n\n', ''.join(out))


def zero(items):
    out = ['// Generated by header.py from abi.blood. Do not edit.\nnamespace austerity_sim\n']
    literal = {'f64': '0.0'}
    for kind, x, _ in items:
        if kind != 'struct':
            continue
        name, fields = x
        out.append(f'\npub fn {name}.zero() -> {name} {{\n    {name} {{\n')
        for f, t, count, _ in fields:
            v = f'{t}.zero()' if t.startswith('Aus') else literal.get(t, '0')
            if f == 'size' and fields[1][0] == 'version':
                v = f'std.mem.size_of<{name}>().to_u32()'
            elif f == 'version':
                v = 'AUS_ABI_VERSION'
            out.append(f'        {f}: {f"[{v}; {count}]" if count else v}\n')
        out.append('    }\n}\n')
    return ''.join(out)


def shape(text):
    """Struct bodies and prototypes, without comments, prefixes, or argument names."""
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S).replace('austerity_sim_Aus', 'Aus')
    found = {}
    for body, name in re.findall(r'typedef struct \w+ \{(.*?)\} (\w+);', text, re.S):
        found[name] = re.sub(r'\s+', ' ', body).strip()
    text = re.sub(r'typedef struct \w+ \{.*?\} \w+;', '', text, flags=re.S)
    for ret, name, args in re.findall(r'(?:extern )?(\w+) (aus_(?!rt_)\w+)\((.*?)\);', text, re.S):
        types = [re.sub(r'\w+$', '', a.strip()).strip() for a in args.split(',')]
        found[name] = f'{ret} ' + ','.join(types)
    return found


def main():
    items = parse()
    check = sys.argv[1] == '--check'
    paths = [Path(p) for p in sys.argv[1 + check:]]
    for path, text in ((paths[0], header(items)), (paths[1], zero(items))):
        if check and path.read_text() != text:
            sys.exit(f'{path.name} is stale. Run Tools/build-sim.sh --update and review the diff.')
        if not check:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
    if check:
        ours, theirs = shape(paths[0].read_text()), shape(paths[2].read_text())
        used = set(re.findall(r'Aus\w+', ' '.join(theirs.values()))) | set(theirs)
        for name in sorted(used | {n for n in ours if n.startswith('aus_')}):
            if ours.get(name) != theirs.get(name):
                sys.exit(f'{name} differs from the compiled library:\n  header:  {ours.get(name)}\n  library: {theirs.get(name)}')
        print(f'header matches the library: {len(used)} structs and functions')


main()
