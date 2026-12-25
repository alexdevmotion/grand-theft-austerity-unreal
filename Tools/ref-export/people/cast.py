"""Write Data/people/cast.json from the finished slot tables: python cast.py <studio-out> <cast.json>"""
import json
import sys
from pathlib import Path

studio, out = Path(sys.argv[1]), Path(sys.argv[2])
# walk: which move carries them. crowd: may be drawn as a passer-by. speakers: how lines name them.
PROFILE = {
    'ilie': {'speakers': ['Ilie', 'Ilie Bolojănescu']},
    'mara': {'woman': True, 'speakers': ['Mara', 'Mara Scărescu']},
    'alex': {'speakers': ['Alex', 'Alex Socotescu']},
    'nicu': {'speakers': ['Nicu', 'Nicușor', 'Nicușor Dănescu']},
    'anica': {'woman': True, 'elder': True, 'speakers': ['Tanti Anica', 'Tanti Anica Toderescu', 'Anica']},
    'mama': {'woman': True, 'elder': True, 'speakers': ['Mama', 'Mama Marei']},
    'inspector': {'speakers': ['Inspector', 'Inspectorul']},
    'militian': {'speakers': ['Miliția', 'Milițian', 'Milițianul']},
    'vera': {'woman': True, 'crowd': True, 'speakers': ['Vera']},
    'doru': {'crowd': True, 'walk': 'walk_slouch', 'speakers': ['Doru']},
    'anton': {'elder': True, 'crowd': True, 'speakers': ['Anton']},
    'ana': {'woman': True, 'crowd': True, 'speakers': ['Ana']},
    'ema': {'woman': True, 'crowd': True, 'speakers': ['Ema']},
    'commuter': {'crowd': True},
    'worker': {'crowd': True, 'walk': 'walk_slouch'},
    'tata': {'elder': True, 'crowd': True, 'speakers': ['Tata', 'Tudor']},
    'veta': {'woman': True, 'elder': True, 'crowd': True, 'speakers': ['Tanti Veta', 'Veta']},
    'mioara': {'woman': True, 'elder': True, 'crowd': True, 'speakers': ['Tanti Mioara', 'Mioara']},
}
people = []
for pid, profile in PROFILE.items():
    table = studio / f'{pid}.slots'
    if table.exists():
        made = json.loads(table.read_text())
        people.append({'id': pid, 'name': made['name'], 'height': made['height'], **profile, 'slots': made['slots']})
# Ilie's other clothes are whole bodies of their own, named after the rack in Data/story/life.json.
wardrobe = [{'id': table.stem, 'slots': json.loads(table.read_text())['slots']} for table in sorted(studio.glob('ilie_*.slots'))]
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(json.dumps({'people': people, 'wardrobe': wardrobe}, indent=1, ensure_ascii=False) + '\n')
print(len(people), 'people,', len(wardrobe), 'outfits')
