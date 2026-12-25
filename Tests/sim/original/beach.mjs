// Records the original's volleyball, Disco Ring, giant chess, relay desk, swimming and rowing with
// random input.
//   cd "$GTA_REFERENCE" && node --experimental-transform-types <this file> > Tests/sim/original/beach.txt
import { pathToFileURL } from 'node:url'
const at = (file) => import(pathToFileURL(process.cwd() + '/src/' + file))
const { Volleyball } = await at('litoral/volleyball.ts')
const { Dance, choreography, steps } = await at('litoral/ring.ts')
const { GardenChess, legal, forces } = await at('litoral/chess.ts')
const { Panou } = await at('carpati/panou.ts')
const { Aquatics } = await at('litoral/aquatics.ts')
const { courses, berth, channelDepth, clearance } = await at('litoral/waters.ts')
const { angle, distance } = await at('world.ts')

const dt = 0.0163
let seed = +(process.argv[2] ?? 1989)
const rounds = +(process.argv[3] ?? 1)
const random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
const chance = (p) => random() < p
const between = (a, b) => a + (b - a) * random()
const pick = (n) => Math.floor(random() * n)
const n = (x) => (Number.isFinite(x) ? +x.toFixed(9) : 0)
const out = (...a) => console.log(a.map((x) => (typeof x === 'number' ? n(x) : typeof x === 'boolean' ? +x : x)).join(' '))
// Answers are written when something in `watch` changes and every `calm`th step in between.
let last = '', quiet = 0
const row = (kind, input, watch, rest, calm = 40) => {
  const now = watch.map(Number).join()
  if (now === last && ++quiet < calm) return out(kind, ...input)
  last = now
  quiet = 0
  out(kind, ...input, '|', ...watch, ...rest)
}
const keysOf = (x, y) => [x > 0 && 'KeyD', x < 0 && 'KeyA', y > 0 && 'KeyW', y < 0 && 'KeyS'].filter(Boolean)

console.log('# dt ' + dt)
console.log('# volley: press(1 J, 2 V) across forward | ours theirs server waiting done rallies combo streak digs spikes flying to stroke viable armed, ball left quality pause and x y speed phase jump stroke of the four')
const strokes = ['ready', 'serve', 'swing', 'dig', 'spike']
for (let k = 0; k < 5 * rounds; k++) {
  const v = new Volleyball()
  const skill = [0.95, 0.4, 0.8, 0.98, 0.65][k % 5]
  let x = 0, y = 0, tried
  out('volley', 'new')
  for (let i = 0; i < 40000 && !v.done; i++) {
    if (chance(0.03)) [x, y] = chance(0.6) ? [0, 0] : [pick(3) - 1, pick(3) - 1]
    let press = 0
    if (v.canHit && v.flight !== tried && chance(0.09)) {
      tried = v.flight
      if (chance(skill)) press = chance(0.75) ? 2 : 1
    }
    if (chance(v.waiting ? 0.03 : 0.004)) press = 1 + pick(2)
    if (press) v.tap(press === 2 ? 'KeyV' : 'KeyJ')
    v.tick(new Set(keysOf(x, y)), dt)
    const f = v.flight
    row('volley', [press, x, y],
      [v.ours, v.theirs, v.server, v.waiting, v.done, v.rallies, v.combo, v.streak, v.digs, v.spikes, !!f, f ? f.to : 0,
        f ? strokes.indexOf(f.move) : 0, f ? f.viable : 0, v.armed === 'spike' ? 4 : v.armed === 'receive' ? 3 : v.armed ? 1 : 0, v.canHit],
      [v.ball.x, v.ball.z, v.ball.y, f ? v.left : 0, v.quality, v.point,
        ...v.players.flatMap((a) => [a.x, a.z, a.speed, a.phase, a.jump, strokes.indexOf(a.action)])], 90)
  }
}

console.log('# note: lane time')
for (const c of choreography) out('note', c.lane, c.time)
console.log('# dance: lane(-1 none) time | good perfect errors streak best percent done grades')
for (let k = 0; k < 4 * rounds; k++) {
  const d = new Dance()
  const skill = [0.97, 0.7, 0.4, 0.9][k % 4]
  const plan = choreography.filter(() => chance(skill)).map((c) => ({ lane: c.lane, time: c.time + between(-1, 1) * between(0.02, 0.23) }))
  out('dance', 'new')
  while (!d.done) {
    d.tick(dt * between(0.4, 1.6))
    let lane = -1
    const due = plan.findIndex((c) => c.time <= d.time)
    if (due >= 0) lane = plan.splice(due, 1)[0].lane
    else if (chance(0.002)) lane = pick(4)
    if (lane >= 0) d.tap(steps[lane])
    row('dance', [lane, d.time], [d.good, d.perfect, d.errors, d.combo, d.best, d.score, d.done], [...d.grades], 200)
  }
}

console.log('# chess: what(0 step 1 walk 2 select 3 assist) a b | cursor selected left won slide reply retry hint moves pieces')
const kinds = '.pnbrqk'
const comments = [/^Stalemate/, /^No forced/, /^The king can/, /^Blue can/]
for (let k = 0; k < 12 * rounds; k++) {
  const study = k % 3
  const c = new GardenChess(study)
  out('chess', 'new', study)
  for (let i = 0; i < 1500 && !(c.won && !c.slide); i++) {
    let what = 0, a = 0, b = 0
    if (chance(0.06)) {
      what = 1 + pick(3)
      if (what === 1) [a, b] = [pick(3) - 1, pick(3) - 1]
      if (what === 3 && k < 6 && chance(0.7)) what = 2
      if (what === 2) {
        const moves = c.choices
        a = moves.length && chance(0.8) ? moves[pick(moves.length)].to : chance(0.3) ? -1 : chance(0.7) ? c.board.filter((p) => p.white)[pick(2)]?.at ?? 0 : pick(64)
      }
    }
    if (what === 1) c.walk(a, b)
    else if (what === 2) a < 0 ? c.select() : c.select(a)
    else if (what === 3) c.assist()
    else c.tick(dt)
    const move = (m) => (m ? m.from + 64 * m.to : -1)
    const why = c.retry ? comments.findIndex((t) => t.test(c.comment)) : -1
    let mask = 0n
    for (const m of c.choices) mask |= 1n << BigInt(m.to)
    row('chess', [what, a, b],
      [c.cursor, c.selected, c.left, c.won, move(c.slide), move(c.reply), !!c.retry, move(c.hint), why],
      ['0x' + mask.toString(16), c.board.map((p) => kinds.indexOf(p.kind) + (p.white ? 8 : 0) + 16 * p.at).sort((x, y) => x - y).join(',')])
  }
}

console.log('# desk: lamp(-1 none -2 replay) | round length pointer hits strikes calling done lamp pay result')
for (let series = 0; series < 24 * rounds; series++) {
  const p = new Panou(k0(series))
  out('desk', 'new', k0(series), ...p.pattern)
  for (let i = 0; i < 9000 && !p.done; i++) {
    let press = -1, result
    if (!p.calling && !p.error && chance(0.09)) press = chance(0.93) ? p.pattern[p.pointer] : pick(4)
    else if (chance(0.0007)) press = -2
    else if (chance(0.003)) press = pick(4)
    if (press >= 0) result = p.press(press)
    else if (press === -2) p.replay()
    else p.tick(dt)
    row('desk', [press], [p.round, p.length, p.pointer, p.hits, p.strikes, p.calling, p.done, p.lamp, p.pay,
      ['hit', 'miss', 'round', 'finish'].indexOf(result ?? '')], [p.timer], 120)
  }
}
function k0(series) { return series < 12 ? series : series * 7919 }

console.log('# swim: right forward fast brake guided stroke view depth room away-x away-y | index started finished chain reverse, x y yaw vx vy time phase effort afloat steer drive')
const trials = [undefined, 'swimTime', 'lakeTime', 'seaTime']
const plan = [[1, 0], [1, 1], [2, 1], [3, 1], [0, 1], [0, 0], [2, 0], [0, 0]]
for (let k = 0; k < plan.length * rounds; k++) {
  const [trial, auto] = plan[k % plan.length]
  const boat = trial > 1 || (!trial && auto)
  const sea = trial !== 2
  const hero = { x: 0, z: 0, yaw: 0, speed: 0, active: true, seek(x, z) { this.v = { x, z } }, place(p) { Object.assign(this, { x: p.x, z: p.z, yaw: p.yaw }) } }
  let finished = 0, warned = 0
  const g = {
    hero, state: { hero: {}, driving: false }, notice() {}, save() {}, cue() {}, action: { ground() {} }, space: { water: {} },
    sound(kind) { if (kind === 'lifeguard') warned = 1 }, viewYaw: 0, pitch: 0, orbit: 1, firstPerson: false, time: 0, safeFooting: (p) => p,
    pocket: { refresh() {}, book: {}, post: () => true },
  }
  const q = new Aquatics({ g, holiday: { time: 0 }, show() { finished = 1 } })
  q.begin(sea ? 'sea' : 'lake', boat, { x: 0, z: 0, yaw: 0 }, trials[trial])
  const wade = !trial && !boat
  if (wade) {
    hero.place({ x: 1096, z: 850, yaw: -1.5 })
    g.viewYaw = -1.4
    hero.speed = 3.1
    q.drive = hero.speed
    q.effort = Math.min(1, hero.speed / 3.05)
  } else q.launch()
  if (auto && trial) q.auto = true
  out('swim', 'new', trial, boat, wade ? hero.speed : 0, -hero.z, hero.x, -hero.yaw)
  let x = 0, y = 1, fast = 0, brake = 0, shore = 0
  for (let i = 0; i < 30000 && !finished && !shore; i++) {
    const gate = q.mark
    if (gate && !q.auto) {
      const off = angle(Math.atan2(hero.x - gate.x, hero.z - gate.z) - hero.yaw)
      if (boat) [x, y] = [off > 0.12 ? -1 : off < -0.12 ? 1 : 0, 1]
      else g.viewYaw = Math.atan2(hero.x - gate.x, hero.z - gate.z), y = 1, x = 0
    } else if (!gate && chance(0.01)) {
      ;[x, y] = [pick(3) - 1, chance(0.7) ? 1 : pick(3) - 1]
      if (!boat) g.viewYaw += between(-1.5, 1.5)
    }
    if (gate && q.auto && !boat) g.viewYaw = hero.yaw
    if (!gate && i > 2500) (y = 1), (x = 0), (g.viewYaw = Math.PI / 2)
    if (!gate && boat && i > 2500) break
    if (chance(0.004)) fast = +!fast
    if (chance(brake ? 0.03 : 0.0008)) brake = +!brake
    const turning = gate && chance(0.004)
    const input = [turning ? 1 : x, y]
    let stroke = 0
    if (q.started && (q.stroke ? chance(0.13) : chance(0.004))) stroke = 1
    if (stroke) q.key('KeyJ')
    const view = -g.viewYaw
    const gap = (dx, dz) => clearance(hero.x + dx, hero.z + dz, sea, boat)
    const depth = channelDepth(hero, sea), room = gap(0, 0)
    let ax = gap(0.04, 0) - gap(-0.04, 0), az = gap(0, 0.04) - gap(0, -0.04)
    const len = Math.max(0.001, Math.hypot(ax, az))
    ax /= len
    az /= len
    const near = room < 1.2
    const keys = new Set([...keysOf(...input), fast && 'ShiftLeft', brake && 'Space'].filter(Boolean))
    const boated = q.boat
    q.step(keys, dt)
    if (!q.active && !finished) shore = 1
    if (!finished && !shore) {
      const v = hero.v
      hero.x += v.x * dt
      hero.z += v.z * dt
      hero.speed = Math.hypot(v.x, v.z)
      if (hero.speed > 40) throw new Error('fast')
    }
    row('swim', [...input, fast, brake, q.auto || (finished && auto), stroke, boated || (gate && q.auto) ? 0 : view, boated ? 3 : Math.min(3, depth), near ? room : 9, near ? -az : 0, near ? ax : 0],
      finished || shore ? [99, finished, shore, 0, 0] : [q.index, q.started, 0, q.chain, q.flip],
      finished || shore ? [] : [-hero.z, hero.x, -hero.yaw, -hero.v.z, hero.v.x, q.timer, q.phase, q.effort, q.blend, -q.steer, q.drive], 60)
  }
}
