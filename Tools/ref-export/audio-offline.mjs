/**
 * An offline stand-in for the original's Web Audio `Field`: the same shots, noise bursts and notes, written to a
 * buffer instead of an audio context. Set `Offline.recording` to a function that returns the samples of a clip.
 */
import { readFileSync } from 'node:fs'
import { rate } from './audio-wav.mjs'

let seed = 1
/** Same name, same file. */
export const seedWith = (id) => (seed = [...id].reduce((h, c) => (Math.imul(h, 31) + c.charCodeAt(0)) | 0, 7))
Math.random = () => {
  seed = (seed + 0x6d2b79f5) | 0
  let t = Math.imul(seed ^ (seed >>> 15), 1 | seed)
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296
}

/** 16-bit 48 kHz WAV, as written by audio-wav.mjs. */
export function readWav(path, channels) {
  const file = readFileSync(path).subarray(44)
  const samples = new Float32Array(file.length >> 1)
  for (let i = 0; i < samples.length; i++) samples[i] = file.readInt16LE(i * 2) / 32768
  return { samples, channels, frames: samples.length / channels }
}
export function biquad(type, hz, q) {
  const w = (2 * Math.PI * Math.min(hz, rate * 0.45)) / rate, c = Math.cos(w), a = Math.sin(w) / (2 * q), n = 1 / (1 + a)
  const [b0, b1, b2] = type === 'bandpass' ? [a * n, 0, -a * n]
    : type === 'lowpass' ? [((1 - c) / 2) * n, (1 - c) * n, ((1 - c) / 2) * n] : [((1 + c) / 2) * n, -(1 + c) * n, ((1 + c) / 2) * n]
  const a1 = -2 * c * n, a2 = (1 - a) * n
  let z1 = 0, z2 = 0
  return (x) => {
    const y = b0 * x + z1
    z1 = b1 * x - a1 * y + z2
    z2 = b2 * x - a2 * y
    return y
  }
}
export const noise = () => Math.random() * 2 - 1

/** Everything the original's cue functions ask of a Field, written straight into a stereo buffer. */
export class Offline {
  static recording = () => { throw Error('Offline.recording is not set') }
  constructor(seconds) {
    this.out = new Float32Array(Math.ceil(seconds * rate) * 2)
    this.frames = this.out.length / 2
    const top = { gain: 1 }
    this.space = this.outside = this.game = this.music = this.voice = this.street = top
    this.direct = { effects: top, voices: top }
    this.ready = this.radioReady = true
    this.ctx = {
      currentTime: 0,
      createBuffer: (_, length, hz) => { const data = new Float32Array(length); return { length, hz, getChannelData: () => data } },
      createBufferSource: () => this.source(),
      createBiquadFilter: () => this.node({ cutoff: true, frequency: this.param(20000), Q: this.param(1) }),
      createStereoPanner: () => this.node({ side: true, pan: this.param(0) }),
    }
  }
  param(value) { return { value, setValueAtTime() {}, exponentialRampToValueAtTime() {}, linearRampToValueAtTime() {}, setTargetAtTime() {} } }
  node(extra) { const n = { ...extra, connect: (to) => { n.to = to; return to } }; return n }
  source() {
    const s = this.node({ playbackRate: this.param(1) })
    s.start = (at, offset = 0) => {
      let gain = 1, pan = 0, cut = 20000
      for (let n = s.to; n; n = n.to) {
        if (n.cutoff) cut = Math.min(cut, n.frequency.value)
        if (n.side) pan += n.pan.value
        gain *= n.gain?.value ?? n.gain ?? 1
      }
      const data = s.buffer.getChannelData(0), step = (s.playbackRate.value * s.buffer.hz) / rate
      const air = biquad('lowpass', cut, 0.7)
      const soft = offset ? 0.055 * rate : 1
      for (let i = 0, p = offset * s.buffer.hz; p < data.length - 1; i++, p += step) {
        const k = Math.floor(p)
        this.add(at, i, air(data[k] + (data[k + 1] - data[k]) * (p - k)) * gain * Math.min(1, i / soft), pan)
      }
    }
    return s
  }
  add(at, i, x, pan) {
    const f = Math.round(at * rate) + i
    if (f < 0 || f >= this.frames) return
    // StereoPannerNode, mono input
    const angle = ((Math.max(-1, Math.min(1, pan)) + 1) * Math.PI) / 4
    this.out[f * 2] += x * (pan ? Math.cos(angle) : 1)
    this.out[f * 2 + 1] += x * (pan ? Math.sin(angle) : 1)
  }
  bus(to, level) {
    const gain = this.param(level)
    gain.setTargetAtTime = (value) => { gain.value = value }
    return { gain, to }
  }
  gainOf(bus) { let g = 1; for (let n = bus; n; n = n.to) g *= n.gain?.value ?? n.gain ?? 1; return g }
  shot(clip, at, level, pan = 0, speed = 1, to = this.space, duration = Infinity, _sources, offset = 0) {
    const { samples, channels, frames } = Offline.recording(clip)
    const seconds = Math.min(duration, (frames / rate - offset) / speed), gain = level * this.gainOf(to)
    const n = Math.floor(seconds * rate), release = Math.min(seconds * 0.36, 0.2) * rate
    for (let i = 0; i < n; i++) {
      const p = offset * rate + i * speed, k = Math.floor(p), t = p - k
      const env = gain * Math.min(1, (n - i) / release)
      const read = (c) => { const a = samples[k * channels + c] ?? 0; return a + ((samples[(k + 1) * channels + c] ?? 0) - a) * t }
      if (channels === 1) this.add(at, i, read(0) * env, pan)
      else { this.add(at, i, read(0) * env, -1); this.add(at, i, read(1) * env, 1) }
    }
    return seconds
  }
  burst(at, freq, duration, level, pan = 0, to = this.space, attack = 0.005) {
    const band = biquad('bandpass', freq, 0.85), gain = this.gainOf(to)
    for (let i = 0; i < duration * rate; i++) {
      const t = i / rate
      const env = t < attack ? (level * t) / attack : level * (0.0001 / level) ** ((t - attack) / (duration - attack))
      this.add(at, i, band(noise()) * env * gain, pan)
    }
  }
  rush(at, duration, level, to = this.space) {
    let low = 0, band = 0
    const gain = this.gainOf(to)
    for (let i = 0; i < duration * rate; i++) {
      const t = i / rate, hz = 320 * (1900 / 320) ** Math.min(1, t / 0.95)
      const f = 2 * Math.sin((Math.PI * hz) / rate)
      low += f * band
      band += f * (noise() - low - band / 0.6)
      let env = t < 0.35 ? t / 0.35 : t < 0.95 ? 1 : 0.43 + 0.57 * Math.exp(-(t - 0.95) / 0.5)
      if (t > duration * 0.56) env *= Math.exp(-(t - duration * 0.56) / 0.6)
      this.add(at, i, (band / 0.6) * env * level * gain, 0)
    }
  }
  note(wave, at, pitch, duration, level, pan = 0, glide = 1, attack = 0.005, to = this.space, sustain = false) {
    const gain = this.gainOf(to), rise = Math.min(duration * 0.46, attack), hold = duration * 0.78
    let phase = 0
    for (let i = 0; i < duration * rate; i++) {
      const t = i / rate
      phase += (pitch * (glide === 1 ? 1 : glide ** Math.min(1, t / (duration * 0.68)))) / rate
      const p = phase % 1
      const x = wave === 'sine' ? Math.sin(2 * Math.PI * p) : wave === 'triangle' ? 1 - 4 * Math.abs(((p + 0.25) % 1) - 0.5) : 2 * p - 1
      const fall = (from, start) => from * (0.0001 / from) ** ((t - start) / (duration - start))
      const env = t < rise ? (level * t) / rise
        : sustain ? (t < hold ? level * (1 - (0.24 * (t - rise)) / (hold - rise)) : fall(level * 0.76, hold)) : fall(level, rise)
      this.add(at, i, x * env * gain, pan)
    }
  }
}

/** A stairwell: a handful of hard early returns, then a tail that loses its top. */
export function room(input, { early, decay, bright, wet, flutter = 0 }) {
  const n = input.length, out = Float32Array.from(input)
  for (const [ms, gain] of early) {
    const d = Math.round((ms / 1000) * rate), soften = biquad('lowpass', bright, 0.7)
    for (let i = d; i < n; i++) out[i] += soften(input[i - d]) * gain
  }
  // Four combs of unequal length into two allpasses
  const combs = [1557, 1867, 2131, 2473].map((d) => ({ line: new Float32Array(d), at: 0, low: 0, back: 10 ** ((-3 * d) / rate / decay) }))
  const damp = Math.exp((-2 * Math.PI * bright) / rate)
  const passes = [241, 83].map((d) => ({ line: new Float32Array(d), at: 0 }))
  for (let i = 0; i < n; i++) {
    let sum = 0
    for (const c of combs) {
      const y = c.line[c.at]
      c.low = y * (1 - damp) + c.low * damp
      c.line[c.at] = input[i] + c.low * c.back
      c.at = (c.at + 1) % c.line.length
      sum += y
    }
    for (const p of passes) {
      const y = p.line[p.at], x = sum + y * 0.6
      p.line[p.at] = x
      p.at = (p.at + 1) % p.line.length
      sum = y - x * 0.6
    }
    out[i] += sum * wet
  }
  if (flutter) {
    // Two bare parallel walls
    const d = Math.round(0.058 * rate)
    for (let i = d; i < n; i++) out[i] += out[i - d] * flutter
  }
  return out
}

export const mono = (stereo) => { const m = new Float32Array(stereo.length / 2); for (let i = 0; i < m.length; i++) m[i] = (stereo[i * 2] + stereo[i * 2 + 1]) / 2; return m }
/** Seamless: the tail is folded over the head. */
export function fold(samples, seconds) {
  const n = Math.round(seconds * rate), out = samples.slice(0, n)
  for (let i = 0; i + n < samples.length; i++) {
    const t = i / (samples.length - n)
    out[i] = samples[i] * Math.sqrt(t) + samples[i + n] * Math.sqrt(1 - t)
  }
  return out
}
export function flow(seconds, bands, wobble) {
  const n = Math.round((seconds + 1) * rate), out = new Float32Array(n)
  for (const [hz, q, gain] of bands) {
    const band = biquad('bandpass', hz, q)
    let slow = 0
    for (let i = 0; i < n; i++) {
      slow += (noise() - slow) * 0.0006
      out[i] += band(noise()) * gain * (1 + wobble * slow * 22)
    }
  }
  return fold(out, seconds)
}
