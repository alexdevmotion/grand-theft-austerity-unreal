#!/usr/bin/env python3
"""Assets and maps that the code or the data finds by name but that are not there. The game says nothing: the car mirrors just stayed dark.

named-assets.py          looks in Content/
named-assets.py LIST     looks in the output of UnrealPak -List, for what a package holds
"""
import re, sys
from pathlib import Path

root = Path(__file__).resolve().parent.parent
# Unreal does not tell capitals from small letters in these names.
packed = set(re.findall(r'/content/([\w/-]+)\.(?:uasset|umap)"', Path(sys.argv[1]).read_text(errors='replace').lower())) if len(sys.argv) > 1 else None
missing = []
for f in sorted([*(root / 'Source').rglob('*'), *(root / 'Data').rglob('*.json')]):
    if f.suffix not in ('.cpp', '.h', '.json') or 'Test' in f.name or 'ThirdParty' in f.parts: continue
    for name in re.findall(r'"/Game/([\w/]+)(?:\.\w+)?"', f.read_text(errors='replace')):
        at = root / 'Content' / name
        # The data also names things that a clone does not have, such as private recordings. Of its names only the maps are checked.
        if at.is_dir() or name.endswith('/') or f.suffix == '.json' and not name.startswith('Maps/'): continue
        if not (name.lower() in packed if packed is not None else at.with_suffix('.uasset').exists() or at.with_suffix('.umap').exists()): missing.append(f'/Game/{name} ({f.name})')
print('\n'.join(dict.fromkeys(missing)))
sys.exit(bool(missing))
