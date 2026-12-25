#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.10"
# dependencies = ["faster-whisper==1.2.1", "numpy", "scipy", "soundfile"]
# ///
"""Write down what a speech recogniser understands in a recorded take, first from the voices alone and then from the whole mix.

    Tools/audio/proof.sh mix && Tools/audio/understand.py Saved/Audio/mix

The two should say the same. Every step of the take whose name contains "line" or "floor" is compared. Fails under 80 % of the letters.
"""
import re, sys
from difflib import SequenceMatcher
from pathlib import Path
import numpy as np, soundfile
from faster_whisper import WhisperModel
from scipy.signal import resample_poly

take = Path(sys.argv[1])
model = WhisperModel('small', device='cpu', compute_type='int8', cpu_threads=4)
marks = [line.split('\t') for line in (take / 'marks.tsv').read_text().splitlines()]
starts = [float(m[0]) for m in marks] + [1e9]


def hear(name, start, end):
    sound, rate = soundfile.read(take / name, dtype='float32', always_2d=True)
    mono = sound[int(start * rate):int(min(end * rate, len(sound)))].mean(axis=1)
    words, _ = model.transcribe(np.pad(resample_poly(mono, 1, rate // 16000).astype('float32'), 8000), language='ro', beam_size=5, condition_on_previous_text=False)
    return ' '.join(w.text.strip() for w in words)


worst = 1
for (_, name), start, end in zip(marks, starts, starts[1:]):
    if not re.search('line|floor', name): continue
    alone, mixed = hear('voices.wav', start, end), hear('output.wav', start, end)
    plain = [re.sub(r'\W', '', t.lower()) for t in (alone, mixed)]
    same = SequenceMatcher(None, *plain, autojunk=False).ratio()
    worst = min(worst, same)
    print(f'{name}: {same:.0%} the same\n  alone  {alone}\n  mixed  {mixed}')
sys.exit(worst < 0.8)
