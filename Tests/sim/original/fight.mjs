// Records what the original game's fists, guard, dodge and belt do with random buttons.
//   cd "$GTA_REFERENCE" && node --experimental-transform-types <this file> > Tests/sim/original/fight.txt
// fight.c plays the same buttons into the Blood rules and compares every step.
import { pathToFileURL } from 'node:url'
const { Simulation } = await import(pathToFileURL(process.cwd() + '/src/simulation.ts'))

const dt = 0.0163 // not a multiple of any timer, so rounding cannot move an edge by a step
const seconds = +(process.argv[2] ?? 60)
const [ATTACK, HEAVY, GUARD, DODGE, AIM, RELOAD] = [1, 2, 4, 8, 16, 32]
let seed = +(process.argv[3] ?? 1989)
const random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
const chance = (p) => random() < p

const g = new Simulation([], () => {}, () => {})
const a = g.action, h = g.hero
Object.defineProperty(a, 'huntingKit', { get: () => true })
g.pocket.post('', 9000)
g.pocket.buySpanner()
g.pocket.buySignal()
const foe = g.space.actor('inspector', { x: 0, z: -1.2, yaw: Math.PI })
const stage = (near) => {
  h.place({ x: 0, z: 0, yaw: 0 })
  foe.reset({ x: 0, z: near ? -1.2 : -30, yaw: Math.PI })
  g.viewYaw = g.pitch = 0
  g.state.stars = 0
  g.pressure = 0
  g.grace = 10
  g.events.length = 0
}
stage(false)
g.step(new Set(), dt)

const n = (x) => +x.toFixed(9)
console.log('# dt ' + dt)
console.log('# pressed held select cycle airborne near flares hit loss | punch dodge guard aim health slot combo riposte pulse scatter arc spray wait')
let held = 0, near = true, calm = 0
for (let i = 0; i < seconds / dt; i++) {
  let pressed = 0, select = -1, cycle = 0, hit = 0, loss = 0
  if (chance(0.006)) near = !near
  stage(near)
  if (calm) {
    calm--
    held = 0
  } else {
    for (const [button, down, up] of [
      [ATTACK, 0.05, 0.07],
      [GUARD, 0.02, 0.05],
      [AIM, 0.008, 0.03],
    ]) {
      if (held & button) {
        if (chance(up)) held &= ~button
      } else if (chance(down)) {
        held |= button
        pressed |= button
      }
    }
    if (chance(0.02)) pressed |= HEAVY
    if (chance(0.015)) pressed |= DODGE
    if (chance(0.01)) pressed |= RELOAD
    if (!held && !pressed) {
      if (chance(0.06)) select = Math.floor(random() * 8)
      // Mid-blow the original turns the wheel from the slot on show, not the one in hand.
      else if (!a.punch && chance(0.03)) cycle = chance(0.5) ? 1 : -1
    }
    if (chance(0.03)) {
      hit = 1 + Math.floor(random() * 3) // front, behind, shot
      loss = 5 + Math.floor(random() * 20)
    }
  }
  const flares = g.pocket.book.flares
  // A blow or a shot arrives between two steps, before the buttons.
  if (hit === 1) a.defend(loss, foe)
  if (hit === 2) a.defend(loss, { x: 0, z: 1.2, floor: 0, shove() {} })
  if (hit === 3 && !a.evading) a.hurt(loss, foe)
  a.holdAim = !!(held & AIM)
  if (select >= 0) a.equip(select)
  if (cycle) a.cycle(cycle)
  a.holdAim = !!(held & AIM)
  if (!(held & GUARD)) a.block(false)
  if (pressed & GUARD) a.block(true)
  if (pressed & RELOAD) a.charge()
  if (pressed & DODGE) a.evade(new Set())
  if (pressed & HEAVY) a.attack(true)
  if (pressed & ATTACK) a.press()
  if (!(held & ATTACK)) a.firing = false
  if (!a.buffered && chance(0.01)) a.jump()
  const airborne = +a.airborne
  if (!g.pocket.book.flares) g.pocket.post('', 0, {}, { flares: 9 })
  const down = h.hp
  g.step(new Set(), dt)
  if (!down) calm = 3
  const p = a.packs
  const wait = { signal: Math.min(1.65, a.launcher.wait), bow: a.bow.wait, spray: a.spray.refill }[a.holster] ?? p[a.weapon].reload
  console.log(
    [pressed, held, select, cycle, airborne, +near, flares, hit, loss].join(' ') + ' ' +
    [a.punch, a.dodge, a.guard, a.aim, h.hp].map(n).join(' ') + ' ' +
    [a.slot, a.combo, +a.riposte, p.pulse.ammo, p.scatter.ammo, p.arc.ammo, a.spray.charge, n(wait)].join(' ')
  )
}
