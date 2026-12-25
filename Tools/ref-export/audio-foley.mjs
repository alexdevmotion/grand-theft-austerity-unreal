#!/usr/bin/env node
/**
 * Render the sounds the original layers in Web Audio, and the few the remake adds, to SourceArt/Audio/foley.
 *
 *   node --experimental-transform-types Tools/ref-export/audio-foley.mjs
 *
 * Runs the original's own cue functions against a small offline stand-in for its `Field`: the same shots, noise
 * bursts and notes, mixed to a buffer instead of an audio context. Run audio-cues.mjs and audio-public.mjs first.
 *
 * A composite that layers a recording from ElevenLabs is made twice: from the replacements for SourceArt, and from
 * the originals for Local/Audio/original/foley, which Git ignores. `uses` lists the recordings in each composite.
 */
import { existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'
import { loudness, rate, wav } from './audio-wav.mjs'
import { Offline, biquad, flow, mono, noise, readWav, room, seedWith } from './audio-offline.mjs'

const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..')
const reference = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
const load = (path) => import(pathToFileURL(join(reference, 'src', path)).href)
const { streetCue } = await load('audio/signatures.ts')
const { breakSound } = await load('audio/breaks.ts')
const { typewriter } = await load('audio/tape.ts')
const { turnstile } = await load('audio/metro.ts')
const { WildSounds } = await load('audio/wild.ts')
const manifest = JSON.parse(readFileSync(join(root, 'Data/audio/cues.json'), 'utf8'))

const pcm = new Map(), used = new Set()
/** The takes a composite may layer, from the tracked files or from the local originals. */
const takes = (local) => (id) => {
  const cue = manifest.cues[id]
  if (!cue) throw Error('No cue ' + id)
  used.add(id)
  const { file, channels } = local ? cue.original ?? cue : cue
  if (!pcm.has(file)) pcm.set(file, readWav(join(root, file), channels))
  return pcm.get(file)
}

// ---------------------------------------------------------------- pipes and water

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

// ---------------------------------------------------------------- the list

const made = {}
const local = Object.values(manifest.cues).some((c) => c.original && existsSync(join(root, c.original.file)))
/** Level is already in the file, so play it at 1. */
function save(id, file, samples, channels, loop, gain, level) {
  let peak = 0
  for (let i = 0; i < samples.length; i++) peak = Math.max(peak, Math.abs((samples[i] *= gain)))
  if (!(peak > 0.001)) throw Error(id + ' is silent')
  // Both versions of a composite are played at the level of the public one.
  level ??= Math.max(1, peak / 0.9)
  const bend = peak / level > 0.98
  for (let i = 0; i < samples.length; i++) samples[i] = bend ? 0.95 * Math.tanh(samples[i] / level / 0.95) : samples[i] / level
  if (!loop) {
    // Trim the silent end
    let end = samples.length / channels
    while (end > 1 && Math.abs(samples[(end - 1) * channels]) < 0.00015 && Math.abs(samples[end * channels - 1]) < 0.00015) end--
    samples = samples.slice(0, Math.min(samples.length, Math.max(end, 480) * channels))
    const n = samples.length / channels, release = Math.min(n, 0.03 * rate)
    for (let i = 0; i < release; i++) for (let c = 0; c < channels; c++) samples[(n - 1 - i) * channels + c] *= i / release
  }
  const duration = +(samples.length / channels / rate).toFixed(4)
  wav(join(root, file), samples, channels)
  return [{ file, duration, loop: loop ? [0, duration] : null, channels, lufs: +loudness(samples, channels).toFixed(1) }, level]
}
rmSync(join(root, 'SourceArt/Audio/foley'), { recursive: true, force: true })
function render(id, seconds, play, { stereo = false, category = 'foley', group = 'effects', trigger, loop = false,
  source = 'Synthesis made for the original game, rendered offline', gain = 1 } = {}) {
  const channels = stereo ? 2 : 1
  const samples = (from) => {
    seedWith(id)
    used.clear()
    Offline.recording = takes(from)
    const f = new Offline(seconds), result = play(f)
    return result instanceof Float32Array ? result : stereo ? f.out : mono(f.out)
  }
  const [{ file, duration, loop: turn, lufs }, level] = save(id, `SourceArt/Audio/foley/${id}.wav`, samples(false), channels, loop, gain)
  const uses = [...used].sort(), stays = uses.some((u) => manifest.cues[u].original)
  let original = manifest.cues[id]?.original
  if (stays && local) {
    const [take] = save(id, `Local/Audio/original/foley/${id}.wav`, samples(true), channels, loop, gain, level)
    original = { ...take, origin: 'elevenlabs', licence: 'Project original', source: 'ElevenLabs Sound Effects v3 layered with synthesis made for the original game' }
  }
  const gemini = uses.some((u) => manifest.cues[u].origin === 'gemini')
  if (gemini) throw Error(id + ' layers a voice')
  made[id] = { id, file, asset: `/Game/Audio/Cues/foley/${id}`, bank: 'foley', speaker: '', text: '', english: '', duration,
    loop: turn, channels, lufs, category, group, priority: 40, level: +level.toFixed(3), trigger,
    origin: uses.length ? 'cc0' : 'synthesis', licence: uses.length ? 'Project original, with CC0-1.0 recordings in some layers' : 'Project original',
    source, uses, ...(stays ? { original } : {}) }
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
  const { samples, frames } = Offline.recording('fxBird')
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
