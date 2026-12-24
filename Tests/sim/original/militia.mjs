// Records the original's patrol plan, search, arrest and pistols on random chases.
//   cd "$GTA_REFERENCE" && node --experimental-transform-types <this file> > Tests/sim/original/militia.txt
import { pathToFileURL } from 'node:url'
const { Simulation } = await import(pathToFileURL(process.cwd() + '/src/simulation.ts'))

const dt = 0.0317
let seed = +(process.argv[2] ?? 1989)
const seconds = +(process.argv[3] ?? 80)
const random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
const chance = (p) => random() < p
const between = (a, b) => a + (b - a) * random()
const n = (x) => (Number.isFinite(x) ? +x.toFixed(9) : 10000)
const wrap = (a) => Math.atan2(Math.sin(a), Math.cos(a))
const street = () => {
  const g = new Simulation([], () => {}, () => {})
  g.traffic.reset()
  return g
}

console.log('# plan: stars driving officers cruisers vans')
{
  const { traffic } = street()
  for (let stars = 0; stars <= 5; stars++)
    for (const driving of [false, true]) {
      const count = { inspector: 0, car: 0, van: 0 }
      if (stars) traffic.patrols.slice(0, -2).forEach((a, i) => (count[a.kind] += traffic.assigned(a, i, stars, driving)))
      console.log(['plan', stars, +driving, count.inspector, count.car, count.van].join(' '))
    }
}

console.log('# chase: crime calm(-1 none) stage driving seen pursuers pressure nearest speed | stars pressure escape searching arrest spotted')
{
  const g = street()
  const { dispatch } = g.traffic
  const unit = g.traffic.patrols[0], cruiser = g.traffic.patrols[7]
  const wall = { actor: g.space.actor('wall', { x: 900, z: 900, yaw: 0 }) }
  let hidden = false, arrest = 0, stage = 'free', driving = false, pressure = 0, chasers = 1, cooldown = 0
  g.space.trace = () => (hidden ? wall : {})
  g.advance = () => {}
  g.recover = () => {
    arrest = 1
    g.traffic.reset()
    g.heat(stage === 'gate' ? 5 : stage === 'hold' ? 4 : stage === 'evade' ? 3 : 0)
    g.grace = 9
    g.pressure = 0
  }
  Object.defineProperty(g, 'speed', { get: () => speed })
  let speed = 0
  g.grace = 0
  for (let i = 0; i < (2 * seconds) / dt; i++) {
    let crime = -1, calm = -1
    if (chance(0.012)) hidden = !hidden
    if (chance(0.006)) pressure = chance(0.5) ? 0 : +between(0.5, 1).toFixed(3)
    if (chance(0.01)) chasers = Math.floor(random() * 4)
    if (chance(0.004)) driving = !driving
    if (chance(0.02)) speed = +(driving ? between(0, 30) : between(0, 7)).toFixed(3)
    if (chance(0.002)) stage = ['free', 'free', 'evade', 'hold', 'gate', 'escape'][Math.floor(random() * 6)]
    if (chance(0.0015)) (calm = +between(0, 4).toFixed(2)), (g.grace = Math.max(g.grace, calm)), (g.pressure = 0)
    const s = g.state
    s.stage = stage
    s.driving = driving
    if (chance(s.stars ? 0.004 : 0.04)) {
      crime = Math.floor(random() * 10)
      const stars = s.stars
      const want = [Math.max(2, stars), Math.max(3, stars), Math.max(2, stars + 1), Math.max(3, stars + 1), Math.max(2, stars),
        Math.max(3, stars), Math.max(1, stars), stars + 1, Math.max(1, stars), Math.max(1, stars)][crime]
      const crowd = crime === 2 || crime === 3
      if (crowd ? cooldown <= 0 : !(crime === 7 && stage === 'evade')) g.heat(want)
      if (crowd && cooldown <= 0) cooldown = 0.75
    }
    const player = driving ? g.car : g.hero
    player.place({ x: 0, z: 0, yaw: 0 })
    unit.reset({ x: 0, z: 14, yaw: 0 })
    cruiser.active = chance(0.9)
    cruiser.reset({ x: 0, z: +between(10, 40).toFixed(2), yaw: 0 })
    dispatch.units.splice(0, 9, unit, cruiser)
    g.time += dt
    g.grace -= dt
    cooldown -= dt
    const report = s.stars > dispatch.stars
    const check = dispatch.sample - dt <= 0 || report
    dispatch.update(player, s.stars, dt, g.time)
    // A new report counts as a sighting.
    const seen = +(check && (dispatch.spotted || report) && s.stars > 0)
    arrest = 0
    g.respond(dt, pressure, Array(chasers).fill(unit))
    console.log(
      ['c', crime, n(calm), ['escape', 'evade', 'hold', 'gate', 'free'].indexOf(stage), +driving, seen, chasers, n(pressure),
        n(dispatch.closestMotor), n(speed), s.stars, n(g.pressure), n(g.escape), +(dispatch.searching && s.stars > 0), arrest, +dispatch.reacquired].join(' ')
    )
  }
}

console.log('# pistols: stars driving blocked speed count (can clear distance angle)* | aiming fixed elapsed duration shot')
{
  const g = street()
  const officers = g.traffic.patrols.slice(0, 4)
  const fire = g.traffic.sidearms
  const blind = new Set()
  const bystander = g.space.actor('walker', { x: 900, z: 900, yaw: 0 })
  let shot = -1
  g.space.trace = (from) => {
    const shooter = officers.find((a) => Math.hypot(a.x - from.x, a.z - from.z) < 1e-6)
    return { ...from, actor: blind.has(shooter) ? bystander : target() }
  }
  g.action.hurt = (loss) => (shot = loss)
  g.damageVehicle = (car, at, severity) => (shot = severity * 53)
  const target = () => (g.state.driving ? g.car : g.hero)
  const spots = officers.map(() => ({ x: 0, z: 10, yaw: 0, vx: 0, vz: 0, turn: 0 }))
  let count = 4, stars = 3, driving = false, speed = 0
  g.grace = 0
  for (let i = 0; i < (2 * seconds) / dt; i++) {
    if (chance(0.003)) stars = Math.floor(1 + random() * 5)
    if (chance(0.003)) driving = !driving
    if (chance(0.004)) count = Math.floor(random() * 5)
    if (chance(0.01)) speed = between(0, driving ? 18 : 7)
    if (chance(0.0015)) g.grace = 1
    g.state.stars = stars
    g.state.driving = driving
    g.hero.active = !driving
    target().place({ x: 0, z: 0, yaw: 0 })
    target().body.setLinearVelocity({ x: 0, y: speed })
    officers.forEach((a, k) => {
      const p = spots[k]
      if (chance(0.005)) {
        const away = between(3, 28), at = between(-3, 3)
        p.x = Math.sin(at) * away
        p.z = Math.cos(at) * away
        p.vx = between(-1, 1)
        p.vz = between(-1, 1)
        p.turn = between(-0.9, 0.9)
      }
      p.x += p.vx * dt
      p.z += p.vz * dt
      const stunned = chance(0.002) ? 0.4 : Math.max(0, a.stunned - dt)
      a.reset({ x: p.x, z: p.z, yaw: Math.atan2(p.x, p.z) + p.turn })
      a.stunned = stunned
      if (chance(blind.has(a) ? 0.02 : 0.003)) blind.has(a) ? blind.delete(a) : blind.add(a)
    })
    g.traffic.pursuers.splice(0, 9, ...officers.slice(0, count))
    g.time += dt
    g.grace -= dt
    shot = -1
    fire.update(g, dt)
    const aim = fire.aim
    const facts = officers.slice(0, count).flatMap((a) => {
      const d = Math.hypot(a.x, a.z)
      return [+!a.stunned, +!blind.has(a), n(d), n(wrap(Math.atan2(a.x, a.z) - a.yaw))]
    })
    console.log(
      ['f', stars, +driving, +(g.grace > 0), n(target().speed), count, ...facts, aim ? officers.indexOf(aim.officer) : -1,
        +!!aim?.committed, n(aim?.elapsed ?? 0), n(aim?.duration ?? 0), n(shot)].join(' ')
    )
  }
}
