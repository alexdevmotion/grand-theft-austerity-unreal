import * as T from 'three'
import type { Box } from '/src/world.ts'
import { Batch, propSpans } from '/src/city/batch.ts'
import { groundY } from '/src/render/carpati/grade.ts'
import { physicalSize } from './crisp.ts'
import { glb, section, type Model } from './glb.ts'
import { edge, kerb } from './ground.ts'
import type { Part } from './parts.ts'

type Send = (path: string, body: BodyInit) => Promise<unknown>
type Log = (...text: unknown[]) => unknown
/** Buildings are cut into small pieces, because Lumen describes each mesh with a handful of flat cards. Beyond the middle of the city pieces are larger, for the sake of loading. */
const cell = { solid: 32, block: 128, soft: 128 }
type Kind = keyof typeof cell
const names = ['render', 'brick', 'metal', 'light', 'ash', 'canvas', 'fabric', 'fabric', 'beacon', 'wood', 'boarding', 'vertical', 'frost', 'shingle', 'conifer', 'conifer', 'wallpaper', 'textile', 'cable', 'shopfront', 'neon', 'floodlit']
/** Nothing walks on, or bumps into, these. */
const soft = /^(cable|cascade|conifer|fabric|light|beacon|neon|glow|sign|glass)|__m$/
// The story spawns Punct termic, the barricade and the valves itself, because they change with its stage.
const skipped = /^Punct termic$|^Vana · |^Ministry barricade$|\/ contur$|^Distant street$|^Contact shadows$|^Shop light$|^Baked contacts$|^Gutter light$|^I\.T\.B\. \/ autobuz$|^Streetlight$|^Lamp|^Semafoare$|^Dîmbovi|^Dâmbovița$|^Umbr|^Foot contact$|^Reflexe$|^Abur|^Pescăruși|^Păsări|catadioptri$|contact$|^Mingi de plajă|^Plajă · alegere$|^Cupa|^Forum •|^Sticle și/
/** Fairground rides turn, so each moving part is a mesh of its own, placed by rides.json. */
const rides: Record<string, string> = { 'Roata Mare / spițe': 'ride_wheel', 'Roata Mare / nacelă': 'ride_cabin', 'Carusel / alb': 'ride_horse_1', 'Carusel / roib': 'ride_horse_2', 'Luna Park / scaune': 'ride_swing' }
/** The regions the story walks through. Same rule as `near` in build_world.py. */
const near = (x: number, z: number) => x >= -1024 && x < 1024 && z >= -512 && z < 512
const tile = (kind: Kind, x: number, z: number) => kind + '_' + Math.floor(x / cell[kind]) + '_' + Math.floor(z / cell[kind])
const slug = (s: string) => s.normalize('NFD').replace(/[\u0300-\u036f]/g, '').replace(/[^A-Za-z0-9]+/g, '_').replace(/^_|_$/g, '').toLowerCase()

class Sheet {
  alpha?: Uint8Array
  constructor(readonly name: string, readonly map: T.Texture, readonly image: HTMLCanvasElement | HTMLImageElement, readonly w: number, readonly h: number) {
    // One bit per 8 px block: does anything here show the wall behind?
    const c = document.createElement('canvas')
    c.width = Math.ceil(w / 8); c.height = Math.ceil(h / 8)
    const g = c.getContext('2d', { willReadFrequently: true })!
    g.drawImage(image, 0, 0, c.width, c.height)
    const [pw, ph] = physicalSize(c)
    const data = g.getImageData(0, 0, pw, ph).data
    let clear = false
    const alpha = new Uint8Array(c.width * c.height)
    for (let y = 0; y < c.height; y++) for (let x = 0; x < c.width; x++) {
      const a = data[(Math.floor((y * ph) / c.height) * pw + Math.floor((x * pw) / c.width)) * 4 + 3]
      alpha[y * c.width + x] = a
      if (a < 200) clear = true
    }
    if (clear) this.alpha = alpha
    this.cols = c.width; this.rows = c.height
  }
  cols: number
  rows: number
  /** Does this UV rectangle have holes? */
  masked(u0: number, v0: number, u1: number, v1: number) {
    if (!this.alpha) return false
    const c = (v: number, n: number) => Math.max(0, Math.min(n - 1, Math.floor(v * n)))
    for (let y = c(v0, this.rows); y <= c(v1, this.rows); y++) for (let x = c(u0, this.cols); x <= c(u1, this.cols); x++) if (this.alpha[y * this.cols + x] < 200) return true
    return false
  }
}

const byte = (v: number) => Math.round(255 * Math.min(1, Math.max(0, v / 2) ** (1 / 2.2)))

/** Pieces that wait in one pile until the game throws them, like the paper of the last scene. Until then every instance sits at the origin at full size. */
function piled(m: T.InstancedMesh) {
  const a = m.instanceMatrix.array
  for (let i = 0; i < m.count * 16; i++) if (a[i] !== (i % 16 % 5 ? 0 : 1)) return false
  return m.count > 1
}

export async function exportScene(parts: Part[], solids: Box[], send: Send, log: Log) {
  const chunks = new Map<string, Model>()
  const sheets = new Map<unknown, Sheet>()
  const kinds = new Map<string, string>()
  for (const b of solids) if (b.prop) kinds.set(b.prop.id, b.prop.kind)
  const props = new Map<string, Model>()
  const extent = new Map<string, number[]>()
  const crowd: Record<string, { mesh: T.InstancedMesh; name: string }> = {}
  const census: Record<string, number> = {}
  const moving: [string, Model][] = []

  function sheet(map: T.Texture | null | undefined, title: string) {
    const image = map?.image as any
    if (!image || !(image instanceof HTMLCanvasElement || image instanceof HTMLImageElement || image instanceof ImageBitmap)) return
    let s = sheets.get(image)
    if (!s) {
      const [w, h] = image instanceof HTMLCanvasElement ? physicalSize(image) : [image.width, image.height]
      const known: Record<string, string> = { '8192x8192': 'city', '4096x3072': 'capital' }
      let name = (map!.name === 'cabins' ? 'cabins' : known[w + 'x' + h]) ?? slug(title).slice(0, 40)
      const taken = new Set([...sheets.values()].map((x) => x.name))
      for (let i = 2, first = name; taken.has(name); i++) name = first + '_' + i
      sheets.set(image, (s = new Sheet(name, map!, image as any, w, h)))
    }
    return s
  }

  function add(part: string, mesh: T.Mesh, matrix: T.Matrix4, title: string, tint?: T.Color, into?: Model) {
    const geo = mesh.geometry
    const mats = [mesh.material].flat() as any[]
    const position = geo.attributes.position
    if (!position || position.count < 3) return
    const index = geo.index
    const total = index ? index.count : position.count
    const normal = geo.attributes.normal, uv = geo.attributes.uv, colour = geo.attributes.color, finish = geo.attributes.finish
    const emitted = (Batch as any).emitted.get(geo) as { paint: number[] } | undefined
    const flip = matrix.determinant() < 0
    const normalMatrix = new T.Matrix3().getNormalMatrix(matrix)
    // Which breakable each vertex belongs to.
    let owner: (string | undefined)[] | undefined
    const spans = propSpans.get(mesh) ?? (mesh.userData.spans as any)
    if (spans?.length) {
      owner = []
      for (const s of spans) if (s.motion === 'move' && kinds.has(s.id)) for (let i = s.start; i < s.start + s.count; i++) owner[i] = s.id
    }
    const world = new Float32Array(position.count * 3), normals = new Float32Array(position.count * 3)
    const v = new T.Vector3()
    for (let i = 0; i < position.count; i++) {
      v.fromBufferAttribute(position as any, i).applyMatrix4(matrix)
      world[i * 3] = v.x; world[i * 3 + 1] = v.y; world[i * 3 + 2] = v.z
      if (normal) { v.fromBufferAttribute(normal as any, i).applyMatrix3(normalMatrix).normalize(); normals[i * 3] = v.x; normals[i * 3 + 1] = v.y; normals[i * 3 + 2] = v.z }
    }
    const groups = geo.groups.length && mats.length > 1 ? geo.groups : [{ start: 0, count: total, materialIndex: 0 }]
    const ranged = geo.drawRange.count === Infinity ? total : Math.min(total, geo.drawRange.start + geo.drawRange.count)
    const remap = new Map<object, Map<number, number>>()
    const e1 = new T.Vector3(), e2 = new T.Vector3(), face = new T.Vector3()
    for (const group of groups) {
      const mat = mats[group.materialIndex ?? 0]
      if (!mat || mat.visible === false) continue
      const paint = sheet(mat.map, title)
      const texture = mat.map as T.Texture | undefined
      if (texture) texture.updateMatrix()
      const shader = mat.type === 'ShaderMaterial'
      if (mat.type === 'MeshBasicMaterial' && mat.transparent && paint && Math.max(paint.w, paint.h) <= 256) continue
      let base = ''
      if (shader) base = /Vitrin|geam/i.test(title) ? 'glass' : /Seara la bloc/.test(title) ? 'evening' : /Dincolo de dig/.test(title) ? 'backdrop' : /praguri de ap/.test(title) ? 'cascade' : mats.length > 1 ? 'casement' : ''
      if (shader && !base) continue
      const flat = !finish && !emitted
      const own = tint ?? (mat.color && (flat || mat.type === 'MeshBasicMaterial') ? mat.color : { r: 1, g: 1, b: 1 })
      const ridge = /creasta din zare|acoperiș de granit/.test(title)
      const end = Math.min(group.start + group.count, ranged)
      for (let k = group.start; k + 2 < end; k += 3) {
        const ids = [0, 1, 2].map((j) => (index ? index.getX(k + j) : k + j))
        if (flip) ids.reverse()
        const [a, b, c] = ids
        e1.set(world[b * 3] - world[a * 3], world[b * 3 + 1] - world[a * 3 + 1], world[b * 3 + 2] - world[a * 3 + 2])
        e2.set(world[c * 3] - world[a * 3], world[c * 3 + 1] - world[a * 3 + 1], world[c * 3 + 2] - world[a * 3 + 2])
        face.crossVectors(e1, e2)
        const area = face.length()
        if (!(area > 1e-7)) continue
        face.divideScalar(area)
        const surf = finish ? finish.getX(a) : emitted ? emitted.paint[(a >> 2) * 2 + 1] : -1
        // Atlas rectangle of this face.
        let su: number[] | undefined, sv: number[] | undefined
        if (uv && paint) {
          const m = texture!.matrix.elements
          su = []; sv = []
          for (const i of ids) {
            const u0 = uv.getX(i), v0 = uv.getY(i)
            const u1 = m[0] * u0 + m[3] * v0 + m[6], v1 = m[1] * u0 + m[4] * v0 + m[7]
            su.push(u1); sv.push(texture!.flipY ? 1 - v1 : v1)
          }
        }
        // Glazing of the flats: the place in the pane, then a number for the flat, whether somebody is home, whether it is a loggia.
        const pane = base === 'evening' && !!uv
        if (base === 'cascade') { su = ids.map((i) => uv.getX(i)); sv = ids.map((i) => uv.getY(i)) }
        if (pane) { su = ids.map((i) => uv.getX(i)); sv = ids.map((i) => 1 - uv.getY(i)) }
        let textured = !!su && !pane && base !== 'cascade'
        if (textured && emitted) textured = emitted.paint[(a >> 2) * 2] === 1
        else if (textured && finish) {
          // Batches made elsewhere point plain faces at the white corner of the sheet.
          const w = Math.max(...su!) - Math.min(...su!), h = Math.max(...sv!) - Math.min(...sv!)
          textured = !(Math.min(...su!) > 0.975 && Math.min(...sv!) > 0.975 && w < 0.01 && h < 0.01)
        }
        let key = ridge ? 'slope' : base
        if (!key) {
          if (surf >= 0) key = names[surf] ?? 'render'
          else if (mat.type === 'MeshBasicMaterial') key = mat.transparent ? 'glass' : textured ? 'sign' : 'glow'
          else if (mat.type === 'MeshPhongMaterial') key = 'gloss'
          else if (mat.type === 'MeshStandardMaterial') key = 'gloss'
          else key = 'render'
          if (mat.type === 'MeshBasicMaterial' && surf >= 0 && title === 'Skyline') key = 'render'
        }
        if (textured && paint) {
          const u0 = Math.min(...su!), u1 = Math.max(...su!), v0 = Math.min(...sv!), v1 = Math.max(...sv!)
          if (paint.name === 'city' && v0 < 0.7499 && key === 'render') key = 'facade'
          else if (paint.name === 'capital' && key !== 'casement') {
            const tile = Math.floor(((u0 + u1) / 2) * 8) + Math.floor(((v0 + v1) / 2) * 6) * 8
            if (tile < 10 || (tile >= 30 && tile <= 36)) key = 'casement'
            else key += '__' + paint.name + (paint.masked(u0, v0, u1, v1) ? '__m' : '')
          } else key += '__' + paint.name + ((mat.transparent || mat.alphaTest > 0) && paint.masked(u0, v0, u1, v1) ? '__m' : '')
          if (key === 'casement') key = 'casement__capital'
        }
        const mx = (world[a * 3] + world[b * 3] + world[c * 3]) / 3, my = (world[a * 3 + 1] + world[b * 3 + 1] + world[c * 3 + 1]) / 3, mz = (world[a * 3 + 2] + world[b * 3 + 2] + world[c * 3 + 2]) / 3
        const id = owner?.[a]
        let model: Model
        if (into) model = into
        else if (id) {
          model = props.get(id) ?? new Map()
          props.set(id, model)
          const x = extent.get(id) ?? [Infinity, Infinity, Infinity, -Infinity, -Infinity, -Infinity]
          extent.set(id, x)
          for (const i of ids) for (let q = 0; q < 3; q++) { x[q] = Math.min(x[q], world[i * 3 + q]); x[q + 3] = Math.max(x[q + 3], world[i * 3 + q]) }
          if (kinds.get(id) === 'tree') continue
        } else {
          const layer = ridge ? 'ridge_' + Math.floor(mx / 1024) + '_' + Math.floor(mz / 1024) : part === 'metro' ? 'metro_' + title.split('|')[1] : tile(soft.test(key) ? 'soft' : near(mx, mz) ? 'solid' : 'block', mx, mz)
          model = chunks.get(layer) ?? new Map()
          chunks.set(layer, model)
        }
        census[key] = (census[key] ?? 0) + 1
        const s = section(model, key)
        let seen = remap.get(s)
        if (!seen) remap.set(s, (seen = new Map()))
        // Metres along the wall and down it, or across the floor.
        const level = Math.abs(face.y) > 0.6
        const smooth = !finish && !emitted
        let tx = 0, tz = 0
        if (!level) {
          if (smooth) { if (Math.abs(face.x) > Math.abs(face.z)) tz = face.x > 0 ? -1 : 1; else tx = face.z > 0 ? 1 : -1 }
          else { const l = Math.hypot(face.x, face.z); tx = face.z / l; tz = -face.x / l }
        }
        // Metres per atlas unit along and down the wall. Windows are cut in metres.
        let mu = 0, mv = 0
        if (/^(facade|shopfront|casement|evening)/.test(key) && su && !level) {
          const s3 = ids.map((i) => world[i * 3] * tx + world[i * 3 + 2] * tz), t3 = ids.map((i) => -world[i * 3 + 1])
          const du1 = su[1] - su[0], dv1 = sv![1] - sv![0], du2 = su[2] - su[0], dv2 = sv![2] - sv![0], det = du1 * dv2 - du2 * dv1
          if (Math.abs(det) > 1e-12) {
            mu = ((s3[1] - s3[0]) * dv2 - (s3[2] - s3[0]) * dv1) / det
            mv = ((t3[2] - t3[0]) * du1 - (t3[1] - t3[0]) * du2) / det
          }
        }
        const out: number[] = []
        for (let j = 0; j < 3; j++) {
          const i = ids[j]
          // Faces of a box never share a vertex, so the vertex alone is enough unless the mesh is smooth.
          const tag = smooth ? i * 8 + (level ? 0 : tx > 0 ? 1 : tx < 0 ? 2 : tz > 0 ? 3 : 4) : i
          let n = seen.get(tag)
          if (n === undefined) {
            const x = world[i * 3], z = world[i * 3 + 2]
            let y = world[i * 3 + 1]
            // Whatever stood on the flat street now stands on asphalt a kerb lower.
            if (part !== 'metro' && !into && y > -0.03 && y < 0.07 && edge(x, z) < 0) y -= kerb
            const nx = normal ? normals[i * 3] : face.x, ny = normal ? normals[i * 3 + 1] : face.y, nz = normal ? normals[i * 3 + 2] : face.z
            const cr = colour && mat.vertexColors !== false ? colour.getX(i) : 1, cg = colour && mat.vertexColors !== false ? colour.getY(i) : 1, cb = colour && mat.vertexColors !== false ? colour.getZ(i) : 1
            n = s.vertex([x, y, z], [nx, ny, nz], level ? x : x * tx + z * tz, level ? z : -y, ridge ? 60 : su ? su[j] : 0, ridge ? -32 : sv ? sv[j] : 0, pane ? [Math.round(cr) & 255, cg > 0.5 ? 255 : 0, cb > 0.5 ? 255 : 0, 255] : [byte(cr * own.r), byte(cg * own.g), byte(cb * own.b), 255])
            if (mu) s.measure(n, mu, mv)
            seen.set(tag, n)
          }
          out.push(n)
        }
        s.tri(out[0], out[1], out[2])
      }
    }
  }

  for (const { name, scene } of parts) {
    if (name === 'lamps') continue
    scene.updateMatrixWorld(true)
    const walk = (o: T.Object3D, station: string) => {
      if (skipped.test(o.name) || o.name === 'Scene' || (o as any).isSkinnedMesh) return
      // Far things in the mountains are only switched off until the player comes near.
      if (!o.visible && name !== 'metro' && name !== 'range' && name !== 'cabins') return
      const seal = o.getWorldPosition(new T.Vector3())
      if (!o.name && Math.hypot(seal.x + 284.32, seal.y - 2.26, seal.z - 226) < 0.05) return
      if (name === 'metro' && o.parent?.name === 'Metrou / stație') station = String(o.parent.children.indexOf(o))
      const m = o as T.InstancedMesh
      const title = o.name || o.parent?.name || name
      const ride = m.isMesh && rides[o.name]
      if (ride) {
        const model: Model = new Map()
        moving.push([ride, model])
        // The wheel sets its cabins every frame, so there is no place to copy. The horses stand still on a floor that turns.
        for (let i = 0; i < (m.isInstancedMesh && ride !== 'ride_cabin' ? m.count : 1); i++) {
          const k = new T.Matrix4()
          if (m.isInstancedMesh && ride !== 'ride_cabin') m.getMatrixAt(i, k)
          add(name, m, k, title, undefined, model)
        }
      } else if (m.isMesh) {
        if (m.isInstancedMesh) {
          if (name === 'range') crowd[title + '|' + m.id] = { mesh: m, name: title }
          else if (!piled(m)) for (let i = 0; i < m.count; i++) {
            const k = new T.Matrix4(), c = m.instanceColor ? new T.Color() : undefined
            m.getMatrixAt(i, k)
            if (c) m.getColorAt(i, c)
            add(name, m, k.premultiply(m.matrixWorld), title, c)
          }
        } else if (name !== 'range' || m.geometry.attributes.finish || /creasta|granit|praguri de ap/.test(title)) add(name, m, m.matrixWorld, name === 'metro' ? title + '|' + station : title)
      }
      for (const c of o.children) walk(c, station)
    }
    walk(scene, '')
    await log(name + ': ' + chunks.size + ' chunks, ' + props.size + ' props')
  }

  await shelter(chunks, props, send, log)
  let bytes = 0
  const regions = new Map<string, [string, Model][]>()
  for (const [name, model] of chunks) {
    const [kind, x, z] = [name.split('_')[0] as Kind, ...name.split('_').slice(1).map(Number)]
    const span = 512 / (cell[kind] ?? 128)
    const region = name.startsWith('metro') ? 'metro' : name.startsWith('ridge') ? 'mountain_ridge' : 'city_' + Math.floor(x / span) + '_' + Math.floor(z / span)
    regions.set(region, [...(regions.get(region) ?? []), [name, model]])
  }
  for (const [name, models] of regions) {
    const blob = glb(models)
    bytes += blob.size
    await send('SourceArt/World/regions/' + name + '.glb', blob)
  }
  await log(chunks.size + ' models in ' + regions.size + ' regions, ' + Math.round(bytes / 1e6) + ' MB')
  await send('SourceArt/World/rides.glb', glb(moving))
  await log(moving.length + ' moving parts of rides')
  await exportProps(props, extent, kinds, solids, crowd, send, log)
  for (const s of sheets.values()) {
    const type = s.alpha ? 'image/png' : 'image/jpeg'
    let source = s.image as HTMLCanvasElement
    if (!(s.image instanceof HTMLCanvasElement)) {
      source = document.createElement('canvas')
      ;[source.width, source.height] = [s.image.width, s.image.height]
      source.getContext('2d')!.drawImage(s.image, 0, 0)
    }
    const blob = await new Promise<Blob>((r, x) => source.toBlob((b) => (b ? r(b) : x(new Error('No image for ' + s.name))), type, 0.95))
    await send('SourceArt/World/sheets/' + s.name + (s.alpha ? '.png' : '.jpg'), blob)
    await log('  ' + s.name + ' ' + s.w + '×' + s.h + (s.alpha ? ' with holes' : '') + ', ' + Math.round(blob.size / 1e5) / 10 + ' MB')
  }
  await send('Saved/export/census.json', JSON.stringify({ census, sheets: [...sheets.values()].map((s) => [s.name, s.w, s.h, !!s.alpha]) }, null, 1))
}

/** Rain does not reach under a roof. Rasterise the highest surface over every half metre, then mark each vertex below it. */
async function shelter(chunks: Map<string, Model>, props: Map<string, Model>, send: Send, log: Log) {
  const side = 256, half = 0.5, tiles = new Map<number, Float32Array>()
  const key = (i: number, j: number) => (i + 512) * 1024 + j + 512
  const raise = (gx: number, gz: number, y: number) => {
    const i = Math.floor(gx / side), j = Math.floor(gz / side), k = key(i, j)
    let t = tiles.get(k)
    if (!t) tiles.set(k, (t = new Float32Array(side * side).fill(-1000)))
    const c = gx - i * side + (gz - j * side) * side
    if (y > t[c]) t[c] = y
  }
  const top = (x: number, z: number) => {
    const gx = Math.floor(x / half), gz = Math.floor(z / half), i = Math.floor(gx / side), j = Math.floor(gz / side)
    return tiles.get(key(i, j))?.[gx - i * side + (gz - j * side) * side] ?? -1000
  }
  for (const [name, model] of chunks) {
    if (!/^(solid|block)/.test(name)) continue
    for (const s of model.values()) for (let t = 0; t < s.count; t += 3) {
      const [a, b, c] = [s.index[t] * 3, s.index[t + 1] * 3, s.index[t + 2] * 3], p = s.position
      if (Math.abs(s.normal[a + 1]) < 0.35) continue
      const minx = Math.min(p[a], p[b], p[c]), maxx = Math.max(p[a], p[b], p[c]), minz = Math.min(p[a + 2], p[b + 2], p[c + 2]), maxz = Math.max(p[a + 2], p[b + 2], p[c + 2])
      if ((maxx - minx) * (maxz - minz) < 0.35 || Math.max(p[a + 1], p[b + 1], p[c + 1]) < 1.9) continue
      const d = (p[b + 2] - p[c + 2]) * (p[a] - p[c]) + (p[c] - p[b]) * (p[a + 2] - p[c + 2])
      if (Math.abs(d) < 1e-6) continue
      for (let gz = Math.floor(minz / half); gz <= maxz / half; gz++) for (let gx = Math.floor(minx / half); gx <= maxx / half; gx++) {
        const x = (gx + 0.5) * half, z = (gz + 0.5) * half
        const u = ((p[b + 2] - p[c + 2]) * (x - p[c]) + (p[c] - p[b]) * (z - p[c + 2])) / d, v = ((p[c + 2] - p[a + 2]) * (x - p[c]) + (p[a] - p[c]) * (z - p[c + 2])) / d
        if (u < 0 || v < 0 || u + v > 1) continue
        raise(gx, gz, u * p[a + 1] + v * p[b + 1] + (1 - u - v) * p[c + 1])
      }
    }
  }
  let dry = 0, all = 0
  for (const [name, model] of chunks) {
    if (name.startsWith('ridge')) continue
    for (const s of model.values()) for (let i = 0; i < s.verts; i++) {
      // Look from half a metre in front of a wall, or the wall's own roof would count.
      const x = s.position[i * 3] + s.normal[i * 3] * 0.8, z = s.position[i * 3 + 2] + s.normal[i * 3 + 2] * 0.8
      const under = name.startsWith('metro') || top(x, z) > s.position[i * 3 + 1] + 0.6
      if (under) { s.colour[i * 4 + 3] = 0; dry++ }
      all++
    }
  }
  const index: number[] = [], data = new Float32Array(tiles.size * side * side)
  let n = 0
  for (const [k, t] of tiles) { index.push(k); data.set(t, n++ * side * side) }
  await send('Saved/export/cover.json', JSON.stringify({ side, half, tiles: index }))
  await send('Saved/export/cover.bin', data)
  await log(Math.round((100 * dry) / all) + '% of vertices are under a roof, ' + tiles.size + ' cover tiles')
}

/** Street furniture repeats. Turn each piece to a common pose, keep one copy of each shape and a list of places. */
async function exportProps(props: Map<string, Model>, extent: Map<string, number[]>, kinds: Map<string, string>, solids: Box[], crowd: Record<string, { mesh: T.InstancedMesh; name: string }>, send: Send, log: Log) {
  const first = new Map<string, Box>()
  const boxes = new Map<string, Box[]>()
  for (const b of solids) if (b.prop) {
    if (!first.has(b.prop.id)) first.set(b.prop.id, b)
    boxes.set(b.prop.id, [...(boxes.get(b.prop.id) ?? []), b])
  }
  /** The original's own collision, as the UBX boxes Unreal looks for. */
  function hulls(name: string, id: string, px: number, pz: number, ground: number, yaw: number): [string, Model][] {
    return boxes.get(id)!.filter((b) => b.height !== undefined).map((b, i) => {
      const m: Model = new Map(), g = section(m, 'collision')
      const c = Math.cos(yaw), s = Math.sin(yaw), cb = Math.cos(b.yaw ?? 0), sb = Math.sin(b.yaw ?? 0)
      const at = (u: number, y: number, w: number) => {
        const X = b.x + cb * u + sb * w - px, Z = b.z - sb * u + cb * w - pz
        return [c * X - s * Z, y, s * X + c * Z]
      }
      const y0 = groundY(b) + (b.lift ?? 0) - ground, y1 = y0 + b.height!
      const ids = [[-1, -1], [1, -1], [1, 1], [-1, 1]].flatMap(([u, w]) => [y0, y1].map((y) => g.vertex(at((u * b.w) / 2, y, (w * b.d) / 2), [0, 1, 0], 0, 0, 0, 0, [255, 255, 255, 255])))
      for (let k = 0; k < 4; k++) { const a = ids[k * 2], d = ids[k * 2 + 1], e = ids[((k + 1) % 4) * 2], f = ids[((k + 1) % 4) * 2 + 1]; g.tri(a, d, f); g.tri(a, f, e) }
      g.tri(ids[1], ids[5], ids[3]); g.tri(ids[1], ids[7], ids[5]); g.tri(ids[0], ids[2], ids[4]); g.tri(ids[0], ids[4], ids[6])
      return ['UCX_' + name + '_' + String(i + 1).padStart(2, '0'), m]
    })
  }
  const collision: [string, Model][] = []
  const shapes = new Map<string, { name: string; model: Model; places: unknown[] }>()
  const trees: unknown[] = []
  const count: Record<string, number> = {}
  const n = (v: number, p = 3) => +v.toFixed(p)
  for (const [id, model] of props) {
    const b = first.get(id)!, kind = kinds.get(id)!, x = extent.get(id)!
    const ground = groundY(b)
    if (kind === 'tree') {
      trees.push([id, n(b.x), n(ground), n(b.z), n(x[4] - ground, 2), n(Math.max(x[3] - x[0], x[5] - x[2]), 2)])
      continue
    }
    const drop = ground === 0 && edge(b.x, b.z) < 0 ? kerb : 0
    const keys = [...model.keys()].sort()
    const s0 = model.get(keys[0])!
    // The first edge that lies flat fixes the heading.
    let yaw = 0
    for (let i = 0; i + 1 < Math.min(s0.verts, 40); i++) {
      const dx = s0.position[i * 3 + 3] - s0.position[i * 3], dy = s0.position[i * 3 + 4] - s0.position[i * 3 + 1], dz = s0.position[i * 3 + 5] - s0.position[i * 3 + 2]
      if (Math.abs(dy) < 0.002 && Math.hypot(dx, dz) > 0.02) { yaw = Math.atan2(-dz, dx); break }
    }
    const c = Math.cos(yaw), s = Math.sin(yaw)
    // A stand-in pivot that does not depend on which collision box came first.
    let px = 0, pz = 0
    for (let i = 0; i < s0.verts; i++) { px += s0.position[i * 3]; pz += s0.position[i * 3 + 2] }
    px /= s0.verts; pz /= s0.verts
    let hash = kind
    for (const key of keys) {
      const g = model.get(key)!
      let h = 2166136261, q = 5381
      const mix = (v: number) => { h = Math.imul(h ^ v, 16777619); q = (Math.imul(q, 33) + v) | 0 }
      for (let i = 0; i < g.verts; i++) {
        const X = g.position[i * 3] - px, Y = g.position[i * 3 + 1] - ground, Z = g.position[i * 3 + 2] - pz
        const lx = c * X - s * Z, lz = s * X + c * Z
        g.position[i * 3] = lx; g.position[i * 3 + 1] = Y; g.position[i * 3 + 2] = lz
        const a = g.normal[i * 3], d = g.normal[i * 3 + 2]
        g.normal[i * 3] = c * a - s * d; g.normal[i * 3 + 2] = s * a + c * d
        const level = Math.abs(g.normal[i * 3 + 1]) > 0.6
        g.uv0[i * 2] = level ? lx : Math.abs(g.normal[i * 3]) > Math.abs(g.normal[i * 3 + 2]) ? lz : lx
        g.uv0[i * 2 + 1] = level ? lz : -Y
        for (const w of [lx, Y, lz]) mix(Math.round(w * 40))
        for (let k = 0; k < 3; k++) mix(g.colour[i * 4 + k] >> 4)
        mix(Math.round(g.uv1[i * 2] * 512)); mix(Math.round(g.uv1[i * 2 + 1] * 512))
      }
      hash += key + g.verts + h + q
    }
    let shape = shapes.get(hash)
    if (!shape) {
      count[kind] = (count[kind] ?? 0) + 1
      shapes.set(hash, (shape = { name: 'prop_' + kind + '_' + count[kind], model, places: [] }))
      collision.push(...hulls(shape.name, id, px, pz, ground, yaw))
    }
    shape.places.push([id, n(px), n(ground - drop), n(pz), n(yaw, 4)])
  }
  await send('SourceArt/World/props.glb', glb([...[...shapes.values()].map((s) => [s.name, s.model] as [string, Model]), ...collision]))
  const rows = [...shapes.values()].map((s) => JSON.stringify(s.name) + ': [\n' + s.places.map((p) => '  ' + JSON.stringify(p)).join(',\n') + ']')
  await send('Data/world/placements.json', '{"space": "ref-m-yup-negz", "about": "Where each prop mesh stands: [prop id, x, y, z, yaw]. Trees: [prop id, x, y, z, height, spread].",\n"props": {\n' + rows.join(',\n') + '},\n"trees": [\n' + trees.map((t) => ' ' + JSON.stringify(t)).join(',\n') + ']}\n')
  await log(props.size + ' props in ' + shapes.size + ' shapes ' + JSON.stringify(count) + ', ' + trees.length + ' trees')
  // The forest, scree and meadows of the mountains, as places for meshes grown in kit.mjs.
  const species: [RegExp, string][] = [[/molid/, 'spruce'], [/Jnepeni/, 'dwarf'], [/Grohotiș|Depuneri|praguri$|șist|pietriș/, 'rock'], [/Pajiște|Flori/, 'tuft']]
  const scatter: Record<string, string[]> = {}
  for (const { mesh, name } of Object.values(crowd)) {
    const kind = species.find(([r]) => r.test(name))?.[1]
    if (!kind) { await log('nothing grows as', name); continue }
    const box = new T.Box3().setFromBufferAttribute(mesh.geometry.attributes.position as T.BufferAttribute), size = box.getSize(new T.Vector3())
    const m = new T.Matrix4(), at = new T.Vector3(), turn = new T.Quaternion(), scale = new T.Vector3(), e = new T.Euler()
    for (let i = 0; i < mesh.count; i++) {
      mesh.getMatrixAt(i, m)
      m.premultiply(mesh.matrixWorld).decompose(at, turn, scale)
      e.setFromQuaternion(turn, 'YXZ')
      ;(scatter[kind] ??= []).push(JSON.stringify([n(at.x, 2), n(at.y + box.min.y * scale.y, 2), n(at.z, 2), n(e.y, 2), n(size.x * scale.x, 2), n(size.y * scale.y, 2), n(size.z * scale.z, 2)]))
    }
  }
  await send('Data/world/scatter.json', '{"space": "ref-m-yup-negz", "about": "What grows and lies in the mountains: [x, y, z, yaw, width, height, depth] in metres."' + Object.entries(scatter).map(([k, rows]) => ',\n"' + k + '": [\n' + rows.join(',\n') + ']').join('') + '}\n')
  await log(Object.entries(scatter).map(([k, r]) => r.length + ' ' + k).join(', '))
}
