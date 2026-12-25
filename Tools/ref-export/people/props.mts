// Everything a hand holds, already placed in the wrist's own frame (metres, +Y along the fingers, palm on −X).
// usage: tsx props.mts <reference checkout> <out folder>
import { writeFile, mkdir } from 'node:fs/promises'
import { join } from 'node:path'
import { pathToFileURL } from 'node:url'

const [reference, out] = process.argv.slice(2)
const load = (path: string) => import(pathToFileURL(join(reference, path)).href)
const T = await load('node_modules/three/build/three.module.js')
const { Forms } = await load('src/models/forms.ts')
const { induction } = await load('src/models/induction.ts')
const { makeSpanner } = await load('src/models/spanner.ts')
const { makeSignalPistol } = await load('src/models/signal.ts')
const { servicePistol } = await load('src/models/militia/sidearm.ts')

type Slot = 'Trim' | 'Metal' | 'Glow'
type Buffers = { p: number[]; n: number[]; c: number[]; i: number[]; seen: Map<string, number> }

/** The reference paints one mesh and says per vertex how it shines. Above 1 it gives light. */
function gather(root: any, metal: (r: number, g: number, b: number, shine: number) => boolean) {
  root.updateMatrixWorld(true)
  const slots = new Map<Slot, Buffers>()
  root.traverse((o: any) => {
    if (!o.isMesh || !o.geometry.attributes.color) return
    for (let q = o; q; q = q.parent) if (!q.visible) return
    const g = o.geometry
    const { position, normal, color } = g.attributes
    const finish = Object.entries(g.attributes).find(([k, a]: any) => !['position', 'normal', 'color', 'uv'].includes(k) && a.itemSize === 1)?.[1] as any
    const turn = new T.Matrix3().getNormalMatrix(o.matrixWorld)
    const v = new T.Vector3()
    const index = g.index ? Array.from(g.index.array as ArrayLike<number>) : Array.from({ length: position.count }, (_, i) => i)
    for (let t = 0; t < index.length; t += 3) {
      const shine = finish ? finish.getX(index[t]) : 0.4
      const c = [color.getX(index[t]), color.getY(index[t]), color.getZ(index[t])] as const
      const slot: Slot = shine > 1 ? 'Glow' : metal(...c, shine) ? 'Metal' : 'Trim'
      let b = slots.get(slot)
      if (!b) slots.set(slot, (b = { p: [], n: [], c: [], i: [], seen: new Map() }))
      for (let k = 0; k < 3; k++) {
        const j = index[t + k], key = `${o.id}:${j}`
        let at = b.seen.get(key)
        if (at === undefined) {
          at = b.p.length / 3
          b.seen.set(key, at)
          b.p.push(...v.fromBufferAttribute(position, j).applyMatrix4(o.matrixWorld).toArray())
          b.n.push(...v.fromBufferAttribute(normal, j).applyMatrix3(turn).normalize().toArray())
          const s = finish ? finish.getX(j) : 0.4
          const peak = slot === 'Glow' ? Math.max(1, color.getX(j), color.getY(j), color.getZ(j)) : 1
          b.c.push(color.getX(j) / peak, color.getY(j) / peak, color.getZ(j) / peak, Math.min(0.95, Math.max(0.12, 0.86 - 0.95 * Math.min(1, s))))
        }
        b.i.push(at)
      }
    }
  })
  return slots
}

function glb(name: string, slots: Map<Slot, Buffers>) {
  const chunks: Buffer[] = [], views: any[] = [], accessors: any[] = []
  const put = (a: Float32Array | Uint32Array, type: string, target: number) => {
    const data = Buffer.from(a.buffer, a.byteOffset, a.byteLength)
    views.push({ buffer: 0, byteOffset: chunks.reduce((s, c) => s + c.length, 0), byteLength: data.length, target })
    chunks.push(data)
    const size = type === 'VEC4' ? 4 : type === 'VEC3' ? 3 : 1
    const accessor: any = { bufferView: views.length - 1, componentType: a instanceof Float32Array ? 5126 : 5125, count: a.length / size, type }
    if (type === 'VEC3') {
      accessor.min = [0, 1, 2].map((k) => a.reduce((m, x, i) => (i % 3 === k ? Math.min(m, x) : m), Infinity))
      accessor.max = [0, 1, 2].map((k) => a.reduce((m, x, i) => (i % 3 === k ? Math.max(m, x) : m), -Infinity))
    }
    return accessors.push(accessor) - 1
  }
  const primitives = [...slots].map(([, b], material) => ({
    attributes: {
      POSITION: put(new Float32Array(b.p), 'VEC3', 34962),
      NORMAL: put(new Float32Array(b.n), 'VEC3', 34962),
      COLOR_0: put(new Float32Array(b.c), 'VEC4', 34962),
    },
    indices: put(new Uint32Array(b.i), 'SCALAR', 34963),
    material,
  }))
  const bin = Buffer.concat(chunks)
  const json = {
    asset: { version: '2.0', generator: "props.mts" }, scene: 0, scenes: [{ nodes: [0] }], nodes: [{ name, mesh: 0 }],
    meshes: [{ name, primitives }], materials: [...slots.keys()].map((n) => ({ name: n, doubleSided: true })),
    accessors, bufferViews: views, buffers: [{ byteLength: bin.length }],
  }
  let text = Buffer.from(JSON.stringify(json))
  text = Buffer.concat([text, Buffer.alloc((4 - (text.length % 4)) % 4, 32)])
  const head = Buffer.alloc(20), mid = Buffer.alloc(8)
  head.writeUInt32LE(0x46546c67, 0); head.writeUInt32LE(2, 4); head.writeUInt32LE(28 + text.length + bin.length, 8)
  head.writeUInt32LE(text.length, 12); head.writeUInt32LE(0x4e4f534a, 16)
  mid.writeUInt32LE(bin.length, 0); mid.writeUInt32LE(0x004e4942, 4)
  return Buffer.concat([head, text, mid, bin])
}

const steel = (r: number, g: number, b: number, shine: number) => shine > 0.36 && Math.max(r, g, b) - Math.min(r, g, b) < 0.16
const props: [string, any, typeof steel][] = []

for (const signal of ['pulse', 'scatter', 'arc'] as const) {
  const hand = new T.Group()
  const cuff = induction(hand)
  cuff.update(signal, 0, 1, 0, 0)
  props.push(['cuff_' + signal, hand, (r, g, b, s) => s > 0.4 && s <= 1 && r > 0.2 && b > 0.2])
}
{
  const hand = new T.Group()
  const tool = makeSpanner()
  tool.position.set(-0.027, 0.088, -0.004)
  tool.quaternion.set(0.5, 0.5, 0.5, 0.5)
  tool.rotateZ(-0.186)
  hand.add(tool)
  props.push(['spanner', hand, () => true])
}
{
  const hand = new T.Group()
  const { root } = makeSignalPistol()
  root.position.set(-0.035, 0.082, -0.004)
  root.rotation.x = Math.PI / 2 - 0.19
  hand.add(root)
  props.push(['signal', hand, steel])
}
{
  const hand = new T.Group()
  servicePistol(hand)
  props.push(['pistol', hand, (r, g, b, s) => s > 0.26])
}
{
  // A folded typed page between thumb and first finger.
  const f = new Forms()
  const page = (i: number, j: number) => [-0.03 + 0.004 * Math.sin(j * 0.9), 0.09 + j * 0.026, -0.02 + (i - 2) * 0.026] as [number, number, number]
  f.patch(0xe9e2cf, 4, 7, page, 0)
  for (let j = 1; j < 7; j++) f.box(0x55514a, -0.0325 + 0.004 * Math.sin(j * 0.9), 0.09 + j * 0.026, -0.02, 0.0006, 0.004, 0.07 - (j % 3) * 0.012)
  props.push(['paper', f.mesh(), () => false])
}
{
  // The string bag everyone carries just in case, with two milk bottles in it. It hangs from the fist when the arm is down.
  const f = new Forms()
  const tau = Math.PI * 2, ring = 12
  const net = (j: number, i: number) => {
    const t = j / 7, a = (i * tau) / ring + (j % 2) * (Math.PI / ring), r = 0.03 + 0.088 * Math.sin(Math.PI * Math.min(1, t * 1.08)) ** 0.6 * (0.4 + 0.6 * t)
    return [-0.02 + Math.cos(a) * r * 0.72, 0.17 + t * 0.3, Math.sin(a) * r] as [number, number, number]
  }
  for (const s of [-1, 1]) f.path(0x8c2f2a, [[-0.02, 0.085, s * 0.03], [-0.02, 0.09, s * 0.035], [-0.02, 0.17, s * 0.03]], 0.0028, 0)
  for (let j = 0; j < 7; j++) for (let i = 0; i < ring; i++) {
    f.rod(0x8c2f2a, net(j, i), net(j + 1, i), 0.0014, 3, 0)
    f.rod(0x8c2f2a, net(j, i), net(j + 1, (i + (j % 2 ? 1 : ring - 1)) % ring), 0.0014, 3, 0)
  }
  for (const s of [-1, 1]) {
    f.rod(0xdfe2da, [-0.02, 0.45, s * 0.045], [-0.02, 0.3, s * 0.043], 0.034, 12, 0.6)
    f.rod(0xdfe2da, [-0.02, 0.3, s * 0.043], [-0.02, 0.235, s * 0.04], 0.034, 12, 0.6, 0.017)
    f.rod(0xb9bfc4, [-0.02, 0.236, s * 0.04], [-0.02, 0.228, s * 0.04], 0.02, 12, 0.7)
  }
  props.push(['bag', f.mesh(), () => false])
}
{
  // A birch broom, held low on the shaft.
  const f = new Forms()
  f.rod(0x9a7b52, [-0.03, 0.09, 0.5], [-0.03, 0.09, -0.72], 0.0125, 8, 0.08)
  for (let i = 0; i < 26; i++) {
    const a = i * 2.4, r = 0.016 + 0.0042 * Math.sqrt(i) * 1.1, wide = 2.6 + (i % 5) * 0.32
    f.rod(i % 3 ? 0x5d4328 : 0x74573a, [-0.03 + Math.cos(a) * r * 0.6, 0.09 + Math.sin(a) * r * 0.6, -0.62], [-0.03 + Math.cos(a) * r * wide, 0.09 + Math.sin(a) * r * wide, -1.06 - (i % 4) * 0.02], 0.0042, 3, 0, 0.0016)
  }
  for (const z of [-0.67, -0.73]) f.rod(0xb99a63, [-0.03, 0.09, z], [-0.03, 0.09, z - 0.014], 0.036, 10, 0.1)
  props.push(['broom', f.mesh(), () => false])
}

await mkdir(out, { recursive: true })
for (const [name, root, metal] of props) {
  const slots = gather(root, metal)
  await writeFile(join(out, name + '.glb'), glb(name, slots))
  console.log(name, [...slots].map(([k, b]) => `${k} ${b.i.length / 3}`).join(', '))
}
