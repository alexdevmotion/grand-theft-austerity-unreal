/** The moves the generator's library lacks, written in its own clip format (see its core/anim/clips/types.ts). */
import type { Ch, Clip, HandTarget, Sample } from '../../src/core/anim/clips/types'
import { cyc, fingers, fist, FISTS, grip, side, smoother, track, v } from '../../src/core/anim/clips/helpers'
import { idle } from '../../src/core/anim/clips/basic'
import { recordedRun, recordedWalk, armLayer, pace } from '../../src/core/anim/clips/recorded'
import { qaxis, qmul } from '../../src/core/anim/quat'

type V3 = [number, number, number]
type Bones = Record<string, Ch>
const TAU = Math.PI * 2
const at = (T: number[], t: number) => (values: number[]) => track(T, values)(t)
const mix = (a: V3, b: V3, w: number): V3 => v(a[0] + (b[0] - a[0]) * w, a[1] + (b[1] - a[1]) * w, a[2] + (b[2] - a[2]) * w)
const hand = (a: HandTarget, b: HandTarget, w: number): HandTarget => ({
  ...b, pos: mix(a.pos, b.pos, w), pole: mix(a.pole, b.pole, w), dir: mix(a.dir!, b.dir!, w), palm: mix(a.palm!, b.palm!, w),
})
/** A hand through timed keys. */
const path = (T: number[], keys: HandTarget[], t: number): HandTarget => {
  const k = (f: (h: HandTarget) => V3) => v(...([0, 1, 2].map((d) => track(T, keys.map((h) => f(h)[d]))(t)) as V3))
  return { ...keys[0], pos: k((h) => h.pos), pole: k((h) => h.pole), dir: k((h) => h.dir!), palm: k((h) => h.palm!) }
}
/** Ease in and out of the idle pose, so gestures layer over standing without a pop. */
const eased = (s: Sample, t: number, duration: number, into = 0.3, out = 0.35): Sample => {
  const w = Math.min(smoother(t / into), smoother((duration - t) / out))
  return w < 1 ? { ...s, blend: { sample: idle.sample(0), w: 1 - w } } : s
}
const stand = (out: Bones) => {
  side(out, 'UpLeg', [0, 0, -3], [0, 0, -3])
  side(out, 'Leg', [-3, 0, 0], [-3, 0, 0])
}

// --- Boxing ---------------------------------------------------------------------------------------------------------

const GUARD_L: HandTarget = { pos: v(0.11, 0.0, 0.3), pole: v(0.5, -1, 0), dir: v(-0.45, 0.8, 0.4), palm: v(-1, 0, 0) }
const GUARD_R: HandTarget = { pos: v(-0.08, 0.02, 0.22), pole: v(-0.5, -1, 0), dir: v(0.4, 0.85, 0.3), palm: v(1, 0, 0) }
const HIGH_L: HandTarget = { pos: v(0.08, 0.08, 0.23), pole: v(0.4, -1, 0.3), dir: v(-0.1, 1, 0.1), palm: v(0, 0, -1) }
const HIGH_R: HandTarget = { pos: v(-0.08, 0.09, 0.22), pole: v(-0.4, -1, 0.3), dir: v(0.1, 1, 0.1), palm: v(0, 0, -1) }
const box = (out: Bones, sink = 0) => {
  side(out, 'UpLeg', [16 + 8 * sink, 0, 4], [-12 + 10 * sink, 0, 6])
  side(out, 'Leg', [-24 - 16 * sink, 0, 0], [-14 - 18 * sink, 0, 0])
  side(out, 'Foot', [8 + 8 * sink, 0, 0], [4 + 8 * sink, 0, 0])
  out.Spine = [6, 0, 0]
  out.Spine1 = [4, -10, 0]
  out.Neck = [0, 6, 0]
  out.Head = [-4, 4, 0]
  fist(out)
}
const fight = (bones: Bones, Left: HandTarget, Right: HandTarget, extra: Partial<Sample> = {}): Sample =>
  ({ bones, root: { ground: true }, ik: { Left, Right }, thumbs: FISTS, gaze: [0, 0], plant: { Left: 1, Right: 1 }, ...extra })

/** One punch. Contact is where the original puts it: 0.43 of a light swing, 0.52 of a heavy one. */
function punch(id: string, name: string, duration: number, arm: 'Left' | 'Right', reach: HandTarget, wind: HandTarget, turn: [number, number], contact: number, sink = 0): Clip {
  const T = [0, contact * 0.45, contact, contact + 0.1, 1].map((x) => x * duration)
  return {
    id, name, category: 'Combat', duration, loop: false,
    sample: (t) => {
      const k = at(T, t), out: Bones = {}
      box(out, k([0, 0.5 * sink, sink, sink * 0.8, 0]))
      const yaw = k([0, turn[0], turn[1], turn[1] * 0.9, 0]), drive = k([0, -0.3, 1, 0.9, 0])
      out.Hips = [0, yaw * 0.45, 0]
      out.Spine1 = [4 + 5 * Math.max(0, drive), -10 + yaw * 0.55, 0]
      out.Neck = [0, 6 - yaw * 0.5, 0]
      out.Head = [-4 - 3 * Math.max(0, drive), 4 - yaw * 0.4, 0]
      if (arm === 'Right') {
        side(out, 'UpLeg', [16 + 6 * drive, 0, 4], [-12 - 5 * Math.max(0, drive), 0, 6])
        out.RightFoot = [4 - 18 * Math.max(0, drive), 0, 0]
      }
      const guard = arm === 'Left' ? GUARD_L : GUARD_R
      const moving = path(T, [guard, wind, reach, reach, guard], t)
      const other = arm === 'Left' ? hand(GUARD_R, HIGH_R, 0.4) : hand(GUARD_L, HIGH_L, 0.4)
      return fight(out, arm === 'Left' ? moving : other, arm === 'Left' ? other : moving, { root: { ground: true, z: 0.05 * Math.max(0, drive) } })
    },
  }
}
const straight = (x: number, z: number, s: 1 | -1): HandTarget => ({ pos: v(x, 0.03, z), pole: v(0.4 * s, -1, 0), dir: v(-0.1 * s, 0.05, 1), palm: v(0, -1, 0) })
const boxing: Clip[] = [
  punch('jab', 'Jab', 0.35, 'Left', straight(0.12, 0.57, 1), GUARD_L, [-6, -4], 0.43),
  punch('cross', 'Cross', 0.33, 'Right', straight(-0.2, 0.56, -1), { ...GUARD_R, pos: v(-0.12, -0.02, 0.16) }, [-8, 26], 0.43),
  punch('hook', 'Hook', 0.47, 'Left', { pos: v(0.24, 0.05, 0.4), pole: v(1, 0.25, 0.2), dir: v(-0.75, 0, 0.66), palm: v(0, -1, 0) }, { ...GUARD_L, pos: v(0.3, -0.06, 0.16) }, [18, -30], 0.43),
  punch('overhand', 'Overhand right', 0.54, 'Right', { pos: v(-0.14, -0.02, 0.56), pole: v(-1, 0.2, 0), dir: v(0.2, -0.3, 1), palm: v(0.2, -1, -0.2) }, { ...GUARD_R, pos: v(-0.3, 0.14, 0.02), pole: v(-1, -0.4, -0.4) }, [-26, 34], 0.52, 0.7),
  {
    // The street finisher: a short left front kick to the thigh, knee first.
    id: 'kick', name: 'Short kick', category: 'Combat', duration: 0.47, loop: false,
    sample: (t) => {
      const k = at([0, 0.11, 0.2, 0.27, 0.47], t), out: Bones = {}
      box(out)
      side(out, 'UpLeg', [k([16, 74, 66, 66, 16]), 0, 4], [-6, 0, 5])
      side(out, 'Leg', [k([-24, -105, -14, -30, -24]), 0, 0], [-16, 0, 0])
      out.LeftFoot = [k([8, -12, 24, 8, 8]), 0, 0]
      out.Spine = [k([6, -4, -12, -8, 6]), 0, 0]
      const off = track([0, 0.06, 0.38, 0.47], [1, 0, 0, 1])(t)
      return fight(out, GUARD_L, GUARD_R, { plant: { Left: off, Right: 1 } })
    },
  },
  {
    id: 'guard', name: 'High guard', category: 'Combat', duration: 2, loop: true,
    sample: (t) => {
      const b = Math.sin(t * TAU) * 0.5 + 0.5, out: Bones = {}
      box(out, 0.45 + 0.1 * b)
      out.Spine = [11, 0, 0]
      out.Head = [6, 4, 0]
      return fight(out, HIGH_L, HIGH_R)
    },
  },
  {
    // Slap the blow aside with the left, right hand loaded.
    id: 'parry', name: 'Parry', category: 'Combat', duration: 0.42, loop: false,
    sample: (t) => {
      const k = at([0, 0.09, 0.2, 0.42], t), out: Bones = {}
      box(out, k([0, 0.4, 0.4, 0]))
      const yaw = k([0, -16, -22, 0])
      out.Hips = [0, yaw * 0.4, 0]
      out.Spine1 = [4, -10 + yaw * 0.6, 0]
      out.Head = [-4, 4 - yaw * 0.6, 0]
      const swat: HandTarget = { pos: v(-0.1, 0.05, 0.42), pole: v(0.8, -0.8, 0), dir: v(-0.6, 0.6, 0.5), palm: v(-0.9, -0.1, -0.2) }
      return fight(out, path([0, 0.09, 0.2, 0.42], [GUARD_L, swat, swat, GUARD_L], t), hand(GUARD_R, { ...GUARD_R, pos: v(-0.16, -0.05, 0.12) }, k([0, 1, 1, 0])))
    },
  },
  {
    id: 'guard_hit', name: 'Blow on the guard', category: 'Combat', duration: 0.36, loop: false,
    sample: (t) => {
      const k = at([0, 0.07, 0.36], t), out: Bones = {}
      box(out, 0.5 + 0.4 * k([0, 1, 0]))
      out.Spine = [11 - 16 * k([0, 1, 0]), 0, 0]
      out.Head = [6 - 8 * k([0, 1, 0]), 4, 0]
      const back = (h: HandTarget): HandTarget => ({ ...h, pos: v(h.pos[0], h.pos[1], h.pos[2] - 0.06 * k([0, 1, 0])) })
      return fight(out, back(HIGH_L), back(HIGH_R), { root: { ground: true, z: -0.06 * k([0, 1, 0.3]) } })
    },
  },
  {
    // Rocked and open after a parry or a heavy blow.
    id: 'stagger', name: 'Stagger', category: 'Reactions', duration: 1.06, loop: false,
    sample: (t) => {
      const T = [0, 0.12, 0.36, 0.62, 1.06], k = at(T, t), out: Bones = {}
      out.Spine = [k([4, -18, -8, 6, 4]), k([0, 14, -8, 4, 0]), k([0, -6, 8, -3, 0])]
      out.Spine1 = [k([2, -10, -4, 4, 2]), 0, 0]
      out.Neck = [k([0, -8, 8, 4, 0]), 0, 0]
      out.Head = [k([0, -18, 10, 8, 0]), k([0, 16, -10, 6, 0]), k([0, 8, -8, 0, 0])]
      side(out, 'UpLeg', [k([6, 24, -4, 12, 6]), 0, 4], [k([-4, -24, 22, -6, -4]), 0, k([5, 8, 10, 6, 5])])
      side(out, 'Leg', [k([-10, -18, -34, -20, -10]), 0, 0], [k([-8, -30, -30, -16, -8]), 0, 0])
      side(out, 'Arm', [k([10, 34, 20, 14, 10]), 0, k([8, 46, 34, 18, 8])], [k([10, 26, 30, 16, 10]), 0, k([8, 54, 30, 16, 8])])
      side(out, 'ForeArm', [k([40, 30, 46, 50, 40]), 0, 0], [k([40, 24, 50, 54, 40]), 0, 0])
      fingers(out, 26)
      return { bones: out, root: { ground: true, z: k([0, -0.1, -0.16, -0.12, 0]) } }
    },
  },
  {
    // A quick slip backwards, weight on the back foot.
    id: 'dodge_back', name: 'Dodge back', category: 'Actions', duration: 0.5, loop: false, travel: [0, 0, -2.4],
    sample: (t) => {
      const k = at([0, 0.12, 0.3, 0.5], t), out: Bones = {}
      box(out, k([0.2, 0.7, 0.5, 0.2]))
      out.Spine = [k([6, -8, -12, 6]), 0, 0]
      out.Head = [k([-4, 6, 8, -4]), 4, 0]
      side(out, 'UpLeg', [k([16, 34, 22, 16]), 0, 4], [k([-12, -26, 10, -12]), 0, 6])
      return fight(out, hand(GUARD_L, HIGH_L, 0.6), hand(GUARD_R, HIGH_R, 0.6), { plant: undefined, root: { ground: true, lift: k([0, 0.05, 0.02, 0]) } })
    },
  },
]

// --- The spanner ------------------------------------------------------------------------------------------------------

/** Right hand on a shaft that points along `shaft`, knuckles towards `edge`. */
function held(pos: V3, shaft: V3, edge: V3, pole: V3 = v(-1, -0.7, -0.2)): HandTarget {
  const n = (a: V3) => { const l = Math.hypot(...a) || 1; return v(a[0] / l, a[1] / l, a[2] / l) }
  const B = n(shaft), d = edge[0] * B[0] + edge[1] * B[1] + edge[2] * B[2]
  const F = n(v(edge[0] - B[0] * d, edge[1] - B[1] * d, edge[2] - B[2] * d))
  return { pos, pole, dir: F, palm: v(B[1] * F[2] - B[2] * F[1], B[2] * F[0] - B[0] * F[2], B[0] * F[1] - B[1] * F[0]) }
}
const IRON = held(v(-0.2, -0.12, 0.26), v(0.1, 0.9, -0.2), v(0, 0.2, 1))
function swing(id: string, name: string, duration: number, contact: number, wind: HandTarget, hit: HandTarget, through: HandTarget, yaw: [number, number, number], lean: number): Clip {
  const T = [0, contact * 0.55, contact, contact + 0.14, 1].map((x) => x * duration)
  return {
    id, name, category: 'Combat', duration, loop: false,
    sample: (t) => {
      const k = at(T, t), out: Bones = {}, turn = k([0, ...yaw, 0])
      box(out, k([0, 0.3, 0.8, 0.8, 0]))
      out.Hips = [0, turn * 0.45, 0]
      out.Spine = [6 + k([0, -4, lean, lean * 1.1, 0]), 0, 0]
      out.Spine1 = [4, -10 + turn * 0.6, 0]
      out.Head = [-4 - k([0, 0, lean * 0.5, lean * 0.5, 0]), 4 - turn * 0.8, 0]
      return fight(out, hand(GUARD_L, HIGH_L, 0.3), path(T, [IRON, wind, hit, through, IRON], t))
    },
  }
}
const spanner: Clip[] = [
  {
    id: 'iron_idle', name: 'Spanner ready', category: 'Combat', duration: 2, loop: true,
    sample: (t) => {
      const b = Math.sin((t / 2) * TAU), out: Bones = {}
      box(out, 0.15 + 0.1 * b)
      return fight(out, GUARD_L, { ...IRON, pos: v(IRON.pos[0], IRON.pos[1] + 0.008 * b, IRON.pos[2]) })
    },
  },
  swing('iron_1', 'Spanner across', 0.46, 0.43, held(v(-0.4, 0.06, 0.02), v(-0.5, 0.5, -0.6), v(0.3, 0.4, 0.8)), held(v(-0.04, -0.1, 0.5), v(0.3, 0, 0.95), v(1, 0, -0.2)), held(v(0.2, -0.24, 0.36), v(0.9, -0.2, 0.2), v(0, -0.2, -1)), [-24, 14, 26], 6),
  swing('iron_2', 'Spanner backhand', 0.44, 0.43, held(v(0.2, -0.02, 0.22), v(0.7, 0.4, -0.4), v(-0.5, 0, 0.8)), held(v(-0.1, -0.08, 0.52), v(0, 0.05, 1), v(-1, 0, 0)), held(v(-0.38, -0.14, 0.26), v(-0.8, 0, 0.4), v(-0.4, 0, -0.8)), [24, -10, -24], 4),
  swing('iron_3', 'Spanner down', 0.56, 0.43, held(v(-0.16, 0.26, 0.02), v(-0.1, 0.5, -0.85), v(0, 0.8, 0.5)), held(v(-0.08, -0.08, 0.5), v(0, 0.2, 1), v(0, -1, 0.2)), held(v(-0.04, -0.42, 0.4), v(0, -0.6, 0.8), v(0, -0.8, -0.6)), [-14, 10, 14], 20),
  swing('iron_heavy', 'Spanner sweep', 0.67, 0.52, held(v(-0.44, -0.06, -0.08), v(-0.8, 0.2, -0.6), v(0.2, 0.2, 1)), held(v(-0.02, -0.14, 0.52), v(0.2, 0, 1), v(1, 0, -0.1)), held(v(0.3, -0.18, 0.26), v(0.95, 0, -0.2), v(-0.2, 0, -1)), [-40, 22, 44], 10),
]

// --- Getting about ----------------------------------------------------------------------------------------------------

/** The recorded run, faster and leaning into it. */
const sprint: Clip = (() => {
  const fast = pace(recordedRun, 0.82)
  return {
    ...fast, id: 'sprint', name: 'Sprint', travel: fast.travel?.map((x) => x * 1.22) as V3,
    sample: (t) => {
      const s = fast.sample(t), m = s.mocap!, rot = { ...m.rot }
      for (const n of Object.keys(rot)) if (/^(Spine|Neck|Left(Shoulder|Arm|ForeArm|Hand)|Right(Shoulder|Arm|ForeArm|Hand))/.test(n)) rot[n] = qmul(qaxis([1, 0, 0], 7), rot[n])
      return { ...s, mocap: { ...m, key: 'sprint', rot } }
    },
  }
})()

interface Stair { thigh: number[]; knee: number[]; foot: number[]; lean: number; bob: number }
function stairs(id: string, name: string, duration: number, g: Stair, rise: number): Clip {
  const c = { thigh: cyc(g.thigh), knee: cyc(g.knee), foot: cyc(g.foot) }
  return {
    id, name, category: 'Locomotion', duration, loop: true, travel: [0, rise, 0.56 / duration],
    sample: (t) => {
      const p = t / duration, out: Bones = {}, swing = Math.sin(p * TAU)
      side(out, 'UpLeg', [c.thigh(p), 0, -4], [c.thigh(p + 0.5), 0, -4])
      side(out, 'Leg', [c.knee(p), 0, 0], [c.knee(p + 0.5), 0, 0])
      side(out, 'Foot', [c.foot(p), 0, 3], [c.foot(p + 0.5), 0, 3])
      side(out, 'Arm', [-14 * swing, 0, 4], [14 * swing, 0, 4])
      side(out, 'ForeArm', [22 - 8 * swing, 0, 0], [22 + 8 * swing, 0, 0])
      out.Hips = [0, 4 * swing, 0]
      out.Spine = [g.lean * 0.6, -2 * swing, 0]
      out.Spine1 = [g.lean * 0.4, -2 * swing, 0]
      out.Head = [-g.lean * 0.3 + (rise < 0 ? 12 : 0), 0, 0]
      fingers(out, 14)
      // The stairs lift the body. The clip only carries the small dip over each planted foot.
      return { bones: out, root: { y: -0.045 + g.bob * Math.cos(p * TAU * 2) } }
    },
  }
}

const wade: Clip = {
  id: 'wade', name: 'Wade', category: 'Locomotion', duration: 1.5, loop: true, travel: [0, 0, recordedWalk.travel![2] * 0.6],
  sample: (t) => {
    const s = armLayer(recordedWalk.sample((t / 1.5) * recordedWalk.duration)), a = (t / 1.5) * TAU
    const out: Bones = { ...s.bones }
    fingers(out, 8)
    const arm = (sgn: 1 | -1): HandTarget => ({
      pos: v(sgn * (0.42 + 0.03 * Math.sin(a)), -0.18 + 0.03 * Math.cos(a), 0.16 + 0.08 * sgn * Math.sin(a)), pole: v(sgn, -0.5, -0.6), dir: v(sgn * 0.5, 0, 0.9), palm: v(0, -1, 0),
    })
    return { ...s, bones: out, ik: { Left: arm(1), Right: arm(-1) } }
  },
}

/** A panicked run with the hands up by the head. */
const flee: Clip = {
  ...recordedRun, id: 'flee', name: 'Run for cover',
  sample: (t) => {
    const s = armLayer(recordedRun.sample(t)), a = (t / recordedRun.duration) * TAU, out: Bones = { ...s.bones }
    fingers(out, 30)
    const arm = (sgn: 1 | -1): HandTarget => ({ pos: v(sgn * 0.13, 0.12 + 0.02 * Math.sin(a), 0.14 + 0.02 * sgn * Math.cos(a)), pole: v(sgn, -0.4, 0.5), dir: v(-sgn * 0.35, 0.9, -0.2), palm: v(-sgn * 0.6, 0, -0.8) })
    return { ...s, bones: out, ik: { Left: arm(1), Right: arm(-1) } }
  },
}

/** Settling out of a walk: the last foot catches the weight and the trunk rocks back. */
const stop: Clip = {
  id: 'stop', name: 'Stop', category: 'Locomotion', duration: 0.55, loop: false,
  sample: (t) => {
    const k = at([0, 0.16, 0.34, 0.55], t), out: Bones = {}
    side(out, 'UpLeg', [k([20, 14, 4, 0]), 0, -3], [k([-14, -6, 0, 0]), 0, -3])
    side(out, 'Leg', [k([-8, -18, -8, -3]), 0, 0], [k([-20, -26, -8, -3]), 0, 0])
    side(out, 'Foot', [k([8, 4, 2, 0]), 0, 0], [k([-14, -4, 0, 0]), 0, 0])
    side(out, 'Arm', [k([-14, 12, 4, 0]), 0, 4], [k([14, 14, 4, 0]), 0, 4])
    side(out, 'ForeArm', [18, 0, 0], [18, 0, 0])
    out.Spine = [k([4, -5, 1, 0]), 0, 0]
    out.Head = [k([0, 4, 0, 0]), 0, 0]
    fingers(out, 14)
    return { bones: out, root: { ground: true } }
  },
}

/** Low behind something waist high, one hand on it. */
const cover: Clip = {
  id: 'cover', name: 'Behind cover', category: 'Idle & stance', duration: 3.2, loop: true,
  sample: (t) => {
    const a = (t / 3.2) * TAU, out: Bones = {}
    side(out, 'UpLeg', [104, 0, 9], [88, 0, 8])
    side(out, 'Leg', [-136, 0, 0], [-142, 0, 0])
    side(out, 'Foot', [36, 0, 0], [50, 0, 0])
    out.Spine = [24, 0, 0]
    out.Spine1 = [6 + Math.sin(a * 2), 0, 0]
    out.Neck = [-8, 14 * Math.sin(a), 0]
    out.Head = [-16, 20 * Math.sin(a), 0]
    fingers(out, 16)
    return {
      bones: out, root: { ground: true },
      ik: {
        Left: { pos: v(0.2, -0.12, 0.4), pole: v(1, -0.7, 0), dir: v(-0.1, 0.8, 0.5), palm: v(0, -0.3, 1) },
        Right: { pos: v(-0.2, -0.38, 0.3), pole: v(-1, -0.6, -0.3), dir: v(0.3, -0.4, 0.9), palm: v(0.4, -0.9, 0) },
      },
    }
  },
}
const crouchWalk: Clip = {
  id: 'crouch_walk', name: 'Crouched walk', category: 'Locomotion', duration: 1.2, loop: true, travel: [0, 0, 1.2],
  sample: (t) => {
    const p = t / 1.2, out: Bones = {}, thigh = cyc([84, 72, 54, 36, 34, 58, 84, 92]), knee = cyc([-84, -92, -92, -84, -98, -116, -108, -92]), foot = cyc([16, 22, 36, 34, 6, 6, 16, 18])
    side(out, 'UpLeg', [thigh(p), 0, 4], [thigh(p + 0.5), 0, 4])
    side(out, 'Leg', [knee(p), 0, 0], [knee(p + 0.5), 0, 0])
    side(out, 'Foot', [foot(p), 0, 0], [foot(p + 0.5), 0, 0])
    const s = Math.sin(p * TAU)
    out.Hips = [0, 5 * s, 0]
    out.Spine = [24, -3 * s, 0]
    out.Spine1 = [10, -2 * s, 0]
    out.Head = [-24, 0, 0]
    side(out, 'Arm', [26 - 12 * s, 0, 10], [26 + 12 * s, 0, 10])
    side(out, 'ForeArm', [52, 0, 0], [52, 0, 0])
    fingers(out, 22)
    return { bones: out, root: { ground: true } }
  },
}

// --- Work and gestures ------------------------------------------------------------------------------------------------

const REST_L: HandTarget = { pos: v(0.24, -0.6, 0.06), pole: v(1, -0.6, -0.4), dir: v(0, -1, 0.15), palm: v(-1, 0, 0) }
const REST_R: HandTarget = { pos: v(-0.24, -0.6, 0.06), pole: v(-1, -0.6, -0.4), dir: v(0, -1, 0.15), palm: v(1, 0, 0) }
type Pose = { bones?: Bones; Left?: HandTarget; Right?: HandTarget; face?: Sample['face']; thumbs?: Sample['thumbs']; root?: Sample['root'] }
/** A standing gesture: idle at both ends, `pose` in between. */
function gesture(id: string, name: string, duration: number, pose: (t: number) => Pose, loop = false, into = 0.35, out = 0.4): Clip {
  return {
    id, name, category: 'Interaction', duration, loop,
    sample: (t) => {
      const p = pose(t), bones: Bones = {}
      stand(bones)
      fingers(bones, 14)
      side(bones, 'Arm', [0, 0, 3], [0, 0, 3])
      side(bones, 'ForeArm', [12, 0, 0], [12, 0, 0])
      Object.assign(bones, p.bones)
      const s: Sample = { bones, root: { ground: true, ...p.root }, ik: { Left: p.Left, Right: p.Right }, thumbs: p.thumbs, face: p.face }
      return loop ? s : eased(s, t, duration, into, out)
    },
  }
}
const gripped = (sides: ('Left' | 'Right')[], curl = 1): Bones => { const b: Bones = {}; for (const s of sides) grip(b, s, false, curl); return b }

const work: Clip[] = [
  // Three knocks and a listen. The spanner meets the pipe at 0.55, 1.0 and 1.45 s.
  gesture('knock_pipe', 'Knock on the pipe', 2.8, (t) => {
    const T = [0, 0.4, 0.55, 0.68, 0.86, 1.0, 1.13, 1.31, 1.45, 1.6, 2.1, 2.8], k = at(T, t)
    const tap = k([0, 0, 1, 0.5, 0, 1, 0.5, 0, 1, 0.45, 0.1, 0]), listen = smoother((t - 1.6) / 0.35)
    return {
      bones: { ...gripped(['Right']), Spine: [6, -8 + 5 * tap, 0], Spine1: [2, -6 + 4 * tap, 0], Head: [4 - 4 * listen, 6 + 22 * listen, -9 * listen] },
      Right: held(v(-0.2 + 0.04 * tap, 0.04 - 0.05 * tap, 0.34 + 0.12 * tap), v(0.05, 0.9 - 0.75 * tap, 0.1 + 0.95 * tap), v(0, -0.1 - 0.8 * tap, 1 - 0.7 * tap)),
      Left: { pos: v(0.24, -0.08, 0.44), pole: v(1, -0.8, 0), dir: v(-0.2, 0.85, 0.5), palm: v(-0.2, -0.4, 1) }, thumbs: { Right: 0.4 },
    }
  }),
  gesture('hand_over', 'Hand over paper', 2.2, (t) => {
    const T = [0, 0.7, 1.45, 2.2], w = track(T, [0, 1, 1, 0])(t)
    return {
      bones: { ...gripped(['Right'], 0.45 * (t < 1.35 ? 1 : 0.4)), Spine: [4 * w, 6 * w, 0], Head: [3 * w, 0, 0] },
      Right: path(T, [REST_R, { pos: v(-0.08, -0.26, 0.52), pole: v(-1, -0.8, -0.2), dir: v(0.1, 0.1, 1), palm: v(0.4, 0.9, 0) }, { pos: v(-0.08, -0.25, 0.53), pole: v(-1, -0.8, -0.2), dir: v(0.1, 0.1, 1), palm: v(0.4, 0.9, 0) }, REST_R], t),
    }
  }),
  gesture('turn_valve', 'Turn a valve', 3.2, (t) => {
    // Two hands on a hand wheel at chest height. A quarter turn, regrip, another quarter.
    const turn = track([0, 0.5, 1.25, 1.6, 2.35, 3.2], [-35, -35, 42, -35, 42, 42])(t) * (Math.PI / 180)
    const rim = (a: number, s: 1 | -1): HandTarget => ({ pos: v(0.17 * Math.sin(a), -0.24 + 0.17 * Math.cos(a), 0.42), pole: v(s, -0.7, -0.3), dir: v(-s * 0.25, 0.3, 1), palm: v(-s * Math.abs(Math.cos(a - (s * Math.PI) / 2)), 0, 0.35) })
    const effort = Math.sin(Math.min(1, Math.max(0, (t - 0.5) / 0.75)) * Math.PI) + Math.sin(Math.min(1, Math.max(0, (t - 1.6) / 0.75)) * Math.PI)
    return { bones: { ...gripped(['Left', 'Right']), Spine: [8 + 5 * effort, -10 * Math.sin(turn), 6 * Math.sin(turn)], Head: [6, 4 * Math.sin(turn), 0] }, Left: rim(Math.PI / 2 - turn, 1), Right: rim(-Math.PI / 2 - turn, -1), thumbs: { Left: 0.5, Right: 0.5 } }
  }),
  gesture('console', 'Work a console', 4, (t) => {
    const a = (t / 4) * TAU, tap = (f: number, o: number) => Math.max(0, Math.sin(a * f + o)) ** 6
    const key = (s: 1 | -1, p: number, x: number): HandTarget => ({ pos: v(s * 0.14 + x, -0.42 - 0.012 * p, 0.42), pole: v(s, -0.8, -0.3), dir: v(-s * 0.15, -0.1, 1), palm: v(0, -1, 0) })
    return { bones: { Spine: [9, 2 * Math.sin(a), 0], Head: [13 - 7 * Math.max(0, Math.sin(a)), 8 * Math.sin(a), 0] }, Left: key(1, tap(6, 0), 0.02 * Math.sin(a * 2)), Right: key(-1, tap(5, 1.4), 0.03 * Math.sin(a * 2 + 1)) }
  }, true),
  gesture('salute', 'Salute', 1.9, (t) => {
    const T = [0, 0.38, 1.3, 1.9], bones: Bones = { Spine: [-3, 0, 0], Head: [-2, 0, 0] }
    for (const f of ['Index', 'Middle', 'Ring', 'Pinky']) for (const j of [1, 2, 3]) bones[`RightHand${f}${j}`] = [2, 0, 0]
    const brow: HandTarget = { pos: v(-0.2, 0.13, 0.16), pole: v(-1, -0.1, 0.1), dir: v(0.62, 0.74, 0.05), palm: v(0.35, -0.3, -0.6) }
    return { bones, Right: path(T, [REST_R, brow, brow, REST_R], t), Left: REST_L }
  }, false, 0.25, 0.3),
  gesture('whistle', 'Whistle with two fingers', 1.7, (t) => {
    const T = [0, 0.4, 1.15, 1.7], w = track(T, [0, 1, 1, 0])(t), bones: Bones = { ...gripped(['Right'], 0.9 * w), Spine: [-3 * w, 0, 0], Head: [-6 * w, 0, 0] }
    for (const j of [1, 2, 3]) { bones[`RightHandIndex${j}`] = [8, 0, 0]; bones[`RightHandMiddle${j}`] = [10, 0, 0] }
    const mouth: HandTarget = { pos: v(-0.1, 0.0, 0.24), pole: v(-1, -0.8, 0.1), dir: v(0.62, 0.62, -0.42), palm: v(0.2, -0.5, -0.8) }
    return { bones, Right: path(T, [REST_R, mouth, mouth, REST_R], t), face: { mouthPucker: 0.8 * w, jawOpen: 0.1 * w } }
  }),
  gesture('shrug', 'Shrug', 1.5, (t) => {
    const T = [0, 0.4, 0.9, 1.5], w = track(T, [0, 1, 1, 0])(t)
    const open = (s: 1 | -1): HandTarget => ({ pos: v(s * 0.36, -0.28, 0.24), pole: v(s, -1, -0.4), dir: v(s * 0.55, 0.15, 0.8), palm: v(0, 1, 0.1) })
    const bones: Bones = { Head: [2 * w, 0, 8 * w] }
    side(bones, 'Shoulder', [0, 0, 9 * w], [0, 0, 9 * w])
    return { bones, Left: path(T, [REST_L, open(1), open(1), REST_L], t), Right: path(T, [REST_R, open(-1), open(-1), REST_R], t) }
  }),
  // Queueing in January: hands deep in the pockets, shoulders up, shifting from foot to foot.
  gesture('cold_wait', 'Wait in the cold', 5, (t) => {
    const a = (t / 5) * TAU, shift = Math.sin(a), stamp = Math.max(0, Math.sin(a * 4)) * (t > 3.4 && t < 4.6 ? 1 : 0), bones: Bones = { Hips: [0, 0, 3 * shift], Spine: [6, 3 * Math.sin(a), -2 * shift], Head: [7, 18 * Math.sin(a) * Math.abs(Math.sin(a)), 0] }
    side(bones, 'UpLeg', [2 + 12 * stamp, 0, -3], [2, 0, -3])
    side(bones, 'Leg', [-4 - 24 * stamp, 0, 0], [-4 - 4 * Math.abs(shift), 0, 0])
    side(bones, 'Shoulder', [0, 0, 7], [0, 0, 7])
    const pocket = (s: 1 | -1): HandTarget => ({ pos: v(s * 0.19, -0.5, 0.14), pole: v(s, -0.2, -1), dir: v(-s * 0.35, -0.75, 0.5), palm: v(-s * 0.75, 0, -0.5) })
    return { bones, Left: pocket(1), Right: pocket(-1), root: { x: 0.02 * shift } }
  }, true),
  // Caught in rain with nothing better than a coat collar.
  gesture('collar', 'Hold the collar', 3.4, (t) => {
    const a = (t / 3.4) * TAU, bones: Bones = { ...gripped(['Left', 'Right'], 0.8), Spine: [8 + Math.sin(a), 0, 0], Head: [14, 6 * Math.sin(a), 0] }
    side(bones, 'Shoulder', [0, 0, 8], [0, 0, 8])
    const up = (s: 1 | -1): HandTarget => ({ pos: v(s * 0.07, -0.1, 0.18), pole: v(s, -1, 0.3), dir: v(-s * 0.5, 0.75, -0.2), palm: v(-s * 0.3, 0.1, -1) })
    return { bones, Left: up(1), Right: up(-1) }
  }, true),
  // At a balcony rail or a window sill, about a metre high.
  gesture('rail', 'Lean on the rail', 6, (t) => {
    const a = (t / 6) * TAU, bones: Bones = { ...gripped(['Left', 'Right'], 0.7), Spine: [20, 5 * Math.sin(a), 0], Spine1: [8, 4 * Math.sin(a), 0], Head: [-8, 24 * Math.sin(a), 0] }
    side(bones, 'UpLeg', [-6, 0, -3], [6, 0, -3])
    side(bones, 'Leg', [-3, 0, 0], [-16, 0, 0])
    const rail = (s: 1 | -1): HandTarget => ({ space: 'floor', pos: v(s * 0.27, 1.05, 0.4), pole: v(s, -0.4, -0.6), dir: v(-s * 0.2, -0.2, 1), palm: v(0, -1, 0) })
    return { bones, Left: rail(1), Right: rail(-1) }
  }, true),
  gesture('read', 'Read a paper', 5, (t) => {
    const a = (t / 5) * TAU, bones: Bones = { ...gripped(['Left', 'Right'], 0.4), Spine: [3, 0, 0], Head: [20 + 2 * Math.sin(a), 6 * Math.sin(a * 2), 0] }
    const sheet = (s: 1 | -1): HandTarget => ({ pos: v(s * 0.13, -0.24, 0.34), pole: v(s, -1, -0.1), dir: v(-s * 0.25, 0.6, 0.6), palm: v(-s * 0.7, 0.2, -0.6) })
    return { bones, Left: sheet(1), Right: sheet(-1) }
  }, true),
  // Shopping: a bag in the left hand and a reach along the shelf.
  gesture('browse', 'Look over a shelf', 4.5, (t) => {
    const T = [0, 0.8, 1.5, 2.6, 3.4, 4.5], k = at(T, t)
    const shelf = (x: number, y: number): HandTarget => ({ pos: v(x, y, 0.46), pole: v(-1, -0.8, -0.2), dir: v(0.1, 0.2, 1), palm: v(0.5, -0.8, 0) })
    return { bones: { Head: [k([6, 4, 10, 8, 4, 6]), k([0, -14, -8, 12, 6, 0]), 0], Spine: [3, k([0, -6, -4, 5, 3, 0]), 0] }, Right: path(T, [REST_R, shelf(-0.22, -0.1), shelf(-0.2, -0.08), shelf(0.02, -0.26), shelf(0, -0.3), REST_R], t) }
  }, true),
  // One hand up against headlights or a shout to stop.
  gesture('halt', 'Halt', 2.4, (t) => {
    const T = [0, 0.35, 1.8, 2.4], bones: Bones = { Spine: [2, 8, 0] }
    for (const f of ['Index', 'Middle', 'Ring', 'Pinky']) for (const j of [1, 2, 3]) bones[`RightHand${f}${j}`] = [1, 0, 0]
    const palm: HandTarget = { pos: v(-0.18, 0.06, 0.52), pole: v(-1, -0.8, 0), dir: v(0, 1, -0.15), palm: v(0, 0.1, 1) }
    return { bones, Right: path(T, [REST_R, palm, palm, REST_R], t) }
  }),
]

/** Pulled out of a car by the collar: folded forward, feet scrambling to catch up, then upright and off balance. */
const dragged: Clip = {
  id: 'dragged', name: 'Dragged out', category: 'Reactions', duration: 1.6, loop: false,
  sample: (t) => {
    const T = [0, 0.3, 0.7, 1.1, 1.6], k = at(T, t), out: Bones = {}
    out.Spine = [k([10, 40, 46, 22, 4]), k([0, -14, 10, -6, 0]), 0]
    out.Spine1 = [k([4, 18, 20, 8, 2]), 0, 0]
    out.Head = [k([0, -10, -20, -10, 0]), k([0, 14, -8, 4, 0]), 0]
    side(out, 'UpLeg', [k([84, 70, 14, 30, 2]), 0, k([4, 14, 4, 6, 0])], [k([84, 88, 52, -10, -2]), 0, 4])
    side(out, 'Leg', [k([-88, -60, -34, -48, -4]), 0, 0], [k([-88, -96, -44, -22, -4]), 0, 0])
    side(out, 'Arm', [k([30, 62, 50, 30, 6]), 0, k([10, 34, 40, 26, 6])], [k([30, 50, 58, 36, 6]), 0, k([10, 30, 44, 30, 6])])
    side(out, 'ForeArm', [k([50, 34, 30, 40, 14]), 0, 0], [k([50, 40, 26, 36, 14]), 0, 0])
    fingers(out, 18)
    return { bones: out, root: { ground: true } }
  },
}

/** Taking hold and hauling somebody out. */
const haul: Clip = gesture('haul', 'Haul somebody out', 1.6, (t) => {
  const T = [0, 0.35, 0.8, 1.2, 1.6], k = at(T, t), pull = k([0, 0, 1, 0.8, 0])
  const bones: Bones = { ...gripped(['Left', 'Right']), Spine: [k([4, 26, 6, 2, 4]), k([0, 10, -18, -10, 0]), 0], Spine1: [k([0, 10, 0, 0, 0]), 0, 0] }
  side(bones, 'UpLeg', [k([4, 26, 12, 6, 0]), 0, 2], [k([-4, -16, 14, 4, 0]), 0, 4])
  side(bones, 'Leg', [k([-6, -34, -20, -10, -3]), 0, 0], [k([-6, -10, -34, -14, -3]), 0, 0])
  const collar = (s: 1 | -1): HandTarget => ({ pos: v(s * 0.1, -0.1 - 0.12 * pull, 0.55 - 0.3 * pull), pole: v(s, -0.7, -0.2), dir: v(0, 0, 1), palm: v(-s, 0, 0) })
  return { bones, Left: collar(1), Right: collar(-1), root: { z: -0.12 * pull } }
}, false, 0.2, 0.3)

/** Standing about: the weight goes from one leg to the other, with three breaths on the way. */
const standing: Clip = {
  id: 'idle', name: 'Stand', category: 'Idle & stance', duration: 10, loop: true,
  sample: (t) => {
    const w = at([0, 1.3, 4.7, 6.1, 8.8, 10], t)([0, 1, 1, -1, -1, 0]), breath = Math.sin((t / 10) * TAU * 3), a = (t / 10) * TAU
    const look = at([0, 1.5, 3, 4.4, 5.8, 7.4, 8.8, 10], t), out: Bones = {
      Hips: [0, 2.5 * w, 3.4 * w], Spine: [1 + 0.8 * breath, -1.5 * w, -2.6 * w], Spine1: [0, -0.8 * w, -1.2 * w], Spine2: [1.2 * breath, 0, -0.6 * w],
      Neck: [0, 0, 0.5 * w], Head: [look([1, 3, 0, 2, 4, -1, 2, 1]), look([0, 9, 7, -3, -10, -8, 4, 0]), 0.9 * w],
    }
    stand(out)
    side(out, 'Arm', [1.5 * breath + 2 * w, 0, 3 + 1.2 * w], [1.5 * breath - 2 * w, 0, 3 - 1.2 * w])
    side(out, 'ForeArm', [12 + 3 * w + Math.sin(a), 0, 0], [12 - 3 * w, 0, 0])
    fingers(out, 16)
    return { bones: out, root: { x: 0.034 * w, y: -0.006 * Math.abs(w), ground: true }, plant: { Left: 1, Right: 1 } }
  },
}

export const MOVES: Clip[] = [
  standing,
  ...boxing, ...spanner, sprint, wade, flee, stop, cover, crouchWalk, ...work, dragged, haul,
  stairs('stairs_up', 'Climb stairs', 1.0, { thigh: [52, 40, 22, 6, -8, 10, 46, 60], knee: [-58, -44, -26, -12, -20, -70, -92, -74], foot: [8, 6, 6, 8, -18, -6, 8, 12], lean: 12, bob: 0.018 }, 0.34),
  stairs('stairs_down', 'Go down stairs', 0.92, { thigh: [20, 16, 16, 24, 22, 14, 30, 28], knee: [-10, -18, -34, -62, -74, -58, -42, -18], foot: [-16, 4, 18, 28, 6, -8, -18, -24], lean: -2, bob: 0.02 }, -0.37),
]
