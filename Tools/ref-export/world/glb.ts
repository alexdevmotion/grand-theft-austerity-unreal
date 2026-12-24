/** Growable buffers and a small binary glTF writer: position, normal, two UV sets, colour, one primitive per material. */
export class Section {
  position = new Float32Array(1024 * 3)
  normal = new Float32Array(1024 * 3)
  uv0 = new Float32Array(1024 * 2)
  uv1 = new Float32Array(1024 * 2)
  /** Metres per texture unit, for sections whose shader draws in metres. */
  size?: Float32Array
  colour = new Uint8Array(1024 * 4)
  index = new Uint32Array(2048)
  verts = 0
  count = 0
  vertex(p: number[], n: number[], u: number, v: number, s: number, t: number, c: number[]) {
    const i = this.verts++
    if (i * 3 + 3 > this.position.length) {
      const grow = <A extends Float32Array | Uint8Array>(a: A) => { const b = new (a.constructor as any)(a.length * 2); b.set(a); return b as A }
      this.position = grow(this.position); this.normal = grow(this.normal); this.uv0 = grow(this.uv0); this.uv1 = grow(this.uv1); if (this.size) this.size = grow(this.size); this.colour = grow(this.colour)
    }
    this.position.set(p, i * 3)
    this.normal.set(n, i * 3)
    this.uv0[i * 2] = u; this.uv0[i * 2 + 1] = v
    this.uv1[i * 2] = s; this.uv1[i * 2 + 1] = t
    this.colour.set(c, i * 4)
    return i
  }
  measure(i: number, u: number, v: number) {
    this.size ??= new Float32Array((this.uv1.length))
    this.size[i * 2] = u; this.size[i * 2 + 1] = v
  }
  tri(a: number, b: number, c: number) {
    if (this.count + 3 > this.index.length) { const b = new Uint32Array(this.index.length * 2); b.set(this.index); this.index = b }
    this.index[this.count++] = a; this.index[this.count++] = b; this.index[this.count++] = c
  }
}
export type Model = Map<string, Section>

export function section(m: Model, key: string) {
  let s = m.get(key)
  if (!s) m.set(key, (s = new Section()))
  return s
}

export function glb(models: Iterable<[string, Model]>) {
  const chunks: ArrayBufferView[] = []
  let size = 0
  const bufferViews: object[] = [], accessors: object[] = [], meshes: object[] = [], nodes: object[] = []
  const materials: string[] = []
  const view = (a: Float32Array | Uint8Array | Uint32Array, componentType: number, type: string, count: number, extra = {}) => {
    bufferViews.push({ buffer: 0, byteOffset: size, byteLength: a.byteLength })
    accessors.push({ bufferView: bufferViews.length - 1, componentType, type, count, ...extra })
    chunks.push(a)
    size += a.byteLength
    return accessors.length - 1
  }
  for (const [name, model] of models) {
    const primitives: object[] = []
    for (const key of [...model.keys()].sort()) {
      const s = model.get(key)!
      if (!s.count) continue
      const p = s.position.subarray(0, s.verts * 3)
      const min = [Infinity, Infinity, Infinity], max = [-Infinity, -Infinity, -Infinity]
      for (let i = 0; i < p.length; i += 3) for (let k = 0; k < 3; k++) { min[k] = Math.min(min[k], p[i + k]); max[k] = Math.max(max[k], p[i + k]) }
      let material = materials.indexOf(key)
      if (material < 0) material = materials.push(key) - 1
      primitives.push({
        attributes: {
          POSITION: view(p, 5126, 'VEC3', s.verts, { min, max }),
          NORMAL: view(s.normal.subarray(0, s.verts * 3), 5126, 'VEC3', s.verts),
          TEXCOORD_0: view(s.uv0.subarray(0, s.verts * 2), 5126, 'VEC2', s.verts),
          TEXCOORD_1: view(s.uv1.subarray(0, s.verts * 2), 5126, 'VEC2', s.verts),
          ...(s.size ? { TEXCOORD_2: view(s.size.subarray(0, s.verts * 2), 5126, 'VEC2', s.verts) } : {}),
          COLOR_0: view(s.colour.subarray(0, s.verts * 4), 5121, 'VEC4', s.verts, { normalized: true }),
        },
        indices: view(s.index.subarray(0, s.count), 5125, 'SCALAR', s.count),
        material,
      })
    }
    if (!primitives.length) continue
    meshes.push({ name, primitives })
    nodes.push({ name, mesh: meshes.length - 1 })
  }
  const json = JSON.stringify({ asset: { version: '2.0', generator: 'austerity ref-export' }, scene: 0, scenes: [{ nodes: nodes.map((_, i) => i) }], nodes, meshes, materials: materials.map((name) => ({ name, doubleSided: true })), accessors, bufferViews, buffers: [{ byteLength: size }] })
  let text = new TextEncoder().encode(json)
  if (text.length % 4) { const t = new Uint8Array(text.length + 4 - (text.length % 4)).fill(32); t.set(text); text = t }
  const head = new Uint32Array([0x46546c67, 2, 28 + text.length + size, text.length, 0x4e4f534a])
  return new Blob([head, text, new Uint32Array([size, 0x004e4942]), ...chunks] as BlobPart[])
}
