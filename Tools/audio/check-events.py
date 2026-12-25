#!/usr/bin/env python3
"""Every sound named in the game's code must exist. A misspelt cue is otherwise only a silence that nobody reports.

    python3 Tools/audio/check-events.py
"""
import json, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
events = json.loads((ROOT / 'Data/audio/triggers.json').read_text())['events']
cues = json.loads((ROOT / 'Data/audio/cues.json').read_text())
cues = cues.get('cues', cues)
known = set(events['cue'])
wrong, seen = [], set()
for file in sorted((ROOT / 'Source').rglob('*.cpp')):
    if {'Tests', 'ThirdParty'} & set(file.parts): continue
    for number, line in enumerate(file.read_text(errors='replace').splitlines(), 1):
        # Cue(TEXT("paper")), Cue(this, TEXT("medal")), Cue(bLeft ? TEXT("pipeLeft") : TEXT("pipeRight")), Send(this, TEXT("cue"), TEXT("stamp"))
        for call in re.findall(r'(?:\bCue\(|TEXT\("cue"\),)([^;]*?)(?:\);|$)', line):
            for name in re.findall(r'(?<!== )TEXT\("([A-Za-z0-9_.]+)"\)', call):
                if name == 'cue': continue
                seen.add(name)
                if name not in known and name not in cues: wrong.append(f'{file.relative_to(ROOT)}:{number}: no sound called {name}')
print('\n'.join(wrong) or f'All {len(seen)} cues named in the code have a sound')
sys.exit(bool(wrong))
