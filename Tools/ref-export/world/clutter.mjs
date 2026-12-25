// Fetch CC0 photo-scanned things from Poly Haven, put each in one mesh with its foot at the origin, and keep their textures.
import { createHash } from 'node:crypto'
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { root } from './ref.mjs'
import { glb, section } from './glb.ts'

/** Our name: [Poly Haven id, whether it stops a car]. */
export const things = {
  manhole: ['water_manhole_cover', false], barrel: ['Barrel_01', true], drum: ['barrel_03', true], crate: ['wooden_crate_01', true], box: ['wooden_crate_02', true],
  carton: ['cardboard_box_01', true], tyre: ['old_tyre', true], can: ['metal_trash_can', true], utility: ['utility_box_01', true], power: ['power_box_01', true],
  covered: ['covered_car', true], jerrycan: ['metal_jerrycan', true], tin: ['can_rusted', false], trolley: ['hand_truck', true], stump: ['tree_stump_01', true],
  branches: ['dry_branches_medium_01', false], boulder: ['boulder_01', true], stone: ['rock_07', true], slab: ['rock_09', true], bush: ['shrub_04', false],
  broom: ['wooden_broom', false], bottles: ['wine_bottles_01', false], milk: ['plastic_crate_02', true], ladder: ['wooden_ladder', true],
  television: ['Television_01', true], stove: ['electric_stove', true], kettle: ['vintage_electric_kettle', false], lantern: ['vintage_oil_lamp', false],
  chair: ['SchoolChair_01', true], armchair: ['ArmChair_01', true], clock: ['wall_clock', false],
}
const out = join(root, 'SourceArt/World/clutter'), cache = join(root, 'Saved/polyhaven')
mkdirSync(out, { recursive: true })
mkdirSync(cache, { recursive: true })
const sum = (b) => createHash('md5').update(b).digest('hex')
const get = async (url) => { const r = await fetch(url, { headers: { 'User-Agent': 'Mozilla/5.0' } }); if (!r.ok) throw new Error(r.status + ' ' + url); return Buffer.from(await r.arrayBuffer()) }
async function file(f) {
  const at = join(cache, f.md5)
  if (existsSync(at)) return readFileSync(at)
  const data = await get(f.url)
  if (sum(data) !== f.md5) throw new Error('Bad checksum for ' + f.url)
  writeFileSync(at, data)
  return data
}

const mul = (a, b) => Array.from({ length: 16 }, (_, i) => [0, 1, 2, 3].reduce((s, k) => s + a[k * 4 + (i % 4)] * b[(i >> 2) * 4 + k], 0))
function local(n) {
  if (n.matrix) return n.matrix
  const [x, y, z, w] = n.rotation ?? [0, 0, 0, 1], [sx, sy, sz] = n.scale ?? [1, 1, 1], [tx, ty, tz] = n.translation ?? [0, 0, 0]
  return [(1 - 2 * (y * y + z * z)) * sx, 2 * (x * y + z * w) * sx, 2 * (x * z - y * w) * sx, 0, 2 * (x * y - z * w) * sy, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z + x * w) * sy, 0,
    2 * (x * z + y * w) * sz, 2 * (y * z - x * w) * sz, (1 - 2 * (x * x + y * y)) * sz, 0, tx, ty, tz, 1]
}
const kinds = { 5121: [Uint8Array, 1], 5123: [Uint16Array, 2], 5125: [Uint32Array, 4], 5126: [Float32Array, 4] }, width = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }
function read(doc, bin, i) {
  const a = doc.accessors[i], v = doc.bufferViews[a.bufferView], [Kind, bytes] = kinds[a.componentType], w = width[a.type], step = v.byteStride || w * bytes
  const from = bin.byteOffset + (v.byteOffset ?? 0) + (a.byteOffset ?? 0), all = new Kind(a.count * w), view = new DataView(bin.buffer)
  const take = { 1: 'getUint8', 2: 'getUint16', 4: Kind === Float32Array ? 'getFloat32' : 'getUint32' }[bytes]
  for (let k = 0; k < a.count; k++) for (let c = 0; c < w; c++) all[k * w + c] = view[take](from + k * step + c * bytes, true)
  return all
}

const models = [], size = {}
for (const [name, [id, solid]] of Object.entries(things)) {
  let files
  try { files = JSON.parse(await get('https://api.polyhaven.com/files/' + id)) } catch (e) { console.log('skipped', id, e.message); continue }
  const g = files.gltf['1k'].gltf, doc = JSON.parse(await file(g)), bin = await file(Object.entries(g.include).find(([k]) => k.endsWith('.bin'))[1])
  const model = new Map(), rows = []
  const visit = (i, up) => {
    const n = doc.nodes[i], m = mul(up, local(n))
    if (n.mesh !== undefined) for (const p of doc.meshes[n.mesh].primitives) rows.push([p, m])
    for (const c of n.children ?? []) visit(c, m)
  }
  for (const i of doc.scenes[doc.scene ?? 0].nodes) visit(i, [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1])
  // Parts with the same picture share a section.
  const looks = new Map()
  const box = [[1e9, 1e9, 1e9], [-1e9, -1e9, -1e9]]
  for (const [p, m] of rows) {
    const at = read(doc, bin, p.attributes.POSITION), nor = read(doc, bin, p.attributes.NORMAL), uv = read(doc, bin, p.attributes.TEXCOORD_0), idx = read(doc, bin, p.indices)
    const mat = doc.materials[p.material], look = mat.pbrMetallicRoughness?.baseColorTexture?.index ?? -1
    if (!looks.has(look)) looks.set(look, looks.size + 1)
    const key = 'scan__' + name + (looks.get(look) > 1 ? '_' + looks.get(look) : '') + (mat.alphaMode && mat.alphaMode !== 'OPAQUE' ? '__m' : '')
    const s = section(model, key), first = s.verts
    for (let k = 0; k < at.length / 3; k++) {
      const [x, y, z] = at.subarray(k * 3, k * 3 + 3), [a, b, c] = nor.subarray(k * 3, k * 3 + 3)
      const q = [m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13], m[2] * x + m[6] * y + m[10] * z + m[14]]
      const v = [m[0] * a + m[4] * b + m[8] * c, m[1] * a + m[5] * b + m[9] * c, m[2] * a + m[6] * b + m[10] * c], l = Math.hypot(...v) || 1
      for (let i = 0; i < 3; i++) { box[0][i] = Math.min(box[0][i], q[i]); box[1][i] = Math.max(box[1][i], q[i]) }
      s.vertex(q, v.map((e) => e / l), uv[k * 2], uv[k * 2 + 1], 0, 0, [186, 186, 186, 255])
    }
    for (let k = 0; k < idx.length; k += 3) s.tri(first + idx[k], first + idx[k + 1], first + idx[k + 2])
    for (const [kind, tex] of [['col', mat.pbrMetallicRoughness?.baseColorTexture], ['nor', mat.normalTexture], ['arm', mat.pbrMetallicRoughness?.metallicRoughnessTexture]]) {
      if (!tex) continue
      const uri = doc.images[doc.textures[tex.index].source].uri, ext = uri.split('.').pop()
      writeFileSync(join(out, key.replace('scan__', '').replace(/__m$/, '') + '_' + kind + '.' + ext), await file(g.include[uri]))
    }
  }
  const mid = [(box[0][0] + box[1][0]) / 2, box[0][1], (box[0][2] + box[1][2]) / 2]
  for (const s of model.values()) for (let k = 0; k < s.verts; k++) for (let i = 0; i < 3; i++) s.position[k * 3 + i] -= mid[i]
  size[name] = box[1].map((v, i) => +(v - box[0][i]).toFixed(2))
  models.push([name, model])
  if (solid) {
    const h = new Map(), s = section(h, 'collision'), [w, t, d] = size[name].map((v, i) => (i === 1 ? v : v / 2))
    for (const [n, a, b] of [[[1, 0, 0], [0, 1, 0], [0, 0, 1]], [[-1, 0, 0], [0, 0, 1], [0, 1, 0]], [[0, 1, 0], [0, 0, 1], [1, 0, 0]], [[0, -1, 0], [1, 0, 0], [0, 0, 1]], [[0, 0, 1], [1, 0, 0], [0, 1, 0]], [[0, 0, -1], [0, 1, 0], [1, 0, 0]]]) {
      const v = [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([e, f]) => { const p = n.map((q, i) => q + a[i] * e + b[i] * f); return s.vertex([p[0] * w, (p[1] + 1) / 2 * t, p[2] * d], n, 0, 0, 0, 0, [255, 255, 255, 255]) })
      s.tri(v[0], v[1], v[2]); s.tri(v[0], v[2], v[3])
    }
    models.push(['UCX_' + name + '_01', h])
  }
  console.log(name, id, size[name].join(' × '), rows.length, [...model.keys()].join(' '), [...model.values()].reduce((a, s) => a + s.count / 3, 0))
}
const blob = glb(models)
writeFileSync(join(out, 'clutter.glb'), Buffer.from(await blob.arrayBuffer()))
writeFileSync(join(out, 'sizes.json'), JSON.stringify(size, null, 1) + '\n')
console.log(Math.round(blob.size / 1e5) / 10 + ' MB')
