#!/usr/bin/env -S uv run
# /// script
# requires-python = ">=3.11,<3.14"
# dependencies = ["numpy", "scipy", "soundfile", "pyloudnorm", "piper-tts==1.9.1", "pyworld==0.3.5", "setuptools<81"]
# ///
"""Two windows of Scara B: „S-a dat apă!” and „Închide, că se duce!”.

    Tools/audio/shout.py

The original game has no recording of these lines. The first is cut from the Canal 0 news („…s-a dat apă caldă”), which
Google Gemini TTS spoke for the original game. Piper reads the second with ro_RO-mihai, trained on a CC0 dataset. WORLD
turns both into shouts by two other people: a higher and wider pitch, held vowels, and the brighter spectrum of a
pressed voice. The words come from Data/story/campaign.json. Writes SourceArt/Audio/coda and two rows of
Data/audio/cues.json. Run it after Tools/ref-export/audio-cues.mjs.
"""
import hashlib
import json
import subprocess
import sys
import urllib.request
import wave
from pathlib import Path

import numpy as np
import pyloudnorm as pyln
import pyworld as pw
import soundfile as sf
from scipy import ndimage, signal

ROOT = Path(__file__).resolve().parent.parent.parent
CACHE = ROOT / 'Local/Audio/piper'
RATE = 48000
VOICE = 'https://huggingface.co/rhasspy/piper-voices/resolve/main/ro/ro_RO/mihai/medium/'
SHA = {
    'ro_RO-mihai-medium.onnx': 'ac9e1be65c059279c53500f11e8c276657c7e48a2d33b733add35dbe75748e29',
    'ro_RO-mihai-medium.onnx.json': '676076b40563fd494fca394265b0a90f9a984f2949b89ed3c83447917b3e8f3a',
}
# Pitch in Hz, size of the head, and the call as semitones over the voiced part of the line. `hold` stretches vowels:
# one number for the last ones, or a factor for each stretch of the source in seconds. `gap` is how far below the
# loudest vowel, in dB, the mouth counts as shut. All of it was settled by letting a speech recogniser write down the result.
WINDOWS = {
    'codaWater': dict(cue='water', pitch=330, head=1.15, seed=3, gap=20, cut=('water', 1.18, 1.895),
                      hold=[(0.16, 0.24, 1.4), (0.3, 0.39, 1.7), (0.47, 0.59, 2.9), (0.63, 0.68, 4.2)],
                      call=[(0, -4), (0.2, -2), (0.4, 3), (0.72, 4), (0.82, 0), (1, -4)]),
    'codaShut': dict(cue='shut', pitch=236, head=1.0, seed=5, gap=24, pace=1.12, hold=1.35,
                     call=[(0, -2), (0.18, 3), (0.42, -1), (0.6, -2), (0.8, 3), (1, -4)]),
}
SOURCES = {
    'gemini': 'Google Gemini Flash TTS, generated for the original game, turned into a shout with WORLD by Tools/audio/shout.py',
    'piper': 'Piper ro_RO-mihai (CC0-1.0 dataset), turned into a shout with WORLD by Tools/audio/shout.py',
}


def voice():
    from piper_tts import PiperVoice
    CACHE.mkdir(parents=True, exist_ok=True)
    for name, digest in SHA.items():
        path = CACHE / name
        if not path.exists():
            urllib.request.urlretrieve(VOICE + name, path)
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            sys.exit(f'{name} is not the version this was made with')
    return PiperVoice.load(CACHE / 'ro_RO-mihai-medium.onnx')


def read(model, text, pace):
    from piper_tts import SynthesisConfig
    path = CACHE / 'reading.wav'
    with wave.open(str(path), 'wb') as out:
        model.synthesize_wav(text, out, SynthesisConfig(length_scale=pace, noise_scale=0.35, noise_w_scale=0.2))
    x, rate = sf.read(path)
    x = signal.resample_poly(x, RATE, rate) if rate != RATE else x
    loud = np.flatnonzero(np.abs(x) > 0.01 * np.abs(x).max())
    return np.ascontiguousarray(x[max(0, loud[0] - 900):loud[-1] + 2400])


def shout(x, pitch, head, hold, call, seed, gap):
    rng = np.random.default_rng(seed)
    f, t = pw.harvest(x, RATE, f0_floor=62, f0_ceil=360)
    f = pw.stonemask(x, f, t, RATE)
    spectrum, air = pw.cheaptrick(x, f, t, RATE), pw.d4c(x, f, t, RATE)
    # The mouth is shut on p, t, d and k. Keep those gaps silent, or they fill up and the word is lost.
    power = 10 * np.log10(ndimage.gaussian_filter1d(spectrum.sum(1), 1) + 1e-12)
    shut = ndimage.binary_dilation(power < power.max() - gap, iterations=1)
    f[shut] = 0
    spectrum[shut] *= 0.12
    voiced = f > 35
    # Hold the vowels, the later the longer. Consonants keep their speed or they smear.
    along = np.cumsum(voiced) / voiced.sum()
    vowel = ndimage.gaussian_filter1d((voiced & (power > np.percentile(power[voiced], 35))).astype(float), 3)
    if isinstance(hold, list):
        stretch = np.ones(len(f))
        for start, end, factor in hold:
            stretch[(t >= start) & (t < end)] = factor
        stretch = np.maximum(1, ndimage.gaussian_filter1d(stretch, 1.5))
    else:
        stretch = 1 + (hold - 1) * vowel * (0.35 + 0.65 * along)
    at = np.cumsum(stretch)
    source = np.interp(np.arange(int(at[-1])), at, np.arange(len(f)))
    near = np.clip(np.round(source).astype(int), 0, len(f) - 1)
    voiced, along = voiced[near], along[near]
    f = np.where(voiced, f[near], 0)
    air = air[near]
    # A bigger mouth raises the first formant more than the rest.
    hz = np.arange(spectrum.shape[1]) * RATE / 2 / (spectrum.shape[1] - 1)
    warp = head * (1 + 0.09 * np.exp(-(hz / 900) ** 2))
    columns = np.arange(spectrum.shape[1]) / warp
    spectrum = ndimage.map_coordinates(spectrum, np.array(np.broadcast_arrays(source[:, None], columns[None, :])), order=1, mode='nearest')
    # Pressed vocal folds: less of the fundamental, much more between 1 and 4 kHz.
    lift = np.interp(np.log2(np.maximum(hz, 40)), np.log2([40, 300, 600, 1200, 2600, 4200, 9000, 24000]), [-7, -5, 0, 6, 12, 11, 6, 2])
    spectrum *= 10 ** (lift / 10)
    # The reader's own small movements stay under the call.
    middle = np.median(f[voiced])
    own = np.zeros_like(f)
    own[voiced] = 12 * np.log2(f[voiced] / middle)
    tune = np.interp(along, *zip(*call)) + 0.45 * np.clip(own, -5, 5)
    tune += 0.32 * ndimage.gaussian_filter1d(rng.standard_normal(len(f)), 3) * 2.6
    f = np.where(voiced, pitch * 2 ** (tune / 12), 0)
    y = pw.synthesize(f, np.ascontiguousarray(spectrum), np.ascontiguousarray(air), RATE)
    y /= np.abs(y).max()
    y = np.tanh(2.1 * y)
    y = signal.sosfilt(signal.butter(2, 170, 'highpass', fs=RATE, output='sos'), y)
    # The room behind the window. The street's own echo belongs to the game.
    tail = np.zeros(int(0.22 * RATE))
    spots = rng.integers(int(0.004 * RATE), len(tail), 260)
    tail[spots] += rng.standard_normal(260) * np.exp(-spots / RATE / 0.05)
    wet = signal.sosfilt(signal.butter(1, 3200, fs=RATE, output='sos'), signal.fftconvolve(y, tail))
    out = np.pad(y, (0, len(wet) - len(y))) + 0.06 * wet / np.abs(wet).max()
    edge = int(0.006 * RATE)
    out[:edge] *= np.linspace(0, 1, edge)
    out[-4 * edge:] *= np.linspace(1, 0, 4 * edge)
    return out


def main():
    coda = json.loads((ROOT / 'Data/story/campaign.json').read_text('utf8'))['coda']
    path = ROOT / 'Data/audio/cues.json'
    book = json.loads(path.read_text('utf8'))
    folder = ROOT / 'SourceArt/Audio/coda'
    folder.mkdir(parents=True, exist_ok=True)
    meter = pyln.Meter(RATE, block_size=0.2)
    for name, window in WINDOWS.items():
        line = coda[window['cue']]
        if 'cut' in window:
            cue, start, end = window['cut']
            take, _ = sf.read(ROOT / book['cues'][cue]['file'])
            take = np.ascontiguousarray(take[int(start * RATE):int(end * RATE)])
            origin = book['cues'][cue]['origin']
        else:
            take, origin = read(voice(), line['text'], window['pace']), 'piper'
        y = shout(take, *(window[k] for k in ('pitch', 'head', 'hold', 'call', 'seed', 'gap')))
        y *= 10 ** ((-17 - meter.integrated_loudness(y)) / 20)
        y *= min(1, 0.89 / np.abs(y).max())
        sf.write(folder / f'{name}.wav', y, RATE, subtype='PCM_16')
        loud = round(float(meter.integrated_loudness(y)), 1)
        book['cues'][name] = {
            'id': name, 'file': f'SourceArt/Audio/coda/{name}.wav', 'asset': f'/Game/Audio/Cues/coda/{name}', 'bank': 'coda',
            'speaker': line['speaker'], 'text': line['text'], 'english': line['english'], 'duration': round(len(y) / RATE, 4),
            'loop': None, 'channels': 1, 'lufs': loud, 'category': 'dialogue', 'group': 'voices', 'priority': 100, 'level': 0.9,
            'trigger': 'story:coda', 'origin': origin, 'licence': 'Project original',
            'source': SOURCES[origin],
        }
        print(f'{name}: {len(y) / RATE:.2f} s, {loud} LUFS, peak {20 * np.log10(np.abs(y).max()):.1f} dBFS')
    path.write_text(json.dumps(book, ensure_ascii=False, indent=1) + '\n', 'utf8')


if __name__ == '__main__':
    main()
