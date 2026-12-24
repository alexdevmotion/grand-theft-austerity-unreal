// Production-resolution versions of the original's modelling tools. Each call
// is recorded as one primitive with its colour, finish and call site, so the
// Blender stage can recognise a door skin or a lamp lens and treat it as such.
let T

const tau = Math.PI * 2
const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
const mul = (a, k) => [a[0] * k, a[1] * k, a[2] * k]
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
const len = (a) => Math.hypot(...a)
const unit = (a) => mul(a, 1 / (len(a) || 1))
const dist = (a, b) => len(sub(a, b))

const own = /\/(fabrication|forms)\.ts|vehicles-tools\.mjs|vehicles\.mjs|node:/
function site() {
  const old = Error.stackTraceLimit
  Error.stackTraceLimit = 24
  const lines = new Error().stack.split('\n')
  Error.stackTraceLimit = old
  const out = []
  for (const l of lines) {
    const m = l.match(/([\w-]+)\.ts:(\d+):\d+/)
    if (!m || own.test(l)) continue
    out.push(m[1] + ':' + m[2])
    if (out.length === 5) break
  }
  return out.join(' ')
}

/** Piecewise spline that keeps deliberate corners. */
export function spline(points, tolerance = 0.0006, longest = 0.06, corner = 0.62) {
  const P = points.filter((p, i) => !i || dist(p, points[i - 1]) > 1e-6)
  if (P.length < 3) return P
  const closed = dist(P[0], P[P.length - 1]) < 1e-5
  const tangents = P.map((p, i) => {
    const a = i ? P[i - 1] : closed ? P[P.length - 2] : null
    const b = i < P.length - 1 ? P[i + 1] : closed ? P[1] : null
    if (!a) return [null, unit(sub(b, p))]
    if (!b) return [unit(sub(p, a)), null]
    const u = unit(sub(p, a)), v = unit(sub(b, p))
    if (Math.acos(Math.max(-1, Math.min(1, dot(u, v)))) > corner) return [u, v]
    const la = dist(p, a), lb = dist(b, p)
    const t = unit(add(mul(u, lb), mul(v, la)))
    return [t, t]
  })
  const out = [P[0]]
  for (let i = 1; i < P.length; i++) {
    const a = P[i - 1], b = P[i], l = dist(a, b)
    const ta = mul(tangents[i - 1][1], l), tb = mul(tangents[i][0], l)
    const at = (t) => {
      const t2 = t * t, t3 = t2 * t
      return [0, 1, 2].map((k) => (2 * t3 - 3 * t2 + 1) * a[k] + (t3 - 2 * t2 + t) * ta[k] + (3 * t2 - 2 * t3) * b[k] + (t3 - t2) * tb[k])
    }
    const bend = dist(at(0.5), mul(add(a, b), 0.5))
    const n = Math.min(12, Math.max(1, Math.ceil(Math.sqrt(bend / tolerance)), Math.ceil(l / longest)))
    for (let k = 1; k <= n; k++) out.push(k === n ? b : at(k / n))
  }
  return out
}

function record(form, kind, color, finish, data, extra = {}) {
  ;(form._prims ??= []).push({ kind, color, finish, site: site(), ...extra, ...data })
}
class Build {
  pos = []
  uv = []
  idx = []
  tint = []
  point(p, u = 0, v = 0, k = 1) {
    this.pos.push(p[0], p[1], p[2])
    this.uv.push(u, v)
    this.tint.push(k)
    return this.tint.length - 1
  }
  /** Rows of points as one smooth sheet, with arc-length texture coordinates. */
  sheet(rows, shade) {
    const n = rows[0].length, m = rows.length
    const us = [], vs = []
    const mid = rows[m >> 1]
    let u = 0
    for (let i = 0; i < n; i++) us.push((u += i ? dist(mid[i], mid[i - 1]) : 0))
    let v = 0
    const c = n >> 1
    for (let j = 0; j < m; j++) vs.push((v += j ? dist(rows[j][c], rows[j - 1][c]) : 0))
    const base = this.tint.length
    for (let j = 0; j < m; j++) for (let i = 0; i < n; i++) this.point(rows[j][i], us[i], vs[j], shade?.(i / (n - 1), j / (m - 1)) ?? 1)
    for (let j = 1; j < m; j++)
      for (let i = 1; i < n; i++) {
        const k = base + j * n + i
        this.idx.push(k - n - 1, k - n, k, k, k - 1, k - n - 1)
      }
    return [n - 1, m - 1]
  }
  fan(points, k = 1) {
    const base = this.tint.length
    points.forEach((p) => this.point(p, p[0], p[1], k))
    for (let i = 2; i < points.length; i++) this.idx.push(base, base + i - 1, base + i)
  }
}

export function install(three, Forms, Coach, Markings, options = {}) {
  T = three
  const longest = options.longest ?? 0.035
  const F = Forms.prototype, C = Coach.prototype

  C.grid = function (c, nu, nv, fn, finish = 0.28, shade) {
    const at = (u, v) => fn(Math.min(1, Math.max(0, u)), Math.min(1, Math.max(0, v)))
    const rows = Array.from({ length: nv + 1 }, (_, j) => Array.from({ length: nu + 1 }, (_, i) => at(i / nu, j / nv)))
    const same = (a, b) => dist(a, b) < 1e-7
    // Printed profiles are looked up with Math.round. They cannot be sampled
    // between their stations.
    let stepU = false, stepV = false, bendU = 0, bendV = 0, lenU = 0, lenV = 0
    const J = [0, nv >> 1, nv], I = [0, nu >> 1, nu]
    for (const j of J) {
      let l = 0
      for (let i = 0; i < nu; i++) {
        const a = rows[j][i], b = rows[j][i + 1], q = at((i + 0.499) / nu, j / nv)
        l += dist(a, b)
        if (dist(a, b) > 1e-4 && (same(q, a) || same(q, b))) stepU = true
        else bendU = Math.max(bendU, dist(at((i + 0.5) / nu, j / nv), mul(add(a, b), 0.5)))
      }
      lenU = Math.max(lenU, l)
    }
    for (const i of I) {
      let l = 0
      for (let j = 0; j < nv; j++) {
        const a = rows[j][i], b = rows[j + 1][i], q = at(i / nu, (j + 0.499) / nv)
        l += dist(a, b)
        if (dist(a, b) > 1e-4 && (same(q, a) || same(q, b))) stepV = true
        else bendV = Math.max(bendV, dist(at(i / nu, (j + 0.5) / nv), mul(add(a, b), 0.5)))
      }
      lenV = Math.max(lenV, l)
    }
    const panel = finish > 0.19 && finish < 0.36 && Math.min(lenU, lenV) > 0.12
    const span = panel || finish === 0.81 ? longest : 0.09
    const fine = (step, n, bend, l) =>
      step ? 1 : Math.min(8, Math.max(1, Math.ceil(Math.sqrt(bend / 0.0004)), l > span * 2 ? Math.ceil(l / n / span) : 1))
    const ku = fine(stepU, nu, bendU, lenU), kv = fine(stepV, nv, bendV, lenV)
    const NU = nu * ku, NV = nv * kv
    const b = new Build()
    const fineRows = Array.from({ length: NV + 1 }, (_, j) => Array.from({ length: NU + 1 }, (_, i) => at(i / NU, j / NV)))
    const size = b.sheet(fineRows, shade)
    record(this, 'grid', c, finish, b, { size, step: [stepU, stepV] })
  }

  globalThis.__tube = (f, c, points, radius, finish = 0.56, sides = 6) => {
    const path = spline(points, 0.0005, 0.08)
    const n = Math.max(sides, radius < 0.0025 ? 5 : radius < 0.007 ? 8 : radius < 0.016 ? 12 : 16)
    const closed = path.length > 3 && dist(path[0], path[path.length - 1]) < 1e-5
    let up = [0, 1, 0]
    const rows = path.map((p, i) => {
      const a = i ? path[i - 1] : closed ? path[path.length - 2] : p
      const q = i < path.length - 1 ? path[i + 1] : closed ? path[1] : p
      const t = unit(sub(q, a))
      if (Math.abs(dot(up, t)) > 0.97) up = [1, 0, 0]
      const r = unit(cross(up, t))
      up = unit(cross(t, r))
      return Array.from({ length: n + 1 }, (_, k) => {
        const g = (tau * (k % n)) / n
        return add(p, add(mul(r, Math.cos(g) * radius), mul(up, Math.sin(g) * radius)))
      })
    })
    const b = new Build()
    b.sheet(rows)
    if (!closed && radius > 0.004)
      for (const e of [0, rows.length - 1]) b.fan(e ? rows[e].slice(0, n) : rows[e].slice(0, n).reverse())
    record(f, 'tube', c, finish, b, { radius, path: [path[0], path[path.length - 1]], turns: path.length })
  }

  F.rod = function (c, from, to, r, n = 6, shine = 0, end = r) {
    const l = dist(from, to)
    const d = unit(sub(to, from))
    const u = unit(cross(Math.abs(d[1]) > 0.9 ? [1, 0, 0] : [0, 1, 0], d)), v = cross(d, u)
    const big = Math.max(r, end)
    const sides = Math.max(n, big < 0.003 ? 6 : big < 0.008 ? 10 : big < 0.02 ? 14 : big < 0.045 ? 24 : 40)
    const e = Math.min(big * 0.2, 0.0028, l * 0.18)
    const ring = (t, rad) => Array.from({ length: sides + 1 }, (_, k) => {
      const g = (tau * (k % sides)) / sides
      return add(add(from, mul(d, t)), add(mul(u, Math.cos(g) * rad), mul(v, Math.sin(g) * rad)))
    })
    const rows = big > 0.004 ? [ring(0, r - e), ring(e, r), ring(l - e, end), ring(l, Math.max(0, end - e))] : [ring(0, r), ring(l, end)]
    const b = new Build()
    b.sheet(rows)
    b.fan(rows[0].slice(0, sides).reverse())
    b.fan(rows[rows.length - 1].slice(0, sides))
    record(this, 'rod', c, shine, b, { from, to, radius: r, end })
  }

  F.box = function (c, x, y, z, w, h, d, shine = 0) {
    const H = [Math.abs(w) / 2, Math.abs(h) / 2, Math.abs(d) / 2], O = [x, y, z]
    const small = Math.min(...H)
    const e = small < 0.0012 ? 0 : Math.min(small * 0.32, 0.004)
    const b = new Build()
    for (let a = 0; a < 3; a++)
      for (const s of [-1, 1]) {
        const i = (a + 1) % 3, j = (a + 2) % 3
        const along = (k) => (e ? [-H[k], -H[k] + e, H[k] - e, H[k]] : [-H[k], H[k]])
        const rows = along(j).map((q, qi, Q) => along(i).map((p, pi, A) => {
          const at = [0, 0, 0]
          at[a] = s * H[a]
          at[i] = p
          at[j] = q
          if (e) {
            const inner = at.map((t, k) => Math.max(-H[k] + e, Math.min(H[k] - e, t)))
            const n = sub(at, inner)
            const m = len(n)
            if (m > e * 1.01) for (let k = 0; k < 3; k++) at[k] = inner[k] + (n[k] / m) * e
          }
          return add(at, O)
        }))
        if (s < 0) rows.reverse()
        b.sheet(rows, () => 1)
      }
    record(this, 'box', c, shine, b, { center: O, dims: [w, h, d] })
  }

  F.ball = function (c, x, y, z, a, b0, d, n = 8, shine = 0) {
    const big = Math.max(a, b0, d)
    const sides = big < 0.008 ? 10 : big < 0.03 ? 16 : 28, bands = sides >> 1
    const b = new Build()
    b.sheet(Array.from({ length: bands + 1 }, (_, j) => {
      const t = (Math.PI * j) / bands
      return Array.from({ length: sides + 1 }, (_, i) => {
        const g = (tau * (i % sides)) / sides
        return [x + a * Math.sin(t) * Math.cos(g), y - b0 * Math.cos(t), z + d * Math.sin(t) * Math.sin(g)]
      })
    }))
    record(this, 'ball', c, shine, b, { center: [x, y, z], dims: [a, b0, d] })
  }

  F.loft = function (c, x, bands, n = 10, exponent = 1, shine = 0, horizontal = false) {
    const sides = Math.max(n * 2, 24)
    const signed = (v) => Math.sign(v) * Math.abs(v) ** exponent
    const b = new Build()
    const rings = spline(bands.map(([y, w, d, z = 0, , dx = 0]) => [y, w, d, z, dx]).map((r) => r), 1, 1)
    const raw = bands.map(([y, w, d, z = 0, , dx = 0]) => [y, w, d, z, dx])
    void rings
    const lerp = []
    raw.forEach((r, i) => {
      if (i) {
        const q = raw[i - 1], p = raw[i - 2] ?? q, s = raw[i + 1] ?? r
        const k = Math.min(5, Math.max(1, Math.ceil(dist(r.slice(0, 3), q.slice(0, 3)) / 0.03)))
        for (let j = 1; j < k; j++) {
          const t = j / k
          lerp.push(q.map((v, a) => {
            const m0 = (r[a] - p[a]) * 0.5, m1 = (s[a] - q[a]) * 0.5, t2 = t * t, t3 = t2 * t
            return (2 * t3 - 3 * t2 + 1) * v + (t3 - 2 * t2 + t) * m0 + (3 * t2 - 2 * t3) * r[a] + (t3 - t2) * m1
          }))
        }
      }
      lerp.push(r)
    })
    const rows = lerp.map(([y, w, d, z, dx]) => Array.from({ length: sides + 1 }, (_, i) => {
      const g = (tau * (i % sides)) / sides
      const l = x + dx + w * signed(Math.cos(g)), h = z + d * signed(Math.sin(g))
      return horizontal ? [l, h, y] : [l, y, h]
    }))
    b.sheet(rows)
    b.fan(rows[0].slice(0, sides).reverse())
    b.fan(rows[rows.length - 1].slice(0, sides))
    record(this, 'loft', c, shine, b)
  }

  F.panel = function (c, points, shine = 0, values) {
    const b = new Build()
    b.fan(points)
    if (values) b.tint = points.map((_, i) => values[i] ?? 1)
    record(this, 'panel', c, shine, b, { points: points.length })
  }
  F.patch = function (c, columns, rows, at, shine = 0, light) {
    const b = new Build()
    b.sheet(Array.from({ length: rows + 1 }, (_, j) => Array.from({ length: columns + 1 }, (_, i) => at(i, j))))
    record(this, 'patch', c, shine, b, { size: [columns, rows] })
  }
  F.path = function (c, points, r, shine = 0) {
    globalThis.__tube(this, c, points, r, shine, 8)
  }

  C.bezel = function (c, x, y, z, w, h, depth, r, finish = 0.56, n = 4) {
    r = Math.min(w * 0.49, h * 0.49, r)
    const taper = Math.min(Math.abs(depth) * 0.37, r * 0.76)
    const arc = Math.max(n, r < 0.004 ? 2 : r < 0.012 ? 4 : r < 0.03 ? 6 : 10)
    const sign = Math.sign(depth) || 1
    const ring = (inset, dz) => {
      const out = []
      const R = Math.max(0.0002, r - inset)
      for (let q = 0; q < 4; q++)
        for (let k = 0; k <= arc; k++) {
          const g = (q + k / arc) * Math.PI * 0.5
          const sx = q === 0 || q === 3 ? 1 : -1, sy = q < 2 ? 1 : -1
          out.push([x + sx * (w * 0.5 - r) + R * Math.cos(g), y + sy * (h * 0.5 - r) + R * Math.sin(g), z + dz])
        }
      out.push(out[0])
      return out
    }
    const rows = [ring(0, 0)]
    const steps = taper < 0.0015 ? 1 : taper < 0.006 ? 3 : 5
    for (let k = 0; k <= steps; k++) {
      const g = (k / steps) * Math.PI * 0.5
      rows.push(ring(taper * (1 - Math.cos(g)), depth - sign * taper * (1 - Math.sin(g))))
    }
    const b = new Build()
    b.sheet(rows)
    const cap = rows[rows.length - 1].slice(0, -1), back = rows[0].slice(0, -1)
    b.fan(sign > 0 ? cap : cap.slice().reverse())
    b.fan(sign > 0 ? back.slice().reverse() : back, 0.53)
    // Texture the visible face with its own plane.
    record(this, 'bezel', c, finish, b, { center: [x, y, z], dims: [w, h, depth], radius: r })
  }

  function bake(form) {
    const prims = form._prims ?? []
    let nv = 0, ni = 0
    for (const p of prims) {
      nv += p.pos.length / 3
      ni += p.idx.length
    }
    const position = new Float32Array(nv * 3), color = new Float32Array(nv * 3), finish = new Float32Array(nv)
    const index = new Uint32Array(ni)
    const ranges = []
    const tint = new T.Color()
    let v = 0, i = 0
    for (const p of prims) {
      const count = p.pos.length / 3
      position.set(p.pos, v * 3)
      tint.setHex(p.color)
      for (let k = 0; k < count; k++) {
        color.set([tint.r * p.tint[k], tint.g * p.tint[k], tint.b * p.tint[k]], (v + k) * 3)
        finish[v + k] = p.finish
      }
      for (let k = 0; k < p.idx.length; k++) index[i + k] = p.idx[k] + v
      ranges.push({ prim: p, v, count })
      v += count
      i += p.idx.length
    }
    const g = new T.BufferGeometry()
    g.setAttribute('position', new T.BufferAttribute(position, 3))
    g.setAttribute('color', new T.BufferAttribute(color, 3))
    g.setAttribute('finish', new T.BufferAttribute(finish, 1))
    g.setAttribute('strike', new T.BufferAttribute(new Float32Array(nv), 1))
    g.setIndex(new T.BufferAttribute(index, 1))
    if (nv) {
      g.computeVertexNormals()
      g.computeBoundingSphere()
    } else {
      g.setAttribute('normal', new T.BufferAttribute(new Float32Array(0), 3))
      g.boundingSphere = new T.Sphere()
    }
    g.userData.prims = ranges
    return g
  }
  F.geometry = function () { return bake(this) }
  C.finalize = function () { return bake(this) }

  C.include = function (source, pose = (x, y, z) => [x, y, z], proxy) {
    const mesh = source instanceof Coach ? bake(source) : source
    const at = mesh.attributes.position
    const here = site()
    if (!mesh.userData.prims) throw Error('include without record ' + here)
    for (const { prim, v, count } of mesh.userData.prims) {
      const pos = []
      for (let k = v; k < v + count; k++) pos.push(...pose(at.getX(k), at.getY(k), at.getZ(k)))
      ;(this._prims ??= []).push({ ...prim, pos, site: prim.site + ' < ' + here, proxy })
    }
    // Commuters are never part of a drivable export.
  }

  const print = Markings.prototype.print
  Markings.prototype.print = function (label, fn, nu = 4, nv = 2) {
    ;(this._prints ??= []).push({ label: String(label), site: site(), start: this.xyz.length / 3 })
    print.call(this, label, fn, nu > 2 ? nu * 3 : nu * 6, nv * 4)
    this._prints.at(-1).count = this.xyz.length / 3 - this._prints.at(-1).start
  }
  const build = Markings.prototype.build
  Markings.prototype.build = function () {
    const g = build.call(this)
    g.userData.prints = this._prints ?? []
    return g
  }
}
