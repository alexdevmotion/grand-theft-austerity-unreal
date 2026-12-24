import type { Box } from '/src/world.ts'
import { groundY } from '/src/render/carpati/grade.ts'
import { build } from './parts.ts'
import { exportScene } from './scene.ts'

type Send = (path: string, body: BodyInit) => Promise<unknown>
type Log = (...text: unknown[]) => unknown
const space = 'ref-m-yup-negz'
const n = (v: number, p = 3) => +v.toFixed(p)
const lines = (rows: unknown[]) => '[\n' + rows.map((r) => ' ' + JSON.stringify(r)).join(',\n') + '\n]'
const document = (head: object, tables: Record<string, unknown[]>) =>
  JSON.stringify({ space, ...head }).slice(0, -1) + Object.entries(tables).map(([k, v]) => ',\n' + JSON.stringify(k) + ': ' + lines(v)).join('') + '}\n'

/** [x, y, z, w, h, d, yaw, material, floor]. y is the underside. Boxes without a height are walls nobody can climb. */
const shape = (b: Box) => [n(b.x), n(groundY(b) + (b.lift ?? 0) + (b.floor === 1 ? 5.1 : 0)), n(b.z), n(b.w), n(b.height ?? 12), n(b.d), n(b.yaw ?? 0, 4), b.kind ?? 'concrete', b.floor ?? 0]

function collision(solids: Box[], overhangs: any[], fires: any[], metro: any[]) {
  const fixed: unknown[] = []
  const props = new Map<string, { id: string; kind: string; boxes: unknown[]; x: number; z: number; volume: number }>()
  for (const b of solids) {
    if (b.lamp !== undefined) continue
    if (!b.prop) { fixed.push(shape(b)); continue }
    let p = props.get(b.prop.id)
    if (!p) props.set(b.prop.id, (p = { id: b.prop.id, kind: b.prop.kind, x: n(b.x), z: n(b.z), volume: 0, boxes: [] }))
    p.volume = n(p.volume + b.w * b.d * (b.height ?? 2))
    p.boxes.push(shape(b))
  }
  return {
    collision: document({ about: 'Solid boxes: [x, y, z, w, h, d, yaw, material, floor]. x and z are the centre, y the underside.' }, { fixed, metro: metro.map((b) => [n(b.x), 0, n(b.z), n(b.w), 3.4, n(b.d), 0, 'concrete', 0]) }),
    props: document({ about: 'Street furniture that gives way as one piece. Boxes as in collision.json. Meshes use the same id.' }, { props: [...props.values()] }),
    scene: document({ about: 'Overhangs clear a head but not a camera: [minx, miny, minz, maxx, maxy, maxz].' }, {
      overhangs: overhangs.map((b) => [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z].map((v) => n(v, 2))),
      fires: fires.map((f) => ({ x: n(f.x), z: n(f.z), size: f.size, prop: f.prop })),
    }),
  }
}

export async function run(mode: string, send: Send, log: Log) {
  const world = await build(log)
  const files = collision(world.solids, world.overhangs, world.fires, world.metro.solids as any)
  for (const [name, text] of Object.entries(files)) await send('Data/world/' + name + '.json', text)
  await log(world.solids.length + ' solids in ' + Object.keys(files).join(', '))
  if (mode === 'data') return
  await exportScene(world.parts, world.solids, send, log)
}
