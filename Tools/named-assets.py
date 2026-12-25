#!/usr/bin/env python3
"""Assets that the code finds by name but that are not in Content/. The game says nothing when one is missing: the car mirrors just stayed dark."""
import re, sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
missing = []
for f in sorted((root / 'Source').rglob('*')):
    if f.suffix not in ('.cpp', '.h') or 'Test' in f.name or 'ThirdParty' in f.parts: continue
    for name in re.findall(r'"/Game/([\w/]+)(?:\.\w+)?"', f.read_text(errors='replace')):
        at = root / 'Content' / name
        if not (at.with_suffix('.uasset').exists() or at.with_suffix('.umap').exists() or at.is_dir()): missing.append(f'/Game/{name} ({f.name})')
print('\n'.join(dict.fromkeys(missing)))
sys.exit(bool(missing))
