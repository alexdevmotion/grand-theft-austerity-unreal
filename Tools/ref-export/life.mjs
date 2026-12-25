// Export the data behind the 1989 life, the jobs, the tapes, the night events and the achievements.
//   node --experimental-transform-types Tools/ref-export/life.mjs
// Reads $GTA_REFERENCE, default ~/pers/toolchains/gta-reference. Writes Data/story/life.json and Data/story/english.json.
import { mkdirSync, readFileSync, readdirSync, statSync, writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { dirname, join } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'

const ref = process.env.GTA_REFERENCE || join(homedir(), 'pers/toolchains/gta-reference')
const out = join(dirname(fileURLToPath(import.meta.url)), '../../Data/story')
const load = (p) => import(pathToFileURL(join(ref, 'src', p)).href)

const { inEnglish } = await load('audio/english.ts')
const { cast, speakerName } = await load('cast.ts')
const p = await load('life/pocket.ts')
const u = await load('life/unirea.ts')
const { rentals } = await load('life/hire.ts')
const places = await load('life/places.ts')
const { editions, postcards } = await load('life/press.ts')
const home = await load('life/home.ts')
const { dial, songs } = await load('life/wireless.ts')
const { garageName } = await load('fleet.ts')
const { landmarks, lots } = await load('outer-capital.ts')
const { metroStops } = await load('metro-stops.ts')
const plan = await load('plan/districts.ts')
const boards = await load('plan/boards.ts')
const activity = await load('plan/activity.ts')
const { rallySplits } = await load('plan/pace.ts')
const venues = await load('night/venues.ts')
const { roster } = await load('night/ring.ts')
const merit = await load('achievements/profile.ts')
const { outerStops, circus } = await load('outer.ts')
const { studies } = await load('litoral/chess.ts')
const waters = await load('litoral/waters.ts')
const { courses } = await load('carpati/rally.ts')
const desks = await load('carpati/desks.ts')
const { signs } = await load('carpati/mountain.ts')
const { concertTitle, chart, concertDuration, windowSeconds } = await load('life/concert.ts')
const { choreography, stepTime } = await load('litoral/ring.ts')
const desk = await load('paperwork.ts')
const { registration } = await load('plates.ts')
const beats = (list) => list.map((n) => ({ at: Math.round(n.time * 1e4) / 1e4, lane: n.lane }))

const at = ({ x, z, yaw = 0 }) => ({ x: +x.toFixed(3), z: +z.toFixed(3), yaw: +yaw.toFixed(4) })
const said = (text) => ({ text, english: inEnglish(text) ?? '' })
const queue = (id) => Array.from({ length: places.numberAhead[id] + 1 }, (_, i) => at(places.linePlace(id, i)))
const clock = { line: 6.42, works: 15.22, promenade: 16.05, ignat: 16.18, sea: 10.33, pass: 9.25 }
const { place } = places

const life = {
  about: 'Prices, places, papers and rules of București ’89, the jobs, the tapes and the achievements. Exported by Tools/ref-export/life.mjs. Poses are in the original’s metres, see docs/data-world.md.',
  space: 'ref-m-yup-negz',
  goods: p.items.map((id) => ({ id, ...p.goods[id] })),
  orders: p.orders,
  prices: { spanner: p.spannerPrice, signalKit: p.signalKitPrice, flares: p.flarePrice, flareCapacity: p.flareCapacity, radio: u.radioPrice, pot: u.enamelPrice },
  rack: u.rack.map((id) => ({ id, ...u.department[id], owned: !!(u.atHome & (1 << u.rack.indexOf(id))) })),
  rentals: rentals.map((r) => ({ style: r.id, name: garageName(r.id), price: r.price, detail: r.detail })),
  routes: Object.fromEntries(places.outings.map((id) => {
    const r = places.routes[id]
    return [id, { title: r.title, label: r.label, guide: r.guide, hint: r.hint, location: r.location, lot: r.lot, style: r.style, clock: clock[id] }]
  })),
  lots: Object.fromEntries(Object.entries(lots).map(([id, l]) => [id, at(l)])),
  queues: {
    ration: { places: queue('ration'), serve: 2.48, exit: [[-10.7, 15.9], [-10.7, 8.6], [-14, 3.2], [-29, 2.2], [-56, 1.6]].map(([x, d]) => at(place('alimentara', x, d))) },
    fruit: { places: queue('fruit'), serve: 2.35, exit: [[13.3, 10.1], [14.6, 3.8], [29, 1.4], [55, 1.7]].map(([x, d]) => at(place('alimentara', x, d))) },
  },
  bottles: places.bottleSites.map((s) => ({ title: s.title, count: s.count, ...at(s.at) })),
  neighbours: places.neighbours.map((n) => ({ ...n, ...said(n.response) })),
  sights: places.sights.map((id) => ({ id, name: landmarks[id].name, ...postcards[id], ...at({ yaw: 0, ...landmarks[id] }) })),
  editions: editions.map((e) => ({ ...e, columnEnglish: inEnglish(e.column) ?? '', noteEnglish: inEnglish(e.note) ?? '', headlineEnglish: inEnglish(e.headline) ?? '' })),
  programme: home.programme.map((title, i) => ({ title, at: home.programmeMinutes[i] })),
  dial: dial.map((d) => ({ title: d.title, detail: d.detail, band: d.band, music: d.music, mark: d.mark })),
  songs: songs.map((s) => ({ title: s.title, music: s.music })),
  father: at(landmarks.village.parking),
  stops: [
    { key: 'afi', name: 'AFI Park 1', label: 'Cotroceni', ...at(places.stations.landing), ...{ x: undefined, z: undefined, yaw: undefined } },
    ...places.stops.map((s) => ({ key: s.key, name: s.name, label: s.label, ...at(s.landing) })),
  ],
  desks: places.countersOnMap.map(({ id, key, label, name }) => ({ id, key, label, name })),
  metro: metroStops.map((s) => ({ key: s.key, name: s.name, ...at(s.landing) })),
  concertTitle,
  concert: { length: concertDuration, window: windowSeconds, perfect: 0.098, notes: beats(chart) },
  dance: { length: 64 * stepTime, window: 0.213, perfect: 0.096, notes: beats(choreography) },
  circusSeconds: circus.duration,

  jobs: plan.jobs.map((id) => ({
    id, ...plan.papers[id], line: undefined, said: plan.papers[id].line, label: plan.offices[id].label,
    ...at(plan.offices[id]), goal: { ...at({ ...plan.offices[id].goal }) }, car: plan.offices[id].car,
    fee: { press: 55, power: 80, video: 110, taxi: 0, rally: 175 }[id], limit: activity.limits[id] ?? 0,
    route: (plan.routes[id] ?? []).map((q) => ({ x: q.x, z: q.z })),
  })),
  copyLines: plan.copyLines,
  fares: plan.stops.map((s) => ({ at: s.at, stand: s.stand, line: s.line })),
  rallySplits,
  headlines: boards.headlines,
  tapes: plan.tapes.map((t) => ({ ...t, near: { x: t.near.x, z: t.near.z }, english: inEnglish(t.transcript) ?? '' })),
  coda: { ...plan.coda, english: inEnglish(plan.coda.transcript) ?? '' },
  projector: at(plan.projector), booth: at({ ...plan.booth, yaw: plan.projector.yaw }),

  // The number painted on each style, by session and by edition. The last digit decides the Sunday.
  plates: {
    standard: Object.fromEntries(Array.from({ length: 32 }, (_, i) => [i, registration(i)]).filter(([, n]) => n)),
    outing: Object.fromEntries(Array.from({ length: 32 }, (_, i) => [i, registration(i, false, true)]).filter(([i, n]) => n && n !== registration(i))),
    editions: { prize: registration(8, 'prize'), cruiser: registration(8, 'cruiser'), van: registration(31, 'van') },
  },
  sunday: { village: at(landmarks.village.parking), press: at(landmarks.press.parking) },

  // Ghișeul Unic and the fruit counter, and what each hands over. presentFile(window, papers so far).
  windows: desk.windows.map((w, i) => ({ ...at({ ...w, yaw: 0 }), prompts: desk.windowPrompt[i] })),
  papers: Object.fromEntries(Object.entries({ ticket: [0, 0], invoice: [1, 1], certificate: [0, 2], bananas: [1, 0], duplicate: [0, 3] }).map(([id, [window, papers]]) => {
    const { paper } = desk.presentFile(window, papers)
    return [id, { ...paper, english: inEnglish(paper.copy) ?? '' }]
  })),

  venues: venues.challenges.map((id) => {
    const v = venues.venues[id], s = venues.nightStart(id)
    return { id, title: v.title, site: v.site, style: v.style, sport: v.sport, sub: v.sub, keys: v.keys, ...at({ yaw: 0, ...v.goal }), hero: at(s.hero), car: at(s.car), driving: s.driving }
  }),
  roster,
  medals: merit.ids.map((id, i) => ({
    id, group: merit.groups[Math.floor(i / merit.groupSize)], title: merit.medals[id].title, goal: merit.medals[id].goal,
    hint: merit.medals[id].hint ?? merit.medals[id].event ?? '', total: merit.target(id),
  })),
  outerStops: outerStops.map((s) => ({ name: s.name, x: s.x, z: s.z })),
  waters: Object.fromEntries(Object.entries(waters.courses).map(([id, c]) => [id, { title: c.title ?? c.name ?? id, gold: c.gold }])),
  studies: studies.map((s) => ({ ...s })),
  courses: courses.map((c) => ({ ...c })),
  crew: desks.crew,
  signs,
  greetings: desks.greetings.map(([title, card, reply]) => ({ title, card, cardEnglish: inEnglish(card) ?? '', reply, replyEnglish: inEnglish(reply) ?? '' })),
}
life.stops[0] = { key: 'afi', name: 'AFI Park 1', label: 'Cotroceni', x: -289.7, z: 234, yaw: 0.135 }

// Every Romanian string of the original that has a subtitle, found in its sources.
const lines = {}
const files = (dir) => readdirSync(dir).flatMap((name) => {
  const path = join(dir, name)
  return statSync(path).isDirectory() ? files(path) : /\.(ts|json)$/.test(name) && !/\.test\./.test(name) ? [path] : []
})
const keep = (text) => {
  const words = text.slice(text.indexOf('|') + 1)
  const english = inEnglish(text)
  if (english && english !== words) lines[words] = english
}
for (const file of files(join(ref, 'src'))) {
  const source = readFileSync(file, 'utf8')
  for (const m of source.matchAll(/'((?:[^'\\\n]|\\.)*)'|"((?:[^"\\\n]|\\.)*)"|`((?:[^`\\$]|\\.)*)`/g)) {
    const raw = m[1] ?? m[2] ?? m[3]
    if (raw.length > 1) keep(raw.replace(/\\(['"`\\])/g, '$1').replace(/\\u([0-9a-f]{4})/gi, (_, h) => String.fromCharCode(parseInt(h, 16))).replace(/\\n/g, '\n'))
  }
}
for (const milk of ['Am și lapte și pâine, dacă veniți acum.', 'La lapte s-a terminat.'])
  for (const fruit of ['Au mai rămas portocale la tarabă.', 'S-au dat și portocalele.']) keep(`${milk} ${fruit} Mazăre avem destulă.`)
const speakers = Object.fromEntries(Object.keys(cast).map((id) => [id, speakerName(id)]).filter(([id, name]) => id !== name))

mkdirSync(out, { recursive: true })
writeFileSync(join(out, 'life.json'), JSON.stringify(life, null, 1) + '\n')
writeFileSync(join(out, 'english.json'), JSON.stringify({ about: 'Romanian text to its English subtitle, and short speaker names to the credited ones.', speakers, lines: Object.fromEntries(Object.entries(lines).sort()) }, null, 1) + '\n')
console.log(Object.keys(lines).length, 'subtitles,', life.medals.length, 'medals,', life.tapes.length, 'tapes')
