// Road graph: junctions, carriageways, directed lanes and the curves that join them.
import { load, save } from './ref.mjs'

const outer = await load('outer.ts')
const capital = await load('outer-capital.ts')
const { seasideStreets, causewayHalf } = await load('litoral.ts')
const { passRoad, passLength, terraces, tunnel, arch, passAt } = await load('carpati/terrain.ts')
const { curveRadius, passSpeed, travelLane } = await load('carpati/motoring/course.ts')
const { shoreDepth, trackDistance } = await load('fringe.ts')
const { inPass } = await load('carpati.ts')

/** Asphalt lies this far below the pavement. The kerb is real in the remake. */
export const kerb = 0.12
const smooth = (a, b, v) => { const t = Math.min(1, Math.max(0, (v - a) / (b - a))); return t * t * (3 - 2 * t) }
const passDrop = (s) => kerb * (1 - smooth(6, 46, Math.min(s, passLength - s)))

const classes = {
  street: { half: 8, lanes: [2, 5.6], speed: 13.9, walk: 10.1, surface: 'asphalt' },
  tramway: { half: 8, lanes: [5.6], speed: 13.9, walk: 10.1, surface: 'asphalt', tram: 2 },
  link: { half: 8, lanes: [2.4, 5.65], speed: 16.7, walk: 9.7, surface: 'asphalt' },
  ring: { half: 8, lanes: [2.35, 5.65], speed: 19.4, walk: 10.15, surface: 'asphalt' },
  service: { half: 5, lanes: [2.7], speed: 11.1, walk: 6.31, surface: 'asphalt' },
  avenue: { half: 6.5, lanes: [2.5], speed: 13.9, walk: 8.3, surface: 'asphalt' },
  seaside: { half: 6, lanes: [2.5], speed: 11.1, walk: 8.3, surface: 'asphalt' },
  causeway: { half: 6, lanes: [2.5], speed: 16.7, walk: 8.3, surface: 'asphalt' },
  pass: { half: 5.8, lanes: [travelLane], speed: 16.7, walk: 6.5, surface: 'asphalt' },
  track: { half: 1.6, lanes: [], speed: 8.3, walk: 0, surface: 'gravel' },
}

const nodes = new Map()
const edges = []
const key = (x, z) => Math.round(x * 10) + ',' + Math.round(z * 10)
function node(x, z, y = -kerb) {
  const k = key(x, z)
  if (!nodes.has(k)) nodes.set(k, { id: 'n' + nodes.size, x, y, z, edges: [] })
  return nodes.get(k)
}
function edge(cls, points, extra = {}) {
  const pts = points.map((p) => ({ x: p.x, y: p.y ?? -kerb, z: p.z }))
  const a = node(pts[0].x, pts[0].z, pts[0].y),
    b = node(pts.at(-1).x, pts.at(-1).z, pts.at(-1).y)
  const e = { id: 'e' + edges.length, class: cls, a: a.id, b: b.id, pts, ...extra }
  edges.push(e)
  a.edges.push(e)
  b.edges.push(e)
  return e
}
const line = (a, b, step = 10) => {
  const n = Math.max(1, Math.ceil(Math.hypot(b.x - a.x, b.z - a.z) / step))
  return Array.from({ length: n + 1 }, (_, i) => ({ x: a.x + ((b.x - a.x) * i) / n, z: a.z + ((b.z - a.z) * i) / n }))
}

for (let r = -400; r <= 400; r += 100)
  for (let u = -400; u < 400; u += 100) {
    edge('street', line({ x: r, z: u }, { x: r, z: u + 100 }))
    edge(r === 100 ? 'tramway' : 'street', line({ x: u, z: r }, { x: u + 100, z: r }))
  }
const quarter = outer.orbitalLength / 4
const { sectorPoint, bridgeOffset, beltway, serviceRoad, junctions } = outer
for (let side = 0; side < 4; side++) {
  for (const u of [-200, 200]) edge('link', line(sectorPoint(side, u, 400), sectorPoint(side, u, beltway)))
  for (const u of junctions) edge('service', line(sectorPoint(side, u, beltway), sectorPoint(side, u, serviceRoad)))
  for (const u of [-200, 200, ...(side ? [] : [0])])
    edge('avenue', line(sectorPoint(side, u, serviceRoad), sectorPoint(side, u, 832)))
}
for (const [cls, lane] of [['ring', 0], ['service', serviceRoad - beltway]]) {
  const stations = []
  for (let side = 0; side < 4; side++)
    for (const u of [...junctions].reverse()) stations.push(side * quarter + bridgeOffset - u)
  stations.sort((a, b) => a - b)
  stations.forEach((from, i) => {
    const to = i + 1 < stations.length ? stations[i + 1] : stations[0] + outer.orbitalLength
    const n = Math.ceil((to - from) / 6)
    edge(cls, Array.from({ length: n + 1 }, (_, j) => {
      const p = outer.orbitalRoad(from + ((to - from) * j) / n, lane)
      return j && j < n ? p : { x: Math.round(p.x * 10) / 10, z: Math.round(p.z * 10) / 10 }
    }))
  })
}
// Avenues are drawn whole in the original. Split them where the cross streets meet them.
for (let side = 0; side < 4; side++) {
  for (const d of capital.capitalAvenues)
    for (let i = 1; i < capital.capitalLanes.length; i++) {
      const [u, v] = [capital.capitalLanes[i - 1], capital.capitalLanes[i]]
      edge('avenue', line(sectorPoint(side, u, d), sectorPoint(side, v, d)))
    }
  for (const u of capital.capitalLanes)
    for (const [d, f] of u ? [[832, 984], [984, 1192]] : [[832, 984]])
      edge('avenue', line(sectorPoint(side, u, d), sectorPoint(side, u, f)))
}
for (const { from, to } of seasideStreets)
  edge(Math.min(from.x, from.z) === 400 ? 'causeway' : 'seaside', line(from, to))
{
  // Split the pass at its terraces so a driver can plan to a named stop.
  const marks = [0, ...Object.values(terraces).map((t) => t.s), passLength].sort((a, b) => a - b)
  for (let i = 1; i < marks.length; i++) {
    const [s, t] = [marks[i - 1], marks[i]]
    const n = Math.ceil((t - s) / 4)
    edge('pass', Array.from({ length: n + 1 }, (_, j) => {
      const p = passAt(s + ((t - s) * j) / n)
      return { x: p.x, z: p.z, y: p.y - passDrop(p.s) }
    }), { s: [s, t] })
  }
}

// Lanes. Offsets are metres to the driver's right of the centreline.
const heading = (p, q) => { const l = Math.hypot(q.x - p.x, q.z - p.z) || 1; return { x: (q.x - p.x) / l, z: (q.z - p.z) / l } }
function shifted(pts, offset) {
  return pts.map((p, i) => {
    const d = heading(pts[Math.max(0, i - 1)], pts[Math.min(pts.length - 1, i + 1)])
    return { x: p.x - d.z * offset, y: p.y, z: p.z + d.x * offset }
  })
}
function trim(pts, start, end) {
  const at = [0]
  for (let i = 1; i < pts.length; i++) at.push(at[i - 1] + Math.hypot(pts[i].x - pts[i - 1].x, pts[i].z - pts[i - 1].z))
  const total = at.at(-1), stop = total - end
  const point = (s) => {
    let i = 1
    while (i < at.length - 1 && at[i] < s) i++
    const t = (s - at[i - 1]) / (at[i] - at[i - 1] || 1), a = pts[i - 1], b = pts[i]
    return { x: a.x + (b.x - a.x) * t, y: a.y + (b.y - a.y) * t, z: a.z + (b.z - a.z) * t }
  }
  return [point(start), ...pts.filter((_, i) => at[i] > start + 0.5 && at[i] < stop - 0.5), point(stop)]
}
const byId = new Map([...nodes.values()].map((n) => [n.id, n]))
const real = (n) => n.edges.filter((e) => classes[e.class].lanes.length)
for (const n of nodes.values()) {
  const list = real(n)
  n.signal = Math.max(Math.abs(n.x), Math.abs(n.z)) <= 400 && n.x % 100 === 0 && n.z % 100 === 0
  n.reach = list.length < 2 ? 0 : n.signal ? 13 : list.length === 2 && list[0].class === list[1].class && list[0].class === 'pass' ? 0
    : Math.max(...list.map((e) => classes[e.class].half)) + 5
  n.kind = n.signal ? 'signal' : list.length > 2 ? 'junction' : list.length === 2 ? 'bend' : 'end'
}
const lanes = []
for (const e of edges) {
  const c = classes[e.class], a = byId.get(e.a), b = byId.get(e.b)
  const total = e.pts.slice(1).reduce((s, p, i) => s + Math.hypot(p.x - e.pts[i].x, p.z - e.pts[i].z), 0)
  e.length = total
  const [ra, rb] = [a.reach, b.reach].map((r) => Math.min(r, total * 0.4))
  for (const dir of [1, -1])
    c.lanes.forEach((offset, index) => {
      const pts = trim(shifted(dir > 0 ? e.pts : [...e.pts].reverse(), offset), dir > 0 ? ra : rb, dir > 0 ? rb : ra)
      lanes.push({ id: 'l' + lanes.length, edge: e.id, class: e.class, dir, index, count: c.lanes.length, from: dir > 0 ? e.a : e.b, to: dir > 0 ? e.b : e.a, offset, speed: c.speed, pts })
    })
}
const turns = []
for (const n of nodes.values()) {
  const into = lanes.filter((l) => l.to === n.id), out = lanes.filter((l) => l.from === n.id)
  // At a corner of the grid both lanes have to take the only way out.
  const corner = new Set(out.map((l) => l.edge)).size === 2
  for (const a of into) {
    const d = heading(a.pts.at(-2), a.pts.at(-1))
    for (const b of out) {
      if (a.edge === b.edge && out.some((o) => o.edge !== a.edge)) continue
      const f = heading(b.pts[0], b.pts[1])
      const cross = d.x * f.z - d.z * f.x, dot = d.x * f.x + d.z * f.z
      const turn = a.edge === b.edge ? 'uturn' : Math.abs(cross) < 0.5 && dot > 0 ? 'straight' : cross > 0 ? 'right' : 'left'
      const outside = a.index === a.count - 1, inside = a.index === 0
      if (turn === 'straight' && a.count === b.count && a.index !== b.index) continue
      if (turn === 'straight' && a.count > b.count && b.index !== Math.min(a.index, b.count - 1)) continue
      if (corner && turn !== 'uturn' && a.count === b.count && a.index !== b.index) continue
      if (!corner && turn === 'right' && !(outside && b.index === b.count - 1)) continue
      if (!corner && turn === 'left' && !(inside && b.index === 0)) continue
      if (turn === 'uturn' && !(inside && b.index === 0)) continue
      const p = a.pts.at(-1), q = b.pts[0], gap = Math.hypot(q.x - p.x, q.z - p.z)
      if (gap < 0.05) { turns.push({ from: a.id, to: b.id, turn, pts: [] }); continue }
      const k = turn === 'uturn' ? gap * 0.9 : turn === 'straight' ? gap / 3 : gap * 0.39
      const c1 = { x: p.x + d.x * k, z: p.z + d.z * k }, c2 = { x: q.x - f.x * k, z: q.z - f.z * k }
      const steps = Math.max(2, Math.ceil(gap / 2.5))
      const pts = Array.from({ length: steps + 1 }, (_, i) => {
        const t = i / steps, u = 1 - t, w = [u * u * u, 3 * u * u * t, 3 * u * t * t, t * t * t]
        return { x: w[0] * p.x + w[1] * c1.x + w[2] * c2.x + w[3] * q.x, y: p.y + (q.y - p.y) * t, z: w[0] * p.z + w[1] * c1.z + w[2] * c2.z + w[3] * q.z }
      })
      turns.push({ from: a.id, to: b.id, node: n.id, turn, pts })
    }
  }
}

// Gravel tracks outside the asphalt, thinned from the 2 m walkable field the route planner uses.
const tracks = []
{
  const open = new Set(), seen = new Set(), step = 6
  const good = (x, z) => {
    const r = Math.max(Math.abs(x), Math.abs(z))
    return r >= 408 && r <= 500 && !inPass({ x, z }) && shoreDepth(x, z) < -5 && trackDistance(x, z) < 3 && Math.min(Math.abs(Math.abs(x) - 200), Math.abs(Math.abs(z) - 200)) > 9
  }
  for (let z = -498; z <= 498; z += step) for (let x = -498; x <= 498; x += step) if (good(x, z)) open.add(x + ',' + z)
  for (const k of open) {
    if (seen.has(k)) continue
    const pts = []
    let at = k
    while (at) {
      seen.add(at)
      const [x, z] = at.split(',').map(Number)
      pts.push({ x, y: 0, z })
      at = [[1, 0], [0, 1], [1, 1], [-1, 1], [-1, 0], [0, -1], [1, -1], [-1, -1]].map(([i, j]) => x + i * step + ',' + (z + j * step)).find((q) => open.has(q) && !seen.has(q))
    }
    if (pts.length > 3) tracks.push({ id: 't' + tracks.length, pts })
  }
}

const flat = (pts) => pts.map((p) => [p.x, p.y, p.z])
save('roads.json', {
  about: 'Points are [x, y, z] on the asphalt. Lane offsets are metres to the driver’s right. See docs/data-world.md.',
  kerb,
  signals: { cycle: 20, greenNorthSouth: [0, 9], amberNorthSouth: [9, 10], greenEastWest: [10, 19], amberEastWest: [19, 20], phase: '(time + (x + z) * 0.03 + 100) % 20', stop: 13 },
  classes,
  nodes: [...nodes.values()].map((n) => ({ id: n.id, x: n.x, y: n.y, z: n.z, kind: n.kind, reach: n.reach, edges: n.edges.map((e) => e.id) })),
  edges: edges.map(({ pts, ...e }) => ({ ...e, pts: flat(pts) })),
  lanes: lanes.map(({ pts, ...l }) => ({ ...l, pts: flat(pts) })),
  turns: turns.map(({ pts, ...t }) => ({ ...t, pts: flat(pts) })),
  tram: [-1, 1].map((side) => ({ dir: side, pts: flat(line({ x: -400, z: 100 + 2 * side }, { x: 400, z: 100 + 2 * side }, 20).map((p) => ({ ...p, y: -kerb }))), stops: [-99, 99] })),
  tracks: tracks.map((t) => ({ id: t.id, pts: flat(t.pts) })),
  pass: {
    length: passLength, half: 5.8, lane: travelLane, tunnel, arch, terraces,
    knots: Array.from({ length: Math.ceil(passLength / 12) + 1 }, (_, i) => {
      const s = Math.min(passLength, i * 12), p = passAt(s)
      return { s, x: p.x, y: p.y - passDrop(s), z: p.z, yaw: p.yaw, radius: Math.round(curveRadius(s)), up: +passSpeed(s, 1, 25).toFixed(1), down: +passSpeed(s, -1, 25).toFixed(1) }
    }),
  },
}, 3)
console.log({ nodes: nodes.size, edges: edges.length, lanes: lanes.length, turns: turns.length, tracks: tracks.length })
const dead = lanes.filter((l) => !turns.some((t) => t.from === l.id))
console.log('lanes without an exit', dead.length, dead.slice(0, 5).map((l) => [l.class, l.pts.at(-1)]))
