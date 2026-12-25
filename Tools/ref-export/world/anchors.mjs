// Named places, doors, stops and starting poses. Run with: node --experimental-transform-types
import { load, save } from './ref.mjs'

const world = await load('world.ts')
const { contacts, lamps, workDesks } = await load('obstacles.ts')
const { offices, tapes, projector, booth, rally, copies, stops: fares, rendezvous } = await load('plan/districts.ts')
const outer = await load('outer.ts')
const capital = await load('outer-capital.ts')
const { coast, beachSpeakers } = await load('litoral.ts')
const { transitStops, boardingPlaces, busArrival } = await load('transit-stops.ts')
const metro = await load('metro-stops.ts')
const { peco, pecoLane } = await load('peco-site.ts')
const places = await load('life/places.ts')
const { residents, collective } = await load('life/residents.ts')
const mountain = await load('carpati/places.ts')
const terrain = await load('carpati/terrain.ts')
const { fountainStops, riverZ } = await load('city/riverPath.ts')
const { venues, nightStart, lapGates } = await load('night/venues.ts')
const { groundY } = await load('render/carpati/grade.ts')
const { stages } = await load('story.ts')

const lift = (p) => ({ x: p.x, y: p.y ?? groundY(p), z: p.z, ...(p.yaw === undefined ? {} : { yaw: p.yaw }) })
const table = (from) => Object.fromEntries(Object.entries(from).map(([k, p]) => [k, lift(p)]))
const { afi, sites } = world

// The Dacia stands where simulation.ts parks it for a new story.
const story = {
  hero: { ...afi(10.3, 34), yaw: 0 },
  dacia: { ...world.garage, yaw: 0 },
}
const { readFileSync } = await import('node:fs')
const { reference } = await import('./ref.mjs')
const code = readFileSync(reference + '/src/simulation.ts', 'utf8')
const fresh = code.match(/fresh = \(\)[\s\S]*?\n}\)/)?.[0] ?? code.match(/function fresh\(\)[\s\S]*?\n}/)?.[0]
if (process.argv.includes('--show')) console.log(fresh)

save('anchors.json', {
  about: 'Poses in the original’s metres. yaw is radians about +Y, 0 faces -Z. y is the ground at that point.',
  sites: table(sites),
  story: table(story),
  stages,
  contacts: contacts.map((p, i) => ({ id: ['mara', 'alex', 'nicu'][i] ?? 'crowd-' + (i - 3), ...lift(p) })),
  ministry: {
    lobby: { x: -275, z: 227, w: 17, d: 25, y: 0, height: 4.8 },
    office: { x: -275, z: 227, w: 17, d: 25, y: 5.1, height: 4.8 },
    barrier: { ...lift(afi(15.42, 26)), w: 1.18, d: 4.12, height: 3.85 },
    escapeRadius: 180,
    broadcastRadius: 55,
    desks: workDesks.map((d) => lift(afi(d.x, d.z))),
    upstairsY: 5.1,
  },
  kiosks: world.kiosks.map(lift),
  race: world.race.map(lift),
  offices: Object.values(offices).map((o) => ({ ...lift(o), id: o.id, label: o.label, car: o.car, goal: lift(o.goal), start: rendezvous(o.id) })),
  tapes: tapes.map((t) => ({ id: t.id, n: t.n, label: t.label, clue: t.clue, ...lift(t) })),
  projector: { ...projector, booth: lift(booth) },
  rally: rally.map(lift),
  copies: copies.map(lift),
  fares: fares.map((s) => ({ at: lift(s.at), stand: lift(s.stand), line: s.line })),
  stations: table(places.stations),
  lots: table(capital.lots),
  bottles: places.bottleSites.map((b) => ({ title: b.title, count: b.count, ...lift(b.at) })),
  outings: Object.entries(places.routes).map(([id, r]) => ({ id, title: r.title, lot: r.lot, style: r.style, hero: lift(r.hero), car: lift(r.car), goal: lift(r.goal) })),
  residents: (collective ?? residents).map((r) => ({ ref: r.ref, seed: r.seed, outfit: r.outfit, task: r.task, seller: r.seller, after: r.after, ...lift(r.pos) })),
  mapStops: places.mapStops.map((s) => ({ key: s.key, label: s.label, name: s.name, ...lift(s) })),
  coast: { ...table(Object.fromEntries(Object.entries(coast).filter(([, v]) => 'x' in v))), speakers: beachSpeakers.map(lift) },
  peco: { ...table(peco), lane: Array.from({ length: 20 }, (_, i) => lift(pecoLane(-18 + i * 3))) },
  circus: { tent: outer.circus.tent, entry: outer.circus.entry, seat: outer.circus.seat },
  venues: Object.entries(venues).map(([id, v]) => ({ id, site: v.site, style: v.style, goal: lift(v.goal), start: nightStart(id) })),
  lapGates: lapGates.map(lift),
  mountain: {
    stops: table(mountain.mountainStops),
    clerks: table(mountain.mountainClerks),
    entrances: table(mountain.entrances),
    terraces: terrain.terraces,
    start: table(mountain.mountainStart),
    shelters: table(mountain.shelters),
    fronts: table(mountain.villageFronts),
    trail: lift(terrain.trailStop),
    tunnel: terrain.tunnel,
    dam: terrain.arch,
  },
  fountains: fountainStops.map(lift),
})

save('landmarks.json', {
  landmarks: Object.entries({ ...capital.landmarks, ...capital.bonusSights }).map(([id, p]) => ({ id, name: p.name, ...lift(p), parking: lift(p.parking) })),
  outerStops: outer.outerStops.map((p) => ({ name: p.name, ...lift(p) })),
  districts: [
    ['Piața Victoriei', -250, -50], ['Universitate', 110, -135], ['Lipscani', 0, 0], ['Obor', 250, 50], ['Cotroceni', -275, 227],
    ['Piața Unirii', 0, 150], ['Gara de Nord', -250, -300], ['Dorobanți', 250, -300], ['Tineretului', 250, 300],
    ['Casa Poporului', 0, -440], ['Termocentrala', -450, 0], ['Triaj', 450, 0], ['Lunca de Sud', 0, 450],
  ].map(([name, x, z]) => ({ name, x, z })),
})

save('transit.json', {
  buses: transitStops.map((s, i) => ({ key: s.key, name: s.name, board: s.board, line: s.line, stand: !!s.stand, ...lift(s), boarding: lift(boardingPlaces[i]), bay: lift(busArrival(s, 1)) })),
  metro: metro.metroStops.map((s) => ({ key: s.key, name: s.name, landing: lift(s.landing), origin: { x: s.landing.x, y: -40, z: s.landing.z, yaw: 0 } })),
  platform: {
    ...metro.platform,
    columns: metro.columnStops,
    benches: metro.metroBenches,
    booth: metro.ticketBooth,
    stairBank: metro.stairBank,
    commuters: metro.waitingCommuters,
    solids: metro.platformSolids,
    trackX: 5.64,
    gauge: 1.435,
    railBelow: 1.165,
    towards: { positiveX: 'Pipera, facing -Z', negativeX: 'Unirii, facing +Z' },
  },
  well: metro.well,
  river: Array.from({ length: 81 }, (_, i) => ({ x: -400 + i * 10, z: riverZ(-400 + i * 10) })),
})

save('lamps.json', {
  about: 'Street lamps. The arm reaches 2.22 m towards (dx, dz) and the lens is 6.32 m up.',
  lens: { reach: 2.22, y: 6.32, w: 1.1, d: 0.39 },
  lamps: lamps.map(([x, z, dx, dz], i) => ({ i, x, z, dx, dz })),
})
