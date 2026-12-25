#!/usr/bin/env python3
"""Fail if a tracked file holds sound that may not be published as a file. Needs only Git and Python.

    Tools/audio/check-public.py            check
    Tools/audio/check-public.py --record   after a new local import: note the digests of the withheld originals

Every tracked recording must belong to a cue in Data/audio/cues.json whose origin is on the list below, and so must
every recording inside a composite and inside the vehicle bank.
"""
import hashlib
import json
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
ALLOWED = {
    'cc0': 'CC0 recordings and instruments',
    'synthesis': 'synthesis',
    'piper': 'voices from a CC0 Piper model',
    'gemini': 'Gemini speech',
}
SOUND = {'.wav', '.mp3', '.ogg', '.oga', '.opus', '.flac', '.m4a', '.aac', '.aif', '.aiff', '.bnk', '.bink', '.bik', '.mp4', '.mov', '.webm', '.mkv'}
bad = []


def pcm(path):
    data = path.read_bytes()
    at = 12
    while at < len(data):
        tag, size = data[at:at + 4], struct.unpack_from('<I', data, at + 4)[0]
        if tag == b'data':
            return data[at + 8:at + 8 + size]
        at += 8 + size + (size & 1)
    return b''


def record():
    """Write the digests of every recording in Local/, so that the check works without having them."""
    cues = json.loads((ROOT / 'Data/audio/cues.json').read_text('utf8'))['cues'].values()
    files = [c['original']['file'] for c in cues if 'original' in c] + [c['file'] for c in cues if c.get('local')]
    missing = [name for name in files if not (ROOT / name).exists()]
    if missing:
        sys.exit(f'{len(missing)} originals are not in Local/, first {missing[0]}. Run the exporters in Tools/ref-export.')
    digests = sorted(hashlib.sha256(pcm(ROOT / name)).hexdigest() for name in files)
    (ROOT / 'Tools/audio/withheld.txt').write_text('\n'.join(digests) + '\n')
    print(f'{len(digests)} withheld originals')


def main():
    if '--record' in sys.argv:
        return record()
    tracked = subprocess.run(['git', 'ls-files', '-z'], cwd=ROOT, check=True, capture_output=True, text=True).stdout.split('\0')
    tracked = [name for name in tracked if name and (ROOT / name).exists()]
    cues = json.loads((ROOT / 'Data/audio/cues.json').read_text('utf8'))['cues']
    owner = {}
    for cue in cues.values():
        name = cue['id']
        if cue.get('local'):
            if not cue['file'].startswith('Local/'):
                bad.append(f'{name}: a local recording outside Local/')
            continue
        owner[cue['file']] = cue
        if cue.get('origin') not in ALLOWED:
            bad.append(f"{cue['file']}: origin {cue.get('origin')}")
        if not cue.get('licence') or not cue.get('source'):
            bad.append(f"{cue['file']}: no licence or source")
        if 'original' in cue and not cue['original']['file'].startswith('Local/'):
            bad.append(f"{cue['original']['file']}: an original outside Local/")
        for part in cue.get('uses', []):
            if cues[part].get('local') or cues[part].get('origin') not in ALLOWED:
                bad.append(f"{cue['file']}: layers {part}, origin {cues[part].get('origin')}")

    recordings = [name for name in tracked if Path(name).suffix.lower() in SOUND]
    for name in recordings:
        if name not in owner:
            bad.append(f'{name}: not in Data/audio/cues.json')
    for name in tracked:
        if name.startswith(('Local/', 'Content/')):
            bad.append(f'{name}: must not be tracked')

    # The originals themselves, wherever they went. Only their digests are in the repository.
    digests = set((ROOT / 'Tools/audio/withheld.txt').read_text().split())
    for name in recordings:
        if Path(name).suffix.lower() == '.wav' and hashlib.sha256(pcm(ROOT / name)).hexdigest() in digests:
            bad.append(f'{name}: this is a withheld original')

    # The vehicle bank is made of cues, so every take must be the public one.
    bank = (ROOT / 'Data/audio/vehicle-bank.bin').read_bytes()
    count = struct.unpack_from('<I', bank, 4)[0]
    samples = 12 + count * 40
    for i in range(count):
        name, _, _, first, length = struct.unpack_from('<24sfIII', bank, 12 + i * 40)
        name = name.rstrip(b'\0').decode()
        take = bank[samples + first * 2:samples + (first + length) * 2]
        if name not in cues or take != pcm(ROOT / cues[name]['file']):
            bad.append(f'Data/audio/vehicle-bank.bin: {name} is not the take in {cues.get(name, {}).get("file")}')

    if bad:
        print('\n'.join(bad))
        sys.exit(f'{len(bad)} problems. See docs/provenance.md.')
    origins = {code: sum(cue['origin'] == code for cue in owner.values()) for code in ALLOWED}
    print(f'{len(recordings)} tracked recordings are fit to publish: ' + ', '.join(f'{n} {ALLOWED[code]}' for code, n in origins.items()))


main()
