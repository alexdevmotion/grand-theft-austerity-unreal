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
export const cell = 128
const names = ['render', 'brick', 'metal', 'light', 'ash', 'canvas', 'fabric', 'fabric', 'beacon', 'wood', 'boarding', 'vertical', 'frost', 'shingle', 'conifer', 'conifer', 'wallpaper', 'textile', 'cable', 'shopfront', 'neon', 'floodlit']
/** Nothing walks on, or bumps into, these. */
const soft = /^(cable|conifer|fabric|light|beacon|neon|glow|sign|glass)|__m$/
// The story spawns the last three itself, because they change with its stage.
const skipped = /^Punct termic$|^Ministry barricade$|\/ contur$|^Distant street$|^Contact shadows$|^Shop light$|^Baked contacts$|^Gutter light$|^I\.T\.B\. \/ autobuz$|^Streetlight$|^Lamp|^Semafoare$|^Dîmbovi|^Dâmbovița$|^Umbr|^Foot contact$|^Reflexe$|^Abur|^Pescăruși|^Păsări|catadioptri$|contact$|creasta din zare|^Mingi de plajă|^Plajă · alegere$|^Cupa|^Forum •|^Sticle și/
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

export async function exportScene(parts: Part[], solids: Box[], send: Send, log: Log) {
  const chunks = new Map<string, Model>()
  const sheets = new Map<unknown, Sheet>()
  const kinds = new Map<string, string>()
  for (const b of solids) if (b.prop) kinds.set(b.prop.id, b.prop.kind)
  const props = new Map<string, Model>()
  const extent = new Map<string, number[]>()
  const crowd: Record<string, { mesh: T.InstancedMesh; name: string }> = {}
  const census: Record<string, number> = {}

  function sheet(map: T.Texture | null | undefined, title: string) {
    const image = map?.image as any
    if (!image || !(image instanceof HTMLCanvasElement || image instanceof HTMLImageElement || image instanceof ImageBitmap)) return
    let s = sheets.get(image)
    if (!s) {
      const [w, h] = image instanceof HTMLCanvasElement ? physicalSize(image) : [image.width, image.height]
      const known: Record<string, string> = { '8192x8192': 'city', '4096x3072': 'capital' }
      let name = known[w + 'x' + h] ?? slug(title).slice(0, 40)
      const taken = new Set([...sheets.values()].map((x) => x.name))
      for (let i = 2, first = name; taken.has(name); i++) name = first + '_' + i
      sheets.set(image, (s = new Sheet(name, map!, image as any, w, h)))
    }
    return s
  }

  function add(part: string, mesh: T.Mesh, matrix: T.Matrix4, title: string) {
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
      if (shader) base = /Vitrin|geam/i.test(title) ? 'glass' : /Seara la bloc/.test(title) ? 'evening' : /Dincolo de dig/.test(title) ? 'backdrop' : mats.length > 1 ? 'casement' : ''
      if (shader && !base) continue
      const flat = !finish && !emitted
      const own = mat.color && (flat || mat.type === 'MeshBasicMaterial') ? mat.color : { r: 1, g: 1, b: 1 }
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
        let textured = !!su
        if (textured && emitted) textured = emitted.paint[(a >> 2) * 2] === 1
        else if (textured && finish) {
          // Batches made elsewhere point plain faces at the white corner of the sheet.
          const w = Math.max(...su!) - Math.min(...su!), h = Math.max(...sv!) - Math.min(...sv!)
          textured = !(Math.min(...su!) > 0.975 && Math.min(...sv!) > 0.975 && w < 0.01 && h < 0.01)
        }
        let key = base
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
        if (id) {
          model = props.get(id) ?? new Map()
          props.set(id, model)
          const x = extent.get(id) ?? [Infinity, Infinity, Infinity, -Infinity, -Infinity, -Infinity]
          extent.set(id, x)
          for (const i of ids) for (let q = 0; q < 3; q++) { x[q] = Math.min(x[q], world[i * 3 + q]); x[q + 3] = Math.max(x[q + 3], world[i * 3 + q]) }
          if (kinds.get(id) === 'tree') continue
        } else {
          const layer = part === 'metro' ? 'metro_' + title.split('|')[1] : (soft.test(key) ? 'soft' : 'solid') + '_' + Math.floor(mx / cell) + '_' + Math.floor(mz / cell)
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
            if (part !== 'metro' && y > -0.03 && y < 0.07 && edge(x, z) < 0) y -= kerb
            const nx = normal ? normals[i * 3] : face.x, ny = normal ? normals[i * 3 + 1] : face.y, nz = normal ? normals[i * 3 + 2] : face.z
            const cr = colour && mat.vertexColors !== false ? colour.getX(i) : 1, cg = colour && mat.vertexColors !== false ? colour.getY(i) : 1, cb = colour && mat.vertexColors !== false ? colour.getZ(i) : 1
            n = s.vertex([x, y, z], [nx, ny, nz], level ? x : x * tx + z * tz, level ? z : -y, su ? su[j] : 0, sv ? sv[j] : 0, [byte(cr * own.r), byte(cg * own.g), byte(cb * own.b), 255])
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
      if (!o.visible && name !== 'metro') return
      const seal = o.getWorldPosition(new T.Vector3())
      if (!o.name && Math.hypot(seal.x + 284.32, seal.y - 2.26, seal.z - 226) < 0.05) return
      if (name === 'metro' && o.parent?.name === 'Metrou / stație') station = String(o.parent.children.indexOf(o))
      const m = o as T.InstancedMesh
      const title = o.name || o.parent?.name || name
      if (m.isMesh) {
        if (m.isInstancedMesh) {
          if (m.count > 12 && name !== 'metro') crowd[name + '|' + title + '|' + m.id] = { mesh: m, name: title }
          else for (let i = 0; i < m.count; i++) { const k = new T.Matrix4(); m.getMatrixAt(i, k); add(name, m, k.premultiply(m.matrixWorld), title) }
        } else if (name !== 'range' || (m.geometry.attributes.finish as any)) add(name, m, m.matrixWorld, name === 'metro' ? title + '|' + station : title)
      }
      for (const c of o.children) walk(c, station)
    }
    walk(scene, '')
    await log(name + ': ' + chunks.size + ' chunks, ' + props.size + ' props')
  }

  let bytes = 0
  const regions = new Map<string, [string, Model][]>()
  for (const [name, model] of chunks) {
    const [, x, z] = name.split('_').map(Number)
    const region = name.startsWith('metro') ? 'metro' : 'city_' + Math.floor(x / 4) + '_' + Math.floor(z / 4)
    regions.set(region, [...(regions.get(region) ?? []), [name, model]])
  }
  for (const [name, models] of regions) {
    const blob = glb(models)
    bytes += blob.size
    await send('SourceArt/World/regions/' + name + '.glb', blob)
  }
  await log(chunks.size + ' models in ' + regions.size + ' regions, ' + Math.round(bytes / 1e6) + ' MB')
  await exportProps(props, extent, kinds, solids, crowd, send, log)
  for (const s of sheets.values()) {
    if (s.image instanceof HTMLImageElement) continue
    const type = s.alpha ? 'image/png' : 'image/jpeg'
    const source = s.image as HTMLCanvasElement
    const blob = await new Promise<Blob>((r, x) => source.toBlob((b) => (b ? r(b) : x(new Error('No image for ' + s.name))), type, 0.95))
    await send('SourceArt/World/sheets/' + s.name + (s.alpha ? '.png' : '.jpg'), blob)
    await log('  ' + s.name + ' ' + s.w + '×' + s.h + (s.alpha ? ' with holes' : '') + ', ' + Math.round(blob.size / 1e5) / 10 + ' MB')
  }
  await send('Saved/export/census.json', JSON.stringify({ census, sheets: [...sheets.values()].map((s) => [s.name, s.w, s.h, !!s.alpha]) }, null, 1))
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
  await send('Saved/export/crowd.json', JSON.stringify(Object.entries(crowd).map(([k, v]) => [k, v.mesh.count, v.mesh.geometry.attributes.position.count]), null, 1))
}
