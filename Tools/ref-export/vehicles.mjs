// Export the original's procedural fleet at production resolution.
//
//   npm install --prefix Local/vehicles-node @napi-rs/canvas
//   node Tools/ref-export/vehicles.mjs [style ...|cruiser|van|patrolvan|prize]
//
// Writes Local/vehicles/ref/<slug>.{json,bin} plus the printed atlases. All
// coordinates stay in the original's space: metres, +Y up, -Z forward.
import './vehicles-hooks.mjs'
import { mkdirSync, writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { resolve } from 'node:path'
import { pathToFileURL } from 'node:url'
import { install as installCanvas } from './vehicles-canvas.mjs'
import { install } from './vehicles-tools.mjs'

const reference = process.env.GTA_REFERENCE ?? resolve(homedir(), 'pers/toolchains/gta-reference')
const out = resolve(import.meta.dirname, '../../Local/vehicles/ref')
mkdirSync(out, { recursive: true })
const font = (w) => [resolve(reference, `node_modules/@fontsource/barlow-condensed/files/barlow-condensed-latin-ext-${w}-normal.woff2`), 'Barlow Condensed']
installCanvas(4, [font(700), font(900)])

const load = (path) => import(pathToFileURL(resolve(reference, 'src', path)).href)
const { Forms } = await load('models/forms.ts')
const { Coach } = await load('models/vehicles/fabrication.ts')
const { Markings } = await load('models/vehicles/markings.ts')
const T = await import(pathToFileURL(resolve(reference, 'node_modules/three/build/three.module.js')).href)
install(T, Forms, Coach, Markings)
const fleet = await load('fleet.ts')
const plates = await load('plates.ts')
const { makeCar, makeCruiser, makePatrolVan, makePrizeCar } = await load('models/vehicles.ts')
const { profile } = await load('models/vehicles/profiles.ts')
const { classicBody } = await load('models/vehicles/classics.ts')
const { layout } = await load('models/vehicles/truck-frame.ts')
const aro = await load('models/vehicles/aro-kit.ts')
const { cabinEye, rearGlass } = await load('models/vehicles/cockpit.ts')
const { dialScale, tachScale, dialAngle } = await load('models/vehicles/instruments.ts')
const service = await load('models/vehicles/service.ts')

export const slugs = [
  'dacia1300-scarab', 'dacia-break', 'oltcit-club', 'dacia-nova', 'daewoo-cielo', 'dacia-liberta', 'dacia-papuc',
  'daewoo-tico', 'dacia1300', 'dac-26280', 'roman-8135', 'dacia500-lastun', 'trabant601', 'dacia-logan', 'gaz24-volga',
  'aro244', 'dacia1410-sport', 'lada2105-vfts', 'renault5-turbo', 'mercedes-500e', 'bmw-m3-e30', 'porsche-930',
  'dacia1100', 'dacia-d6-estafette', 'aro10', 'fiat126p', 'wartburg353-tourist', 'moskvich412', 'skoda120l',
  'dacia1310-tx', 'dacia1310-acr',
]
const jobs = [
  ...slugs.map((slug, style) => ({ slug, style, make: () => makeCar('dacia', style) })),
  { slug: 'militia-cruiser', style: 8, edition: 'cruiser', make: () => makeCruiser(true) },
  { slug: 'militia-van', style: fleet.vanStyle, edition: 'patrol', make: () => makePatrolVan() },
  { slug: 'dacia1300-prize', style: 8, edition: 'prize', make: () => makePrizeCar() },
]
const wanted = process.argv.slice(2)
const chosen = wanted.length ? jobs.filter((j) => wanted.includes(j.slug) || wanted.includes(String(j.style)) && !j.edition) : jobs

const sheets = new Map()
function sheet(map) {
  if (!map?.image?.real) return null
  if (!sheets.has(map)) {
    const name = `atlas-${sheets.size}.png`
    writeFileSync(resolve(out, chosen.length === jobs.length ? name : `${chosen[0].slug}-${name}`), map.image.real.toBuffer('image/png'))
    sheets.set(map, chosen.length === jobs.length ? name : `${chosen[0].slug}-${name}`)
  }
  return sheets.get(map)
}

const plain = (o) => JSON.parse(JSON.stringify(o, (_k, v) => (typeof v === 'function' ? undefined : v)))

for (const job of chosen) {
  const car = job.make()
  const size = fleet.vehicleFor({ style: job.style })
  try {
    car.animate(0, 0, 0, false, undefined, false, 0)
    car.cockpit?.(true, 0, 0, 0, 0)
  } catch (error) {
    console.warn(job.slug, 'cockpit', error.message)
  }
  car.body?.position.set(0, 0, 0)
  car.body?.rotation.set(0, 0, 0)
  car.root.updateMatrixWorld(true)
  const chunks = []
  let offset = 0
  const put = (array) => {
    const at = offset
    const b = Buffer.from(array.buffer, array.byteOffset, array.byteLength)
    chunks.push(b)
    offset += b.length
    return at
  }
  const parts = []
  car.root.traverse((m) => {
    if (!m.isMesh || !m.geometry.attributes.position.count) return
    const g = m.geometry
    const chain = []
    for (let q = m.parent; q && q !== car.root; q = q.parent) chain.push([q.name || '-', q.position.toArray().map((v) => +v.toFixed(5))])
    const entry = {
      name: m.name || '-',
      chain,
      material: m.material.type,
      position: m.position.toArray(),
      rotation: [m.rotation.x, m.rotation.y, m.rotation.z, m.rotation.order],
      scale: m.scale.toArray(),
      matrix: m.matrixWorld.toArray(),
      prims: [],
    }
    const pos = g.attributes.position.array
    if (g.userData.prims) {
      for (const { prim, v, count } of g.userData.prims) {
        const { pos: _p, uv, idx, tint, color, ...meta } = prim
        entry.prims.push({
          ...meta,
          color,
          points: undefined,
          count,
          p: put(new Float32Array(pos.subarray(v * 3, (v + count) * 3))),
          t: put(new Float32Array(uv)),
          k: put(new Float32Array(tint)),
          i: put(new Uint32Array(idx)),
          indices: idx.length,
        })
      }
    } else if (g.attributes.uv && g.index) {
      entry.sheet = sheet(m.material.map)
      entry.prints = g.userData.prints
      entry.count = g.attributes.position.count
      entry.indices = g.index.count
      entry.p = put(new Float32Array(pos))
      entry.t = put(new Float32Array(g.attributes.uv.array))
      entry.i = put(new Uint32Array(g.index.array))
    } else entry.raw = true
    parts.push(entry)
  })
  const road = !size.heavy && size !== fleet.ministryVan && job.style !== 15
  const p = road ? profile(job.style) : null
  const spec = p
    ? plain({ ...p, press: undefined, classic: classicBody(job.style) })
    : size.heavy
      ? plain(layout(job.style))
      : job.style === 15
        ? plain({ hub: aro.axle, wide: aro.wide, hinge: aro.hinge, lamps: [aro.mounts(1, false), aro.mounts(1, true)] })
        : { hub: { x: 0.982, y: 0.356, front: -1.593, rear: 1.591 }, mirrors: plain(service.vanMirrors) }
  const lamps = p ? { low: p.lamp(1, false), stop: p.lamp(1, true) } : undefined
  const head = {
    space: 'ref-m-yup-negz',
    slug: job.slug,
    style: job.style,
    edition: job.edition,
    size: plain(size),
    spec,
    lamps,
    doorSpace: fleet.doorSpace({ style: job.style }),
    doorSpacePair: fleet.doorSpace({ style: job.style }, true),
    eye: cabinEye(job.style),
    rearGlass: rearGlass(job.style),
    plate: plates.registration(job.style, job.edition === 'patrol' ? 'van' : job.edition),
    plate1989: plates.registration(job.style, job.edition === 'patrol' ? 'van' : job.edition, true),
    dials: { maxKmh: dialScale(p ?? { style: job.style }), maxRpm: tachScale(p ?? { style: job.style }), from: dialAngle(0), to: dialAngle(1) },
    parts,
  }
  writeFileSync(resolve(out, job.slug + '.json'), JSON.stringify(head))
  writeFileSync(resolve(out, job.slug + '.bin'), Buffer.concat(chunks))
  console.log(job.slug, parts.length, 'meshes', parts.reduce((n, q) => n + q.prims.length, 0), 'prims', parts.reduce((n, q) => n + q.prims.reduce((a, b) => a + b.indices / 3, 0), 0), 'triangles')
}
