#!/usr/bin/env node
/**
 * Cut the original game's sound banks into one 48 kHz WAV per cue and write Data/audio/cues.json.
 *
 *   node --experimental-transform-types Tools/ref-export/audio-cues.mjs [--json-only]
 *
 * Each bank is one MP3 with a JSON index of [start, length, pitch] in seconds. A pitch of 0.5 marks speech
 * packed at half the sample rate. A sync pulse 50 ms into every bank gives the decoder delay.
 * The 58 Ce Ne Enervează extracts go to Local/Audio/recorder, which Git ignores.
 */
import { spawnSync } from 'node:child_process'
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'

const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..')
const reference = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
const source = join(reference, 'src/audio')
const jsonOnly = process.argv.includes('--json-only')
const rate = 48000

const read = (name) => JSON.parse(readFileSync(join(source, name + '.json'), 'utf8'))
const load = (path) => import(pathToFileURL(join(reference, 'src', path)).href)
const { inEnglish } = await load('audio/english.ts')
const { summerScript } = await load('audio/summer-lines.ts')
const { queueScript } = await load('audio/queue-lines.ts')
const { familyCaptions } = await load('audio/family-lines.ts')
const { paceLines } = await load('carpati/notes.ts')
const { calls } = await load('audio/mountain/lines.ts')
const { tapes, coda } = await load('plan/districts.ts')
const { Wireless } = await load('life/wireless.ts')
const { beachSlot } = await load('audio/beach.ts')

// ---------------------------------------------------------------- script and triggers

const stage = {
  storyBrief: 'brief', storyMeter: 'meter', storyLoad: 'load', storyEscape: 'escape', storyAlex: 'alex',
  storyNicu: 'nicu', storyEvade: 'evade', storyPetition: 'petition', storyTower: 'tower', storyHold: 'hold',
  storyGate: 'gate', storyLift: 'lift', storyDesk: 'desk', storyFree: 'free:city', storyBlock: 'free:block',
}
const airing = { storyAir0: 7, storyAir1: 14, storyAir2: 20 }
const street = {
  lastInLine: 'La coadă', bottles: 'La coadă', bag: 'La coadă', ration: 'La coadă', paperBag: 'La coadă',
  arrival: 'La coadă', ticket: 'La ghișeu', fileCopy: 'La ghișeu', change: 'Clienți', biscuit: 'Clienți',
  coffee: 'Cofetărie', tray: 'Cofetărie', punchClock: 'La uzină', lathe: 'La uzină', bus: 'La uzină',
  clay: 'La masă', polenta: 'La masă',
}
const publicNotice = {
  queue: 'rotation', water: 'district:Cotroceni', train: 'district:Gara de Nord', market: 'district:Obor',
  protest: 'district:Piața Victoriei', parking: 'driving:stopped', collision: 'driving:damaged',
  speeding: 'driving:over 22 m/s', petition: 'driving:horn', runner: 'foot:running', municipal: 'vehicle:13',
  lost: 'vehicle:11', sport: 'vehicle:16', russian: 'vehicle:17', french: 'vehicle:18', delegation: 'vehicle:19',
  indicator: 'vehicle:20', tractor: 'vehicle:21',
}
const jobs = ['press', 'power', 'video', 'taxi', 'rally']
const programme = ['balcony', 'digits', 'orbit', 'future', 'jammer', 'moon', 'lift', 'wedding']
const links = { marchLink: 'march', popLink: 'pop', folkLink: 'folk', anthemLink: 'anthem' }
const recorder = {
  cneIdent: 'station:tuned', cneMorning: 'stage:brief', cneRoad: 'event:escaped', cneApology: 'event:spotted',
  cneDisaster: 'event:partMiss, condition<40', cneRefusal: 'event:fail', cneSuccess: 'event:win',
  cneBlessing: 'event:delivered, place:La masă', cneExact: 'event:stamp', cneMoney: 'event:till, place:Clienți',
  cneOrder: 'event:horn, stars>=3, place:La coadă', cneArmy: 'stars>=5', cneBeach: 'place:litoral',
  cneWires: 'crash, condition 40-90', cneWhistle: 'driving:over 30 m/s', cneFuel: 'peco:drive',
  cneDacia: 'driving:Dacia', cneNorth: 'weather:snow', cneDark: 'flat:blackout', cneInspect: 'shift:inspection',
  cneBananas: 'place:La coadă', cneOfficials: 'place:La ghișeu', cneCourt: 'place:La ghișeu',
  cneReview: 'place:La ghișeu', cneQueue: 'place:Clienți', cneHoliday: 'place:Cofetărie',
  cneStability: 'place:La uzină', cneFormula: 'place:La uzină', cneGrill: 'place:La masă',
}
const beach = { summerID: 'beach:station', summerLost: 'beach:key missing', summerFound: 'beach:key returned',
  summerCourt: 'beach:court', summerDana: 'beach:dedication paid' }

/** Romanian line, speaker, category, priority, playback level and trigger for every spoken cue. */
function spoken() {
  const out = {}
  const add = (id, line, extra) => {
    const bar = line.indexOf('|')
    out[id] = { speaker: bar < 0 ? undefined : line.slice(0, bar), text: bar < 0 ? line : line.slice(bar + 1),
      english: inEnglish(line) ?? '', ...extra }
    if (!out[id].speaker) out[id].speaker = extra.speaker ?? ''
  }
  for (const [id, line] of Object.entries(read('story-lines'))) {
    const heat = /^storyHeat(\d)$/.exec(id)
    const trigger = stage[id] ? 'stage:' + stage[id] : airing[id] ? `broadcast:${airing[id]} s`
      : heat ? (heat[1] === '0' ? 'event:escaped' : 'stars:' + heat[1]) : 'event:retry after a fine'
    add(id, line, { category: 'dialogue', priority: heat ? 60 : 100, level: 0.73, trigger })
  }
  for (const [id, line] of Object.entries(read('voices'))) {
    if (links[id]) add(id, line, { speaker: 'Radio Plan', category: 'radio', priority: 30, level: 0.68, trigger: 'radio:' + links[id] })
    else if (id.startsWith('tv')) add(id, line, { speaker: 'Televizor', category: 'television', priority: 30, level: 0.34, trigger: 'flat:television' })
    else if (id.startsWith('phone')) add(id, line, { category: 'telephone', priority: 80, level: 0.73, trigger: 'flat:telephone' })
    else if (/^line\d/.test(id)) add(id, line, { category: 'dialogue', priority: 70, level: 0.73, trigger: 'milk queue:' + id.slice(4) })
    else if (street[id]) add(id, line, { speaker: street[id], category: 'street', priority: 20, level: 0.45, trigger: 'place:' + street[id] })
    else add(id, line, { category: 'dialogue', priority: 80, level: 0.73, trigger: 'conversation:' + line.split('|')[0] })
  }
  for (const [id, line] of Object.entries(read('bulletins')))
    add(id, line, { speaker: 'Canal 0', category: 'announcement', priority: 25, level: 0.47, trigger: publicNotice[id] })
  for (const [id, line] of Object.entries(read('airwaves'))) {
    if (id === 'left' || id === 'right') add(id, line, { speaker: 'Miliția', category: 'militia', priority: 90, level: 0.91, trigger: 'event:roadblock ' + id })
    else if (id === 'chase') add(id, line, { speaker: 'Miliția', category: 'militia', priority: 60, level: 0.61, trigger: 'stage:evade or stars>=3, any car but the story Dacia' })
    else if (id === 'pa4') add(id, line, { speaker: 'Canal 0', category: 'announcement', priority: 60, level: 0.77, trigger: 'stage:evade or stars>=3 in the story Dacia' })
    else if (id === 'pa5') add(id, line, { speaker: 'Canal 0', category: 'announcement', priority: 60, level: 0.77, trigger: 'stage:gate' })
    else if (id.startsWith('pa')) add(id, line, { speaker: 'Canal 0', category: 'announcement', priority: 25, level: 0.34, trigger: 'rotation' })
    else if (jobs.includes(id)) add(id, line, { speaker: 'Radio 89,9', category: 'pirate', priority: 40, level: 0.62, trigger: 'job finished:' + id })
    else add(id, line, { speaker: 'Radio 89,9', category: 'pirate', priority: 30, level: 0.62, trigger: 'pirate programme:' + programme.indexOf(id) })
  }
  for (const t of [...tapes, coda])
    add('vhs' + t.n, t.voice + '|' + t.transcript, { category: 'tape', priority: 85, level: 0.41, trigger: 'tape:' + t.n })
  for (const [id, line] of Object.entries(read('metro-lines')))
    add(id, line, { speaker: id.startsWith('m2Owner') ? '' : 'Metrou', category: 'metro', level: id.startsWith('m2Owner') ? 0.77 : 0.476,
      priority: id.startsWith('m2Close') ? 75 : id.startsWith('m2Owner') ? 70 : 50,
      trigger: id.startsWith('m2Owner') ? 'lost property:' + id.slice(7, 8) : id.startsWith('m2Close') ? 'train:doors closing'
        : id.startsWith('m2Next') ? 'train:next ' + id.slice(6) : id.startsWith('m2At') ? 'train:at ' + id.slice(4)
        : id === 'm2Line' ? 'platform:idle 92 s' : 'platform:train for ' + id.slice(2) })
  for (const [id, line] of Object.entries(read('peco-lines')))
    add(id, line, { speaker: 'PECO', category: 'street', priority: 70, level: id === 'pecoAfter' ? 0.56 : 0.67, trigger: 'peco:' + id.slice(4) })
  for (const [id, line] of Object.entries(read('nina-lines')))
    add(id, line, { category: 'dialogue', priority: 80, level: 0.73, trigger: 'place:returns window' })
  for (const [id, [line]] of Object.entries(queueScript))
    add(id, line, { category: 'dialogue', priority: 70, level: 0.73, trigger: 'milk queue:reply' })
  for (const [id, [line]] of Object.entries(summerScript))
    add(id, line, { speaker: 'Radio Vacanța', category: 'beach', priority: 30, level: 0.92, trigger: beach[id] })
  for (const [id, line] of Object.entries(calls)) {
    const count = /^pass(One|Two|Three)$/.test(id)
    add(id, line, { speaker: count ? 'Copilot' : 'Telecabină', category: count ? 'codriver' : 'announcement', priority: 90, level: 0.67,
      trigger: count ? 'rally:countdown' : 'cable car:' + id.slice(4) })
  }
  for (const [id, line] of Object.entries(paceLines))
    add(id, line, { speaker: 'Copilot', category: 'codriver', priority: 90, level: 0.67, trigger: 'rally:pace note' })
  for (const [id, line] of Object.entries(read('recorder-lines')))
    add(id, line, { speaker: 'Ce Ne Enervează', category: 'recorder', priority: 28, level: 0.7, trigger: recorder[id] ?? 'station:rotation' })
  return out
}

// ---------------------------------------------------------------- sounds without words

const loops = new Set(('idle low mid high tripleIdle triplePull dieselIdle dieselPull lastunIdle lastunPull lastunRun trabantIdle ' +
  'trabantPull trabantRun loganIntake volgaLow aroPull sportPull sportRun vftsPull vftsRun turboRun v8Idle v8Pull v8Run m3Pull ' +
  'm3Run flatIdle flatPull flatRun spool skid scrape rain wind fire rail streetTires wheelsWet rotor sirenCar sirenVan ' +
  'chatter mill pan turboprop kitchen receiver carousel supper m2Vent m2Escalator m2Converter m2Drive m2Rail m2Brake ' +
  'pecoMotor bulevard nocturne streets pirate pursuit hora summerSea summerRing passWind passFalls passCable').split(' '))
const music = { march: 'radio:plan', pop: 'radio:plan', folk: 'radio:plan', anthem: 'radio:plan', tricolor: 'radio:plan',
  bulevard: 'music:driving', nocturne: 'radio:nocturna, music:tower', streets: 'music:street', pirate: 'radio:89,9',
  pursuit: 'music:pursuit', hora: 'music:rooftop party', rooftops: 'music:opening', colind: 'place:village church',
  carousel: 'place:Luna Park', supper: 'event:ignat', tramHora: 'concert', summerTrain: 'beach:relay', summerRing: 'beach:disco',
  winterPortrait: 'event:family photograph', passSong: 'cable car, rally desk', shortwave: 'flat:shortwave' }
const radioMusic = new Set(['march', 'pop', 'folk', 'anthem', 'tricolor', 'nocturne', 'pirate', 'summerTrain', 'shortwave'])
const engines = /^(idle|low|mid|high|triple(Idle|Pull|Start)|diesel(Idle|Pull|Start)|lastun.*|trabant.*|loganIntake|volgaLow|aroPull|sport(Pull|Run)|vfts.*|turboRun|v8.*|m3.*|flat(Idle|Pull|Run)|spool|flutter|start|stop)$/
const ambient = new Set(('rain wind fire thunder chatter mill crowd gulls belfry dogYard dogReply hens cluck kitchen receiver turboprop ' +
  'm2Vent m2Escalator summerSea passWind passFalls passHawk passThrush passCuckoo passBell passSteeple pigGrass pigSnuffle').split(' '))
const actionLevel = { jump: 0.49, land: 0.73, swing: 0.44, punch: 0.78, punchAlt: 0.78, heavy: 0.88, block: 0.56, parry: 0.55,
  dodge: 0.42, hurt: 0.68, scuffle: 0.47, patrolAim: 0.65, patrolFire: 0.95, patrolImpact: 0.53, scatter: 0.82, arc: 0.51,
  pulse: 0.72, shock: 0.66, empty: 0.31, charge: 0.46, repair: 0.52, glass: 0.84, switch: 0.27, doorOpen: 0.63, doorShut: 0.73,
  gear_ironDraw: 0.34, gear_ironSwing: 0.4, gear_ironHit: 1, gear_ironGuard: 0.62, gear_flareDraw: 0.34, gear_flareFire: 0.63,
  gear_flareBloom: 0.53, gear_flareLoad: 0.32, gear_bottles: 0.32, gear_returns: 0.36 }
const cueLevel = { stingStart: [0.51, 'event:start'], stingMission: [0.47, 'event:mission'], stingDelivered: [0.47, 'event:delivered'],
  stingWin: [0.55, 'event:win'], stingFail: [0.45, 'event:fail'], stingMedal: [0.48, 'event:medal'], stingPing: [0.31, 'event:ping'],
  news: [0.49, 'event:opening titles'], delivered: [0.47, 'event:delivered'], spotted: [0.38, 'event:spotted'],
  escaped: [0.31, 'event:escaped'], tune: [0.38, 'event:tune'], stamp: [0.55, 'event:stamp'], horn: [0.64, 'event:horn'],
  airHorn: [0.64, 'event:horn, heavy vehicle'], cash: [0.61, 'event:till'], belfry: [0.37, 'place:village church'] }
const musicLevel = { streets: 0.19, bulevard: 0.41, nocturne: 0.41, hora: 0.49, pirate: 0.4, pursuit: 0.39, rooftops: 0.44,
  march: 0.49, pop: 0.49, folk: 0.49, anthem: 0.49, tricolor: 0.49, colind: 0.42, supper: 0.57, passSong: 0.322 }
const instruments = new Set(('cello bass spic fiddle violin pizz piano clarinet harp darbuka darbuka2 snare hat kick frame brake bang ' +
  'course48 course57 course64 course72').split(' '))

function wordless(id) {
  if (id in music) return { category: 'music', group: radioMusic.has(id) ? 'radio' : 'music', priority: 10, level: musicLevel[id] ?? 0.45, trigger: music[id] }
  if (id.startsWith('sting') || id === 'news') return { category: 'sting', group: 'music', priority: 40, level: cueLevel[id][0], trigger: cueLevel[id][1] }
  if (instruments.has(id)) return { category: 'instrument', group: 'music', priority: 10, level: 0.3, trigger: 'character motifs, foley layers' }
  if (engines.test(id)) return { category: 'engine', group: 'effects', priority: 30, level: 0.35, trigger: 'vehicle' }
  if (/^siren/.test(id)) return { category: 'siren', group: 'effects', priority: 50, level: id === 'sirenVan' ? 0.216 : 0.197, trigger: id === 'sirenVan' ? 'Ministry van in pursuit' : 'Miliția Dacia in pursuit' }
  if (id === 'rotor') return { category: 'aircraft', group: 'effects', priority: 50, level: 0.45, trigger: 'stars>=4' }
  if (ambient.has(id)) return { category: 'ambience', group: 'ambience', priority: 10, level: cueLevel[id]?.[0] ?? 0.2, trigger: 'place or weather' }
  if (/^(step|wet|snow)\d$/.test(id)) return { category: 'footstep', group: 'effects', priority: 20, level: 0.6, trigger: 'surface:' + { step: 'paving', wet: 'wet', snow: 'snow' }[id.slice(0, -1)] }
  if (/^m2/.test(id)) return { category: 'metro', group: 'effects', priority: 40, level: 0.4, trigger: 'train' }
  if (/^pass/.test(id)) return { category: 'cablecar', group: 'effects', priority: 40, level: 0.26, trigger: 'cable car' }
  if (/^peco/.test(id)) return { category: 'foley', group: 'effects', priority: 40, level: 0.4, trigger: 'peco:pump' }
  return { category: id in actionLevel ? 'action' : 'foley', group: 'effects', priority: 40,
    level: actionLevel[id] ?? cueLevel[id]?.[0] ?? 0.45, trigger: cueLevel[id]?.[1] ?? 'action:' + id.replace('gear_', '') }
}

// ---------------------------------------------------------------- provenance

const cc0 = 'CC0-1.0'
const own = 'Project original'
const freesound = (...ids) => ids.map((id) => 'https://freesound.org/s/' + id + '/').join(' ')
const eleven = [own, 'ElevenLabs Sound Effects v3, generated for the original game']
const score = [own, 'ElevenLabs Music v2.5, generated for the original game']
const versilian = [cc0, 'Versilian VSCO 2 Community Edition and Versilian Community Sample Library']
const recorded = {
  idle: 401552, low: 401556, mid: 401555, high: 401551, unlatch: 558146, slam: 558146, tripleIdle: 170744, triplePull: 584878,
  tripleStart: 170744, dieselIdle: 435656, dieselPull: 680686, dieselStart: 435656, loganIntake: 401555, volgaLow: 401556,
  aroPull: 680686, cash: 452572, glassMilk: 67041, glassBag: 67041, crinkle: 445783, paperFold: 445783, crunch: 543559, pan: 811952,
  crowd: 859009, ringBell: 520998, pigGrass: 612677, pigSnuffle: 612680, gulls: 468080, dogYard: 189895, dogReply: 813116,
  hens: 362069, cluck: 362069,
}
const layered = { lastunIdle: 170744, lastunPull: 170744, lastunRun: 170744, trabantIdle: 584878, trabantPull: 584878, trabantRun: 584878,
  sportPull: 401555, sportRun: 401551, vftsPull: 401556, vftsRun: 401551, turboRun: 401555, v8Idle: 401552, v8Pull: 401556,
  v8Run: 401555, m3Pull: 401555, m3Run: 401551, flatIdle: 401552, flatPull: 401555, flatRun: 401551 }
const songs = new Set(['march', 'pop', 'folk', 'anthem', 'rooftops', 'colind', 'carousel', 'supper', 'tramHora', 'summerTrain', 'summerRing', 'passSong'])
function provenance(bank, id, text) {
  if (bank === 'recorder') return ['Approved for the original game only. Remake use not confirmed.', 'Recorder Talks, Ce Ne Enervează']
  if (id === 'shortwave' || text) return [own, 'Google Gemini Flash TTS, generated for the original game']
  if (id === 'winterPortrait') return [own, 'ElevenLabs Music v2.5 with Google Gemini Flash TTS voices, generated for the original game']
  if (id === 'tricolor') return [cc0, 'New arrangement of Ciprian Porumbescu, 1880 (public domain), on Versilian CC0 instruments']
  if (bank === 'score' || songs.has(id)) return score
  if (recorded[id]) return [cc0, freesound(recorded[id])]
  if (layered[id]) return [cc0, freesound(layered[id]) + ' layered with synthesis made for the original game']
  if (id === 'spool' || id === 'flutter') return [own, 'Synthesis made for the original game']
  if (instruments.has(id)) return versilian
  if (id === 'chatter') return [own, 'Google Gemini Flash TTS crowd layers, generated for the original game']
  return eleven
}

// ---------------------------------------------------------------- cutting

const banks = [['story', 'story'], ['field', 'field'], ['plan', 'plan'], ['score', 'score'], ['metro', 'metro'], ['peco', 'peco'],
  ['shoppers', 'shoppers'], ['nina', 'nina'], ['summer', 'summer'], ['family', 'family'], ['tricolor', 'tricolor'],
  ['shortwave', 'shortwave'], ['mountain', 'mountain/pass'], ['recorder', 'recorder']]

function decode(path, args = []) {
  const probe = spawnSync('ffprobe', ['-v', 'error', '-show_entries', 'stream=sample_rate,channels', '-of', 'csv=p=0', path], { encoding: 'utf8' })
  const [sampleRate, channels] = probe.stdout.trim().split(',').map(Number)
  const run = spawnSync('ffmpeg', ['-v', 'error', '-i', path, ...args, '-f', 'f32le', '-'], { maxBuffer: 2 ** 31 })
  if (run.status) throw Error(run.stderr.toString())
  const copy = new Uint8Array(run.stdout)
  return { samples: new Float32Array(copy.buffer, 0, copy.length >> 2), sampleRate, channels }
}
function pulse({ samples, channels }, seconds) {
  let peak = 0
  for (let i = 1; i < rate * seconds; i++) if (Math.abs(samples[i * channels]) > Math.abs(samples[peak * channels])) peak = i
  return peak
}
function wav(path, samples, channels) {
  const data = Buffer.alloc(44 + samples.length * 2)
  data.write('RIFF', 0); data.writeUInt32LE(36 + samples.length * 2, 4); data.write('WAVEfmt ', 8)
  data.writeUInt32LE(16, 16); data.writeUInt16LE(1, 20); data.writeUInt16LE(channels, 22); data.writeUInt32LE(rate, 24)
  data.writeUInt32LE(rate * channels * 2, 28); data.writeUInt16LE(channels * 2, 32); data.writeUInt16LE(16, 34)
  data.write('data', 36); data.writeUInt32LE(samples.length * 2, 40)
  for (let i = 0; i < samples.length; i++) data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(samples[i] * 32767))), 44 + i * 2)
  mkdirSync(dirname(path), { recursive: true })
  writeFileSync(path, data)
}
/** Integrated loudness, ITU-R BS.1770. Clips shorter than one block are measured whole. */
function loudness(samples, channels) {
  const frames = samples.length / channels
  const power = new Float64Array(frames)
  for (let c = 0; c < channels; c++) {
    let x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, v1 = 0, v2 = 0
    for (let i = 0; i < frames; i++) {
      const x = samples[i * channels + c]
      const y = 1.53512485958697 * x - 2.69169618940638 * x1 + 1.19839281085285 * x2 + 1.69065929318241 * y1 - 0.73248077421585 * y2
      x2 = x1; x1 = x; y2 = y1; y1 = y
      const v = y - 2 * u1 + u2 + 1.99004745483398 * v1 - 0.99007225036621 * v2
      u2 = u1; u1 = y; v2 = v1; v1 = v
      power[i] += v * v
    }
  }
  const block = Math.min(frames, Math.round(rate * 0.4)), hop = Math.max(1, Math.round(rate * 0.1))
  const energies = []
  for (let at = 0; at + block <= frames; at += hop) {
    let sum = 0
    for (let i = at; i < at + block; i++) sum += power[i]
    energies.push(sum / block)
  }
  const lufs = (e) => -0.691 + 10 * Math.log10(Math.max(e, 1e-12))
  const mean = (list) => list.reduce((a, b) => a + b, 0) / Math.max(1, list.length)
  const audible = energies.filter((e) => lufs(e) > -70)
  const gate = lufs(mean(audible)) - 10
  return lufs(mean(audible.filter((e) => lufs(e) > gate)))
}

const words = spoken()
const captions = {
  shortwave: (() => {
    const set = new Wireless(), out = []
    set.tune(6)
    for (const at of [0.3, 3.13, 8.9, 14.14, 18.08]) {
      set.tune(6, at + 0.01)
      const [text, english] = set.caption
      out.push({ start: at, end: 0, text, english })
    }
    out.forEach((line, i) => (line.end = out[i + 1]?.start ?? set.duration))
    return out
  })(),
  winterPortrait: familyCaptions.map((c) => ({ ...c, english: inEnglish(c.text) ?? '' })),
  anthem: [1, 2, 3].map((n) => {
    const verse = (16 * 60) / 124
    const text = n === 1 ? 'Hai, tovarăși, la uzină! Zi de zi muncim cu spor.' : 'Când se stinge iar lumina, planul crește-n difuzor!'
    return { start: +(n * verse).toFixed(3), end: +((n + 1) * verse).toFixed(3), text, english: inEnglish(text) ?? '' }
  }),
}
captions.summerTrain = [16, 64].flatMap((at) => [0, 1, 0, 2].map((_, i) => beachSlot(at + i * 4)))
  .map(({ from, to, text }) => ({ start: from, end: to, text, english: inEnglish(text) ?? '' }))

const cues = {}
const before = existsSync(join(root, 'Data/audio/cues.json')) ? JSON.parse(readFileSync(join(root, 'Data/audio/cues.json'), 'utf8')).cues : {}
for (const [bank, index] of banks) {
  const cuts = read(index)
  const packed = Object.values(cuts).some((c) => c[2])
  let full, half
  if (!jsonOnly) {
    const path = join(source, index + '.mp3')
    full = decode(path, ['-ar', String(rate)])
    if (packed) {
      const { sampleRate } = full
      full.half = decode(path, ['-af', `asetrate=${sampleRate / 2},aresample=${rate}`])
      half = pulse(full.half, 0.24) - Math.round(0.1 * rate)
    }
    full.delay = pulse(full, 0.12) - Math.round(0.05 * rate)
  }
  for (const [id, [start, length, pitch = 1]] of Object.entries(cuts)) {
    if (cues[id]) throw Error('Duplicate cue ' + id)
    const speech = words[id]
    const about = speech ? { ...speech, group: ['radio', 'pirate', 'recorder', 'beach'].includes(speech.category) ? 'radio' : 'voices' } : wordless(id)
    const seconds = length / pitch
    const local = bank === 'recorder'
    const file = local ? `Local/Audio/recorder/${id}.wav` : `SourceArt/Audio/${bank}/${id}.wav`
    let measured = before[id]?.lufs ?? null
    let channels = before[id]?.channels ?? 1
    if (!jsonOnly) {
      const { samples, channels: count } = pitch === 1 ? full : full.half
      channels = count
      const from = Math.round((start / pitch) * rate) + (pitch === 1 ? full.delay : half)
      const frames = Math.round(seconds * rate)
      const cut = samples.slice(from * count, (from + frames) * count)
      if (cut.length !== frames * count) throw Error('Short cut for ' + id)
      if (!loops.has(id)) {
        // The original ramps the end of every one-shot. Bake it so that a cue can simply be played.
        const release = Math.round(Math.min(seconds * 0.36, 0.2) * rate)
        for (let i = 0; i < release; i++) for (let c = 0; c < count; c++) cut[(frames - release + i) * count + c] *= 1 - i / release
      }
      measured = +loudness(cut, count).toFixed(1)
      wav(join(root, file), cut, count)
    }
    const [licence, origin] = provenance(bank, id, speech?.text)
    cues[id] = {
      id, file, asset: `/Game/Audio/${local ? 'Recorder' : 'Cues/' + bank}/${id}`, bank,
      speaker: about.speaker ?? '', text: about.text ?? '', english: about.english ?? '',
      duration: +seconds.toFixed(4), loop: loops.has(id) ? [0, +seconds.toFixed(4)] : null, channels, lufs: measured,
      category: about.category, group: about.group, priority: about.priority, level: about.level, trigger: about.trigger,
      licence, source: origin,
      ...(captions[id] ? { captions: captions[id] } : {}), ...(local ? { local: true } : {}),
    }
  }
}
const missing = Object.keys(words).filter((id) => !cues[id])
if (missing.length) throw Error('Lines without a recording: ' + missing.join(', '))
const untranslated = Object.values(cues).filter((c) => c.text && !c.english && c.id !== 'cneGeorgescu')
if (untranslated.length) throw Error('Lines without English: ' + untranslated.map((c) => c.id).join(', '))

mkdirSync(join(root, 'Data/audio'), { recursive: true })
writeFileSync(join(root, 'Data/audio/cues.json'), JSON.stringify({ version: 1, rate, cues }, null, 1) + '\n')
const spokenCount = Object.values(cues).filter((c) => c.text).length
console.log(`${Object.keys(cues).length} cues, ${spokenCount} spoken, ${Object.values(cues).reduce((a, c) => a + c.duration, 0).toFixed(0)} s`)
