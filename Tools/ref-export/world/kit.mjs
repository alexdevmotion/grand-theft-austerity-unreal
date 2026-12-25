// Meshes that are grown or drawn here rather than copied: the street lamp, bare winter trees, spruces and falling rain.
import { mkdirSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { root } from './ref.mjs'
import { glb, section } from './glb.ts'

const byte = (v) => Math.round(255 * Math.min(1, (Math.max(v, 0) / 2) ** (1 / 2.2)))
const paint = (r, g, b, a = 255) => [byte(r), byte(g), byte(b), a]
const hex = (h) => paint(...[16, 8, 0].map((s) => { const v = ((h >> s) & 255) / 255; return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4 }))
const random = (seed) => () => { seed = (seed + 0x6d2b79f5) | 0; let t = Math.imul(seed ^ (seed >>> 15), 1 | seed); t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t; return ((t ^ (t >>> 14)) >>> 0) / 4294967296 }
const add = (a, b, k = 1) => [a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k]
const unit = (a) => { const l = Math.hypot(...a) || 1; return [a[0] / l, a[1] / l, a[2] / l] }
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]

/** A tube through `points` with a radius at each. */
function tube(s, points, radii, sides, colour, cap = false) {
  let side = unit(cross(unit(add(points[1], points[0], -1)), [0.31, 0.12, 0.94]))
  const rings = []
  let along = 0
  points.forEach((p, i) => {
    const way = unit(add(points[Math.min(i + 1, points.length - 1)], points[Math.max(i - 1, 0)], -1))
    side = unit(add(side, way, -(side[0] * way[0] + side[1] * way[1] + side[2] * way[2])))
    const up = cross(way, side)
    if (i) along += Math.hypot(...add(p, points[i - 1], -1))
    const ring = []
    for (let k = 0; k <= sides; k++) {
      const t = (k / sides) * Math.PI * 2, n = add([side[0] * Math.cos(t), side[1] * Math.cos(t), side[2] * Math.cos(t)], up, Math.sin(t))
      ring.push(s.vertex(add(p, n, radii[i]), n, (k / sides) * Math.max(radii[0] * 6.3, 0.05), along, 0, 0, typeof colour === 'function' ? colour(p, i) : colour))
    }
    rings.push(ring)
  })
  for (let i = 0; i + 1 < rings.length; i++) for (let k = 0; k < sides; k++) {
    const [a, b, c, d] = [rings[i][k], rings[i][k + 1], rings[i + 1][k + 1], rings[i + 1][k]]
    s.tri(a, b, c); s.tri(a, c, d)
  }
  if (cap) for (const [ring, sign, p, r] of [[rings.at(-1), 1, points.at(-1), radii.at(-1)]]) {
    const n = unit(add(points.at(-1), points.at(-2), -sign)), mid = s.vertex(p, n, 0, 0, 0, 0, typeof colour === 'function' ? colour(p, points.length - 1) : colour)
    for (let k = 0; k < sides; k++) s.tri(ring[k], ring[k + 1], mid)
  }
}
function box(s, x, y, z, w, h, d, colour, tilt = 0) {
  const c = Math.cos(tilt), q = Math.sin(tilt)
  for (const [n, u, v] of [[[1, 0, 0], [0, 0, -1], [0, 1, 0]], [[-1, 0, 0], [0, 0, 1], [0, 1, 0]], [[0, 1, 0], [1, 0, 0], [0, 0, -1]], [[0, -1, 0], [1, 0, 0], [0, 0, 1]], [[0, 0, 1], [1, 0, 0], [0, 1, 0]], [[0, 0, -1], [-1, 0, 0], [0, 1, 0]]]) {
    const at = (a, b) => {
      const p = [0, 1, 2].map((i) => ((n[i] + u[i] * a + v[i] * b) * [w, h, d][i]) / 2)
      return s.vertex([x + p[0] * c - p[1] * q, y + p[0] * q + p[1] * c, z + p[2]], [n[0] * c - n[1] * q, n[0] * q + n[1] * c, n[2]], (a * Math.abs(u[0] * w + u[1] * h + u[2] * d)) / 2, (b * Math.abs(v[0] * w + v[1] * h + v[2] * d)) / 2, 0, 0, colour)
    }
    const i = [at(-1, -1), at(1, -1), at(1, 1), at(-1, 1)]
    s.tri(i[0], i[1], i[2]); s.tri(i[0], i[2], i[3])
  }
}
function hull(name, radius, y0, y1, k = 1) {
  const m = new Map(), s = section(m, 'collision'), n = 8, ids = []
  for (let i = 0; i < n; i++) for (const y of [y0, y1]) ids.push(s.vertex([Math.cos((i / n) * 6.2832) * radius, y, Math.sin((i / n) * 6.2832) * radius], [0, 1, 0], 0, 0, 0, 0, [255, 255, 255, 255]))
  for (let i = 0; i < n; i++) { const a = i * 2, b = ((i + 1) % n) * 2; s.tri(ids[a], ids[a + 1], ids[b + 1]); s.tri(ids[a], ids[b + 1], ids[b]) }
  for (let i = 1; i + 1 < n; i++) { s.tri(ids[1], ids[i * 2 + 1], ids[i * 2 + 3]); s.tri(ids[0], ids[i * 2 + 2], ids[i * 2]) }
  return ['UCX_' + name + '_0' + k, m]
}

// The lamp of the original, with rounder steel and a lens that is a real lens.
function lamp() {
  const m = new Map(), s = section(m, 'metal')
  const tint = (h) => hex(h)
  tube(s, [[0, 0, 0], [0, 0.02, 0], [0, 0.86, 0], [0, 0.96, 0]], [0.16, 0.133, 0.12, 0.075], 20, tint(0x443c44))
  tube(s, [[0, 0.71, 0], [0, 0.79, 0]], [0.128, 0.128], 20, tint(0xc1894e))
  tube(s, [[0, 0.94, 0], [0, 3.5, 0], [0, 6.57, 0]], [0.07, 0.06, 0.047], 20, tint(0x6f6c72), true)
  tube(s, [[0, 6.34, 0], [0, 6.58, 0]], [0.085, 0.085], 16, tint(0x484248), true)
  // The arm sweeps up a little instead of leaving the pole at a right angle.
  const arm = []
  for (let i = 0; i <= 10; i++) { const t = i / 10; arm.push([t * 1.72, 6.47 + 0.16 * Math.sin(t * 1.7) - 0.09 * t * t, 0]) }
  tube(s, arm, arm.map((_, i) => 0.036 - i * 0.0006), 12, tint(0x5d565b), true)
  tube(s, [[0.03, 5.98, 0], [0.62, 6.52, 0]], [0.018, 0.018], 8, tint(0x453e45))
  // Head: a shallow shell of superellipse slices around the lens.
  const slices = 14, round = 20, rows = []
  for (let i = 0; i <= slices; i++) {
    const t = i / slices, x = 1.6 + t * 1.24, w = 0.22 * Math.max(0.02, (1 - Math.abs(2 * t - 1) ** 3.2) ** 0.5), h = 0.125 * Math.max(0.02, (1 - Math.abs(2 * t - 0.9) ** 2.6) ** 0.5 || 0.02)
    rows.push(Array.from({ length: round + 1 }, (_, k) => { const a = (k / round) * Math.PI; return [x, 6.36 + Math.sin(a) * h, Math.cos(a) * w] }))
  }
  const grey = tint(0x625d61)
  const ids = rows.map((r, i) => r.map((p, k) => { const a = (k / round) * Math.PI; return s.vertex(p, unit([(i / slices - 0.5) * 0.8, Math.sin(a) + 0.05, Math.cos(a) * 0.7]), p[0], p[2], 0, 0, grey) }))
  for (let i = 0; i < slices; i++) for (let k = 0; k < round; k++) { s.tri(ids[i][k], ids[i][k + 1], ids[i + 1][k + 1]); s.tri(ids[i][k], ids[i + 1][k + 1], ids[i + 1][k]) }
  box(s, 2.22, 6.355, 0, 1.14, 0.03, 0.4, tint(0x4a4548))
  const g = section(m, 'lens')
  const lens = [], u = 12, v = 8
  for (let i = 0; i <= u; i++) for (let k = 0; k <= v; k++) {
    const a = (i / u) * 2 - 1, b = (k / v) * 2 - 1, sag = 0.075 * Math.sqrt(Math.max(0, (1 - a * a) * (1 - b * b)))
    lens.push(g.vertex([2.22 + a * 0.44, 6.34 - sag, b * 0.17], unit([a * 0.4, -1, b * 0.5]), a, b, 0, 0, paint(1, 0.62, 0.27)))
  }
  for (let i = 0; i < u; i++) for (let k = 0; k < v; k++) { const a = i * (v + 1) + k; g.tri(lens[a], lens[a + 1], lens[a + v + 2]); g.tri(lens[a], lens[a + v + 2], lens[a + v + 1]) }
  return m
}

/** Grow a bare broadleaf tree. `shape` sets how wide it opens and how many leaders leave the trunk. */
function broadleaf(seed, tall, shape) {
  const r = random(seed), m = new Map(), s = section(m, 'bark')
  const between = (a, b) => a + (b - a) * r()
  const tone = (p, k = 1) => { const v = (0.105 + 0.03 * r()) * k; return paint(v * 1.08, v, v * 0.88) }
  const base = 0.045 + tall * 0.016
  function branch(from, way, length, radius, level) {
    const steps = level === 0 ? 9 : level === 1 ? 6 : level === 2 ? 4 : level === 3 ? 3 : 2, points = [from], radii = [radius]
    let at = from, dir = way
    for (let i = 1; i <= steps; i++) {
      const wander = level === 0 ? 0.07 : 0.16 + level * 0.05
      dir = unit(add(add(dir, [between(-wander, wander), between(-wander, wander), between(-wander, wander)]), [0, 1, 0], level === 0 ? 0.12 : shape.lift * (level < 3 ? 1 : 0.4)))
      at = add(at, dir, length / steps)
      points.push(at)
      radii.push(Math.max(0.0028, radius * (1 - (i / steps) * (level === 0 ? 0.55 : 0.72))))
    }
    const c = tone(from, level > 2 ? 0.75 : 1)
    if (level === 0) radii[0] *= 1.55
    tube(s, points, radii, [14, 8, 6, 4, 3][level], level === 0 ? (p) => { const damp = 1 - 0.35 * Math.max(0, 1 - p[1] / 1.2); return paint(0.115 * damp, 0.108 * damp, 0.095 * damp) } : c)
    if (level === 4) return
    const count = [shape.leaders, 6, 6, 5][level]
    let turn = r() * 6.28
    for (let i = 0; i < count; i++) {
      const t = level === 0 ? shape.fork + ((1 - shape.fork) * (i + 0.4)) / count : 0.25 + (0.75 * (i + between(0.2, 0.9))) / count
      const f = t * steps, j = Math.min(steps - 1, Math.floor(f)), p = add(points[j], add(points[j + 1], points[j], -1), f - j)
      const way2 = unit(add(points[j + 1], points[j], -1))
      turn += 2.4 + between(-0.4, 0.4)
      const a = unit(cross(way2, [0.3, 0.2, 0.93])), b = cross(way2, a), open = between(0.8, 1.2) * (level === 0 ? shape.open : level === 3 ? 0.85 : 0.75)
      const out = add([a[0] * Math.cos(turn), a[1] * Math.cos(turn), a[2] * Math.cos(turn)], b, Math.sin(turn))
      const next = unit(add([way2[0] * Math.cos(open), way2[1] * Math.cos(open), way2[2] * Math.cos(open)], out, Math.sin(open)))
      const reach = level === 0 ? tall * shape.reach * (1.15 - 0.6 * (t - shape.fork) / (1 - shape.fork)) * between(0.85, 1.1) : length * between(0.42, 0.62) * (level === 1 ? 0.95 : 0.9) * (1.2 - 0.5 * t)
      const rr = radii[j] + (radii[j + 1] - radii[j]) * (f - j)
      branch(p, next, reach, rr * between(0.45, 0.62), level + 1)
    }
  }
  branch([0, -0.15, 0], [between(-0.05, 0.05), 1, between(-0.05, 0.05)], tall * shape.trunk, base, 0)
  return [m, base]
}

/** A spruce: whorls of drooping boughs, each a spine with rows of needle blades. */
function spruce(seed, tall, snow) {
  const r = random(seed), m = new Map(), wood = section(m, 'bark'), leaf = section(m, 'conifer')
  const between = (a, b) => a + (b - a) * r()
  const base = 0.05 + tall * 0.012
  tube(wood, [[0, -0.2, 0], [0, tall * 0.4, 0], [0, tall * 0.98, 0]], [base, base * 0.6, 0.012], 9, paint(0.1, 0.075, 0.058))
  const whorls = Math.round(tall * 2.6)
  for (let i = 0; i < whorls; i++) {
    const t = (i + 0.5) / whorls, y = tall * (0.07 + 0.9 * t), reach = tall * 0.2 * (1 - t) ** 0.8 * between(0.8, 1.12) + 0.16
    const boughs = Math.round(5 + 4 * (1 - t))
    for (let b = 0; b < boughs; b++) {
      const a = ((b + (i % 2) * 0.5) / boughs) * 6.2832 + between(-0.2, 0.2), droop = 0.38 * (1 - t) + 0.05
      const way = [Math.cos(a), 0, Math.sin(a)], side = [-way[2], 0, way[0]], n = 5
      const spine = Array.from({ length: n + 1 }, (_, k) => { const q = k / n; return add([0, y - droop * reach * (1.5 * q - 0.7 * q * q), 0], way, q * reach) })
      for (let k = 0; k < n; k++) {
        const q = k / n, wide = reach * 0.24 * (1 - q * 0.75) * between(0.8, 1.2), p = spine[k], e = spine[k + 1]
        const green = 0.55 + 0.6 * q, cold = snow * Math.max(0, between(-0.2, 1)), g = paint(0.02 * green + cold * 0.62, 0.036 * green + cold * 0.66, 0.024 * green + cold * 0.7)
        for (const w of [-1, 1]) {
          // Fingers of needles hang from each side of the spine.
          for (let f = 0; f < 2; f++) {
            const o = add(p, add(e, p, -1), f / 2), tip = add(add(add(o, side, w * wide), way, wide * 0.75), [0, -wide * between(0.2, 0.55), 0]), back = add(o, way, reach * 0.09)
            const nn = unit([way[0] * 0.3 + side[0] * w * 0.3, 0.9, way[2] * 0.3 + side[2] * w * 0.3])
            const [A, B, C, D] = [o, back, add(tip, way, wide * 0.1), add(tip, side, -w * wide * 0.32)].map((v, j) => leaf.vertex(v, nn, j < 2 ? 0 : 1, j % 2, 0, 0, g))
            leaf.tri(A, B, C); leaf.tri(A, C, D)
          }
        }
      }
    }
  }
  return [m, base]
}

/** A frost-split boulder: a sphere cut by planes, so that it keeps flat faces and hard edges. */
function rock(seed) {
  const r = random(seed), m = new Map(), s = section(m, 'rock'), cuts = Array.from({ length: 11 }, () => [unit([r() - 0.5, (r() - 0.5) * 0.8, r() - 0.5]), 0.26 + r() * 0.2])
  const N = 14, faces = [[[1, 0, 0], [0, 1, 0], [0, 0, 1]], [[-1, 0, 0], [0, 0, 1], [0, 1, 0]], [[0, 1, 0], [0, 0, 1], [1, 0, 0]], [[0, -1, 0], [1, 0, 0], [0, 0, 1]], [[0, 0, 1], [1, 0, 0], [0, 1, 0]], [[0, 0, -1], [0, 1, 0], [1, 0, 0]]]
  const at = (d) => { let k = 0.5; for (const [n, q] of cuts) { const c = d[0] * n[0] + d[1] * n[1] + d[2] * n[2]; if (c > 0.01) k = Math.min(k, q / c) } return [d[0] * k, d[1] * k + 0.38, d[2] * k] }
  for (const [n, u, v] of faces) {
    const grid = []
    for (let i = 0; i <= N; i++) for (let j = 0; j <= N; j++) grid.push(at(unit(add(add(n, u, (i / N) * 2 - 1), v, (j / N) * 2 - 1))))
    for (let i = 0; i < N; i++) for (let j = 0; j < N; j++) {
      const k = [i * (N + 1) + j, (i + 1) * (N + 1) + j, (i + 1) * (N + 1) + j + 1, i * (N + 1) + j + 1].map((q) => grid[q])
      for (const [a, b, c] of [[k[0], k[1], k[2]], [k[0], k[2], k[3]]]) {
        const f = unit(cross(add(b, a, -1), add(c, a, -1)))
        if (!Number.isFinite(f[0])) continue
        const out = f[0] * a[0] + f[1] * (a[1] - 0.38) + f[2] * a[2] > 0
        const nn = out ? f : f.map((q) => -q)
        const ids = (out ? [a, b, c] : [a, c, b]).map((p) => s.vertex(p, nn, p[0] + p[1] * 0.5, p[2] + p[1] * 0.5, 0, 0, paint(0.62, 0.6, 0.56)))
        s.tri(ids[0], ids[1], ids[2])
      }
    }
  }
  return m
}
/** Winter grass: dry blades that lean every way. */
function tuft(seed) {
  const r = random(seed), m = new Map(), s = section(m, 'blade')
  for (let i = 0; i < 46; i++) {
    const a = r() * 6.283, d = Math.sqrt(r()) * 0.42, x = Math.cos(a) * d, z = Math.sin(a) * d, h = 0.45 + r() * 0.55, b = r() * 6.283, lean = 0.12 + r() * 0.42, w = 0.008 + r() * 0.008
    const side = [Math.sin(b) * w, 0, -Math.cos(b) * w], tip = [Math.cos(b) * lean, 0, Math.sin(b) * lean], dry = r()
    const c = (k) => paint((0.2 + 0.16 * dry) * k, (0.17 + 0.1 * dry) * k, (0.075 + 0.05 * dry) * k)
    const rows = [0, 0.45, 0.8, 1].map((t) => { const p = [x + tip[0] * t * t, h * t, z + tip[2] * t * t], q = 1 - t * 0.93, n = unit([Math.cos(b) * 0.4, 1, Math.sin(b) * 0.4]); return [s.vertex(add(p, side, q), n, 0, t, 0, 0, c(0.45 + 0.7 * t)), s.vertex(add(p, side, -q), n, 1, t, 0, 0, c(0.45 + 0.7 * t))] })
    for (let k = 0; k < 3; k++) { s.tri(rows[k][0], rows[k][1], rows[k + 1][1]); s.tri(rows[k][0], rows[k + 1][1], rows[k + 1][0]) }
  }
  return m
}

/** Streaks around the camera. The second UV set and red channel hold each drop's own place in the box; the material moves it. */
function rain(count, size) {
  const r = random(77), m = new Map(), s = section(m, 'rain')
  for (let i = 0; i < count; i++) {
    const p = [(r() - 0.5) * size[0], (r() - 0.5) * size[1], (r() - 0.5) * size[2]], seed = r()
    const v = [[-1, 0], [1, 0], [1, 1], [-1, 1]].map(([a, b]) => s.vertex(p, [0, 1, 0], a, b, p[0] / size[0] + 0.5, p[2] / size[2] + 0.5, [Math.round(((p[1] / size[1]) + 0.5) * 255), Math.round(seed * 255), Math.round(r() * 255), 255]))
    s.tri(v[0], v[1], v[2]); s.tri(v[0], v[2], v[3])
  }
  return m
}

/** Wet plane and lime leaves with a few scraps of paper, blown into a strip 2.6 m long. Every leaf is a bent sheet, not a picture of one. */
function litter(seed, count) {
  const r = random(seed), m = new Map(), s = section(m, 'leaf')
  for (let i = 0; i < count; i++) {
    const paper = r() < 0.05, x = (r() + r() - 1) * 1.3, z = (r() + r() + r() - 1.5) * 0.42, a = r() * 6.283, size = paper ? 0.1 + r() * 0.09 : 0.035 + r() * 0.05
    const u = [Math.cos(a), 0, Math.sin(a)], v = [-Math.sin(a), 0, Math.cos(a)], curl = paper ? 0.01 : 0.012 + r() * 0.03, base = 0.004 + r() * r() * 0.03, tone = 0.55 + r() * 0.8
    const c = paper ? paint(0.62 * tone, 0.59 * tone, 0.5 * tone) : r() < 0.3 ? paint(0.3 * tone, 0.15 * tone, 0.045 * tone) : r() < 0.4 ? paint(0.34 * tone, 0.23 * tone, 0.07 * tone) : paint(0.15 * tone, 0.085 * tone, 0.045 * tone)
    // Outline of half a leaf along its rib, mirrored. Paper is a plain sheet.
    const half = paper ? [[-1, 0.68], [0, 0.7], [1, 0.67]] : [[-1, 0.03], [-0.45, 0.55], [0.1, 0.62], [0.62, 0.3], [1, 0.02]]
    const rows = half.map(([l, w]) => [-1, 0, 1].map((side) => {
      const lift = curl * (Math.abs(side) * w * 1.3 + l * l * (paper ? 0.5 : 1)), p = add(add([x, base + lift, z], u, l * size), v, side * w * size)
      return s.vertex(p, unit([v[0] * -side * curl * 14, 1, v[2] * -side * curl * 14]), l, side, 0, 0, c)
    }))
    for (let k = 0; k + 1 < rows.length; k++) for (const e of [0, 1]) { s.tri(rows[k][e], rows[k][e + 1], rows[k + 1][e + 1]); s.tri(rows[k][e], rows[k + 1][e + 1], rows[k + 1][e]) }
  }
  return m
}

/** Puffs that all start at the origin. The material moves each one from its seeds, so fire and smoke cost no simulation. */
function puffs(key, count, seed) {
  const r = random(seed), m = new Map(), s = section(m, key)
  for (let i = 0; i < count; i++) {
    const [a, b, c] = [i / count, r(), r()]
    const v = [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([x, y]) => s.vertex([x * 0.001, y * 0.001, 0], [0, 0, 1], x, y, a, b, [Math.round(c * 255), Math.round(r() * 255), 0, 255]))
    s.tri(v[0], v[1], v[2]); s.tri(v[0], v[2], v[3])
  }
  return m
}

const out = join(root, 'SourceArt/World/kit')
mkdirSync(out, { recursive: true })
async function save(name, models) {
  const blob = glb(models)
  writeFileSync(join(out, name + '.glb'), Buffer.from(await blob.arrayBuffer()))
  console.log(name, models.map(([n, m]) => n + ' ' + [...m.values()].reduce((a, s) => a + s.count / 3, 0)).join(', '), Math.round(blob.size / 1e5) / 10 + ' MB')
}
await save('lamps', [['lamp_mast', lamp()], hull('lamp_mast', 0.13, 0, 6.5)])
const lime = { trunk: 0.72, fork: 0.32, leaders: 8, open: 0.95, reach: 0.42, lift: 0.16 }
const plane = { trunk: 0.6, fork: 0.42, leaders: 6, open: 0.8, reach: 0.55, lift: 0.12 }
const poplar = { trunk: 0.93, fork: 0.12, leaders: 15, open: 0.42, reach: 0.24, lift: 0.3 }
const trees = []
for (const [i, shape] of [lime, plane, lime, plane, lime, plane, lime, plane, lime, lime, plane, poplar].entries()) {
  const name = 'tree_' + (i + 1), tall = shape === poplar ? 13 : 7.4 + (i % 5) * 0.8, [m, base] = broadleaf(1000 + i * 77, tall, shape)
  trees.push([name, m], hull(name, base * 1.25, -0.1, 2.8))
}
await save('trees', trees)
const firs = []
for (let i = 0; i < 6; i++) { const name = 'spruce_' + (i + 1), [m, base] = spruce(500 + i * 31, 9 + i * 1.7, i > 3 ? 0.55 : 0.08); firs.push([name, m], hull(name, base * 1.3, -0.2, 3)) }
await save('spruces', firs)
await save('ground', [1, 2, 3, 4].flatMap((i) => [['rock_' + i, rock(300 + i * 17)], ['tuft_' + i, tuft(700 + i * 13)], ['litter_' + i, litter(900 + i * 7, 60 + i * 25)]]))
await save('weather', [['rain_box', rain(9000, [28, 16, 28])], ['fire', puffs('flame', 34, 5)], ['smoke', puffs('smoke', 26, 9)]])
