#!/usr/bin/env node
/**
 * Render the sounds the original layers in Web Audio, and the few the remake adds, to SourceArt/Audio/foley.
 *
 *   node --experimental-transform-types Tools/ref-export/audio-foley.mjs
 *
 * Runs the original's own cue functions against a small offline stand-in for its `Field`: the same shots, noise
 * bursts and notes, mixed to a buffer instead of an audio context. Run audio-cues.mjs first.
 */
import { readFileSync, rmSync, writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'
import { loudness, rate, wav } from './audio-wav.mjs'

const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..')
const reference = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
const load = (path) => import(pathToFileURL(join(reference, 'src', path)).href)
const { streetCue } = await load('audio/signatures.ts')
const { breakSound } = await load('audio/breaks.ts')
const { typewriter } = await load('audio/tape.ts')
const { turnstile } = await load('audio/metro.ts')
const { WildSounds } = await load('audio/wild.ts')
const manifest = JSON.parse(readFileSync(join(root, 'Data/audio/cues.json'), 'utf8'))

// Same seed, same files.
let seed = 1
Math.random = () => {
  seed = (seed + 0x6d2b79f5) | 0
  let t = Math.imul(seed ^ (seed >>> 15), 1 | seed)
  t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296
}

const pcm = new Map()
function recording(id) {
  if (pcm.has(id)) return pcm.get(id)
  const cue = manifest.cues[id]
  if (!cue) throw Error('No cue ' + id)
  const file = readFileSync(join(root, cue.file)).subarray(44)
  const samples = new Float32Array(file.length >> 1)
  for (let i = 0; i < samples.length; i++) samples[i] = file.readInt16LE(i * 2) / 32768
  const take = { samples, channels: cue.channels, frames: samples.length / cue.channels }
  pcm.set(id, take)
  return take
}
function biquad(type, hz, q) {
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
const noise = () => Math.random() * 2 - 1

/** Everything the original's cue functions ask of a Field, written straight into a stereo buffer. */
class Offline {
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
        if (typeof n.gain === 'number') gain *= n.gain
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
  bus(to, level) { return { gain: level, to } }
  gainOf(bus) { let g = 1; for (let n = bus; n; n = n.to) g *= n.gain ?? 1; return g }
  shot(clip, at, level, pan = 0, speed = 1, to = this.space, duration = Infinity, _sources, offset = 0) {
    const { samples, channels, frames } = recording(clip)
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

// ---------------------------------------------------------------- rooms

/** A stairwell: a handful of hard early returns, then a tail that loses its top. */
function room(input, { early, decay, bright, wet, flutter = 0 }) {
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

/** What each landing of Scara B does to a knock on the riser. */
const floors = {
  // Ground: raw concrete beside the boiler room. Dark, short, with a boom underneath.
  1: { ring: 0.24, upper: 0.55, boom: 0.2, loose: 0, room: { early: [[7, 0.5], [13, 0.36], [23, 0.27]], decay: 0.75, bright: 1300, wet: 0.17 } },
  // First repair: lagged pipe, tiles, and a bracket that never held. It rattles after the knock.
  2: { ring: 0.13, upper: 0.8, boom: 0, loose: 1, room: { early: [[4, 0.42], [9, 0.34]], decay: 0.42, bright: 3400, wet: 0.11 } },
  // Top: bare pipe under a skylight. Long, bright, and the shaft answers.
  3: { ring: 0.85, upper: 1.5, boom: 0, loose: 0, room: { early: [[11, 0.33], [29, 0.3], [47, 0.24]], decay: 2.3, bright: 5600, wet: 0.15, flutter: 0.3 } },
}
function tap(floor, hz, strength = 1) {
  const voice = floors[floor]
  const f = new Offline(floor === 3 ? 3 : 1.6)
  const a = 1 + Math.random() * 0.05
  f.burst(0, hz * 5.3 * a, 0.045, 0.31 * strength, 0, undefined, 0.001)
  f.shot('clang', 0, 0.19 * strength, 0, (hz / 305) * a, undefined, 0.133)
  f.note('sine', 0, hz, 0.3 + voice.ring, 0.23 * strength, 0, 0.998, 0.001)
  f.note('sine', 0, hz * 2.71, 0.18 + voice.ring * 0.7, 0.105 * strength * voice.upper, 0, 1, 0.001)
  f.note('sine', 0, hz * 5.33, 0.092 + voice.ring * 0.4, 0.083 * strength * voice.upper, 0, 1, 0.001)
  if (voice.boom) f.note('sine', 0, 74, 0.34, voice.boom * strength, 0, 0.86, 0.004)
  if (voice.loose)
    for (const [at, gain] of [[0.061, 0.11], [0.103, 0.085], [0.131, 0.06], [0.151, 0.04]]) {
      f.burst(at, 3100 * a, 0.019, gain * strength, 0, undefined, 0.001)
      f.note('sine', at, 1730, 0.03, gain * 0.4 * strength, 0, 1, 0.001)
    }
  return room(mono(f.out), voice.room)
}
const mono = (stereo) => { const m = new Float32Array(stereo.length / 2); for (let i = 0; i < m.length; i++) m[i] = (stereo[i * 2] + stereo[i * 2 + 1]) / 2; return m }

/** Water reaching one floor: trapped air knocks its way out, then the pipe fills. The column of air above the
 * water shortens as it rises, so the note climbs the way a bottle does under a tap. */
function rise(floor, of = 5) {
  const f = new Offline(3.6)
  const base = 131 * 2 ** (floor / 6)
  for (const [at, ratio, strength] of [[0, 1, 1], [0.13, 0.75, 0.8], [0.31, 1.13, 0.62], [0.44, 0.84, 0.4]]) {
    const t = at * (1 + Math.random() * 0.15), g = strength * (0.85 + Math.random() * 0.2)
    f.burst(t, base * ratio * 5.1, 0.05, 0.26 * g, 0, undefined, 0.001)
    f.note('sine', t, base * ratio, 0.42, 0.24 * g, 0, 0.99, 0.001)
    f.note('sine', t, base * ratio * 2.71, 0.22, 0.09 * g, 0, 1, 0.001)
    f.shot('clang', t, 0.12 * g, 0, 0.5 * ratio, undefined, 0.2)
  }
  for (let i = 0; i < 5; i++) f.burst(0.5 + i * 0.11 + Math.random() * 0.05, 900 + Math.random() * 700, 0.07, 0.12, 0, undefined, 0.006)
  // Filling column
  let low = 0, band = 0, low2 = 0, band2 = 0
  for (let i = 0; i < 3.1 * rate; i++) {
    const t = i / rate, full = Math.min(1, t / 1.5)
    const hz = (190 + floor * 22) / (1.06 - 0.86 * full ** 1.2), a = 2 * Math.sin((Math.PI * hz) / rate), b = 2 * Math.sin((Math.PI * Math.min(5000, hz * 2.9)) / rate)
    const n = noise() * (0.75 + 0.25 * Math.sin(2 * Math.PI * 11 * t + 3 * Math.sin(7 * t)))
    low += a * band; band += a * (n - low - 0.1 * band)
    low2 += b * band2; band2 += b * (n - low2 - 0.3 * band2)
    const env = Math.min(1, t / 0.25) * (t < 1.5 ? 1 : Math.exp(-(t - 1.5) / 0.55))
    f.add(0.42, i, (band * 0.055 + band2 * 0.06) * env, 0)
  }
  return room(mono(f.out), { early: [[8, 0.4], [17, 0.3], [31, 0.2]], decay: 1.1 + 0.25 * floor, bright: 1700 + (3600 * floor) / of, wet: 0.13 })
}

/** Seamless: the tail is folded over the head. */
function fold(samples, seconds) {
  const n = Math.round(seconds * rate), out = samples.slice(0, n)
  for (let i = 0; i + n < samples.length; i++) {
    const t = i / (samples.length - n)
    out[i] = samples[i] * Math.sqrt(t) + samples[i + n] * Math.sqrt(1 - t)
  }
  return out
}
function flow(seconds, bands, wobble) {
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

// ---------------------------------------------------------------- the list

const made = {}
/** Level is already in the file, so play it at 1. */
function save(id, samples, channels, { category = 'foley', group = 'effects', trigger, loop = false, source = 'Synthesis made for the original game, rendered offline', gain = 1 }) {
  let peak = 0
  for (let i = 0; i < samples.length; i++) peak = Math.max(peak, Math.abs((samples[i] *= gain)))
  if (!(peak > 0.001)) throw Error(id + ' is silent')
  let level = 1
  if (peak > 0.9) { level = peak / 0.9; for (let i = 0; i < samples.length; i++) samples[i] /= level }
  if (!loop) {
    // Trim the silent end
    let end = samples.length / channels
    while (end > 1 && Math.abs(samples[(end - 1) * channels]) < 0.00015 && Math.abs(samples[end * channels - 1]) < 0.00015) end--
    samples = samples.slice(0, Math.min(samples.length, Math.max(end, 480) * channels))
    const n = samples.length / channels, release = Math.min(n, 0.03 * rate)
    for (let i = 0; i < release; i++) for (let c = 0; c < channels; c++) samples[(n - 1 - i) * channels + c] *= i / release
  }
  const file = `SourceArt/Audio/foley/${id}.wav`, duration = +(samples.length / channels / rate).toFixed(4)
  wav(join(root, file), samples, channels)
  made[id] = { id, file, asset: `/Game/Audio/Cues/foley/${id}`, bank: 'foley', speaker: '', text: '', english: '', duration,
    loop: loop ? [0, duration] : null, channels, lufs: +loudness(samples, channels).toFixed(1), category, group, priority: 40,
    level: +level.toFixed(3), trigger, licence: 'Project original, with CC0-1.0 recordings where the original layers them', source }
}
rmSync(join(root, 'SourceArt/Audio/foley'), { recursive: true, force: true })
function render(id, seconds, play, { stereo = false, ...about } = {}) {
  seed = [...id].reduce((h, c) => (Math.imul(h, 31) + c.charCodeAt(0)) | 0, 7)
  const f = new Offline(seconds)
  const result = play(f)
  save(id, result instanceof Float32Array ? result : stereo ? f.out : mono(f.out), stereo ? 2 : 1, about)
}
const neighbourhood = { supper() {} }

// One stereo take for anything at the player's hands or on the page, mono for anything with a place in the world.
const hands = { till: [2.2, 2], paper: [1.2, 2], shutter: [1, 1], dial: [1.6, 1], partPass: [0.7, 1], partMiss: [0.7, 1], shift: [1.6, 1],
  bite: [1, 2], seal: [2.2, 1], arrest: [2, 1], waterOn: [8, 1] }
const placed = { tvOn: [1, 1], tvOff: [0.6, 1], knock: [0.9, 2], pipeReply: [0.9, 1], pipeVote: [1.6, 1], tin: [2.6, 1], well: [2, 1],
  queue: [1.6, 2], applause: [3.4, 1], whistle: [2.4, 1] }
for (const [list, stereo] of [[hands, true], [placed, false]])
  for (const [cue, [seconds, takes]] of Object.entries(list))
    for (let i = 0; i < takes; i++)
      render('cue_' + cue + (takes > 1 ? i : ''), seconds, (f) => { streetCue(f, neighbourhood, cue, 0) }, { stereo, trigger: 'cue:' + cue })
for (let i = 0; i < 4; i++) render('cue_key' + i, 0.2, (f) => typewriter(f, 0, false), { stereo: true, trigger: 'cue:key' })
render('cue_newline', 1.2, (f) => typewriter(f, 0, true), { stereo: true, trigger: 'cue:newline' })
render('cue_ticket', 1, (f) => turnstile(f, 0), { stereo: true, trigger: 'cue:ticket' })

// The pipe conversation. 293.66 and 440 Hz never change, the landing does.
for (const floor of [1, 2, 3])
  for (const [side, hz] of [['left', 293.66], ['right', 440]])
    for (let i = 0; i < 2; i++) render(`tap${floor}_${side}${i}`, 1, () => tap(floor, hz), { trigger: `pipes.tap:${side}, floor ${floor}`, gain: 1.35 })
for (const floor of [1, 2, 3])
  render(`tap${floor}_reply`, 1, () => {
    const a = tap(floor, 370, 0.62), b = tap(floor, 293.66, 0.51), out = new Float32Array(a.length + Math.round(0.24 * rate))
    a.forEach((x, i) => (out[i + Math.round(0.09 * rate)] += x))
    b.forEach((x, i) => { const at = i + Math.round(0.239 * rate); if (at < out.length) out[at] += x })
    return out
  }, { trigger: `pipes.tap:reply, floor ${floor}`, gain: 1.35 })

// The payoff.
for (let floor = 0; floor < 5; floor++) render('rise' + floor, 1, () => rise(floor), { trigger: 'water.rise, floor ' + floor, source: 'Synthesis made for the remake' })
render('riserFlow', 1, () => flow(6, [[420, 1.1, 0.16], [1150, 1.4, 0.11], [2900, 1.2, 0.05]], 0.5), { trigger: 'water.rise, after', loop: true, source: 'Synthesis made for the remake' })
render('sinkRun', 1, () => flow(5, [[780, 0.8, 0.12], [2400, 0.7, 0.16], [5600, 0.7, 0.1]], 0.7), { trigger: 'water.rise, taps left open', loop: true, source: 'Synthesis made for the remake' })
for (let i = 0; i < 4; i++)
  render('pipeTick' + i, 1.2, (f) => {
    // The metal pipe makes a few short clicks as it cools.
    for (const [k, pitch] of [347, 946, 1285].entries()) {
      f.note('sine', 0, pitch * (0.94 + i * 0.04), 0.79 / (1 + k), 0.083 / (1 + k), 0, 0.993, 0.001)
      if (i % 2) f.note('sine', 0.21, pitch * 1.013, 0.6 / (1 + k), 0.037 / (1 + k))
    }
    f.shot('clang', 0, 0.07, 0, 0.73, undefined, 0.45)
    return room(mono(f.out), floors[1].room)
  }, { category: 'ambience', group: 'ambience', trigger: 'bed:stairwell' })

for (const kind of ['tree', 'bench', 'stall', 'crate', 'barrier', 'rubble', 'planter', 'monument', 'bollard', 'glass', 'shelter', 'signal', 'pole', 'cabinet', 'bin', 'barrel', 'wreck', 'water'])
  for (let i = 0; i < 2; i++) {
    // Same recipe in the original for these, so one pair serves all of them.
    const twin = { bench: 'crate', stall: 'crate', rubble: 'barrier', planter: 'barrier', monument: 'barrier', bollard: 'barrier', cabinet: 'pole', barrel: 'bin' }[kind]
    if (!twin) render(`break_${kind}${i}`, kind === 'tree' ? 2.6 : 2.4, (f) => breakSound(f, kind, 0, 0.7, 0, 9 + 9 * i), { trigger: 'break:' + kind })
  }

for (const kind of ['bearRoar', 'bearSnarl', 'bearSwipe', 'bearHurt', 'bowDraw', 'bowShot', 'arrowHit', 'spray'])
  for (let i = 0; i < (kind.startsWith('bear') ? 2 : 1); i++)
    render(kind + (kind.startsWith('bear') ? i : ''), 2.4, (f) => { new WildSounds(f).play(kind, 0, 1, 0, 0) }, { category: 'action', trigger: 'action:' + kind })
render('wings', 1.6, (f) => {
  // The original's flock: five birds, each slowing as it leaves.
  const { samples, frames } = recording('fxBird')
  for (let b = 0; b < 5; b++) {
    const start = 0.064 + b * (0.031 + Math.random() * 0.022), length = 0.83 + Math.random() * 0.35, speed = 0.972 + Math.random() * 0.122, close = 0.39 - 0.036 * b
    for (let i = 0, p = (b % 3) * 0.15 * rate; i < length * rate; i++) {
      const t = i / rate, env = t < 0.14 ? close : close * 0.015 ** ((t - 0.14) / (length - 0.14))
      p = (p + speed * 0.91 ** (t / length)) % frames
      f.add(start, i, samples[Math.floor(p)] * env, 0)
    }
  }
}, { trigger: 'action:wings' })

// Radio furniture around spoken lines
render('militiaOpen', 0.3, (f) => { f.burst(0, 1640, 0.15, 0.15); f.note('sine', 0, 1094, 0.12, 0.056, 0, 1, 0.011); f.note('sine', 0.065, 1513, 0.14, 0.048, 0, 1, 0.014) }, { category: 'squelch', group: 'voices', trigger: 'before a Miliția line' })
render('militiaClose', 0.2, (f) => f.burst(0, 1850, 0.11, 0.14), { category: 'squelch', group: 'voices', trigger: 'after a Miliția line' })
render('pirateOpen', 0.7, (f) => { f.shot('unlatch', 0, 0.19, -0.31, 1.21, undefined, 0.16); f.burst(0, 2240, 0.56, 0.19, 0.33); f.note('sine', 0.033, 574, 0.27, 0.058, 0.15, 1.9, 0.018) }, { stereo: true, category: 'squelch', group: 'radio', trigger: 'before a Radio 89,9 bulletin' })
render('claps', 0.5, (f) => {
  for (const [delay, gain, pan] of [[0, 0.61, -0.12], [0.08, 0.16, 0.41], [0.19, 0.082, -0.39]]) {
    f.burst(delay, 1180, 0.088, gain, pan, undefined, 0.001)
    f.burst(delay + 0.006, 2960, 0.084, 0.67 * gain, pan, undefined, 0.002)
    f.burst(delay + 0.011, 620, 0.149, 0.64 * gain, pan, undefined, 0.002)
  }
}, { stereo: true, category: 'tape', group: 'voices', trigger: 'tape 9, at 8.56 s' })

// Small life in rooms and at the port
render('menuFocus', 0.06, (f) => { f.burst(0, 2350, 0.022, 0.11, 0, undefined, 0.001); f.note('sine', 0, 1240, 0.035, 0.022, 0, 0.92, 0.001) }, { stereo: true, category: 'menu', trigger: 'cue:menuFocus' })
render('menuConfirm', 0.2, (f) => { f.note('sine', 0, 172, 0.13, 0.3, 0, 0.55, 0.002); f.burst(0, 640, 0.07, 0.42, 0, undefined, 0.002); f.burst(0.014, 2700, 0.03, 0.1, 0, undefined, 0.001) }, { stereo: true, category: 'menu', trigger: 'cue:menuConfirm' })
for (const [id, pitch] of [['clockTick', 1814], ['clockTock', 1462]])
  render(id, 0.1, (f) => { f.burst(0, pitch, 0.032, 0.07, 0, undefined, 0.001); f.note('sine', 0, pitch / 2.1, 0.053, 0.028, 0, 0.91, 0.001) }, { category: 'ambience', group: 'ambience', trigger: 'bed:clock' })
render('powerOn', 0.4, (f) => { f.shot('unlatch', 0, 0.24, 0, 1.43, undefined, 0.19); f.note('sine', 0, 61, 0.29, 0.105, 0, 1.62) }, { trigger: 'cue:powerOn' })
render('powerOff', 0.4, (f) => { f.shot('unlatch', 0, 0.24, 0, 0.87, undefined, 0.19); f.note('sine', 0, 146, 0.29, 0.105, 0, 0.39) }, { trigger: 'cue:powerOff' })
render('shipHorn', 4.2, (f) => {
  for (const pitch of [98, 123, 146, 196.8]) {
    const gain = (pitch > 160 ? 0.024 : 0.061) * 2.4
    f.note('triangle', 0, pitch, 1.63, gain, 0, 0.983, 0.24, undefined, true)
    f.note('sine', 0.46, pitch, 1.94, gain * 0.4, 0, 1, 0.33, undefined, true)
  }
}, { category: 'ambience', group: 'ambience', trigger: 'bed:port' })
render('dieStamp', 0.9, (f) => { f.shot('bang', 0, 0.29, 0, 0.69, undefined, 0.46); f.note('sine', 0, 121, 0.26, 0.165, 0, 0.52, 0.002); f.burst(0.257, 2217, 0.47, 0.139, 0, undefined, 0.043) }, { trigger: 'bed:press' })
render('drip', 0.5, (f) => { f.note('sine', 0, 620, 0.06, 0.12, 0, 1.9, 0.001); f.note('sine', 0.05, 1180, 0.09, 0.05, 0, 1.3, 0.001); return room(mono(f.out), floors[1].room) }, { category: 'ambience', group: 'ambience', trigger: 'bed:stairwell', source: 'Synthesis made for the remake' })
// Lifting a car off a joint or a tyre going, for people outside it
render('tyreBurst', 0.9, (f) => { f.burst(0, 420, 0.09, 0.9, 0, undefined, 0.001); f.burst(0.004, 2600, 0.42, 0.5, 0, undefined, 0.002); f.note('sine', 0, 96, 0.2, 0.5, 0, 0.5, 0.001) }, { trigger: 'vehicle.tyre', source: 'Synthesis made for the remake' })

for (const id of Object.keys(manifest.cues)) if (manifest.cues[id].bank === 'foley') delete manifest.cues[id]
for (const cue of Object.values(made)) { if (manifest.cues[cue.id]) throw Error('Duplicate cue ' + cue.id); manifest.cues[cue.id] = cue }
writeFileSync(join(root, 'Data/audio/cues.json'), JSON.stringify(manifest, null, 1) + '\n')
console.log(`${Object.keys(made).length} composites, ${Object.values(made).reduce((a, c) => a + c.duration, 0).toFixed(0)} s`)
