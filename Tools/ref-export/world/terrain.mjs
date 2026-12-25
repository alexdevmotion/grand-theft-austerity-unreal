// The ground of the city, its outskirts and the coast. The original paints roads, kerbs and water on one flat plane.
// Here the asphalt sits a kerb lower, kerbs are stone, banks slope into the water and paint lies on the road as geometry.
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { load, root } from './ref.mjs'
import { glb, section } from './glb.ts'

const kerb = 0.12, cell = 128, step = 2, block = 16
const [{ roadEdge, apron }, fringe, gardens, capital, river, litoral, metro, pass, shore] = await Promise.all(
  ['outer', 'fringe', 'outer-gardens', 'outer-capital', 'city/riverPath', 'litoral', 'metro-stops', 'carpati', 'carpati/terrain/shore'].map((m) => load(m + '.ts')))
const roads = JSON.parse(readFileSync(join(root, 'Data/world/roads.json'), 'utf8'))
const out = join(root, 'SourceArt/World/regions')
mkdirSync(out, { recursive: true })
for (const f of readdirSync(out)) if (f.startsWith('ground_')) rmSync(join(out, f))

const mod = (a, n) => ((a % n) + n) % n
const clamp = (v, a = 0, b = 1) => Math.min(b, Math.max(a, v))
const smooth = (a, b, x) => { const t = clamp((x - a) / (b - a)); return t * t * (3 - 2 * t) }
const hash = (i, j) => { let k = Math.imul(i, 11959) ^ Math.imul(j, 57859); k = Math.imul(k ^ (k >>> 15), 0x2c1b3c6d); k = Math.imul(k ^ (k >>> 12), 0x297a2d39); return ((k ^ (k >>> 15)) >>> 0) / 4294967296 }
function noise(x, z) {
  const i = Math.floor(x), j = Math.floor(z), a = x - i, b = z - j, s = a * a * (3 - 2 * a), t = b * b * (3 - 2 * b)
  return (hash(i, j) * (1 - s) + hash(i + 1, j) * s) * (1 - t) + (hash(i, j + 1) * (1 - s) + hash(i + 1, j + 1) * s) * t
}
/** 0 under a roof, 255 in the open. scene.mjs measures the roofs. */
const open = (() => {
  const file = (f) => join(root, 'Saved/export', f)
  if (!existsSync(file('cover.json'))) return () => 255
  const { side, half, tiles } = JSON.parse(readFileSync(file('cover.json'), 'utf8')), raw = readFileSync(file('cover.bin'))
  const data = new Float32Array(raw.buffer.slice(raw.byteOffset, raw.byteOffset + raw.byteLength)), at = new Map(tiles.map((k, i) => [k, i * side * side]))
  return (x, z) => {
    const gx = Math.floor(x / half), gz = Math.floor(z / half), i = Math.floor(gx / side), j = Math.floor(gz / side), t = at.get((i + 512) * 1024 + j + 512)
    return t !== undefined && data[t + gx - i * side + (gz - j * side) * side] > 1.9 ? 0 : 255
  }
})()
const inPass = (x, z) => pass.inPass({ x, z })
const river01 = (x, z) => Math.abs(z - river.riverZ(x)) - river.halfChannel
const bridgeAt = (x) => Math.abs(mod(x + 50, 100) - 50) < 12.5

export function edge(x, z) {
  const r = Math.max(Math.abs(x), Math.abs(z))
  if (r <= 408) {
    const a = Math.abs(mod(x, 100) - 50) - 40, b = Math.abs(mod(z, 100) - 50) - 40
    return -(Math.hypot(Math.max(a, 0), Math.max(b, 0)) + Math.min(Math.max(a, b), 0) - 2)
  }
  return Math.min(r - 408, roadEdge(x, z))
}
/** Metres into the water, positive when wet. */
function depth(x, z) {
  const r = Math.max(Math.abs(x), Math.abs(z))
  if (r <= 401 && !bridgeAt(x) && z > 300) return -river01(x, z)
  if (r <= 404) return -30
  return fringe.shoreDepth(x, z)
}
const quay = (x, z) => Math.max(Math.abs(x), Math.abs(z)) <= 402
/** Ground height for a point on the land side (E >= 0) or the road side. */
function height(x, z, road) {
  if (road) return -kerb
  const d = depth(x, z)
  if (quay(x, z)) return 0
  if (d < -3) return 0
  if (d < 0.6) return -0.42 * smooth(-3, 0.6, d)
  return -0.42 - Math.min(7, (d - 0.6) * 0.34)
}
/** What covers the land: weights of grass, mud, sand and quay on top of paving. */
function cover(x, z) {
  const r = Math.max(Math.abs(x), Math.abs(z))
  const e = edge(x, z)
  if (r <= 404) {
    // Yards behind the façades have gone to mud and weeds.
    const yard = smooth(14, 22, e) * (0.35 + 0.65 * noise(x * 0.11, z * 0.11))
    return [yard * 0.3, yard, 0]
  }
  if (x > 396 && z > 396 && litoral.sandy(x, z)) return [0, 0, 1]
  const d = depth(x, z)
  if (d > -5 && !(x > 396 && z > 396)) return [0.25 * smooth(-2, -5, d), 1, 0]
  if (gardens.lawn(x, z)) return [1, 0.12, 0]
  if (apron(x, z) || e < 1.6) return [0, 0, 0]
  const track = fringe.trackDistance(x, z)
  const beaten = 1 - smooth(1.6, 3.4, track + 2 * (noise(x * 0.35, z * 0.35) - 0.5))
  const wild = noise(x * 0.09, z * 0.09) * 0.65 + noise(x * 0.35, z * 0.35) * 0.45
  const verge = smooth(1.6, 3.4, e)
  return [verge * (1 - beaten) * (0.45 + 0.55 * wild), verge * Math.max(beaten, 0.5 - 0.5 * wild), 0]
}

const chunks = new Map()
const place = (name, x, z, key) => {
  const id = name + '_' + Math.floor(x / cell) + '_' + Math.floor(z / cell)
  let m = chunks.get(id)
  if (!m) chunks.set(id, (m = new Map()))
  return section(m, key)
}
const memo = new Map()
function normalAt(x, z, y) {
  const a = height(x + 0.5, z, false), b = height(x, z + 0.5, false)
  const nx = -(a - y) * 2, nz = -(b - y) * 2, l = Math.hypot(nx, 1, nz)
  return [nx / l, 1 / l, nz / l]
}
const shared = new Map()
/** A convex polygon seen from above, points [x, z]. */
function floor(whole, road, cx, cz) {
  for (const points of around(whole)) flat(points, road, cx, cz)
}
function flat(points, road, cx, cz) {
  const s = place('ground', cx, cz, road ? 'asphalt' : 'land')
  let known = shared.get(s)
  if (!known) shared.set(s, (known = new Map()))
  const ids = points.map(([x, z]) => {
    const tag = Math.round(x * 512) * 4194304 + Math.round(z * 512)
    if (known.has(tag)) return known.get(tag)
    const e = edge(x, z)
    const y = height(x, z, road)
    const c = road ? [0, 0, 0] : cover(x, z)
    const n = road ? [0, 1, 0] : normalAt(x, z, y)
    const id = s.vertex([x, y, z], n, x, z, clamp(road ? -e : e, 0, 32), clamp(depth(x, z), -32, 32), [Math.round(c[0] * 255), Math.round(c[1] * 255), Math.round(c[2] * 255), open(x, z)])
    known.set(tag, id)
    return id
  })
  for (let i = 1; i + 1 < ids.length; i++) s.tri(ids[0], ids[i + 1], ids[i])
}
const area = (p) => { let a = 0; for (let i = 0; i < p.length; i++) { const q = p[(i + 1) % p.length]; a += p[i][0] * q[1] - q[0] * p[i][1] } return Math.abs(a) / 2 }

function curb(p, q) {
  // Land lies towards rising edge distance.
  const grad = ([x, z]) => {
    const h = 0.25, a = edge(x + h, z) - edge(x - h, z), b = edge(x, z + h) - edge(x, z - h), l = Math.hypot(a, b) || 1
    return [a / l, b / l]
  }
  const g = [grad(p), grad(q)]
  let t = [q[0] - p[0], q[1] - p[1]]
  const length = Math.hypot(...t)
  if (length < 0.004) return
  t = [t[0] / length, t[1] / length]
  let n = [-t[1], t[0]]
  if (n[0] * (g[0][0] + g[1][0]) + n[1] * (g[0][1] + g[1][1]) < 0) { n = [-n[0], -n[1]]; [p, q] = [q, p]; g.reverse(); t = [-t[0], -t[1]] }
  for (let i = 0; i < 2; i++) if (g[i][0] * n[0] + g[i][1] * n[1] < 0.6) g[i] = n
  // Out of the city there are no kerbs: the shoulder ramps.
  const r = Math.max(Math.abs(p[0]), Math.abs(p[1]))
  const paved = r <= 410 || capital.capitalPaving(...p) || apron(...p) || litoral.resortPaved(...p)
  const top = paved ? 0.008 : 0.002, wide = paved ? 0.17 : 0.9
  const s = place('ground', p[0], p[1], paved ? 'kerb' : 'land')
  const profile = paved
    ? [[0, -kerb - 0.03, 0, 1], [0.012, top - 0.022, 0, 1], [0.034, top, 0.7, 0.7], [wide, top, 1, 0]]
    : [[0, -kerb - 0.01, 0.99, 0.12], [wide, top, 1, 0]]
  let previous
  for (const [d, y, up, out] of profile) {
    const row = [p, q].map((c, i) => {
      const x = c[0] + g[i][0] * d, z = c[1] + g[i][1] * d
      const k = paved ? [0, 0, 0] : cover(x, z)
      return s.vertex([x, y, z], [-g[i][0] * out, up, -g[i][1] * out], x * t[0] + z * t[1], paved ? d - y : -d, d, 0, paved ? [128, 126, 121, open(x, z)] : [Math.round(k[0] * 255), Math.round(Math.max(k[1], 0.6) * 255), 0, open(x, z)])
    })
    if (previous) { s.tri(previous[0], previous[1], row[1]); s.tri(previous[0], row[1], row[0]) }
    previous = row
  }
}

const limit = 1296
// The stairs of the metro cut the pavement.
const holes = metro.metroStops.map(({ landing: { x, z, yaw } }) => {
  const across = Math.abs(Math.sin(yaw)) > 0.5, { center, clearLength, clearWidth } = metro.well
  return { x: x - center * Math.sin(yaw), z: z - center * Math.cos(yaw), w: (across ? clearLength : clearWidth) / 2, d: (across ? clearWidth : clearLength) / 2 }
})
/** What is left of a convex polygon around the stairwells. */
function around(points) {
  for (const h of holes) {
    if (points.every(([x]) => x < h.x - h.w) || points.every(([x]) => x > h.x + h.w) || points.every(([, z]) => z < h.z - h.d) || points.every(([, z]) => z > h.z + h.d)) continue
    const parts = []
    let rest = points
    for (const far of [([x]) => h.x - h.w - x, ([x]) => x - h.x - h.w, ([, z]) => h.z - h.d - z, ([, z]) => z - h.z - h.d]) {
      const f = rest.map(far)
      const out = clip(rest, f)
      if (out.length > 2 && area(out) > 1e-5) parts.push(out)
      rest = clip(rest, f.map((v) => -v))
      if (rest.length < 3) break
    }
    return parts
  }
  return [points]
}
let quads = 0
for (let bx = -limit; bx < limit; bx += block)
  for (let bz = -limit; bz < limit; bz += block) {
    const mx = bx + block / 2, mz = bz + block / 2
    if (inPass(mx, mz) && [[0, 0], [1, 0], [0, 1], [1, 1]].every(([a, b]) => inPass(bx + a * block, bz + b * block))) continue
    const far = Math.max(Math.abs(mx), Math.abs(mz)) > 796 && Math.min(Math.abs(mx), Math.abs(mz)) > 520 && !(mx > 500 && mz > 500)
    if (far) continue
    // Nothing of interest within reach: one tile is enough.
    let e0 = Infinity, d0 = -Infinity, d1 = Infinity
    for (let i = 0; i <= 4; i++) for (let j = 0; j <= 4; j++) {
      const x = bx + i * 4, z = bz + j * 4
      e0 = Math.min(e0, Math.abs(edge(x, z)))
      d0 = Math.max(d0, depth(x, z))
      d1 = Math.min(d1, depth(x, z))
    }
    const city = Math.max(Math.abs(mx), Math.abs(mz)) < 420
    const size = e0 < 6 ? step : d1 > 24 ? 16 : d1 > 3 ? 8 : d0 > -5 ? step : city ? 4 : 8
    for (let x = bx; x < bx + block; x += size) for (let z = bz; z < bz + block; z += size) {
      const corners = [[x, z], [x + size, z], [x + size, z + size], [x, z + size]]
      const cx = x + size / 2, cz = z + size / 2
      if (inPass(cx, cz)) continue
      const r = Math.max(Math.abs(cx), Math.abs(cz))
      let shape = corners
      if (r <= 400 && cz > 300 && !bridgeAt(cx)) {
        // The Dâmbovița runs between quays. Cut the land at the wall.
        const f = corners.map((c) => river01(...c))
        if (f.every((v) => v <= 0)) continue
        if (f.some((v) => v < 0)) shape = clip(corners, f)
      }
      const f = shape.map((c) => edge(...c))
      quads++
      if (f.every((v) => v >= 0)) floor(shape, false, cx, cz)
      else {
        if (f.every((v) => v <= 0)) floor(shape, true, cx, cz)
        else {
          const land = clip(shape, f), road = clip(shape, f.map((v) => -v))
          if (land.length > 2 && area(land) > 1e-5) floor(land, false, cx, cz)
          if (road.length > 2 && area(road) > 1e-5) floor(road, true, cx, cz)
        }
        const line = clip(shape, f.map((v) => -v)).filter((c) => c.cut || Math.abs(edge(...c)) < 1e-9)
        if (line.length === 2) curb(line[0], line[1])
      }
    }
  }
function clip(points, f) {
  const o = []
  for (let i = 0; i < points.length; i++) {
    const j = (i + 1) % points.length
    if (f[i] >= 0) o.push(points[i])
    if (f[i] * f[j] < 0) {
      const t = f[i] / (f[i] - f[j])
      const c = [points[i][0] + (points[j][0] - points[i][0]) * t, points[i][1] + (points[j][1] - points[i][1]) * t]
      c.cut = true
      o.push(c)
    }
  }
  return o
}

/** A strip of anything along a line on the ground. */
function strip(key, points, a, b, y, name = 'paint') {
  let run = 0
  let last
  for (let i = 0; i < points.length; i++) {
    const p = points[i], q = points[Math.min(i + 1, points.length - 1)], o = points[Math.max(i - 1, 0)]
    let tx = q[0] - o[0], tz = q[1] - o[1]
    const l = Math.hypot(tx, tz) || 1
    tx /= l; tz /= l
    if (i) run += Math.hypot(p[0] - o[0], p[1] - o[1])
    const mid = [(points[0][0] + points.at(-1)[0]) / 2, (points[0][1] + points.at(-1)[1]) / 2]
    const s = place(name, mid[0], mid[1], key)
    // To the right of travel is (-tz, tx).
    const row = [a, b].map((d) => s.vertex([p[0] - tz * d, y, p[1] + tx * d], [0, 1, 0], run, d - a, (d - a) / (b - a), run, [255, 255, 255, open(p[0], p[1])]))
    if (last) { s.tri(last[0], last[1], row[1]); s.tri(last[0], row[1], row[0]) }
    last = row
  }
}
const dash = (key, points, offset, width, on, gap, y) => {
  let s = 0, part = [], draw = true, left = on
  for (let i = 0; i + 1 < points.length; i++) {
    let p = points[i]
    const q = points[i + 1]
    let l = Math.hypot(q[0] - p[0], q[1] - p[1])
    if (!part.length && draw) part.push(p)
    while (l > left) {
      const t = left / l
      p = [p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t]
      l -= left
      if (draw) { part.push(p); strip(key, part, offset - width / 2, offset + width / 2, y); part = [] }
      draw = !draw
      if (draw) part = [p]
      left = draw ? on : gap
    }
    left -= l
    if (draw) part.push(q)
  }
  if (draw && part.length > 1) strip(key, part, offset - width / 2, offset + width / 2, y)
}
const lineY = -kerb + 0.006
const nodes = new Map(roads.nodes.map((n) => [n.id, n]))
/** Cut a metre count off both ends. */
function trim(pts, a, b) {
  const p = pts.map((v) => [v[0], v[2]])
  const cut = (list, d) => {
    while (list.length > 1) {
      const l = Math.hypot(list[1][0] - list[0][0], list[1][1] - list[0][1])
      if (l > d) { const t = d / l; list[0] = [list[0][0] + (list[1][0] - list[0][0]) * t, list[0][1] + (list[1][1] - list[0][1]) * t]; return list }
      d -= l
      list.shift()
    }
    return list
  }
  return cut(cut(p, a).reverse(), b).reverse()
}
for (const e of roads.edges) {
  if (e.class === 'pass' || e.class === 'track') continue
  const c = roads.classes[e.class], a = nodes.get(e.a), b = nodes.get(e.b)
  const signal = (n) => n.kind === 'signal'
  const reach = (n) => (n.kind === 'end' ? 0 : n.kind === 'bend' ? 0 : signal(n) ? 13.2 : Math.max(n.reach, 9))
  const body = trim(e.pts, reach(a), reach(b))
  if (body.length < 2) continue
  // Two solid lines down the middle, dashes between lanes, a line at the kerb.
  if (e.class === 'tramway') {
    for (const s of [-1, 1]) dash('paint', body, s * 4, 0.13, 3, 3, lineY)
  } else if (c.half >= 8) {
    for (const s of [-1, 1]) { strip('paint', body, s * 0.15 - 0.05, s * 0.15 + 0.05, lineY); dash('paint', body, s * 4, 0.13, 3, 3, lineY) }
  } else dash('paint', body, 0, 0.12, 3, 4.5, lineY)
  for (const s of [-1, 1]) strip('paint', body, s * (c.half - 0.42) - 0.06, s * (c.half - 0.42) + 0.06, lineY)
  // Zebras and stop lines where there are lights, and around the capital's squares.
  const crossing = e.class === 'street' || e.class === 'tramway' || e.class === 'avenue'
  for (const [n, flip] of [[a, false], [b, true]]) {
    if (!crossing || n.kind === 'end' || n.kind === 'bend') continue
    const line = trim(e.pts, 0, 0)
    if (flip) line.reverse()
    const at = trim(line.map(([x, z]) => [x, 0, z]), n.reach >= 12 ? 9.2 : n.reach, 0)
    if (at.length < 2) continue
    const [p, q] = at, l = Math.hypot(q[0] - p[0], q[1] - p[1]), t = [(q[0] - p[0]) / l, (q[1] - p[1]) / l]
    if (Math.hypot(line.at(-1)[0] - p[0], line.at(-1)[1] - p[1]) < 20) continue
    const w = c.half - 0.5
    for (let u = -w; u < w - 0.4; u += 0.95) strip('paint', [p, [p[0] + t[0] * 2.9, p[1] + t[1] * 2.9]], u, u + 0.5, lineY)
    // Traffic keeps right, so cars wait on their right-hand half as they come in.
    const d = 4.1
    const z0 = [p[0] + t[0] * d, p[1] + t[1] * d], z1 = [z0[0] + t[0] * 0.34, z0[1] + t[1] * 0.34]
    strip('paint', [z0, z1], -w, -0.3, lineY)
  }
}
// Tram rails: a steel head in a groove, flush with the road.
for (const line of roads.tram) {
  const pts = line.pts.map((p) => [p[0], p[2]])
  for (let i = 0; i + 1 < pts.length; i++) for (const g of [-0.7175, 0.7175]) {
    strip('rail', [pts[i], pts[i + 1]], g - 0.035, g + 0.035, -kerb + 0.012)
    strip('groove', [pts[i], pts[i + 1]], g > 0 ? g - 0.085 : g + 0.035, g > 0 ? g - 0.035 : g + 0.085, -kerb + 0.004)
  }
}

// Quay walls, the river bed and the water surfaces.
for (let x = -400; x < 400; x += 2) {
  if (bridgeAt(x + 1)) continue
  for (const side of [-1, 1]) {
    const s = place('ground', x, 350, 'quay')
    const z0 = river.riverZ(x) + side * river.halfChannel, z1 = river.riverZ(x + 2) + side * river.halfChannel
    const ids = [[x, 0.01, z0], [x + 2, 0.01, z1], [x + 2, -3, z1 - side * 0.5], [x, -3, z0 - side * 0.5]].map((p) => s.vertex(p, [0, 0.16, -side], p[0], -p[1], 0, 0, [134, 131, 124, 255]))
    if (side < 0) { s.tri(ids[0], ids[2], ids[1]); s.tri(ids[0], ids[3], ids[2]) } else { s.tri(ids[0], ids[1], ids[2]); s.tri(ids[0], ids[2], ids[3]) }
  }
  const b = place('ground', x, 350, 'land')
  const bed = [[x, river.riverZ(x) - 17], [x + 2, river.riverZ(x + 2) - 17], [x + 2, river.riverZ(x + 2) + 17], [x, river.riverZ(x) + 17]].map(([u, v]) => b.vertex([u, -2.6, v], [0, 1, 0], u, v, 9, 3, [0, 255, 0, 255]))
  b.tri(bed[0], bed[2], bed[1]); b.tri(bed[0], bed[3], bed[2])
  const w = place('water', x, 350, 'river')
  const top = [[x, river.riverZ(x) - 17], [x + 2, river.riverZ(x + 2) - 17], [x + 2, river.riverZ(x + 2) + 17], [x, river.riverZ(x) + 17]].map(([u, v]) => w.vertex([u, -0.55, v], [0, 1, 0], u, v, 2, 0, [255, 255, 255, 255]))
  w.tri(top[0], top[2], top[1]); w.tri(top[0], top[3], top[2])
}
for (const x of [-400, -300, -200, -100, 0, 100, 200, 300, 400]) for (const side of [-1, 1]) {
  // Abutments under the bridges.
  const X = x + side * 12.5
  if (Math.abs(X) > 400) continue
  const s = place('ground', X, 350, 'quay')
  const z = river.riverZ(X)
  const ids = [[X, 0.01, z - 17], [X, 0.01, z + 17], [X, -3, z + 17], [X, -3, z - 17]].map((p) => s.vertex(p, [side, 0, 0], p[2], -p[1], 0, 0, [134, 131, 124, 255]))
  if (side > 0) { s.tri(ids[0], ids[1], ids[2]); s.tri(ids[0], ids[2], ids[3]) } else { s.tri(ids[0], ids[2], ids[1]); s.tri(ids[0], ids[3], ids[2]) }
}
for (let x = -limit; x < limit + 900; x += 16) for (let z = -limit; z < limit + 900; z += 16) {
  const mx = x + 8, mz = z + 8, r = Math.max(Math.abs(mx), Math.abs(mz))
  if (r < 404 || inPass(mx, mz)) continue
  if (r > 1290 && !(mx > 500 && mz > 500)) continue
  let wet = -Infinity
  for (const [a, b] of [[0, 0], [8, 0], [16, 0], [0, 8], [8, 8], [16, 8], [0, 16], [8, 16], [16, 16]]) wet = Math.max(wet, r > 796 && Math.min(Math.abs(mx), Math.abs(mz)) > 502 && !(mx > 0 && mz > 0) ? 32 : depth(x + a, z + b))
  if (wet < -2) continue
  const s = place('water', mx, mz, mx > 500 && mz > 500 && mx + mz > 1700 ? 'sea' : 'lake')
  const ids = [[x, z], [x + 16, z], [x + 16, z + 16], [x, z + 16]].map(([u, v]) => s.vertex([u, -0.25, v], [0, 1, 0], u, v, clamp(depth(u, v), -32, 32), 0, [255, 255, 255, 255]))
  s.tri(ids[0], ids[2], ids[1]); s.tri(ids[0], ids[3], ids[2])
}

let bytes = 0, tris = 0
const regions = new Map()
for (const [name, model] of chunks) {
  for (const s of model.values()) tris += s.count / 3
  const [, x, z] = name.split('_').map(Number)
  const region = 'ground_' + Math.floor(x / 4) + '_' + Math.floor(z / 4)
  regions.set(region, [...(regions.get(region) ?? []), [name, model]])
}
for (const [name, models] of regions) {
  const file = Buffer.from(await glb(models).arrayBuffer())
  bytes += file.length
  writeFileSync(join(out, name + '.glb'), file)
}
console.log({ cells: quads, meshes: chunks.size, files: regions.size, tris, MB: Math.round(bytes / 1e6) })
