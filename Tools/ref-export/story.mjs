// Export the campaign's exact lines, beats and numbers from the original.
//   node --experimental-transform-types Tools/ref-export/story.mjs
// Reads $GTA_REFERENCE, default ~/pers/toolchains/gta-reference. Writes Data/story/campaign.json.
import { writeFileSync, mkdirSync } from 'node:fs'
import { homedir } from 'node:os'
import { dirname, join } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'

const ref = process.env.GTA_REFERENCE || join(homedir(), 'pers/toolchains/gta-reference')
const out = join(dirname(fileURLToPath(import.meta.url)), '../../Data/story')
const load = (p) => import(pathToFileURL(join(ref, 'src', p)).href)
const json = (p) => import(pathToFileURL(join(ref, 'src', p)).href, { with: { type: 'json' } }).then((m) => m.default)

const story = await load('story.ts')
const { inEnglish } = await load('audio/english.ts')
const { speakerName, cast } = await load('cast.ts')
const { Simulation, newsTime, phoneTime } = await load('simulation.ts')
const { holdDuration } = await load('checkpoint.ts')
const paper = await load('paperwork.ts')
const { Pocket } = await load('life/pocket.ts')
const world = await load('world.ts')
const cues = await json('audio/story-lines.json')
const voices = await json('audio/voices.json')

const cueOf = new Map([...Object.entries(voices), ...Object.entries(cues)].map(([id, line]) => [line, id]))
/** "Speaker|Text" with its cue, the credited name and the English. */
function line(raw) {
  const cut = raw.indexOf('|')
  const text = raw.slice(cut + 1)
  const speaker = cut < 0 ? '' : raw.slice(0, cut)
  return { cue: cueOf.get(raw) ?? '', speaker: speakerName(speaker), role: speaker, text, english: inEnglish(raw) ?? '' }
}
const said = (text) => ({ text, english: inEnglish(text) ?? '' })
const slip = (r) => ({ ...r, english: inEnglish(r.copy) ?? '' })

const g = new Simulation([], () => {}, () => {}, false, undefined, new Pocket())
g.load(null)
/** The panels as the original builds them, without the closures. */
function form(page, setup = () => {}) {
  setup()
  g.life.show(page)
  const f = g.life.form
  g.life.close()
  return {
    issuer: f.issuer, title: f.title, speaker: speakerName(f.speaker ?? ''), ...said(f.text), stamp: f.stamp ?? '',
    choices: f.choices.map(({ title, detail, badge }) => ({ title, detail, badge: badge ?? '' })),
  }
}
const at = (stage, p, upstairs = false) => () => {
  g.state.stage = stage
  g.state.upstairs = upstairs
  g.syncStory()
  Object.assign(g.state.hero, p)
  g.hero.place(g.state.hero, +upstairs)
}
const { stations } = await load('life/places.ts')

const beat = (b) => ({ title: b.title, hint: b.hint, verb: b.verb ?? '', line: line(b.line), heat: b.heat ?? null })
const stages = story.stages.map((id) => {
  const pay = story.storyPay(id)
  return { id, act: story.act(id), ...beat(story.beats[id]), pay: pay ? { label: pay[0], lei: pay[1] } : null }
})
const blockPay = story.storyPay('free', 'block')

const bill = form('bill', at('brief', world.sites.brief))
const register = form('register', at('alex', world.sites.alex))
const valves = form('valves', at('desk', world.sites.desk, true))
const rejections = []
at('alex', world.sites.alex)()
g.life.show('register')
for (const [i, c] of g.life.form.choices.entries()) {
  if (i === 1) continue
  c.select()
  rejections.push(said(g.life.message))
}
g.life.close()

const floors = []
at('petition', stations.neighbour)()
g.life.risers.reset()
for (let i = 0; i < 3; i++) {
  g.life.risers.floor = i
  floors.push(said(g.life.risers.form(g.life).text))
}
g.life.risers.reset()

const aviz = {}
for (const supply of ['city', 'block']) {
  at('free', world.sites.down)()
  g.state.supply = supply
  aviz[supply] = form('aviz')
}

const data = {
  about: 'Written by Tools/ref-export/story.mjs from the original src/. Do not edit by hand.',
  acts: story.acts,
  cast,
  numbers: {
    serial: story.meterSerial, escapeMetres: 180, broadcastMetres: 55, broadcastSeconds: holdDuration, decay: 0.7,
    detentionPenalty: 10, gateMetresPerSecond: 6.94, valveSeconds: 1.25, newsSeconds: newsTime, phoneSeconds: phoneTime,
    frequencies: [...g.frequency], halfWidth: 0.085, startingLei: 75, sprintCity: 60, sprintBlock: 120, relaysToShare: 3,
  },
  stages,
  blockEnding: { ...beat(story.storyBeat('free', 'block')), pay: { label: blockPay[0], lei: blockPay[1] } },
  onAir: story.onAir.map(([at, raw]) => ({ at, line: line(raw) })),
  heat: story.reports.map(line),
  retry: line('Mara|Am strâns bani de amendă. Hai, Ilie, încă o dată!'),
  shared: line('Tanti Anica|E caldă până-n Militari! Să vezi acum ce ne vine la întreținere.'),
  // New in the remake: no recording yet, see docs/parity/story.md.
  coda: {
    water: { speaker: 'O fereastră de la etajul 3', text: 'S-a dat apă!', english: 'The water’s on!', cue: 'codaWater' },
    shut: { speaker: 'O fereastră de la etajul 1', text: 'Închide, că se duce!', english: 'Turn it off before it runs out!', cue: 'codaShut' },
  },
  bill, register, rejections, valves, aviz,
  risers: {
    floors, codes: [[0, 1], [1, 1, 0], [0, 0, 1, 0]],
    wrong: said('Ai chemat liftul. Mai încearcă o dată.'),
    consent: said('Canal 0 cere acordul tuturor celor filmați. Blocul semnează. Bazinul n-a fost întrebat.'),
    done: 'Scara B   /   32 de semnături, 31 de locatari',
  },
  receipts: {
    overleaf: slip(paper.overleaf), redone: slip(paper.redone),
    fines: [1, 2, 3].map((n) => slip(paper.fineSlip(n))),
  },
  file: {
    windows: paper.windows, steps: paper.fileSteps, prompts: paper.windowPrompt,
    papers: Object.fromEntries([[0, 0], [1, 1], [0, 2], [1, 3], [0, 3]].map(([w, p]) => {
      const { paper: r } = paper.presentFile(w, p)
      return [r.id + ' ' + r.name, slip(r)]
    })),
  },
  pirate: story.pirate,
}
mkdirSync(out, { recursive: true })
writeFileSync(join(out, 'campaign.json'), JSON.stringify(data, null, 1) + '\n')
const missing = JSON.stringify(data).match(/"text":"[^"]+","english":""/g) ?? []
console.log('campaign.json:', data.stages.length, 'stages,', missing.length, 'lines without English', missing.slice(0, 5))
console.log('no cue:', data.stages.filter((s) => !s.line.cue).map((s) => s.id))
