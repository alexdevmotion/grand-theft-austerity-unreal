// Decide where the scanned clutter stands: along walls, at kerbs, in yards and beside the mountain road. Same answer every run.
import { readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { load, root } from './ref.mjs'

const read = (f) => JSON.parse(readFileSync(join(root, f)))
const [{ elevation }, { nearestPass }] = await Promise.all(['carpati/terrain/field', 'carpati/terrain/chain'].map((m) => load(m + '.ts')))
const size = read('SourceArt/World/clutter/sizes.json'), roads = read('Data/world/roads.json'), anchors = read('Data/world/anchors.json')
const { fixed } = read('Data/world/collision.json'), { props } = read('Data/world/props.json')
let seed = 1989
const random = () => { seed = (seed + 0x6d2b79f5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296 }
const pick = (a) => a[Math.floor(random() * a.length)]
const n = (v) => +v.toFixed(3)

// What is taken: a grid of boxes, grown as things are put down.
const cell = 16, taken = new Map()
const claim = (x, z, w, d, yaw) => {
  const r = Math.hypot(w, d) / 2, b = { x, z, w, d, c: Math.cos(yaw), s: Math.sin(yaw) }
  for (let i = Math.floor((x - r) / cell); i <= Math.floor((x + r) / cell); i++) for (let j = Math.floor((z - r) / cell); j <= Math.floor((z + r) / cell); j++) {
    const k = i + ',' + j
    if (!taken.has(k)) taken.set(k, [])
    taken.get(k).push(b)
  }
}
const free = (x, z, r) => {
  for (let i = Math.floor((x - r) / cell); i <= Math.floor((x + r) / cell); i++) for (let j = Math.floor((z - r) / cell); j <= Math.floor((z + r) / cell); j++)
    for (const b of taken.get(i + ',' + j) ?? []) {
      const dx = x - b.x, dz = z - b.z, u = Math.abs(dx * b.c - dz * b.s) - b.w / 2, v = Math.abs(dx * b.s + dz * b.c) - b.d / 2
      if (Math.hypot(Math.max(u, 0), Math.max(v, 0)) < r) return false
    }
  return true
}
for (const [x, y, z, w, h, d, yaw, , floor] of fixed) if (!floor && y < 2.2) claim(x, z, w, d, yaw)
for (const p of props) for (const [x, , z, w, , d, yaw] of p.boxes) claim(x, z, Math.max(w, 0.5), Math.max(d, 0.5), yaw)
// Leave room around everybody and every door the game uses.
const poses = (v) => { if (v && typeof v === 'object') { if (typeof v.x === 'number' && typeof v.z === 'number') claim(v.x, v.z, 5, 5, 0); for (const c of Object.values(v)) poses(c) } }
poses(anchors)
for (const s of read('Data/world/transit.json').metro) claim(s.landing.x, s.landing.z, 16, 16, 0)

const lanes = roads.edges.map((e) => ({ ...roads.classes[e.class], kind: e.class, pts: e.pts, id: e.id }))
function roadGap(x, z) {
  let best = 1e9
  for (const { half, pts } of lanes) for (let i = 0; i + 1 < pts.length; i++) {
    const [ax, , az] = pts[i], bx = pts[i + 1][0] - ax, bz = pts[i + 1][2] - az, t = Math.max(0, Math.min(1, ((x - ax) * bx + (z - az) * bz) / (bx * bx + bz * bz || 1)))
    best = Math.min(best, Math.hypot(x - ax - bx * t, z - az - bz * t) - half)
  }
  return best
}

const items = {}
const put = (mesh, x, y, z, yaw = random() * 6.28, scale = 1, pitch = 0, own = true) => {
  const [w, , d] = size[mesh]
  ;(items[mesh] ??= []).push([n(x), n(y), n(z), n(yaw), n(scale), pitch])
  if (own) claim(x, z, w * scale, d * scale, yaw)
}

// Manhole covers in the lanes, flush with worn asphalt.
for (const { kind, half, pts } of lanes) {
  if (kind === 'pass' || kind === 'track' || kind === 'causeway') continue
  let due = 12 + random() * 30
  for (let i = 0; i + 1 < pts.length; i++) {
    const [ax, y, az] = pts[i], dx = pts[i + 1][0] - ax, dz = pts[i + 1][2] - az, l = Math.hypot(dx, dz)
    for (due -= l; due < 0; due += 34 + random() * 46) {
      const t = 1 + due / l, side = (random() < 0.5 ? -1 : 1) * pick([0.3, 0.55]) * half
      put('manhole', ax + dx * t - (dz / l) * side, y - 0.052, az + dz * t + (dx / l) * side, random() * 6.28, 1, 0, false)
    }
  }
}

// Heaps against walls. `out` points away from the wall.
const heaps = {
  crates: (x, z, a) => { put('crate', x, 0, z, a); if (random() < 0.6) put('crate', x, size.crate[1], z, a + 0.12, 1, 0, false); if (random() < 0.5) put('carton', x + Math.cos(a) * 0.75, 0, z - Math.sin(a) * 0.75, a + random()) },
  barrels: (x, z, a) => { put('barrel', x, 0, z); put('drum', x + Math.cos(a) * 0.68, 0, z - Math.sin(a) * 0.68); if (random() < 0.4) put('jerrycan', x - Math.cos(a) * 0.6, 0, z + Math.sin(a) * 0.6) },
  can: (x, z, a) => put('drum', x, 0, z, a),
  tyres: (x, z) => { const k = 1 + Math.floor(random() * 4); for (let i = 0; i < k; i++) put('tyre', x + (random() - 0.5) * 0.09, 0.08 + i * 0.155, z + (random() - 0.5) * 0.09, random() * 6.28, 1, 90, i === 0) },
  utility: (x, z, a, ox, oz) => put('utility', x - ox * 0.22, 0, z - oz * 0.22, a),
  broom: (x, z, a, ox, oz) => { put('broom', x - ox * 0.2, 0, z - oz * 0.2, a, 1, 0); put('tin', x + Math.cos(a) * 0.5, 0, z - Math.sin(a) * 0.5) },
  milk: (x, z, a) => { const k = 1 + Math.floor(random() * 4); for (let i = 0; i < k; i++) put('milk', x, i * 0.245, z, a + (random() - 0.5) * 0.2, 1, 0, i === 0); if (random() < 0.5) put('bottles', x + Math.cos(a) * 0.75, 0, z - Math.sin(a) * 0.75, a) },
  cartons: (x, z, a) => { put('carton', x, 0, z, a + random() * 0.6); put('carton', x + Math.cos(a) * 0.6, 0, z - Math.sin(a) * 0.6, a + random(), 0.8); if (random() < 0.5) put('box', x - Math.cos(a) * 0.95, 0, z + Math.sin(a) * 0.95, a + 1.57) },
  trolley: (x, z, a) => put('trolley', x, 0, z, a),
  ladder: (x, z, a) => put('ladder', x, 0, z, a),
}
const usual = ['crates', 'barrels', 'can', 'can', 'tyres', 'utility', 'utility', 'broom', 'milk', 'cartons', 'cartons', 'can', 'crates', 'tyres', 'milk', 'trolley', 'ladder']
let cars = 0
for (const [x, y, z, w, h, d, yaw, stuff, floor] of fixed) {
  if (floor || y > 0.1 || y < -0.1 || h < 5 || Math.min(w, d) < 5 || stuff !== 'concrete' || Math.hypot(x, z) > 1700 || x < -600 && z < -600) continue
  for (const [nx, nz, reach, along] of [[1, 0, w / 2, d], [-1, 0, w / 2, d], [0, 1, d / 2, w], [0, -1, d / 2, w]]) {
    const c = Math.cos(yaw), s = Math.sin(yaw), ox = nx * c + nz * s, oz = -nx * s + nz * c, a = Math.atan2(ox, oz)
    const spot = (t, off) => [x + ox * (reach + off) + oz * t, z + oz * (reach + off) - ox * t]
    for (let t = -along / 2 + 1.5 + random() * 9; t < along / 2 - 1.5; t += 9 + random() * 17) {
      const [px, pz] = spot(t, 0.5)
      if (random() < 0.62 && free(px, pz, 0.45) && free(px + ox * 1.2, pz + oz * 1.2, 0.8) && roadGap(px, pz) > 0.5) heaps[pick(usual)](px, pz, a, ox, oz)
    }
    // A Dacia under its winter cover, where nobody drives past.
    for (let t = -along / 2 + 3 + random() * 14; t < along / 2 - 3; t += 24 + random() * 60) {
      const [px, pz] = spot(t, 1.7 + random() * 0.5), clear = [-1.9, 0, 1.9].every((k) => free(px + oz * k, pz - ox * k, 1.25))
      if (random() < 0.2 && clear && roadGap(px, pz) > 1.6) { put('covered', px, 0, pz, a + Math.PI / 2 + (random() - 0.5) * 0.08 + (random() < 0.5 ? Math.PI : 0)); cars++ }
    }
  }
}

// Leaves collect in the gutters, under the trees and in corners.
const leaves = (x, y, z, yaw) => (items['litter_' + (1 + Math.floor(random() * 4))] ??= []).push([n(x), n(y), n(z), n(yaw), n(0.8 + random() * 0.6), 0])
for (const { kind, half, pts } of lanes) {
  if (kind === 'pass' || kind === 'track' || kind === 'causeway') continue
  for (let i = 0; i + 1 < pts.length; i++) {
    const [ax, y, az] = pts[i], dx = pts[i + 1][0] - ax, dz = pts[i + 1][2] - az, l = Math.hypot(dx, dz), a = Math.atan2(-dz, dx)
    for (const side of [-1, 1]) for (let t = random() * 7; t < l; t += 3 + random() * 9) if (random() < 0.55) {
      const x = ax + (dx * t - dz * side * (half - 0.38)) / l, z = az + (dz * t + dx * side * (half - 0.38)) / l
      if (roadGap(x, z) > -0.6) leaves(x, y, z, a)
    }
  }
}
for (const p of props) if (p.kind === 'tree' && Math.abs(p.x) < 1100 && Math.abs(p.z) < 1100 && roadGap(p.x, p.z) > 0.8) for (let k = 0; k < 2; k++) leaves(p.x + (random() - 0.5) * 2.2, 0, p.z + (random() - 0.5) * 2.2, random() * 6.28)

// The mountain road: boulders that came down, stumps and broken branches.
for (const { kind, half, pts } of lanes) if (kind === 'pass') for (let i = 0; i + 1 < pts.length; i++) {
  const [ax, , az] = pts[i], dx = pts[i + 1][0] - ax, dz = pts[i + 1][2] - az, l = Math.hypot(dx, dz)
  if (random() > 0.42 || !l) continue
  const side = random() < 0.5 ? -1 : 1, off = side * (half + 1.6 + random() ** 2 * 11), t = random(), x = ax + dx * t - (dz / l) * off, z = az + dz * t + (dx / l) * off
  if (!free(x, z, 1.5) || nearestPass(x, z).distance < half + 1.4) continue
  const h = elevation(x, z), what = pick(['boulder', 'boulder', 'stone', 'stone', 'stone', 'stump', 'branches', 'branches'])
  if (what === 'stump' && h > 150) continue
  put(what, x, h - (what === 'branches' ? 0.02 : 0.12), z, random() * 6.28, what === 'stone' ? 1.5 + random() * 3 : what === 'boulder' ? 0.35 + random() * 0.8 : 0.7 + random() * 0.6)
}
// The open ground between Scara B and Luna Park, where the blocks put out what does not fit in forty square metres.
for (const f of ['after', 'life']) poses(read('Data/story/' + f + '.json'))
claim(615, 17, 22, 58, 0) // The queue at the Alimentara.
claim(666, 60, 66, 14, -0.83) // The wheel swings low.
claim(584, 94, 22, 22, 0)
const at = (x, z, a, u, v) => [x + Math.cos(a) * u + Math.sin(a) * v, z - Math.sin(a) * u + Math.cos(a) * v]
const set = (mesh, x, z, a, u, v, y = 0, turn = 0, scale = 1) => { const [px, pz] = at(x, z, a, u, v); put(mesh, px, y, pz, a + turn, scale, 0, y === 0) }
const scenes = {
  table: (x, z, a) => { set('box', x, z, a, 0, 0); for (const [u, v, t] of [[0, 1.1, 3.1], [0.95, 0, -1.6], [-1, 0.1, 1.5]]) if (random() < 0.85) set('chair', x, z, a, u, v, 0, t + (random() - 0.5) * 0.7); set(pick(['lantern', 'kettle', 'bottles']), x, z, a, 0.02, 0.15, size.box[1]) },
  removal: (x, z, a) => { set('armchair', x, z, a, 0, 0, 0, 0.2); set('crate', x, z, a, 0.1, 1.9); set('television', x, z, a, 0.1, 1.9, size.crate[1], 3.1); set('stove', x, z, a, 1.5, 0.3, 0, -0.4); set('carton', x, z, a, 1.4, 1.3, 0, 0.8); set('chair', x, z, a, -1.2, 0.6, 0, 1) },
  repairs: (x, z, a) => { set('covered', x, z, a, 0, 0); set('jerrycan', x, z, a, 1.5, 1.2); set('crate', x, z, a, 1.7, -0.6, 0, 1.4); for (let i = 0; i < 3; i++) { const [px, pz] = at(x, z, a, -1.6, 1.5); put('tyre', px, 0.08 + i * 0.155, pz, random() * 6.28, 1, 90, i === 0) } },
  car: (x, z, a) => { set('covered', x, z, a, 0, 0); if (random() < 0.5) set('covered', x, z, a, 2.6, (random() - 0.5) * 0.8, 0, random() < 0.5 ? 0 : Math.PI) },
  milk: (x, z, a) => { set('trolley', x, z, a, 0, 0); for (let i = 0; i < 4; i++) set('milk', x, z, a, 0.8, 0.1, i * 0.245, (random() - 0.5) * 0.2); set('milk', x, z, a, 1.4, 0.2, 0, 0.3); set('bottles', x, z, a, 0.9, -0.7) },
  firewood: (x, z, a) => { set('stump', x, z, a, 0, 0); set('branches', x, z, a, 1.3, 0.4); set('branches', x, z, a, 1.1, -0.8, 0, 2); set('crate', x, z, a, -1.4, 0.2, 0, 0.3) },
  fire: (x, z, a) => { set('drum', x, z, a, 0, 0); set('crate', x, z, a, 1.3, 0.2, 0, 1.5); set('box', x, z, a, -1.2, 0.5); set('branches', x, z, a, 0.3, 1.4) },
}
const kindsOf = ['table', 'removal', 'repairs', 'car', 'car', 'milk', 'firewood', 'firewood', 'fire'], done = {}
for (let gx = 563; gx < 780; gx += 11) for (let gz = -150; gz < 170; gz += 11) {
  const x = gx + random() * 7, z = gz + random() * 7, a = random() * 6.28, what = pick(kindsOf), chance = random()
  for (let k = 0; k < 3; k++) { const lx = x + (random() - 0.5) * 9, lz = z + (random() - 0.5) * 9; if (roadGap(lx, lz) > 0.4 && free(lx, lz, 0.8)) leaves(lx, 0, lz, random() * 6.28) }
  if (chance > 0.3 || !free(x, z, 3.6) || roadGap(x, z) < 4.5) continue
  scenes[what](x, z, a); done[what] = (done[what] ?? 0) + 1
}
console.log('open ground:', done)
const lines = Object.entries(items).map(([k, rows]) => ' ' + JSON.stringify(k) + ': [\n' + rows.map((r) => '  ' + JSON.stringify(r)).join(',\n') + '\n ]')
writeFileSync(join(root, 'Data/world/clutter.json'), '{"space": "ref-m-yup-negz", "about": "Scanned things in /Game/World/Clutter: [x, y, z, yaw, scale, pitch in degrees].",\n"items": {\n' + lines.join(',\n') + '\n}}\n')
console.log(Object.entries(items).map(([k, v]) => k + ' ' + v.length).join(', '))
