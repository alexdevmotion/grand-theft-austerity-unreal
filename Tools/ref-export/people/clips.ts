/**
 * Bake every move to Data/people/moves.bin, already in Unreal's axes.
 *
 *   npx tsx scripts/people/clips.ts <Data/people/moves.bin>
 *
 * Layout: "AMOV", uint32 header length, JSON header, then int16 frames. A frame is the hips' offset from the bind pose
 * (x, y, z in tenths of a millimetre at 1.8 m) and one quaternion per bone: the bone's turn away from the bind pose in the
 * character's own space. Turns from the bind pose fit every body, whatever its bones' own axes are.
 */
import { writeFile } from 'node:fs/promises'
import { nodeLibrary } from '../node-assets'
import { buildHuman } from '../../src/core/human'
import { Animator } from '../../src/core/anim/evaluate'
import { clipById } from '../../src/core/anim/clips'
import type { Clip } from '../../src/core/anim/clips/types'
import { quatOf } from '../../src/core/rig/rig'
import { qconj, qmul, type Q } from '../../src/core/anim/quat'
import { cast } from './cast'
import { MOVES } from './moves'

/** Ours : the library's. */
const LIBRARY: Record<string, string> = {
  crouch: 'crouch', walk: 'walk', walk_slouch: 'walk_slouch', walk_back: 'walk_back', run: 'run', strafe_left: 'strafe_left', strafe_right: 'strafe_right',
  run_lean_left: 'run_lean_left', run_lean_right: 'run_lean_right', jump_start: 'jump_start', jump_air: 'jump_air', jump_land: 'jump_land', stumble: 'stumble_recover',
  turn_left: 'turn_left_90', turn_right: 'turn_right_90', dodge_left: 'dodge_left', dodge_right: 'dodge_right', roll: 'roll_forward', fight_idle: 'fight_idle',
  hit_front: 'hit_front', hit_back: 'hit_back', hit_left: 'hit_left', hit_right: 'hit_right', knockdown: 'knockdown', fall_forward: 'death_forward', fall_back: 'death_backward',
  get_up: 'get_up_face_up', get_up_front: 'get_up_face_down', press: 'use_press', open_door: 'open_door', push: 'push', pick_up: 'pick_up', put_down: 'put_down',
  carry_idle: 'carry_idle', carry_walk: 'carry_walk', ladder_up: 'ladder_up', ladder_down: 'ladder_down', vault: 'vault_over', climb: 'ledge_climb_up', lean_wall: 'lean_wall',
  talk: 'talk_gestures', talk_calm: 'talk', phone: 'phone_call', look_around: 'look_around', wave: 'wave', point: 'point', clap: 'clap', cheer: 'cheer', laugh: 'laugh', sweep: 'sweep',
  handshake: 'handshake', sit_down: 'sit_down', sit: 'sit_idle', stand_up: 'stand_up', drive: 'drive_car', ride: 'sit_passenger', enter_left: 'board_car', exit_left: 'alight_car',
  enter_right: 'board_car_passenger', exit_right: 'alight_car_passenger', aim: 'pistol_aim_one_hand', aim_two: 'pistol_aim', fire: 'pistol_fire', swim: 'tread_water',
}
/** The library's people stand like tailor's dummies. Let the shoulders drop and the arms hang by the sides. */
const HANGING = new Set(['idle', 'walk', 'walk_slouch', 'walk_back', 'run', 'sprint', 'strafe_left', 'strafe_right', 'stop', 'turn_left', 'turn_right', 'look_around', 'talk_calm', 'stairs_up', 'stairs_down', 'lean_wall'])
const DROP = 9
function relax(bone: string, q: Q, name: string): Q {
  const side = /^(Left|Right)(Shoulder|Arm|ForeArm|Hand)/.exec(bone)
  if (!side || !HANGING.has(name)) return q
  // A swinging arm already crosses the body a little.
  const hang = /^(walk|stairs|strafe)/.test(name) ? 7 : name === 'run' || name === 'sprint' ? 6 : 11
  // The wrist stays straight, so the fingers point down and not at the thigh.
  const turn = side[2] === 'Shoulder' ? DROP : side[2] === 'Hand' ? hang - 13 : hang
  const angle = ((turn * Math.PI) / 360) * (side[1] === 'Left' ? 1 : -1)
  return qmul([Math.sin(angle), 0, 0, Math.cos(angle)], q)
}
const SETS = { m: 'ilie', f: 'mara' }
const FPS = 30
/** A stroke baked standing up and in the original's time. The water lays the body flat, because it also rolls and floats it. */
const stroke = (id: string, from: string, duration: number): Clip => {
  const clip = clipById.get(from)!
  return { ...clip, id, duration, travel: undefined, sample: (t) => ({ ...clip.sample((t / duration) * clip.duration), root: {} }) }
}
const lib = await nodeLibrary()
const chunks: Int16Array[] = []
const clips: object[] = []
let bones: string[] = [], offset = 0
for (const [set, id] of Object.entries(SETS)) {
  const { kit: _k, head: _h, headColor: _c, hem: _m, ...params } = cast.find((p) => p.id === id)!
  const c = await buildHuman(lib, params), rig = c.rig!, scale = c.height / 1.8
  const animator = new Animator(rig)
  const rest = rig.bones.map((b) => quatOf(b.rot)), hips = rig.bones.findIndex((b) => b.name === 'Hips')
  const keep = rig.bones.flatMap((b, i) => (/^(Hips|Spine\d?|Neck|Head|Jaw|(Left|Right)(Shoulder|Arm|ForeArm|Hand|UpLeg|Leg|Foot|ToeBase|Hand(Thumb|Index|Middle|Ring|Pinky)[123]))$/.test(b.name) ? [i] : []))
  bones = keep.map((i) => rig.bones[i].name)
  const jobs = [...Object.entries(LIBRARY).map(([name, from]) => ({ name, clip: clipById.get(from)! })), ...[...MOVES, stroke('swim_crawl', 'swim_freestyle', 0.98), stroke('swim_breast', 'swim_breaststroke', 1.42)].map((clip) => ({ name: clip.id, clip }))]
  for (const { name, clip } of jobs) {
    if (!clip) throw new Error(`no clip for ${name}`)
    // An empty hand hangs with the thumb against the fingers, not spread as if it held a glass.
    const calm = HANGING.has(name) ? { ...clip, sample: (t: number) => { const s = clip.sample(t); return { ...s, thumbs: { Left: 0.5, Right: 0.5, ...s.thumbs } } } } : clip
    const { frames } = animator.bake(calm, FPS)
    const data = new Int16Array(frames.length * (3 + keep.length * 4))
    let at = 0, previous: Q[] = []
    for (const f of frames) {
      const p = f.rootPos.get(hips) ?? rig.bones[hips].head, b = rig.bones[hips].head
      const d = [0, 1, 2].map((k) => (p[k] - b[k]) / scale)
      // Studio: +X the character's left, +Y up, +Z ahead. Unreal: +X ahead, +Y right, +Z up.
      for (const x of [d[2], -d[0], d[1]]) data[at++] = Math.max(-32767, Math.min(32767, Math.round(x * 10000)))
      const world: Q[] = []
      rig.bones.forEach((bone, i) => (world[i] = bone.parent < 0 ? f.rot[i] : qmul(world[bone.parent], f.rot[i])))
      const now = keep.map((i, k) => {
        const q = qmul(world[i], qconj(rest[i]))
        let u = relax(bones[k], [-q[2], q[0], -q[1], q[3]] as Q, name)
        const o = previous[k]
        if (o && o[0] * u[0] + o[1] * u[1] + o[2] * u[2] + o[3] * u[3] < 0) u = u.map((x) => -x) as Q
        return u
      })
      previous = now
      for (const u of now) for (const x of u) data[at++] = Math.round(x * 32767)
    }
    const t = clip.travel
    clips.push({ name, set, frames: frames.length, duration: +clip.duration.toFixed(4), loop: clip.loop, offset, travel: t ? [t[2], -t[0], t[1]].map((x) => +(x * 100).toFixed(1)) : undefined })
    offset += data.length
    chunks.push(data)
  }
}
const header = Buffer.from(JSON.stringify({ fps: FPS, bones, clips }))
const pad = Buffer.alloc((4 - ((8 + header.length) % 4)) % 4, 32)
const size = Buffer.alloc(4)
size.writeUInt32LE(header.length + pad.length)
await writeFile(process.argv[2], Buffer.concat([Buffer.from('AMOV'), size, header, pad, ...chunks.map((c) => Buffer.from(c.buffer))]))
console.log(clips.length, 'clips', bones.length, 'bones', (offset * 2 / 1e6).toFixed(2), 'MB')
