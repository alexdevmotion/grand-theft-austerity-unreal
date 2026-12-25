import { mkdir, readFile, writeFile } from 'node:fs/promises'
import { join, resolve } from 'node:path'
import sharp from 'sharp'
import { nodeLibrary } from '../node-assets'
import { buildHuman, textureFiles, type Character } from '../../src/core/human'
import type { Material } from '../../src/core/mesh'
import { exportGLB } from '../../src/export/glb'
import { cast } from './cast'
import { kit } from './kit'

/** Sew the original's packs, scarves, badges and boot details on as extra groups. */
function sew(c: Character, role: string) {
  const m = c.mesh
  const named = { ...c, params: { ...c.params, name: role } }
  const groups = new Map<string, { m: Material; pos: number[]; nrm: number[]; uv: number[]; j: number[]; idx: number[] }>()
  for (const { geometry, color, joint, patch, removeInCar } of kit(named)) {
    const key = patch ? `patch_${patch}` : `kit${removeInCar ? 'pack' : ''}_${color.slice(1)}`
    let g = groups.get(key)
    if (!g)
      groups.set(key, (g = {
        m: { name: key, color: patch ? '#ffffff' : color, roughness: 0.8, metalness: /79756a/.test(color) ? 0.6 : 0, alpha: 'opaque', doubleSided: true },
        pos: [], nrm: [], uv: [], j: [], idx: [],
      }))
    const { position, normal, uv } = geometry.attributes
    const base = g.pos.length / 3
    for (let i = 0; i < position.count; i++) {
      g.pos.push(position.getX(i), position.getY(i), position.getZ(i))
      g.nrm.push(normal.getX(i), normal.getY(i), normal.getZ(i))
      g.uv.push(uv?.getX(i) ?? 0, uv?.getY(i) ?? 0)
      g.j.push(joint, 0, 0, 0)
    }
    const index = geometry.index?.array ?? Array.from({ length: position.count }, (_, i) => i)
    for (const i of index) g.idx.push(base + i)
  }
  const join = (a: Float32Array, b: number[]) => { const o = new Float32Array(a.length + b.length); o.set(a); o.set(b, a.length); return o }
  for (const g of groups.values()) {
    const base = m.positions.length / 3
    const n = g.pos.length / 3
    m.materials.push(g.m)
    m.groups.push({ material: m.materials.length - 1, indices: Uint32Array.from(g.idx, (i) => i + base), polySizes: new Uint8Array(), polyIndices: new Uint32Array() })
    m.positions = join(m.positions, g.pos)
    m.normals = join(m.normals, g.nrm)
    m.uvs = join(m.uvs, g.uv)
    m.weights = join(m.weights!, Array.from({ length: n * 4 }, (_, i) => Number(i % 4 === 0)))
    const joints = new Uint16Array(m.joints!.length + g.j.length)
    joints.set(m.joints!)
    joints.set(g.j, m.joints!.length)
    m.joints = joints
    if (m.morphs) m.morphs.deltas = m.morphs.deltas.map((d) => join(d, new Array(n * 3).fill(0)))
  }
}

/** The two sewn emblems and the officer's tab, drawn in the original's atlas recipe. */
async function patches() {
  const source = await readFile(join(import.meta.dirname, 'atlas.ts'), 'utf8')
  const art = source.slice(source.indexOf('const art = {') + 12, source.indexOf('const max255'))
  return new Function(`return ${art}`)() as Record<string, string>
}

const out = resolve(process.argv[2] || 'build/people')
const only = process.argv.slice(3)
await mkdir(out, { recursive: true })
await mkdir(join(out, 'textures'), { recursive: true })
const lib = await nodeLibrary()
for (const [name, body] of Object.entries(await patches()))
  await sharp(Buffer.from(`<svg xmlns="http://www.w3.org/2000/svg" width="640" height="384" viewBox="0 0 160 96">${body}</svg>`))
    .flatten({ background: '#352d3e' }).png().toFile(join(out, 'textures', `patch_${name}.png`))
for (const p of cast) {
  if (only.length && !only.includes(p.id)) continue
  const { id, kit: role, head, headColor, hem, drop, ...params } = p
  const c = await buildHuman(lib, params)
  if (drop) {
    // The finishing pass finds materials by their place, so the list closes up behind the part.
    const kept = c.mesh.groups.filter((g) => c.mesh.materials[g.material].name !== drop)
    c.mesh.materials = kept.map((g) => c.mesh.materials[g.material])
    c.mesh.groups = kept.map((g, i) => ({ ...g, material: i }))
  }
  if (role) sew(c, role)
  for (const f of textureFiles(c.mesh)) await writeFile(join(out, 'textures', f.replace(/\//g, '_')), await lib.texture(f, false))
  // Slot names carry the group index, so the finishing pass can look each one up in the JSON.
  const slots = c.mesh.materials.map((m) => m.name)
  c.mesh.materials.forEach((m, i) => (m.name = `${i}|${slots[i]}`))
  await writeFile(join(out, `${id}.raw.glb`), exportGLB(c.mesh, id, new Map(), c.rig, []))
  c.mesh.materials.forEach((m, i) => (m.name = slots[i]))
  await writeFile(join(out, `${id}.json`), JSON.stringify({
    id, name: p.name, height: c.height, head, headColor, hem,
    materials: c.mesh.groups.map((g) => ({ ...c.mesh.materials[g.material], tris: g.indices.length / 3 })),
    joints: Object.fromEntries(c.rig!.bones.map((b) => [b.name, b.head.map((v) => +v.toFixed(5))])),
  }, null, 1))
  console.log(id, c.height.toFixed(3), 'm', c.mesh.groups.map((g) => `${c.mesh.materials[g.material].name}:${g.indices.length / 3}`).join(' '))
}
