import './crisp.ts'
import * as T from 'three'
import { build } from './parts.ts'

const send = (path: string, body: BodyInit) => fetch('/__write?path=' + encodeURIComponent(path), { method: 'POST', body })
export const log = (...text: unknown[]) => fetch('/__log', { method: 'POST', body: text.map((t) => (typeof t === 'string' ? t : JSON.stringify(t))).join(' ') })
const mode = new URL(location.href).searchParams.get('mode')

async function inventory() {
  const world = await build(log)
  const rows: unknown[] = []
  for (const { name, scene } of world.parts) {
    scene.updateMatrixWorld(true)
    scene.traverse((o) => {
      if (!(o as T.Mesh).isMesh && !(o as T.Points).isPoints && !(o as T.Line).isLine && !(o as T.Sprite).isSprite) return
      const m = o as T.Mesh
      const mats = [m.material].flat() as any[]
      const image = mats[0].map?.image
      m.geometry.computeBoundingBox()
      const box = m.geometry.boundingBox!.clone().applyMatrix4(m.matrixWorld)
      let hidden = false
      const path: string[] = []
      for (let p: T.Object3D | null = o; p; p = p.parent) { if (!p.visible) hidden = true; if (p.name) path.unshift(p.name) }
      rows.push({ part: name, path: path.join(' > '), type: o.type, verts: m.geometry.attributes.position?.count, count: (o as any).count, mat: mats.map((x) => x.type + (x.transparent ? '+a' : '')).join(), map: image ? (image.currentSrc || image.src || 'canvas ') + ' ' + image.width + 'x' + image.height : '', finish: !!m.geometry.attributes.finish, hidden, box: [...box.min.toArray(), ...box.max.toArray()].map((v) => +v.toFixed(1)) })
    })
  }
  await send('Saved/export/inventory.json', '[\n' + rows.map((r) => JSON.stringify(r)).join(',\n') + '\n]')
  await log(rows.length + ' meshes')
}

try {
  if (mode === 'inventory') await inventory()
  else await (await import('./export.ts')).run(mode!, send, log)
  await fetch('/__done')
} catch (e) {
  await log(String((e as Error).stack))
  await fetch('/__done?error=' + encodeURIComponent(String(e)))
}
