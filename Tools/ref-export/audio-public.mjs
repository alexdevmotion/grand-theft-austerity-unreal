#!/usr/bin/env node
/**
 * Make a replacement for every cue whose recording may not be published as a file, and write it to SourceArt/Audio.
 *
 *   node --experimental-transform-types Tools/ref-export/audio-public.mjs
 *
 * The original's music and most of its effects came from ElevenLabs, whose terms allow them inside a game but not
 * as standalone files. An earlier release of the original (0b3ee63) had the same places, songs and actions made
 * from CC0 recordings, CC0 instrument notes and its own synthesis. This script cuts those takes from that release,
 * runs its cue functions and its score offline, and fills the few gaps with synthesis written here.
 *
 * GTA_REFERENCE must be a Git checkout of the original. Run audio-cues.mjs first, then
 * audio-foley.mjs and audio-vehicles.mjs, which build on these files.
 */
import { spawnSync } from 'node:child_process'
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { registerHooks, stripTypeScriptTypes } from 'node:module'
import { homedir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'
import { loudness, rate, wav } from './audio-wav.mjs'
import { Offline, biquad, flow, mono, noise, seedWith } from './audio-offline.mjs'

const revision = '0b3ee63f996ab412c7d69f95ae0102004bf54186'
const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..')
const reference = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
const old = join(root, 'Local/Audio/release-0b3ee63')
if (!existsSync(join(old, 'src/audio/field.mp3'))) {
  // A shallow checkout has no history, so ask the repository it came from for this one revision.
  mkdirSync(old, { recursive: true })
  const run = spawnSync('sh', ['-ec', `
    from=$(git -C "$1" cat-file -e "$2" 2>/dev/null && echo "$1" || git -C "$1" remote get-url origin)
    git init -q --bare "$3/history"
    git -C "$3/history" fetch -q --depth 1 "$from" "$2"
    git -C "$3/history" archive "$2" src > "$3/src.tar"
    tar -xf "$3/src.tar" -C "$3"
    rm -rf "$3/history" "$3/src.tar"`, 'sh', reference, revision, old])
  if (run.status) throw Error('Could not read release ' + revision + '\n' + run.stderr)
}

// The bundler resolves recordings to addresses and JSON to modules. Node needs telling.
registerHooks({
  resolve: (name, context, next) => (name.endsWith('.mp3?url') ? { url: 'data:text/javascript,export default ""', shortCircuit: true } : next(name, context)),
  load: (url, context, next) =>
    url.startsWith('file:') && url.endsWith('.json')
      ? { format: 'module', source: 'export default ' + readFileSync(fileURLToPath(url), 'utf8'), shortCircuit: true }
      : next(url, context),
})
const load = (path) => import(pathToFileURL(join(old, 'src/audio', path)).href)
const { hz, variation } = await load('field.ts')
const { Score } = await load('score.ts')
const { CharacterMusic, streetCue } = await load('signatures.ts')
const { activitySound, typewriter } = await load('tape.ts')
const { Announcer, ident } = await load('broadcast.ts')
const { forge } = await load('iron.ts')
const { signalTake } = await load('flare.ts')
const { bottleTake } = await load('bottles.ts')
const { volleyTake } = await load('volley.ts')
const { waterTake } = await load('water-sounds.ts')
const { wingbeats } = await load('wings.ts')
const { siren } = await load('dispatch.ts')

/** A method of the old `Sound` class, or a private function, as a plain function. */
function borrow(file, from, to, name, scope = {}) {
  const text = readFileSync(join(old, 'src', file), 'utf8')
  const start = text.indexOf(from), end = text.indexOf(to, start)
  if (start < 0 || end < 0) throw Error('No ' + name + ' in ' + file)
  let body = text.slice(start, end)
  if (!body.startsWith('function')) body = 'function ' + body.trim()
  return Function(...Object.keys(scope), stripTypeScriptTypes(body) + '\nreturn ' + name)(...Object.values(scope))
}
const action = borrow('audio.ts', 'action(kind: Action', '\n  cue(event: Cue', 'action', { variation, attenuation: () => 1 })
const cue = borrow('audio.ts', 'cue(event: Cue', '\n  /** Map replay', 'cue', { hz, variation, streetCue, CharacterMusic, Announcer })
const rotorWash = borrow('audio/foley.ts', 'function rotorWash', '\nclass PassingCar', 'rotorWash')

// ---------------------------------------------------------------- the old banks

const banks = {}
const cuts = {}
for (const bank of ['field', 'plan', 'metro', 'peco', 'summer', 'family', 'mountain/pass'])
  for (const [id, [start, length, pitch = 1]] of Object.entries(JSON.parse(readFileSync(join(old, `src/audio/${bank}.json`), 'utf8'))))
    if (pitch === 1) cuts[id] = { bank, start, length }
function decode(bank) {
  if (banks[bank]) return banks[bank]
  const path = join(old, `src/audio/${bank}.mp3`)
  const channels = +spawnSync('ffprobe', ['-v', 'error', '-show_entries', 'stream=channels', '-of', 'csv=p=0', path], { encoding: 'utf8' }).stdout.trim()
  const run = spawnSync('ffmpeg', ['-v', 'error', '-i', path, '-ar', String(rate), '-f', 'f32le', '-'], { maxBuffer: 2 ** 31 })
  if (run.status) throw Error(run.stderr.toString())
  const copy = new Uint8Array(run.stdout), samples = new Float32Array(copy.buffer, 0, copy.length >> 2)
  let pulse = 1
  for (let i = 1; i < rate * 0.12; i++) if (Math.abs(samples[i * channels]) > Math.abs(samples[pulse * channels])) pulse = i
  return (banks[bank] = { samples, channels, delay: pulse - Math.round(0.05 * rate) })
}
const taken = new Map()
function recording(id) {
  if (taken.has(id)) return taken.get(id)
  if (!cuts[id]) throw Error(`No ${id} in release ${revision}`)
  const { bank, start, length } = cuts[id], { samples, channels, delay } = decode(bank)
  const from = Math.round(start * rate) + delay, frames = Math.round(length * rate)
  const take = { samples: samples.slice(from * channels, (from + frames) * channels), channels, frames }
  taken.set(id, take)
  return take
}
Offline.recording = recording

// ---------------------------------------------------------------- where each take comes from

const freesound = { start: 401558, stop: 401557, horn: 871628, bell: 497561, door: 724095, skid: 71738, scrape: 697758, clang: 697758,
  bump: 151624, crumple: 420356, smash: 592388, glass: 877216, shards: 778603, punch: 348243, thunder: 717907, rain: 522129,
  wind: 518459, fire: 363092, airBrake: 801435, airHorn: 174819, mill: 249636 }
for (let i = 0; i < 7; i++) Object.assign(freesound, { ['step' + i]: 546827, ['wet' + i]: 548384, ['snow' + i]: 451962 })
const versilian = 'the Versilian VSCO 2 Community Edition and Versilian Community Sample Library'
const sung = new Set(['pop', 'folk', 'anthem', 'colind', 'tramHora', 'summerTrain', 'winterPortrait'])
const played = new Set(['march', 'rooftops', 'carousel', 'supper', 'summerRing', 'passSong'])
function origin(id) {
  if (freesound[id]) return ['cc0', 'CC0-1.0', `https://freesound.org/s/${freesound[id]}/`]
  if (id === 'rail') return ['cc0', 'CC0-1.0', 'A brake drum from the Versilian Community Sample Library']
  if (sung.has(id)) return ['piper', 'Project original', `Composed for the original game, played with ${versilian} (CC0-1.0) and synthesis, with voices from Piper ro_RO-mihai (CC0-1.0 dataset)`]
  if (played.has(id)) return ['cc0', 'Project original', `Composed for the original game, played with ${versilian} (CC0-1.0) and synthesis`]
  return ['synthesis', 'Project original', 'Synthesis made for the original game']
}

// ---------------------------------------------------------------- rendering

/** 24 kHz takes from the old equipment synths. */
function upsample(x, from = 24000) {
  const out = new Float32Array(Math.floor(((x.length - 1) * rate) / from)), air = biquad('lowpass', from * 0.45, 0.7)
  for (let i = 0; i < out.length; i++) { const p = (i * from) / rate, k = Math.floor(p); out[i] = air(x[k] + (x[k + 1] - x[k]) * (p - k)) }
  return out
}
const fresh = (seconds, play) => { const f = new Offline(seconds); play(f); return f }
const layered = (seconds, play) => () => mono(fresh(seconds, play).out)
const act = (kind, seconds = 1.6) => layered(seconds, (f) => {
  const silent = { cheer() {} }
  action.call({ sound: { f, foley: { room: f.space }, neighbourhood: silent }, lastGlass: -9 }, kind)
})
const event = (kind, seconds = 1.6, stereo = false) => () => {
  const f = fresh(seconds, (f) => cue.call({ sound: { f, foley: {} }, lastDispatch: -9, silence() {}, announcer: { defer() {} } }, kind))
  return stereo ? f.out : mono(f.out)
}
const street = (kind, seconds) => layered(seconds, (f) => { streetCue(f, { supper() {} }, kind, 0) })
const job = (kind) => layered(1.8, (f) => activitySound(f, kind, 0))

/** One turn of the wheel: notes that ring past the end come round again at the start. */
function score(mix, heat, steps, bpm) {
  return () => {
    const seconds = (steps * 15) / bpm, f = new Offline(seconds + 7), band = new Score(f)
    let limit = seconds + 0.06
    // The scheduler looks a quarter of a second ahead. Stop it on the bar.
    const { shot, note, burst } = f
    for (const [name, fn] of Object.entries({ shot, note, burst }))
      f[name] = function (...args) { const at = name === 'burst' ? args[0] : args[1]; return at < limit - 0.001 ? fn.apply(f, args) : 0 }
    for (let now = 0; now < seconds; now += 0.1) band.update(now, mix, heat)
    const n = Math.round(seconds * rate), first = Math.round(0.06 * rate), out = new Float32Array(n * 2)
    for (let i = first; i < f.frames; i++) for (let c = 0; c < 2; c++) out[((i - first) % n) * 2 + c] += f.out[i * 2 + c]
    return out
  }
}

/** The two-tone horn holds each note for 0.53 s. Two of them make a loop. */
const patrol = () => {
  const { getChannelData, hz: from } = siren(new Offline(1).ctx, false)
  return upsample(getChannelData(0).slice(0, Math.round(1.06 * from) + 1), from)
}
/** The Ministry van winds up and down. The pitch is trimmed so that one turn is a whole number of cycles. */
const van = () => {
  const n = Math.round(2.93 * rate), out = new Float32Array(n)
  const trim = Math.round((348 + 112.5) * 2.93) / ((348 + 112.5) * 2.93)
  let phase = 0
  for (let i = 0; i < n; i++) {
    const t = i / rate
    phase += (2 * Math.PI * trim * (348 + 225 * (0.5 - 0.5 * Math.cos((2 * Math.PI * t) / 2.93)))) / rate
    out[i] = Math.sin(phase) + 0.27 * Math.sin(phase * 2) + 0.085 * Math.sin(phase * 3)
  }
  return out
}
const helicopter = () => { const { getChannelData, hz: from } = rotorWash(new Offline(1).ctx); return upsample(getChannelData(0), from) }

function phone(f) {
  // Two gongs a little apart, struck in turn by one clapper.
  for (let i = 0; i < 38; i++) {
    const t = i * 0.041, side = i % 2 ? 1.19 : 1
    for (const [pitch, gain, ring] of [[1046, 0.1, 0.34], [2093 * 1.007, 0.06, 0.2], [3270, 0.035, 0.11]]) f.note('sine', t, pitch * side, ring, gain, 0, 1, 0.001)
    f.burst(t, 3900, 0.012, 0.05, 0, undefined, 0.001)
  }
  for (const pitch of [1046, 1245]) f.note('sine', 1.56, pitch, 0.86, 0.09, 0, 0.999, 0.001)
}
function gravel(f) {
  for (let i = 0; i < 42; i++) {
    const t = 0.42 * Math.random() ** 1.4
    f.burst(t, 1700 + 3600 * Math.random(), 0.012 + 0.03 * Math.random(), 0.05 + 0.13 * Math.random() * (1 - t), 0, undefined, 0.001)
  }
  f.burst(0, 480, 0.2, 0.2, 0, undefined, 0.02)
}
function pistol(f) {
  f.burst(0, 1900, 0.05, 0.95, 0, undefined, 0.0006)
  f.burst(0.001, 640, 0.19, 0.8, 0, undefined, 0.001)
  f.note('sine', 0, 168, 0.17, 0.7, 0, 0.34, 0.001)
  f.shot('bang', 0, 0.55, 0, 0.92)
  // The fronts of two blocks answer.
  for (const [at, gain] of [[0.093, 0.16], [0.171, 0.11], [0.29, 0.06]]) f.burst(at, 780, 0.34, gain, 0, undefined, 0.012)
}

const recipes = {
  sirenCar: patrol, sirenVan: van, rotor: helicopter,
  streetTires: () => flow(7, [[170, 0.6, 0.5], [560, 0.7, 0.36], [1350, 0.8, 0.12]], 0.25),
  wheelsWet: () => flow(6, [[420, 0.6, 0.2], [1900, 0.5, 0.2], [5200, 0.5, 0.2]], 0.35),
  punchAlt: layered(0.9, (f) => { f.shot('punch', 0, 0.7, 0, 0.83); f.shot('frame', 0.009, 0.36, 0, 1.05); f.burst(0.004, 420, 0.1, 0.3, 0, undefined, 0.002) }),
  patrolAim: layered(0.7, (f) => { f.burst(0, 1100, 0.17, 0.2, 0, undefined, 0.07); f.shot('unlatch', 0.13, 0.42, 0, 1.52, undefined, 0.12); f.shot('unlatch', 0.24, 0.3, 0, 1.9, undefined, 0.09) }),
  patrolFire: layered(1.2, pistol),
  patrolImpact: layered(0.8, (f) => { f.burst(0, 3100, 0.05, 0.6, 0, undefined, 0.0006); f.shot('clang', 0, 0.4, 0, 1.7, undefined, 0.3); f.note('sine', 0.01, 2350, 0.38, 0.09, 0, 0.42, 0.002); f.shot('shards', 0.07, 0.25, 0, 0.7) }),
  stamp: event('stamp', 0.8), spotted: event('spotted', 0.8), escaped: event('escaped', 1.8), tune: event('tune', 0.7),
  delivered: layered(0.9, (f) => { f.shot('paperFold', 0, 0.39, -0.22, 1.36, undefined, 0.47); f.shot('frame', 0.14, 0.47, 0.13, 1.33, undefined, 0.27); f.burst(0.15, 848, 0.095, 0.26, 0.12, undefined, 0.002) }),
  fxTv: street('tvOn', 0.9), fxPhone: layered(2.5, phone), fxKey: layered(0.3, (f) => typewriter(f, 0, false)),
  fxLever: layered(1.1, (f) => {
    f.shot('frame', 0, 0.42, 0, 0.8, undefined, 0.24)
    f.shot('scrape', 0.05, 0.3, 0, 0.86, undefined, 0.36)
    for (let i = 0; i < 6; i++) f.shot('unlatch', 0.1 + i * 0.055, 0.12, 0, 1.4 + 0.04 * i, undefined, 0.06)
    f.shot('slam', 0.46, 0.4, 0, 0.9)
  }),
  fxCamera: street('shutter', 0.8),
  fxSteam: layered(1.8, (f) => { f.burst(0, 3400, 1.5, 0.4, 0, undefined, 0.05); f.burst(0.02, 1300, 1.1, 0.2, 0, undefined, 0.09); f.note('sine', 0, 74, 0.3, 0.16, 0, 0.7, 0.004) }),
  fxStatic: () => {
    const out = flow(1.76, [[1500, 0.5, 0.2], [4300, 0.6, 0.22]], 1.2)
    for (let i = 0; i < 70; i++) { const at = Math.floor(Math.random() * (out.length - 300)), gain = 0.5 * Math.random(); for (let k = 0; k < 240; k++) out[at + k] += noise() * gain * Math.exp(-k / 45) }
    return out
  },
  fxPress: job('press'), fxPower: job('power'), fxMeter: job('taxi'), fxFinish: job('rally'), fxVhs: job('video'), fxCassette: job('tape'),
  fxWiper: layered(0.7, (f) => { f.burst(0, 900, 0.48, 0.24, 0, undefined, 0.22); f.burst(0.05, 2600, 0.36, 0.06, 0, undefined, 0.2); f.shot('frame', 0.5, 0.22, 0, 1.7, undefined, 0.08); f.note('sine', 0.5, 118, 0.09, 0.16, 0, 0.7, 0.002) }),
  fxKnock: layered(0.5, (f) => { f.shot('frame', 0, 0.29, 0, 0.82, undefined, 0.129); f.burst(0, 729, 0.081, 0.32, 0, undefined, 0.001); f.note('sine', 0, 192, 0.22, 0.17, 0, 0.86, 0.001); f.note('sine', 0.016, 411, 0.13, 0.071, 0, 0.91, 0.001) }),
  fxPhoneDown: layered(0.6, (f) => { f.shot('frame', 0, 0.4, 0, 1.5, undefined, 0.12); f.shot('unlatch', 0.02, 0.4, 0, 1.1, undefined, 0.2); for (const p of [1046, 1245]) f.note('sine', 0.03, p, 0.42, 0.028, 0, 1, 0.001) }),
  fxGravel: layered(0.6, gravel),
  fxShift: layered(0.6, (f) => { f.shot('unlatch', 0, 0.5, 0, 0.77); f.shot('frame', 0.07, 0.24, 0, 0.9, undefined, 0.16); f.note('sine', 0.075, 131, 0.14, 0.2, 0, 0.42, 0.002) }),
  fxBird: () => { const one = upsample(wingbeats()), out = new Float32Array(Math.round(1.5 * rate)); for (let i = 0; i < out.length; i++) out[i] = one[Math.floor(i * (1.05 - 0.12 * (i / out.length))) % one.length] * Math.min(1, i / 900) * (1 - i / out.length) ** 1.3; return out },
  news: () => fresh(1.6, (f) => ident(f, 0)).out,
  stingStart: event('start', 3, true), stingMission: event('mission', 2, true), stingWin: event('win', 2.6, true), stingFail: event('fail', 2.2, true),
  stingMedal: event('medal', 1.6, true), stingPing: event('ping', 1, true), stingDelivered: event('delivered', 2, true),
  streets: score('city', 0, 256, 72), bulevard: score('avenue', 1, 512, 108), nocturne: score('nocturne', 0, 256, 84),
  hora: score('hora', 0, 256, 138), pirate: score('pirate', 1, 384, 120), pursuit: score('avenue', 5, 256, 108),
}
for (const kind of ['jump', 'land', 'swing', 'heavy', 'block', 'parry', 'dodge', 'hurt', 'scuffle', 'scatter', 'arc', 'pulse', 'shock', 'empty', 'charge', 'repair', 'switch', 'doorOpen', 'doorShut'])
  recipes[kind] = act(kind, 2.2)
for (const [take, kinds] of [
  [forge, ['ironDraw', 'ironSwing', 'ironHit', 'ironGuard']], [signalTake, ['flareDraw', 'flareFire', 'flareBloom', 'flareLoad']],
  [bottleTake, ['bottles', 'returns']], [volleyTake, ['serveBall', 'setBall', 'spikeBall', 'sandBall', 'beachPoint']],
  [waterTake, ['pushboat', 'buoy', 'lap', 'hand', 'blade', 'sweep', 'lift', 'air', 'timber', 'plate', 'landboat', 'lifeguard']],
]) for (const kind of kinds) recipes['gear_' + kind] = () => upsample(take(kind))
const written = new Set(['streetTires', 'wheelsWet', 'punchAlt', 'patrolAim', 'patrolFire', 'patrolImpact', 'fxPhone', 'fxLever', 'fxSteam', 'fxStatic', 'fxWiper', 'fxKnock', 'fxPhoneDown', 'fxGravel', 'fxShift'])
const music = new Set(['streets', 'bulevard', 'nocturne', 'hora', 'pirate', 'pursuit', 'stingStart', 'stingMission', 'stingWin', 'stingFail', 'stingMedal', 'stingPing', 'stingDelivered'])

// ---------------------------------------------------------------- the list

/** As loud as the recording it stands in for, so that `level` suits both. Only the peaks bend. */
function master(x, channels, target) {
  for (let pass = 0; pass < 3; pass++) {
    const gain = 10 ** ((target - loudness(x, channels)) / 20)
    for (let i = 0; i < x.length; i++) { const y = x[i] * gain, a = Math.abs(y); x[i] = a < 0.55 ? y : Math.sign(y) * (0.55 + 0.36 * Math.tanh((a - 0.55) / 0.36)) }
  }
}
function trim(x, channels) {
  let peak = 0
  for (const v of x) peak = Math.max(peak, Math.abs(v))
  let end = x.length
  while (end > channels && Math.abs(x[end - 1]) < peak * 0.0016) end--
  return x.slice(0, Math.ceil(end / channels) * channels)
}

// Too short to measure as loud as they are.
const louder = { fxKey: 6, fxKnock: 6 }
const path = join(root, 'Data/audio/cues.json')
const manifest = JSON.parse(readFileSync(path, 'utf8'))
let count = 0, seconds = 0
for (const cue of Object.values(manifest.cues)) {
  if (cue.original?.origin !== 'elevenlabs' || cue.bank === 'foley') continue
  const { id } = cue, loop = !!cue.original.loop
  seedWith(id)
  let samples, channels
  if (recipes[id]) {
    samples = recipes[id]()
    channels = cue.bank === 'score' ? 2 : 1
    if (!loop) samples = trim(samples, channels)
  } else ({ samples, channels } = recording(id))
  samples = Float32Array.from(samples)
  const frames = samples.length / channels
  if (!loop) {
    const release = Math.round(Math.min((frames / rate) * 0.3, 0.12) * rate)
    for (let i = 0; i < release; i++) for (let c = 0; c < channels; c++) samples[(frames - release + i) * channels + c] *= 1 - i / release
  }
  master(samples, channels, cue.original.lufs + (louder[id] ?? 0))
  wav(join(root, cue.file), samples, channels)
  const [kind, licence, source] = !recipes[id] ? origin(id)
    : music.has(id) ? ['cc0', 'Project original', `Composed for the original game, played with ${versilian} (CC0-1.0) and synthesis`]
    : ['synthesis', 'Project original, with CC0-1.0 recordings in some layers', `Synthesis made for the ${written.has(id) ? 'remake' : 'original game'}`]
  cue.duration = +(frames / rate).toFixed(4)
  Object.assign(cue, { loop: loop ? [0, cue.duration] : null, channels, lufs: +loudness(samples, channels).toFixed(1), origin: kind, licence, source })
  count++
  seconds += cue.duration
}
writeFileSync(path, JSON.stringify(manifest, null, 1) + '\n')
console.log(`${count} replacements, ${seconds.toFixed(0)} s`)
