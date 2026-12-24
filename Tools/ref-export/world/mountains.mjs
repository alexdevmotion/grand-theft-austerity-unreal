// The Carpathians: ground on a 2 m grid from the original's own height function, the pass road as a slab and four lakes.
import { mkdirSync, readdirSync, rmSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { load, root } from './ref.mjs'
import { glb, section } from './glb.ts'

const [field, { nearestPass, passAt }, line, shore, { inPass }] = await Promise.all(
  ['carpati/terrain/field', 'carpati/terrain/chain', 'carpati/terrain/line', 'carpati/terrain/shore', 'carpati'].map((m) => load(m + '.ts')))
const { bedrock, elevation, padDistance } = field
const { terraces, passRoad, passLength, arch, tunnel } = line
const { waters, passDepth, smooth, reservoir, highLake, pool, tailrace } = shore
const out = join(root, 'SourceArt/World/regions')
mkdirSync(out, { recursive: true })
for (const f of readdirSync(out)) if (/^(mountain|pass)_/.test(f)) rmSync(join(out, f))
const save = async (name, models) => {
  const blob = glb(models)
  writeFileSync(join(out, name + '.glb'), Buffer.from(await blob.arrayBuffer()))
  return blob.size
}

// Ground. Tiles of 110 m as in the original, 17 by 17 of them.
const cell = 110, step = 2, n = cell / step, first = 610
const aprons = Object.values(terraces).map((p) => ({ ...p, cos: Math.cos(p.yaw), sin: Math.sin(p.yaw) }))
const side = 17 * n + 1
const height = new Float32Array(side * side), kept = new Uint8Array(side * side), road = new Float32Array(side * side)
for (let j = 0; j < side; j++) for (let i = 0; i < side; i++) {
  const x = -first - i * step, z = -first - j * step, p = nearestPass(x, z), k = i + j * side
  let h = bedrock(x, z, p)
  // The slab of the road and the parking bays lie in a bed cut below them.
  if (p.distance < 8 + step * 0.77) h = Math.min(h, p.y - 0.16)
  for (const t of aprons) {
    if (Math.abs(x - t.x) > 168 || Math.abs(z - t.z) > 168) continue
    const d = padDistance(x, z, t)
    if (d < 0.67 * step) h = Math.min(h, t.y - 0.1)
  }
  height[k] = h
  road[k] = p.distance
  kept[k] = inPass({ x, z }) ? 1 : 0
}
const at = (i, j) => height[Math.max(0, Math.min(side - 1, i)) + Math.max(0, Math.min(side - 1, j)) * side]
const tiles = new Map()
let tris = 0
for (let a = 0; a < 17; a++) for (let b = 0; b < 17; b++) {
  const m = new Map(), s = section(m, 'slope'), ids = new Map()
  const put = (i, j) => {
    const key = i + j * side
    let v = ids.get(key)
    if (v === undefined) {
      const x = -first - i * step, z = -first - j * step
      const nx = (at(i + 1, j) - at(i - 1, j)) / (2 * step), nz = (at(i, j + 1) - at(i, j - 1)) / (2 * step), l = Math.hypot(nx, 1, nz)
      v = s.vertex([x, height[key], z], [nx / l, 1 / l, nz / l], x, z, Math.min(road[key], 60), Math.max(-32, Math.min(32, passDepth(x, z))), [255, 255, 255, 255])
      ids.set(key, v)
    }
    return v
  }
  for (let j = b * n; j < (b + 1) * n; j++) for (let i = a * n; i < (a + 1) * n; i++) {
    const c = [i + j * side, i + 1 + j * side, i + (j + 1) * side, i + 1 + (j + 1) * side]
    if (!(kept[c[0]] || kept[c[1]] || kept[c[2]] || kept[c[3]])) continue
    const [p, q, r, t] = [put(i, j), put(i + 1, j), put(i, j + 1), put(i + 1, j + 1)]
    if (Math.abs(height[c[0]] - height[c[3]]) < Math.abs(height[c[1]] - height[c[2]])) { s.tri(p, r, t); s.tri(p, t, q) } else { s.tri(p, r, q); s.tri(r, t, q) }
    tris += 2
  }
  if (!s.count) continue
  const group = 'mountain_' + Math.floor(a / 6) + '_' + Math.floor(b / 6)
  tiles.set(group, [...(tiles.get(group) ?? []), ['ground_pass_' + a + '_' + b, m]])
}
let bytes = 0
for (const [name, models] of tiles) bytes += await save(name, models)
console.log(tris + ' triangles of ground in ' + tiles.size + ' files, ' + Math.round(bytes / 1e6) + ' MB')

// The road: 11.6 m of asphalt, broken edge, gravel shoulder and a skirt down into the bed.
const strips = []
for (let a = 6.5; a < passLength - 6.5; a += 245) {
  const b = Math.min(a + 245, passLength - 6.5), m = new Map(), s = section(m, 'pass')
  const rows = []
  for (let d = a; d < b; d += 2.5) rows.push(d)
  rows.push(b)
  let last
  for (const d of rows) {
    const p = passAt(d), reach = Math.min(d, passLength - d), causeway = 1 - smooth(213, 234, reach)
    const flat = 8.92 + 2.08 * causeway, top = 0.031 + causeway * 0.018, lip = top - 0.061 + causeway * 0.047, base = -1.7 + causeway * 1.684
    const cross = [[-flat - 0.02, base], [-flat, lip], [-6.9, top - 0.03], [-5.8, top], [-2.9, top + 0.03], [0, top + 0.045], [2.9, top + 0.03], [5.8, top], [6.9, top - 0.03], [flat, lip], [flat + 0.02, base]]
    const c = Math.cos(p.yaw), q = Math.sin(p.yaw)
    const row = cross.map(([w, h], k) => {
      const up = k === 0 || k === 10 ? [Math.sign(w) * c, 0.2, -Math.sign(w) * q] : [w * 0.006 * c, 1, -w * 0.006 * q]
      const l = Math.hypot(...up)
      return s.vertex([p.x + w * c, p.y + h, p.z - w * q], up.map((v) => v / l), w, d, w, d, [255, 255, 255, 255])
    })
    if (last) for (let k = 0; k + 1 < row.length; k++) { s.tri(last[k], last[k + 1], row[k + 1]); s.tri(last[k], row[k + 1], row[k]) }
    last = row
  }
  strips.push(['ground_road_' + Math.round(a), m])
}
bytes = await save('pass_road', strips)
console.log(strips.length + ' strips of road, ' + Math.round(passLength) + ' m')

// Lakes reach a little under their banks, so the shoreline is where the ground cuts them.
const lakes = []
for (const [name, lake, depth, grid] of [['vidraru', waters.vidraru, reservoir, 6], ['balea', waters.balea, highLake, 3], ['cataract', waters.cataract, pool, 2], ['arges', waters.arges, tailrace, 3]]) {
  const m = new Map(), s = section(m, 'lake'), ids = new Map()
  const rx = lake.rx * 1.35 + 20, rz = lake.rz * 1.35 + 20, nx = Math.ceil((2 * rx) / grid), nz = Math.ceil((2 * rz) / grid)
  const depthAt = (i, j) => depth(lake.x - rx + i * grid, lake.z - rz + j * grid)
  const put = (i, j) => {
    const k = i + j * 4096
    if (!ids.has(k)) { const x = lake.x - rx + i * grid, z = lake.z - rz + j * grid; ids.set(k, s.vertex([x, lake.y, z], [0, 1, 0], x, z, Math.max(-32, Math.min(32, depthAt(i, j) * 0.45)), 0, [255, 255, 255, 255])) }
    return ids.get(k)
  }
  for (let j = 0; j < nz; j++) for (let i = 0; i < nx; i++) {
    if (Math.max(depthAt(i, j), depthAt(i + 1, j), depthAt(i, j + 1), depthAt(i + 1, j + 1)) < -7) continue
    const [p, q, r, t] = [put(i, j), put(i + 1, j), put(i, j + 1), put(i + 1, j + 1)]
    s.tri(p, r, t); s.tri(p, t, q)
  }
  lakes.push(['water_' + name, m])
}
await save('pass_lakes', lakes)
console.log('lakes: ' + lakes.map(([name, m]) => name + ' ' + m.get('lake').count / 3).join(', '), 'summit', elevation(-1826, -1650).toFixed(1), 'arch', arch.radius, 'tunnel', tunnel.start | 0, tunnel.end | 0)
