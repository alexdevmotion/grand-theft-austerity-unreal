#!/usr/bin/env python3
"""Counts the statuses in docs/parity/*.md and writes the table in docs/parity.md. --check fails when the table is out of date."""
import re, sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INDEX = ROOT / 'docs/parity.md'
AREAS = {'story': 'Story, both endings, București ’89', 'jobs': 'Night events, Planul cincinal, PECO', 'drive': 'Driving and cameras', 'cars': 'The 31 cars and the Ministry van',
         'people': 'People, movement and combat', 'streets': 'Traffic and the Miliția', 'world': 'City, coast and mountains as places', 'away': 'Metro, Transfăgărășan, Costinești',
         'ui': 'Interface', 'audio': 'Sound', 'sim': 'Rules in Blood', 'qa': 'Packaging, performance and tests'}
KINDS = ('verified', 'playable', 'headless', 'partial', 'missing')


def kind(text):
    """The first word that counts. Rules proven only in the test level, without the city, are counted apart."""
    text = text.lower()
    if 'headless' in text: return 'headless'
    if text.startswith('played in part'): return 'partial'
    if text.startswith(('played in the city', 'seen in the city')): return 'playable'
    return next((k for k in KINDS if text.startswith(k)), 'partial' if text.strip() else 'missing')


def rows(path):
    column = None
    for line in path.read_text().splitlines():
        cells = [c.strip() for c in re.split(r'(?<!\\)\|', line.strip().strip('|'))] if line.startswith('|') else []
        if not cells: column = None
        elif 'Status' in cells: column = cells.index('Status')
        elif column is not None and not set(cells[0]) <= set('-: ') and column < len(cells) and not cells[column].startswith('see '): yield kind(cells[column])


def table():
    out = ['| Area | ' + ' | '.join(k.capitalize() for k in KINDS) + ' |', '| --- |' + ' ---: |' * len(KINDS)]
    total = Counter()
    for name, title in AREAS.items():
        count = Counter(rows(ROOT / f'docs/parity/{name}.md'))
        total += count
        out.append(f'| [{title}](parity/{name}.md) | ' + ' | '.join(str(count[k]) for k in KINDS) + ' |')
    out.append('| **Total** | ' + ' | '.join(f'**{total[k]}**' for k in KINDS) + ' |')
    return '\n'.join(out)


START, END = '<!-- counts: written by Tools/parity.py -->', '<!-- end of counts -->'
old = INDEX.read_text()
new = re.sub(re.escape(START) + '.*?' + re.escape(END), lambda _: f'{START}\n\n{table()}\n\n{END}', old, flags=re.S)
if '--check' in sys.argv: sys.exit('docs/parity.md is out of date. Run Tools/parity.py' if new != old else 0)
INDEX.write_text(new)
print(table())
