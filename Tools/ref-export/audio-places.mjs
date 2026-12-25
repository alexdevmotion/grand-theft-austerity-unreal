#!/usr/bin/env node
/**
 * Where the original game keeps its standing sounds and its small talk, in reference metres.
 *
 *   node --experimental-transform-types Tools/ref-export/audio-places.mjs
 *
 * Writes Data/audio/places.json. Beds are named in Data/audio/triggers.json, lines in Data/audio/cues.json.
 */
import { readFileSync, writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath, pathToFileURL } from 'node:url'

const root = resolve(dirname(fileURLToPath(import.meta.url)), '../..')
const reference = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
const load = (path) => import(pathToFileURL(join(reference, 'src', path)).href)

const { place, stations, soundPlaces } = await load('life/places.ts')
const { fightPlaza, heistSpot, portGallery } = await load('outer.ts')
const { kiosks, local } = await load('world.ts')
const { counters } = await load('city/queue-life.ts')
const { metroStops } = await load('metro-stops.ts')
const { coast, seaDepth } = await load('litoral.ts')
const { entrances, inside } = await load('carpati/places.ts')
const { elevation, passAt, terraces } = await load('carpati/terrain.ts')
const { passLength } = await load('carpati/terrain/line.ts')
const { waters } = await load('carpati/terrain/shore.ts')

const beds = []
const bed = (name, at, y) => {
  const mountain = at.x < -480 && at.z < -480
  const height = y ?? (mountain ? elevation(at.x, at.z) : 0)
  beds.push({ bed: name, x: at.x, y: height, z: at.z })
}

// The kind of place decides the hum. Food in the village is the table by the cauldron.
const village = place('village', 4.2, 19.6)
const hum = { queue: 'chatter', shop: 'chatter', factory: 'mill', ignat: 'pigs', food: 'chatter' }
for (const spot of soundPlaces) {
  bed(hum[spot.kind], spot)
  if (spot.kind === 'food') bed('grill', spot)
}
for (const counter of counters) bed('chatter', counter.line[1])
for (const kiosk of kiosks) bed('kiosk', kiosk)
for (const shop of [stations.shelf, stations.parts, stations.clothes, stations.electro]) bed('kiosk', shop)
bed('crowd', fightPlaza)
bed('mill', heistSpot)
bed('gulls', portGallery)
bed('port', { x: -126, z: 767 })
bed('carousel', { x: 584, z: 94 }, 1)
// The flat above the Alimentara, two floors up. The building shell is measured by its own agent, so use the original's stage.
bed('kitchen', stations.stove, 1)
bed('television', { x: 591, z: 5 }, 1)
bed('clock', stations.wireless, 1.6)
bed('stairwell', stations.landing, 1.2)
// Satul Nou.
const nave = place('village', 35, 64, -0.387)
bed('belfry', local(nave, 0, 6.21), 14)
bed('dog', { x: 304, z: 1009 })
bed('hens', { x: 320, z: 1024 })
bed('fire', stations.fire)
bed('fire', place('factory', -17.42, 18.59), 1)
bed('press', place('factory', 8, 15.01), 1)
for (const stop of metroStops) bed('metro', stop.landing, -4)
bed('pump', stations.peco, 1)
// The coast.
// The water's edge, found where the original's own depth crosses zero.
const edge = (z) => {
  let x = 1000
  while (x < 1400 && seaDepth(x, z) < 0) x++
  return { x, z }
}
for (let z = 700; z <= 1090; z += 65) bed('sea', edge(z))
bed('gulls', edge(coast.court.z), 12)
bed('gulls', coast.wreck, 9)
bed('disco', coast.dance, 2)
bed('relay', coast.radio, 3)
// The Transfăgărășan.
bed('waterfall', { ...waters.cataract, z: waters.cataract.z + 27 })
bed('belfry', inside(terraces.village, -48, 78), undefined)
bed('hens', inside(terraces.village, -28, 52))
bed('fire', inside(entrances.chalet, -4.25, 8.35))
bed('mill', inside(entrances.workshop, 4.55, 5.75))
bed('transformer', inside(entrances.hydro, 0, 9.25))
bed('cable', entrances.cableLow)
bed('cable', entrances.cableHigh)
for (let s = 90; s < passLength; s += 190) {
  const p = passAt(s, s % 380 ? 24 : -24)
  bed('forest', p, p.y)
  if (s % 570 === 90) bed('pass', p, p.y + 6)
}

const talk = []
const group = (who, lines, spots) => {
  for (const at of spots) talk.push({ who, x: at.x, y: 0, z: at.z, lines })
}
const kind = (name) => soundPlaces.filter((p) => p.kind === name)
group('La coadă', ['lastInLine', 'bottles', 'bag', 'ration', 'paperBag', 'arrival'], [...kind('queue'), counters[2].line[1]])
group('La ghișeu', ['ticket', 'fileCopy'], [counters[0].line[1]])
group('Clienți', ['change', 'biscuit', 'paperBag'], [...kind('shop'), counters[1].line[1]])
group('La uzină', ['punchClock', 'lathe', 'bus'], kind('factory'))
group('Cofetărie', ['coffee', 'tray'], kind('food').filter((p) => Math.hypot(p.x - village.x, p.z - village.z) > 1))
group('La masă', ['clay', 'polenta'], [village])

const round = (row) => ({ ...row, x: +row.x.toFixed(2), y: +row.y.toFixed(2), z: +row.z.toFixed(2) })
const { beds: known } = JSON.parse(readFileSync(join(root, 'Data/audio/triggers.json'), 'utf8'))
const cues = JSON.parse(readFileSync(join(root, 'Data/audio/cues.json'), 'utf8'))
const has = (id) => (Array.isArray(cues.cues) ? cues.cues.some((c) => c.id === id) : id in (cues.cues ?? cues))
for (const row of beds) if (!known[row.bed] || ![row.x, row.y, row.z].every(Number.isFinite)) throw new Error(`bad bed ${JSON.stringify(row)}`)
for (const row of talk) for (const id of row.lines) if (!has(id)) throw new Error(`no line ${id}`)
const lines = (rows) => rows.map((r) => '  ' + JSON.stringify(round(r))).join(',\n')
writeFileSync(join(root, 'Data/audio/places.json'), `{\n "version": 1,\n "beds": [\n${lines(beds)}\n ],\n "talk": [\n${lines(talk)}\n ]\n}\n`)
console.log(`places.json: ${beds.length} beds, ${talk.length} groups`)
