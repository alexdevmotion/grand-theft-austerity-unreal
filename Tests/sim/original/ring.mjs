// Records the original's three-round bout with random buttons and distances.
//   cd "$GTA_REFERENCE" && node --experimental-transform-types <this file> > Tests/sim/original/ring.txt
import { pathToFileURL } from 'node:url'
const at = (file) => import(pathToFileURL(process.cwd() + '/src/' + file))
const { Simulation } = await at('simulation.ts')
const { Bout } = await at('night/ring.ts')
const { fightPlaza } = await at('outer.ts')
const { angle } = await at('world.ts')

const dt = 0.0163
let seed = +(process.argv[2] ?? 1989)
const seconds = +(process.argv[3] ?? 150)
const random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
const chance = (p) => random() < p
const n = (x) => +x.toFixed(9)
const [ATTACK, HEAVY, GUARD, DODGE] = [1, 2, 4, 8]

const g = new Simulation([], () => {}, () => {})
const a = g.action, h = g.hero, night = g.night
const rival = g.space.actor('inspector')
let walk = [0, 0], result = 0
const legs = rival.walk.bind(rival)
rival.walk = (yaw, speed, step, facing = yaw) => {
  walk = [speed, speed ? angle(yaw - facing) : 0]
  legs(yaw, speed, step, facing)
}
const outcomes = { won: 1, lost: 2, left: 3 }
const finish = night.finish.bind(night), cancel = night.cancel.bind(night)
night.finish = (won, text) => ((result = won ? 1 : 2), finish(won, text))
night.cancel = (text) => ((result = 3), cancel(text))

console.log('# dt ' + dt)
console.log('# new, then: pressed held distance from-centre heal | round result live combo heavy punch hp stunned guard warning walk turn health player-stunned')
let held = 0, range = 1.3, away = 0, bouts = 0
const place = () => {
  h.place({ x: fightPlaza.x + away, z: fightPlaza.z, yaw: 0 })
  rival.place({ x: h.x, z: h.z - range, yaw: Math.PI })
  g.viewYaw = g.pitch = 0
  g.grace = 10
  g.state.stars = 0
}
for (let i = 0; i < seconds / dt; i++) {
  if (!night.bout) {
    away = 0
    h.hp = 100
    held = 0
    place()
    g.step(new Set(), dt)
    a.block(false)
    a.firing = false
    a.dodge = 0
    night.bout = new Bout(g, rival)
    result = 0
    bouts++
    console.log('new')
  }
  if (chance(0.01)) range = chance(0.7) ? +(1 + 0.8 * random()).toFixed(2) : +(1 + 4 * random()).toFixed(2)
  away = chance(away ? 0.02 : 0.0004) ? (away ? 0 : 9) : away
  let pressed = 0
  // Every other bout goes to a decent boxer, who guards most blows in time.
  const good = bouts % 2 === 1
  const warned = good && night.bout.warning > 0.4
  for (const [button, down, up] of [[ATTACK, good ? 0.05 : 0.03, 0.05], [GUARD, warned ? 0.12 : 0.004, warned ? 0.002 : 0.08]])
    if (held & button) {
      if (chance(up)) held &= ~button
    } else if (chance(down)) {
      held |= button
      pressed |= button
    }
  if (chance(0.02)) pressed |= HEAVY
  // A press between the last closed step and the first live one counts here only a step later.
  if (!night.bout.live && g.time + dt >= night.bout.readyAt) {
    pressed &= ~(ATTACK | HEAVY)
    held &= ~ATTACK
  }
  if (chance(0.008)) pressed |= DODGE
  const heal = +(h.hp > 0 && h.hp < 60 && good && chance(0.01))
  if (heal) h.hp = 100
  place()
  if (!(held & GUARD)) a.block(false)
  if (pressed & GUARD) a.block(true)
  if (pressed & DODGE) a.evade(new Set())
  if (pressed & HEAVY) a.attack(true)
  if (pressed & ATTACK) a.press()
  if (!(held & ATTACK)) a.firing = false
  const bout = night.bout
  walk = [0, 0]
  g.step(new Set(), dt)
  console.log(
    [pressed, held, range, away, heal, Math.min(2, bout.round), result, +(!result && bout.live), bout.combo, +bout.heavy, n(rival.punch),
      n(rival.hp), n(rival.stunned), n(bout.guard), n(result ? 0 : bout.warning), ...walk.map(n), n(h.hp), n(h.stunned)].join(' ')
  )
}
