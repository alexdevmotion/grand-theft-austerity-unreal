// Records the original's bears round a random walker and driver.
//   cd "$GTA_REFERENCE" && node --experimental-transform-types <this file> > Tests/sim/original/bears.txt
import { pathToFileURL } from 'node:url'
const at = (file) => import(pathToFileURL(process.cwd() + '/src/' + file))
const { Simulation } = await at('simulation.ts')
const { Bears, dens, inHaven } = await at('carpati/bears.ts')
const { inPass } = await at('carpati.ts')
const { passAt, nearestPass, passDepth, elevation, tunnel, passLength } = await at('carpati/terrain.ts')
const { angle, distance } = await at('world.ts')

const dt = 0.0163
let seed = +(process.argv[2] ?? 1989)
const seconds = +(process.argv[3] ?? 60)
const random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
const chance = (p) => random() < p
const between = (a, b) => a + (b - a) * random()
const pick = (n) => Math.floor(random() * n)
const n = (x) => (Number.isFinite(x) ? +x.toFixed(9) : 0)
const out = (...a) => console.log(a.map((x) => (typeof x === 'number' ? n(x) : typeof x === 'boolean' ? +x : x)).join(' '))
const moods = ['roam', 'warn', 'charge', 'flee']

// The rules want dens at least 21 m from the road, so that a goal is never on it.
const list = dens()
list.splice(0, list.length, ...list.filter((d) => nearestPass(d.x, d.z).distance > 21.5))

console.log('# dt ' + dt)
console.log('# new | wake slot den x y | rest slot | scare slot s | provoke slot | rescue')
console.log('# see slot helpless blocked health, when they change')
console.log('# step quarry driving car-speed x y lift [car yaw width depth] | hunters, then on changes and every 60th: slot mood swipe yaw vx vy accel since until goal x y')
console.log('# cue slot bits')
for (const [round, start] of [[0, 900], [1, 2400], [2, 5200], [3, 7000]]) {
  const g = new Simulation([], () => {}, () => {})
  const pack = new Bears(g.space)
  pack.pack.splice(12)
  const h = g.hero, car = g.car
  g.action.defend = () => {}
  g.damageVehicle = () => {}
  g.panic = () => {}
  g.notice = () => {}
  h.hp = 100
  g.grace = 0
  g.time = 0
  let cues = new Map()
  const cue = (a, bit) => {
    const b = pack.pack.find((o) => o.actor === a)
    cues.set(b.slot, (cues.get(b.slot) ?? 0) | bit)
  }
  g.sound = (kind, a) => {
    if (kind === 'bearRoar') cue(a, 1)
    if (kind === 'bearSnarl') cue(a, 2)
    if (kind === 'bearSwipe') cue(a, 8)
  }
  const told = new Map(), asleep = new Map(), sight = new Map()
  const blocked = new Map(), fresh = new Set()
  for (const b of pack.pack) {
    const a = b.actor, reset = a.reset.bind(a)
    a.reset = (p) => (fresh.add(b.slot), reset(p))
    a.seek = (x, z, accel) => {
      a.wish = { x, z, accel }
      const px = a.x - Math.sin(a.yaw) * 1.8, pz = a.z - Math.cos(a.yaw) * 1.8
      blocked.set(b.slot, !(passDepth(px, pz) < -0.7 && Math.abs(elevation(px, pz) - elevation(a.x, a.z)) < 3.4))
    }
  }
  const stage = passAt(Math.min(passLength - 300, start), 6)
  let x = stage.x, z = stage.z, yaw = between(-3, 3), speed = 0, driving = false, carSpeed = 0
  out('new')
  for (let i = 0; i < seconds / dt; i++) {
    g.time += dt
    if (chance(0.0012)) driving = !driving
    if (chance(0.01)) speed = chance(0.3) ? 0 : between(1, 7.8)
    if (chance(0.01)) carSpeed = chance(0.4) ? 0 : between(0, 19)
    const pace = driving ? carSpeed : speed
    // Keep to the road, more or less.
    const road = nearestPass(x, z), ahead = passAt(road.s + 9, between(-1, 1) * (driving ? 1 : 12))
    const want = Math.atan2(x - ahead.x, z - ahead.z)
    if (chance(0.03)) yaw = want + between(-0.4, 0.4)
    const nx = x - Math.sin(yaw) * pace * dt, nz = z - Math.cos(yaw) * pace * dt
    if (inPass({ x: nx, z: nz })) (x = nx), (z = nz)
    if (chance(0.0015)) g.grace = g.grace ? 0 : 5
    if (chance(0.01)) h.lift = chance(0.7) ? 0 : 1.1
    g.state.driving = driving
    for (const a of [h, car, g.state.hero, g.state.car]) (a.x = x), (a.z = z), (a.yaw = yaw)
    car.body.setLinearVelocity({ x: -Math.sin(yaw) * pace, y: -Math.cos(yaw) * pace })
    car.lift = 0
    const here = nearestPass(x, z)
    const quarry = !g.grace && !inHaven(car) && !(here.distance < 7 && here.s > tunnel.start - 6 && here.s < tunnel.end + 6)
    // Arrows, spray and falls.
    for (const b of pack.pack) {
      const a = b.actor
      if (!a.active) continue
      a.stunned = Math.max(0, a.stunned - dt)
      if (chance(0.0006)) {
        a.hp = Math.max(0, a.hp - between(10, 45))
        if (a.hp > 0) pack.provoke(a, g.time - dt), out('provoke', b.slot)
        if (chance(0.5)) a.stunned = between(0.3, 1.6)
      }
      if (chance(0.0002) && a.hp > 0) pack.scare(a, g.time - dt), out('scare', b.slot, 11)
    }
    if (chance(0.0003)) out('rescue'), pack.rescue({ time: g.time - dt })
    cues = new Map()
    const before = new Map(pack.pack.map((b) => [b.slot, b.den]))
    const helpless = new Map(pack.pack.map((b) => [b.slot, !!(b.actor.stunned || b.actor.down || b.actor.fall)]))
    pack.update(g, dt)
    for (const b of pack.pack) {
      const a = b.actor
      if (b.den !== before.get(b.slot) || fresh.has(b.slot)) {
        // The same bear may go to rest and wake at the same den in one step.
        if (before.get(b.slot)) out('rest', b.slot)
        if (fresh.delete(b.slot)) out('wake', b.slot, b.den.id, -b.den.z, b.den.x), sight.delete(b.slot), told.delete(b.slot), helpless.set(b.slot, false)
      }
      if (!a.active) continue
      const now = [helpless.get(b.slot), !!blocked.get(b.slot), a.hp].map(Number).join(' ')
      if (now !== sight.get(b.slot)) sight.set(b.slot, now), out('see', b.slot, ...now.split(' ').map(Number))
      if (a.punch === 0.001) cue(a, 4)
    }
    out('step', quarry, driving, driving ? carSpeed : 0, -z, x, driving ? 0 : h.lift, ...(driving ? [-yaw, car.w, car.d] : []), '|', pack.hunting.length)
    for (const [slot, bits] of cues) out('cue', slot, bits)
    for (const b of pack.pack) {
      const a = b.actor
      if (!a.active) continue
      const now = [b.mood, a.punch > 0].join(), quiet = (asleep.get(b.slot) ?? 0) + 1
      if (now !== told.get(b.slot) || quiet >= 60) {
        told.set(b.slot, now)
        asleep.set(b.slot, 0)
        const w = a.dead ? { x: 0, z: 0, accel: 0 } : a.wish
        out('bear', b.slot, moods.indexOf(b.mood), a.punch, a.dead, -angle(a.yaw), -w.z, w.x, w.accel, b.since, b.until, -b.goal.z, b.goal.x, -a.z, a.x)
      } else asleep.set(b.slot, quiet)
      if (!a.dead) {
        a.x += a.wish.x * dt
        a.z += a.wish.z * dt
      }
    }
  }
}
