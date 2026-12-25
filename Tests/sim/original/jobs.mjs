// Records the original's typewriter, switchboard, street jobs, archive, petrol run, night events,
// mountain rally, pace notes and concert with random input.
//   cd "$GTA_REFERENCE" && node --experimental-transform-types <this file> > Tests/sim/original/jobs.txt
import { pathToFileURL } from 'node:url'
const at = (file) => import(pathToFileURL(process.cwd() + '/src/' + file))
const { Simulation } = await at('simulation.ts')
const { Press, Switchboard } = await at('plan/boards.ts')
const { Archive } = await at('plan/archive.ts')
const { paceAt } = await at('plan/pace.ts')
const { Sunday, carAt, parity } = await at('life/sunday.ts')
const { rentalFee } = await at('life/hire.ts')
const { Gallery } = await at('night/gallery.ts')
const { Rally, gradeOf, courses } = await at('carpati/rally.ts')
const { passAt, nearestPass } = await at('carpati/terrain.ts')
const { paceNote, paceLines } = await at('carpati/notes.ts')
const { Concert, chart, concertDuration } = await at('life/concert.ts')

const dt = 0.0163
let seed = +(process.argv[2] ?? 1989)
const rounds = +(process.argv[3] ?? 1)
const some = (a, b) => +between(a, b).toFixed(2)
const random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
const chance = (p) => random() < p
const between = (a, b) => a + (b - a) * random()
const pick = (n) => Math.floor(random() * n)
const n = (x) => (Number.isFinite(x) ? +x.toFixed(9) : 0)
const out = (...a) => console.log(a.map((x) => (typeof x === 'number' ? n(x) : typeof x === 'boolean' ? +x : x)).join(' '))
// Answers are written when something in `watch` changes and every 25th step in between.
let last = '', quiet = 0
const row = (kind, input, watch, rest) => {
  const now = watch.map(Number).join()
  if (now === last && ++quiet < 25) return out(kind, ...input)
  last = now
  quiet = 0
  out(kind, ...input, '|', ...watch, ...rest)
}
const bits = (list) => list.reduce((sum, on, i) => sum | (+!!on << i), 0)

console.log('# dt ' + dt)
console.log('# press: letter(0 a step) | row letters strikes left elapsed done')
for (let k = 0; k < 4 * rounds; k++) {
  const p = new Press()
  const words = ['PAINE', 'CURENT', 'LIBERTATE']
  out('press', 'new')
  for (let i = 0; i < 4000 && p.row < 3; i++) {
    let letter = 0, done = 0
    if (chance(0.07)) letter = (chance(0.8) ? words[p.row][p.letters] : String.fromCharCode(65 + pick(26))).charCodeAt(0)
    if (letter) done = +(p.type(String.fromCharCode(letter)) === 'done')
    else p.tick(dt)
    out('press', letter, p.row, p.letters, p.strikes, p.deadline, p.elapsed, done)
  }
}

console.log('# board: tile | selected turns live sockets done')
for (const second of [false, true]) {
  const b = new Switchboard(second)
  out('board', 'new', +second, b.selected, b.moves, bits([...Array(12).keys()].map((i) => b.live.has(i))), bits(b.sockets), ...b.mask)
  for (let i = 0; i < 500 && !b.sockets.every(Boolean); i++) {
    // Turn the wrong tiles more often, or this would take a while.
    const tile = pick(12)
    if (i > 60 && b.live.has(tile) && chance(0.9)) continue
    const done = b.rotate(tile)
    out('board', tile, b.selected, b.moves, bits([...Array(12).keys()].map((i) => b.live.has(i))), bits(b.sockets), +done)
  }
}

console.log('# file: job score | done best*5 fee best complete')
for (let k = 0; k < 3 * rounds; k++) {
  const g = new Simulation([], () => {}, () => {})
  g.plan.archive.done.clear()
  const names = ['press', 'power', 'video', 'taxi', 'rally']
  out('file', 'new')
  for (let i = 0; i < 40; i++) {
    const job = pick(5), id = names[job]
    const score = +(job === 3 ? 1 + pick(240) : job === 1 ? 1 + pick(60) : between(8, 170)).toFixed(3)
    const lei = g.pocket.lei
    g.plan.finish(id, score, { style: 0, samples: [], splits: [] })
    const a = g.plan.archive
    out('file', job, score, bits(names.map((id) => a.done.has(id))), ...names.map((id) => a.best[id] ?? 0), g.pocket.lei - lei,
      g.plan.result.best, g.plan.result.reward)
  }
}

console.log('# run: ready moving served stars goal damage | index result heat time tips tape score')
{
  const g = new Simulation([], () => {}, () => {})
  const plan = g.plan
  let served = false, goal = 0, heat = 0, score = 0, result = 0
  plan.cab.update = () => served
  plan.cancel = (why) => ((result = !why ? 0 : why === 'Out of time' ? 3 : why === 'The tape snapped' ? 4 : 2), (plan.ride = null))
  plan.finish = (id, n) => ((result = 1), (score = n), (plan.ride = null))
  g.heat = (stars) => (heat = stars)
  g.car.style = 0
  for (let k = 0; k < 9 * rounds; k++) {
    const id = ['video', 'taxi', 'rally'][k % 3]
    out('run', 'new', 2 + (k % 3))
    plan.ride = { id, index: 0, time: 0, started: false, penalty: 0, tape: 100, run: { style: 0, samples: [], splits: [] } }
    const r = plan.ride, step = 0.049, rough = k % 9 === 3, slow = k % 9 > 5
    result = 0
    for (let i = 0; i < 6000 && !result; i++) {
      const moving = chance(0.02), stars = chance(0.2) ? 0 : pick(6), loss = r.started && chance(rough ? 0.1 : 0.004) ? +between(0, 14).toFixed(3) : 0
      const ready = !chance(0.0003)
      goal = chance(slow ? 0.0004 : 0.008) ? some(0, 12) : some(12.1, 200)
      served = chance(0.004)
      const p = plan.goal ?? { x: 0, z: 0 }
      g.state.driving = ready
      g.state.stars = stars
      g.car.place({ x: p.x + goal, z: p.z, yaw: 0 })
      g.car.body.setLinearVelocity({ x: 0, y: 0 })
      heat = 0
      plan.damage(loss)
      plan.update(moving ? new Set(['KeyW']) : new Set(), step)
      const tips = id === 'taxi' ? Math.max(1, Math.round((125 - r.time) * 1.25 + 90 - r.penalty)) : 0
      row('run', [ready, moving, served, stars, goal, loss], [r.index, result, heat], [r.time, tips, r.tape, result === 1 ? score : 0])
    }
  }
}
console.log('# pace: time | x y yaw in Unreal axes')
for (let i = 0; i < 120; i++) {
  const t = i / 2, p = paceAt(undefined, t)
  out('pace', t, -p.z, p.x, -p.yaw)
}
console.log('# hire: style savings | lei')
for (let style = 0; style < 31; style++) for (const saved of [0, 199, 200]) out('hire', style, saved, style === 6 ? 26 : rentalFee(style, saved) ?? -1)

console.log('# lane: place age | metres')
for (let i = 0; i < 400; i++) {
  const place = pick(4), age = between(0, 40)
  out('lane', place, age, carAt(place, age))
}

console.log('# sunday: act driving stars moved speed slip load health goal | phase ahead flowing clean cost net age litres remaining metres')
{
  const g = new Simulation([], () => {}, () => {})
  let net = -1, slip = 0, load = 0
  Object.defineProperty(g, 'slip', { get: () => slip })
  Object.defineProperty(g.motor, 'load', { get: () => load, set() {} })
  g.pocket.finishSunday = (route, n) => ((net = n), true)
  const s = g.life.sunday
  s.park = s.forecourt = () => {}
  s.clearLane = () => true
  g.life.show = g.save = () => {}
  for (let k = 0; k < 5 * rounds; k++) {
    s.reset(true)
    g.state.driving = true
    g.state.stars = 0
    g.state.prize = k % 3 === 0
    g.car.hp = +between(60, 100).toFixed(2)
    const route = k % 2, style = k % 4 < 2 ? 0 : 1
    g.car.place({ x: 0, z: 0, yaw: 0 })
    s.join(route, { age: 0, litres: 0, flow: false })
    out('sunday', 'new', route, g.state.prize, g.car.hp)
    let x = 0, away = 2000 + pick(1500), speed = 0
    for (let i = 0; i < 9000 && s.phase; i++) {
      const step = s.phase === 'drive' ? 0.049 : 0.0489
      const act = chance(s.phase === 'drive' ? (away < 13 ? 0.1 : 0.003) : 0.006)
      if (chance(0.01)) speed = +between(k % 5 === 4 ? 25 : 8, k % 5 === 4 ? 40 : 24).toFixed(2)
      if (away < 13) speed = chance(0.5) ? 1.5 : 3
      const moved = s.phase === 'drive' ? (away < 13 ? 0 : +(speed * step).toFixed(3)) : 0
      if (chance(0.02)) slip = +between(-0.5, 0.5).toFixed(3)
      if (chance(0.02)) load = +random().toFixed(3)
      if (chance(k % 2 ? 0 : 0.002)) g.car.hp = Math.max(1, +(g.car.hp - between(0, 3)).toFixed(2))
      if (chance(0.00004)) g.state.stars = 1
      if (chance(0.00004)) g.state.driving = false
      x += moved
      away = Math.max(5, +(away - moved).toFixed(3))
      g.car.place({ x, z: 0, yaw: 0 })
      g.car.body.setLinearVelocity({ x: speed, y: 0 })
      const target = s.trip.target
      Object.defineProperty(s, 'arrived', { configurable: true, get: () => s.phase === 'drive' && away < 13 })
      net = -1
      if (act) s.interact()
      s.tick(step)
      const phase = { queue: 1, pump: 2, drive: 3 }[s.phase] ?? 0
      row('sunday', [act, g.state.driving, g.state.stars, moved, speed, slip, load, g.car.hp, away],
        [phase, s.ahead, s.flowing, phase ? s.clean : 0, phase ? s.cost : 0, net], [phase ? s.age : 0, s.litres, s.remaining, s.metres])
    }
  }
}

console.log('# night: driving in_van runs busy stars hits speed goal away | result started stage count')
for (let k = 0; k < 9 * rounds; k++) {
  const event = k % 3
  const g = new Simulation([], () => {}, () => {})
  const night = g.night
  let result = 0
  night.stop = () => {}
  night.finish = (won) => (result = won ? 3 : 4)
  night.cancel = () => (result = 5)
  const spot = event === 0 ? (await at('outer.ts')).heistSpot : (await at('outer.ts')).portGallery
  const van = g.space.actor('van', { x: 0, z: 0, yaw: 0 })
  Object.defineProperty(g, 'player', { get: () => (g.state.driving ? g.car : g.hero) })
  g.heat = () => {}
  if (event === 0) night.heist = { van, seated: false }
  if (event === 1) night.gallery = new Gallery(g)
  if (event === 2) night.circuit = { gate: 0, launched: false }
  night.start = g.time
  out('night', 'new', event)
  let driving = event === 2, inVan = false, busy = false, stars = 0
  for (let i = 0; i < 5000 && !result; i++) {
    if (event === 0 && chance(0.01)) (inVan = driving = true)
    if (event === 0 && chance(0.02)) stars = pick(6)
    if (chance(k % 9 === 3 && inVan ? 0.05 : 0.0004)) driving = !driving
    const runs = !(event === 0 && chance(0.0003))
    const goal = event === 0 ? some(0, chance(0.001) ? 70 : 54) : event === 1 ? some(0, chance(0.001) ? 9 : 7.9) : chance(0.03) ? some(0, 11) : some(11.6, 200)
    const away = some(0, 1300), speed = +between(0, 3).toFixed(2)
    let hits = 0
    g.time += dt
    g.state.driving = driving
    g.state.stars = stars
    van.hp = runs ? 100 : 0
    if (event === 0) {
      g.car = inVan ? van : g.dacia
      const p = night.heist.seated ? { x: spot.x + away, z: spot.z } : { x: spot.x, z: spot.z }
      van.place({ x: p.x + (night.heist.seated || inVan ? 0 : goal), z: p.z, yaw: 0 })
      g.hero.place({ ...p, yaw: 0 })
      if (driving && !inVan) g.car.place({ ...p, yaw: 0 })
    } else if (event === 1) {
      g.hero.place({ x: spot.x + goal, z: spot.z, yaw: 0 })
      if (chance(0.02))
        for (const lamp of night.gallery.targets) if (!night.gallery.next && !lamp.lit && hits < 3 && chance(0.4)) (night.gallery.light(lamp, 'pulse'), hits++)
    } else {
      const gate = night.gate
      g.car.place({ x: gate.x + goal, z: gate.z, yaw: 0 })
      g.car.body.setLinearVelocity({ x: speed, y: 0 })
    }
    if (!driving) g.car.body.setLinearVelocity({ x: 0, y: 0 })
    night.update(dt)
    row('night', [driving, inVan && driving, runs, busy, stars, hits, g.car.speed, goal, away],
      [result, event === 0 ? night.heist.seated : event === 2 ? night.circuit.launched : 0,
        event === 1 ? night.gallery.wave : event === 2 ? night.circuit.gate : 0, event === 1 ? night.gallery.count : 0], [])
  }
}

console.log('# pass: reset s off speed | done valid wrong penalty medal total voice turn bend high seconds countdown next note-at note-distance')
{
  const names = Object.keys(paceLines), bends = ['easy', 'medium', 'tight', 'hairpin', 'landmark']
  const medals = { Bronz: 1, Argint: 2, Aur: 3 }
  const records = [[], [], [], []]
  for (let k = 0; k < 5 * rounds; k++) {
    const id = [0, 1, 2, 0, 3][k % 5]
    const r = new Rally(id, 0, records[id])
    out('pass', 'new', id, records[id].length, ...records[id])
    const quick = k % 2 ? 1.35 : 0.8
    let speed = 0, s = r.start, lost = 0
    for (let i = 0; i < 40000 && !r.finished; i++) {
      const step = 0.049
      let act = 0, off = 0, place = r.s
      speed += (between(12, 34) * quick - speed) * 0.05
      if (r.countdown > 0) r.launch(step)
      else {
        if (chance(0.0006)) lost = 5 + pick(30)
        if (lost && !--lost) {
          act = 1
          r.resetToRoad()
          s = r.s
        }
        const back = chance(0.0004) ? -40 : 0
        s = Math.max(0, s + speed * step + back)
        off = lost ? 14 : 0
        const p = passAt(s, off)
        r.advance(p, step)
        // Read the survey the way the rally does, so both hear the same place.
        const spot = nearestPass(p.x, p.z)
        place = spot.s
        off = spot.distance
      }
      const note = r.note(speed)
      row('pass', [act, place, off, speed],
        [r.tape.length, r.valid, r.wrong, r.penalty, r.finished ? medals[gradeOf(r.total, id)] : 0, r.finished ? r.total : 0,
          note ? names.indexOf(note.voice) : -1, note ? { left: -1, straight: 0, right: 1 }[note.turn] : 0, note ? bends.indexOf(note.severity) : 0],
        [r.high, r.seconds, r.countdown, r.next, note?.at ?? 0, note?.distance ?? 0])
      s = r.s
    }
    const best = r.best.at(-1) ?? 0
    if (!best || r.total < best) records[id] = r.tape.slice()
  }
}

console.log('# note: index | lane pitch bass time')
chart.forEach((c, i) => out('note', i, c.lane, c.pitch, c.bass, c.time))
console.log('# concert: lane(-1 none) time | index hits perfect slips streak best percent prize')
for (let k = 0; k < 4 * rounds; k++) {
  const c = new Concert(), skill = [1, 0.93, 0.75, 0.45][k % 4], spread = [0.05, 0.12, 0.2, 0.25][k % 4]
  let time = 0
  c.connect({ now: () => time, strike() {} })
  out('concert', 'new')
  const plan = chart.filter(() => chance(skill)).map((x) => ({ t: x.time + between(-spread, spread), lane: x.lane }))
  if (k % 4) for (let i = 0; i < k * 3; i++) plan.push({ t: between(1, 43), lane: pick(4) })
  plan.sort((a, b) => a.t - b.t)
  let i = 0
  while (!c.complete) {
    time += 0.0487
    let lane = -1
    if (plan[i] && plan[i].t <= time) {
      lane = plan[i].lane
      time = Math.max(plan[i++].t, c.elapsed)
      c.tap(['KeyA', 'KeyS', 'KeyD', 'Space'][lane])
    } else c.tick(dt)
    out('concert', lane, time, c.index, c.hits, c.perfect, c.slips, c.streak, c.best, c.percent, c.prize)
  }
}
