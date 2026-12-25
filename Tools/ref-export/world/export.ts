import type { Box } from '/src/world.ts'
import { metroStops } from '/src/metro-stops.ts'
import { groundY } from '/src/render/carpati/grade.ts'
import { localLights } from '/src/render/life/lamps.ts'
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

/** Every lamp under a roof and along the bridges. The original lights three at a time in candela; ours are lumens. */
function lights() {
  localLights()
  const groups = (globalThis as any).indoorLamps as Record<string, { x: number; y: number; z: number; color: number; strength: number; shimmer: number }[]>
  const rows = Object.entries(groups).flatMap(([group, list]) => list.map((l) => ({
    group, x: n(l.x), y: n(l.y), z: n(l.z), colour: l.color, lumens: Math.round(l.strength * Math.PI * (group === 'candles' ? 4 : 10)),
    radius: group === 'candles' ? 6 : group === 'spans' ? 18 : 11, shimmer: l.shimmer, mains: group !== 'candles', night: group === 'spans',
  })))
  const add = (group: string, x: number, y: number, z: number, colour: number, lumens: number, radius = 13) => rows.push({ group, x, y, z, colour, lumens, radius, shimmer: 0, mains: true, night: false })
  // AFI Park 1: ceiling strips of the lobby and of the dispatch office above it.
  for (const z of [219, 233, 236]) add('lobby', -275, 4.1, z, 0xffdcb4, 1900)
  for (const x of [-280, -271]) for (const z of [217.5, 226, 236]) add('office', x, 9.3, z, z === 226 ? 0xd9f1ff : 0xffe2bb, 2100)
  // Underground halls stand 40 m below their street entrance.
  for (const { landing: { x, z } } of metroStops)
    for (let along = -52; along <= 36; along += 11) for (const side of [-2.6, 2.6]) add('metro', x + side, -36.4, z + along, 0xf3f0d8, 1500, 11)
  return document({ about: 'Lamps under a roof and on the bridges. `candles` burn in a blackout only. `mains` lamps die with the power, `night` ones come on at dusk.' }, { lights: rows })
}

export async function run(mode: string, send: Send, log: Log) {
  const world = await build(log)
  const files = collision(world.solids, world.overhangs, world.fires, world.metro.solids as any)
  for (const [name, text] of Object.entries(files)) await send('Data/world/' + name + '.json', text)
  await send('Data/world/lights.json', lights())
  await log(world.solids.length + ' solids in ' + Object.keys(files).join(', '))
  if (mode === 'data') return
  await exportScene(world.parts, world.solids, send, log)
}
