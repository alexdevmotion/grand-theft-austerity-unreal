// Records the original's accidents, papers, metro trains, swell and achievements.
//   cd "$GTA_REFERENCE" && node --experimental-transform-types <this file> > Tests/sim/original/city.txt
import { pathToFileURL } from 'node:url'
const at = (file) => import(pathToFileURL(process.cwd() + '/src/' + file))
const { Simulation } = await at('simulation.ts')
const { knockOver } = await at('streets/fall.ts')
const { presentFile } = await at('paperwork.ts')
const { Service } = await at('metro/line.ts')
const { swell } = await at('litoral/waters.ts')
const { seaDepth } = await at('litoral.ts')
const { Profile, ids } = await at('achievements/profile.ts')
const { stages } = await at('story.ts')
const { jobs, tapes } = await at('plan/districts.ts')
const { courses } = await at('carpati/rally.ts')
const { outerStops } = await at('outer.ts')
const { race } = await at('world.ts')
const { angle } = await at('world.ts')

let seed = +(process.argv[2] ?? 1989)
const rounds = +(process.argv[3] ?? 1)
const random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
const chance = (p) => random() < p
const between = (a, b) => a + (b - a) * random()
const some = (a, b) => +between(a, b).toFixed(4)
const pick = (n) => Math.floor(random() * n)
const n = (x) => (Number.isFinite(x) ? +x.toFixed(9) : 0)
const out = (...a) => console.log(a.map((x) => (typeof x === 'number' ? n(x) : typeof x === 'boolean' ? +x : x)).join(' '))

console.log('# crash: hit closing own other resistance heavy | severity')
{
  const g = new Simulation([], () => {}, () => {})
  let severity = 0
  g.damageVehicle = (car, at, s) => { if (car === self) severity = s }
  g.damageProp = g.heat = g.panic = g.strikeProp = g.snapped = () => {}
  g.life.beach && (g.life.beach.bounce = () => {})
  const body = (mass) => ({ getMass: () => mass })
  let self
  for (let k = 0; k < 400 * rounds; k++) {
    const hit = pick(7), closing = some(2, 45), own = some(700, 9000), other = some(700, 9000), heavy = chance(0.3)
    self = { kind: 'car', motor: true, style: heavy ? 10 : 0, speed: closing, hp: 100, body: body(own), x: 0, z: 0 }
    const target = [
      { kind: 'wall' }, { kind: 'car', motor: true, style: 0, speed: 0, body: body(other), hp: 100 }, { kind: 'walker', person: true, fall: true, speed: 0 },
      { kind: 'bear', person: true, fall: true, speed: 0 }, { kind: 'cone', prop: true }, { kind: 'wall', lamp: 1, active: false }, { kind: 'wall' },
    ][hit]
    const resistance = some(0, 1)
    severity = 0
    g.impact({ a: self, b: target, speed: closing, at: { x: g.player.x, z: g.player.z }, broken: hit === 6 ? { resistance } : undefined })
    out('crash', hit, closing, own, other, resistance, heavy, severity)
  }
}

console.log('# knock: body closing hit-x hit-y car-yaw vx vy yaw | damage stunned down up push-x push-y yaw spin side')
for (let k = 0; k < 600 * rounds; k++) {
  const body = pick(4), closing = some(5.4, 25), yaw = some(-3.1, 3.1), heading = some(-3.1, 3.1)
  const speed = some(2.3, 30)
  const car = { x: 0, z: 0, yaw, velocity: { x: some(-1, 1) - Math.sin(yaw) * speed, y: some(-1, 1) - Math.cos(yaw) * speed } }
  const hit = chance(0.3) ? { x: -Math.sin(yaw) * 2.1, z: -Math.cos(yaw) * 2.1 } : { x: some(-2.4, 2.4), z: some(-2.4, 2.4) }
  const p = {
    kind: ['walker', 'inspector', 'hero', 'bear'][body], yaw: heading, fallen: 0, lost: 0,
    injure(d) { this.lost = d * (this.kind === 'bear' ? 0.55 : 1) },
    shove(x, z, f) { const l = Math.hypot(x, z) || 1; this.push = { x: (x / l) * f, z: (z / l) * f } },
  }
  knockOver(p, car, hit, closing)
  const lost = body === 2 ? Math.min(86, 5 + closing * 3.05) : p.lost
  out('knock', body, closing, -hit.z, hit.x, -yaw, -car.velocity.y, car.velocity.x, -heading, '|', lost, p.stunned, p.fallen, p.fall.vertical, -p.push.z, p.push.x, -p.yaw, -p.fall.spin, p.fall.side)
}

console.log('# paper: file window | paper next')
{
  const names = new Map()
  const visit = (w, f) => presentFile(w, f)
  const ticket = visit(0, 0).paper, invoice = visit(1, 1).paper, certificate = visit(0, 2).paper, duplicate = visit(0, 3).paper, bananas = visit(1, 0).paper
  ;[ticket, invoice, certificate, duplicate, bananas].forEach((p, i) => names.set(p, i))
  for (let f = 0; f < 4; f++) for (let w = 0; w < 2; w++) out('paper', f, w, names.get(visit(w, f).paper), visit(w, f).next)
}
console.log('# gate: x y')
for (const p of race) out('gate', -p.z, p.x)

console.log('# train: direction first | then: dt | arrived phase doors boarding metres speed wait')
for (const direction of [1, -1]) {
  const t = new Service(direction, direction > 0)
  out('train', 'new', direction, direction > 0)
  for (let i = 0; i < 700; i++) {
    const step = chance(0.02) ? some(0.5, 34) : 0.049
    const arrived = t.advance(step)
    out('train', step, arrived, t.phase, t.doors, t.canBoard, t.metres, t.speed, t.wait)
  }
}
console.log('# swell: x y depth time | height')
for (let k = 0; k < 400 * rounds; k++) {
  const x = some(1000, 1280), z = some(540, 1240), time = some(0, 5000)
  out('swell', -z, x, seaDepth(x, z), time, swell(x, z, time))
}

console.log('# merit: what, then the ledgers | marks')
const bits = (v) => v.toString(2).replaceAll('0', '').length
for (let k = 0; k < 40 * rounds; k++) {
  const p = new Profile()
  const state = { stage: 'brief', hacked: [], file: 0, best: 0, driving: false, upstairs: false }
  const book = {
    papers: 0, portions: 0, checks: 0, ration: false, baskets: 0, tuned: false, dinners: 0, bestConcert: 0, visits: 0, metro: 0, returned: 0, prints: 0,
    passbook: 0, hotelKey: 0, volleyWins: 0, mates: 0, dance: 0, swimTime: 0, lakeTime: 0, seaTime: 0, crossings: 0, samplers: 0, salvage: 0, trailBook: 0, dispatches: 0, rallyRecords: [],
  }
  const archive = { done: new Set(), count: 0, found: 0, medal: false }
  const g = { state, pocket: { book }, plan: { archive }, testDrive: chance(0.3), speed: 0, player: { x: 0, z: 0 } }
  let rally = 0, escapes = 0
  const best = [0, 0, 0, 0]
  out('merit', 'new')
  const feats = ['combo', 'parry', 'contender', 'takeover', 'patrol', 'circuit', 'provisions', 'norm', 'pulse', 'scatter', 'arc']
  for (let i = 0; i < 60; i++) {
    const more = (v, all) => (chance(0.25) ? v | (1 << pick(all)) : v)
    let feat = -1
    if (chance(0.1)) p.earn(feats[(feat = pick(11))])
    if (chance(0.2)) state.stage = stages[Math.min(stages.length - 1, stages.indexOf(state.stage) + 1 + pick(3))]
    if (chance(0.15)) state.hacked = [...new Set([...state.hacked, pick(6)])]
    if (chance(0.06)) state.file = Math.min(3, state.file + 1)
    if (chance(0.03)) state.best = some(60, 200)
    state.upstairs = chance(0.1)
    state.driving = chance(0.5)
    g.speed = chance(0.05) ? some(40, 60) : some(0, 44)
    const near = outerStops[pick(4)]
    g.player = chance(0.12) ? { x: +(near.x + some(-90, 90)).toFixed(4), z: +(near.z + some(-90, 90)).toFixed(4) } : { x: some(-900, 900), z: some(-900, 900) }
    book.papers = more(book.papers, 4)
    book.portions = more(book.portions, 3)
    book.visits = more(book.visits, 8)
    book.metro = more(book.metro, 4)
    book.returned = more(book.returned, 4)
    book.prints = more(book.prints, 8)
    book.mates = more(book.mates, 3)
    book.trailBook = more(book.trailBook, 5)
    if (chance(0.03)) book.checks++
    if (chance(0.03)) book.ration = !book.ration
    if (chance(0.02)) book.baskets++
    if (chance(0.03)) book.tuned = true
    if (chance(0.03)) book.dinners++
    if (chance(0.05)) book.bestConcert = pick(101)
    if (chance(0.06)) book.passbook = Math.min(4, book.passbook + 1)
    if (chance(0.05)) book.hotelKey = Math.min(2, book.hotelKey + 1)
    if (chance(0.02)) book.volleyWins++
    if (chance(0.05)) book.dance = pick(101)
    if (chance(0.03)) book.crossings++
    if (chance(0.03)) book.samplers++
    if (chance(0.04)) book.salvage = Math.min(3, book.salvage + 1)
    if (chance(0.03)) book.dispatches++
    ;[['swimTime', 35], ['lakeTime', 48], ['seaTime', 104]].forEach(([id, gold]) => {
      if (!chance(0.05)) return
      const time = chance(0.2) ? gold * 100 : Math.round(gold * 100 * between(0.8, 1.6))
      if (!book[id] || time < book[id]) book[id] = time
    })
    if (chance(0.06)) archive.done.add(jobs[pick(5)])
    for (let j = 0; j < 2; j++) if (chance(0.15)) archive.done.add(tapes[pick(8)].id)
    archive.count = jobs.filter((j) => archive.done.has(j)).length
    archive.found = tapes.filter((t) => archive.done.has(t.id)).length
    if (chance(0.05)) (rally = some(50, 70)), (archive.medal = rally < 57)
    if (chance(0.08)) {
      const id = pick(4), c = courses[id]
      const time = chance(0.2) ? c.gold * 100 : Math.round(c.gold * 100 * between(0.85, 1.5))
      if (!best[id] || time < best[id]) {
        best[id] = time
        book.rallyRecords[id] = [...Array(Math.ceil((c.end - c.start) / 465) - 1).fill(1), time]
      }
    }
    if (chance(0.02)) escapes++
    g.chaseResult = escapes ? { escaped: true } : undefined
    p.observe(g, outerStops)
    const done = jobs.reduce((m, j, b) => m | (+archive.done.has(j) << b), 0), found = tapes.reduce((m, t, b) => m | (+archive.done.has(t.id) << b), 0)
    out('merit', feat, !g.testDrive, stages.indexOf(state.stage), state.hacked.reduce((m, b) => m | (1 << b), 0), state.file, state.best, state.upstairs, state.driving, g.speed,
      -g.player.z, g.player.x, book.papers, book.portions, book.visits, book.metro, book.returned, book.prints, book.mates, book.trailBook, book.checks, book.ration, book.baskets,
      book.tuned, book.dinners, book.bestConcert, book.passbook, book.hotelKey, book.volleyWins, book.dance, book.crossings, book.samplers, book.salvage, book.dispatches,
      book.swimTime, book.lakeTime, book.seaTime, done, found, rally, ...best, escapes, '|', p.count, p.last ? ids.indexOf(p.last) : -1, ...ids.map((id) => p.progress(id)))
  }
}
