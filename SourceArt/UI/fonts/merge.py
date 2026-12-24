"""Rebuild the Barlow TTFs from the original's web fonts.

Fontsource splits Barlow into Latin and Latin Extended files. Slate wants one file per weight, and Romanian needs both.
Arrows, stars and Mac key symbols come from Inter, so a key prompt never falls back to a system font.

    python -m pip install fonttools brotli
    python SourceArt/UI/fonts/merge.py <folder with Inter.ttf>
"""
import os, sys, tempfile
from pathlib import Path
from fontTools.merge import Merger
from fontTools.subset import Options, Subsetter
from fontTools.ttLib import TTFont
from fontTools.ttLib.scaleUpem import scale_upem
from fontTools.varLib.instancer import instantiateVariableFont

OUT = Path(__file__).resolve().parents[3] / 'Data/ui/fonts'
REFERENCE = Path(os.environ.get('GTA_REFERENCE', Path.home() / 'pers/toolchains/gta-reference'))
SYMBOLS = '←↑→↓↵⌘⌥⌫⇧★☆✓✗●○▶◀▲▼■◆'
FACES = [('barlow', 500), ('barlow', 600), ('barlow', 800), ('barlow-condensed', 700), ('barlow-condensed', 900)]


def symbols(weight, have, out):
    font = TTFont(Path(sys.argv[1]) / 'Inter.ttf')
    font = instantiateVariableFont(font, {'wght': weight, 'opsz': 14})
    options = Options()
    options.layout_features = []
    options.notdef_outline = True
    sub = Subsetter(options)
    sub.populate(text=''.join(c for c in SYMBOLS if ord(c) not in have))
    sub.subset(font)
    scale_upem(font, 1000)
    for tag in ('GSUB', 'GPOS', 'GDEF', 'STAT', 'MVAR', 'avar', 'gasp', 'kern'):
        if tag in font:
            del font[tag]
    font.save(out)


with tempfile.TemporaryDirectory() as scratch:
    for family, weight in FACES:
        files, have = [], set()
        for part in ('latin', 'latin-ext'):
            font = TTFont(REFERENCE / f'node_modules/@fontsource/{family}/files/{family}-{part}-{weight}-normal.woff2')
            font.flavor = None
            have |= set(font.getBestCmap())
            path = f'{scratch}/{part}.ttf'
            font.save(path)
            files.append(path)
        extra = f'{scratch}/symbols.ttf'
        symbols(weight, have, extra)
        name = ('Barlow' if family == 'barlow' else 'BarlowCondensed') + f'-{weight}.ttf'
        merged = Merger().merge([*files, extra])
        merged.save(OUT / name)
        missing = [c for c in SYMBOLS + 'ăâîșțĂÂÎȘȚ„”’–—•×³°²·…€' if ord(c) not in merged.getBestCmap()]
        print(name, len(merged.getBestCmap()), 'glyphs', 'missing ' + ''.join(missing) if missing else '')
