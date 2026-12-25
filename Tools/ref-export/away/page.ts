import * as T from 'three'
import { GLTFExporter } from 'three/addons/exporters/GLTFExporter.js'
import { Batch } from '/src/city/batch.ts'
import { makeMetroTrain } from '/src/city/metro/train.ts'
import { trainCars, trainDoorWidth, trainHalfBody, trainHalfWidth, trainPitch, trainRail } from '/src/city/metro/train-layout.ts'
import { crowdModels } from '/src/city/metro/train-riders.ts'
import { runningLines } from '/src/city/metro/tunnels.ts'
import { property } from '/src/metro/property.ts'
import { bear } from '/src/models/farm/bear.ts'
import { lift } from '/src/render/carpati/cabins/cars.ts'
import { crossing, gauge, grip, lineAt, rope } from '/src/render/carpati/cabins/line.ts'
import { lakeDepth, seaDepth } from '/src/litoral.ts'
import { hullDistance } from '/src/city/litoral/hulls.ts'
import { shoreGuests, balls } from '/src/litoral/pitches.ts'
import { rowingBoat } from '/src/render/litoral/rowboat.ts'
import { waterline } from '/src/render/litoral/waterline.ts'
import { court } from '/src/render/litoral/court.ts'
import { resortScenes } from '/src/render/litoral/resort.ts'
import { specials } from '/src/render/carpati/special.ts'
import { arrowGeometry, makeBow, makeSpray } from '/src/models/hunting.ts'
import { parcelGeometry } from '/src/models/munte/delivery.ts'
import { dens } from '/src/carpati/bears.ts'
import { elevation, passDepth, terraces, tunnel, arch } from '/src/carpati/terrain.ts'
import { glb, section, type Model } from '../world/glb.ts'

const send = (path: string, body: BodyInit) => fetch('/__write?path=' + encodeURIComponent(path), { method: 'POST', body })
const log = (...text: unknown[]) => fetch('/__log', { method: 'POST', body: text.map((t) => (typeof t === 'string' ? t : JSON.stringify(t))).join(' ') })
const only = new URL(location.href).searchParams.get('only') ?? ''
const byte = (v: number) => Math.round(255 * Math.min(1, Math.max(0, v / 2) ** (1 / 2.2)))

/** `key` names the material of a triangle from its finish and may drop it. Gloss goes into the alpha of the colour. */
type Key = (finish: number, mesh: T.Mesh, painted: boolean) => [string, number] | null
function take(model: Model, root: T.Object3D, key: Key, skip: (o: T.Object3D) => boolean = () => false) {
  root.updateMatrixWorld(true)
  const visit = (o: T.Object3D) => {
    if (skip(o)) return
    const m = o as T.InstancedMesh
    if (m.isMesh && m.geometry.attributes.position) {
      if (m.isInstancedMesh) {
        const each = new T.Matrix4()
        for (let i = 0; i < m.count; i++) { m.getMatrixAt(i, each); add(model, m, each.premultiply(m.matrixWorld), key) }
      } else add(model, m, m.matrixWorld, key)
    }
    for (const c of o.children) visit(c)
  }
  visit(root)
  return model
}
function add(model: Model, mesh: T.Mesh, matrix: T.Matrix4, key: Key) {
  const g = mesh.geometry, p = g.attributes.position, n = g.attributes.normal, c = g.attributes.color, uv = g.attributes.uv
  const finish = g.attributes.finish ?? g.attributes.polish
  const painted = (Batch as any).painted.get(g) as number[] | undefined
  const flip = matrix.determinant() < 0, turn = new T.Matrix3().getNormalMatrix(matrix)
  const count = g.index ? g.index.count : p.count, v = new T.Vector3(), face = [new T.Vector3(), new T.Vector3(), new T.Vector3()]
  const seen = new Map<string, number>(), own = (mesh.material as any).color ?? { r: 1, g: 1, b: 1 }
  for (let i = 0; i + 2 < count; i += 3) {
    const ids = [0, 1, 2].map((j) => (g.index ? g.index.getX(i + j) : i + j))
    if (flip) ids.reverse()
    const f = finish ? finish.getX(ids[0]) : -1
    const look = key(f, mesh, !!painted?.[ids[0] >> 2])
    if (!look) continue
    ids.forEach((k, j) => face[j].fromBufferAttribute(p as any, k).applyMatrix4(matrix))
    const flat = face[1].clone().sub(face[0]).cross(face[2].clone().sub(face[0]))
    if (flat.length() < 1e-9) continue
    flat.normalize()
    const s = section(model, look[0])
    const out = ids.map((k, j) => {
      const tag = look[0] + k + ':' + look[1].toFixed(2)
      let id = seen.get(tag)
      if (id === undefined) {
        if (n) v.fromBufferAttribute(n as any, k).applyMatrix3(turn).normalize(); else v.copy(flat)
        const q = face[j], tint = c ? [c.getX(k) * own.r, c.getY(k) * own.g, c.getZ(k) * own.b] : [own.r, own.g, own.b]
        id = s.vertex([q.x, q.y, q.z], [v.x, v.y, v.z], uv ? uv.getX(k) : q.z, uv ? 1 - uv.getY(k) : q.y, q.x + q.z, q.y, [byte(tint[0]), byte(tint[1]), byte(tint[2]), Math.round(255 * Math.min(1, Math.max(0, look[1])))])
        seen.set(tag, id)
      }
      return id
    })
    s.tri(out[0], out[1], out[2])
  }
}
async function store(name: string, models: [string, Model][]) {
  const blob = glb(models)
  await send('SourceArt/Away/' + name + '.glb', blob)
  await log(name, models.map(([k, m]) => k + ' ' + [...m].map(([a, s]) => a + ' ' + s.count / 3).join(', ')).join(' | '), (blob.size / 1e6).toFixed(1) + ' MB')
}

/** Plain blocks to stand on and bump into. */
function block(model: Model, name: string, x0: number, x1: number, y0: number, y1: number, z0: number, z1: number) {
  const s = section(model, name), size = [x1 - x0, y1 - y0, z1 - z0], g = new T.BoxGeometry(...(size as [number, number, number]))
  const p = g.attributes.position, n = g.attributes.normal
  const ids = Array.from({ length: p.count }, (_, i) => s.vertex([p.getX(i) + (x0 + x1) / 2, p.getY(i) + (y0 + y1) / 2, p.getZ(i) + (z0 + z1) / 2], [n.getX(i), n.getY(i), n.getZ(i)], 0, 0, 0, 0, [128, 128, 128, 255]))
  for (let i = 0; i < g.index!.count; i += 3) s.tri(ids[g.index!.getX(i)], ids[g.index!.getX(i + 1)], ids[g.index!.getX(i + 2)])
}
/** The walkable inside of the four coaches and what shuts their doorways. */
function solids(): [string, Model][] {
  const solid: Model = new Map(), gate: Model = new Map(), half = trainDoorWidth / 2, out = trainHalfBody
  for (const car of trainCars) {
    const { minZ, maxZ } = car
    block(solid, 'solid', -out, out, -0.3, 0, minZ - 0.6, maxZ + 0.6)
    block(solid, 'solid', -out, out, 2.12, 2.42, minZ - 0.6, maxZ + 0.6)
    block(solid, 'solid', trainHalfWidth, out + 0.05, 0, 2.2, minZ, maxZ)
    for (const z of [[minZ - 0.6, minZ], [maxZ, maxZ + 0.6]]) block(solid, 'solid', -out, out, 0, 2.2, z[0], z[1])
    let from = minZ
    for (const d of [...car.doors].sort((a, b) => a - b)) {
      block(solid, 'solid', -out, -trainHalfWidth, 0, 2.2, from, d - half)
      block(gate, 'solid', -out, -trainHalfWidth, 0, 2.2, d - half, d + half)
      block(solid, 'solid', -out, -trainHalfWidth, 1.98, 2.2, d - half, d + half)
      from = d + half
    }
    block(solid, 'solid', -out, -trainHalfWidth, 0, 2.2, from, maxZ)
    for (const o of car.obstacles) block(solid, 'solid', o.x - o.w / 2, o.x + o.w / 2, 0, o.w < 0.5 ? 1.7 : 0.9, o.z - o.d / 2, o.z + o.d / 2)
  }
  return [['train_solid', solid], ['train_gate', gate]]
}

/** The train's finishes: paint and metal below one, then lamps and moving parts. */
const stock: Key = (f, mesh) => {
  if (/glazing/.test((mesh.material as T.Material).name)) return ['glass', 1]
  if (f < 0) return ['body', 0.15]
  if (f <= 1) return ['body', f]
  if (f < 1.5) return ['floor', 0.3]
  if (f < 2.25) return ['tube', 1]
  if (f < 2.75) return ['doorlamp', 1]
  if (f < 3.25) return ['headlamp', 1]
  if (f < 3.75) return ['taillamp', 1]
  return ['body', 0.3]
}
async function train() {
  const make = (direction: 1 | -1) => makeMetroTrain(direction)
  const one = make(1), parts: [string, Model][] = []
  const each = (name: string, want: RegExp, key: Key = stock, root = one.root) => {
    const model: Model = new Map()
    take(model, root, (f, m, p) => (want.test(m.name) ? key(f, m, p) : null), (o) => o.name === 'Uși stânga' || o.name === 'Uși dreapta' || o.name.startsWith('Călători'))
    parts.push([name, model])
  }
  one.update(0, 0, 0)
  one.root.traverse((o) => { o.visible = true })
  each('train_body', /^(Cutie|Boghiuri|Pantograf|Salon)$/)
  each('train_glass', /^(Parbriz și geamuri|Paravane)$/)
  // Leaves slide apart. Which way depends on how the coach is turned.
  for (const [name, way] of [['minus', -1], ['plus', 1]] as const) for (const glass of [false, true]) {
    const model: Model = new Map()
    for (const [i, coach] of one.root.children.filter((c) => c.name.startsWith('IVA / vagon')).entries())
      for (const group of coach.children) {
        const sign = group.name === 'Uși stânga' ? -1 : group.name === 'Uși dreapta' ? 1 : 0
        if (sign && sign * trainCars[i].facing === way) take(model, group, (f, m, p) => ((m.name === 'Geam mobil') === glass ? stock(f, m, p) : null))
      }
    parts.push(['train_' + (glass ? 'pane_' : 'leaf_') + name, model])
  }
  const riders = crowdModels()
  riders.cars.forEach((car, i) => {
    const m = new T.Mesh(car.all, new T.MeshLambertMaterial())
    m.position.z = trainCars[i].z
    parts.push(['train_riders_' + i, take(new Map(), m, () => ['cloth', 0.1])])
  })
  // Names, maps and notices differ by direction and share one sheet.
  let sheet: HTMLCanvasElement | undefined
  for (const direction of [1, -1] as const) {
    const t = direction === 1 ? one : make(-1), model: Model = new Map()
    take(model, t.root, (f, m) => { if (m.name !== 'Inscripții') return null; sheet = (m.material as any).map.image; return ['print', 0.2] }, (o) => o.name.startsWith('Călători'))
    parts.push([direction === 1 ? 'train_signs_pipera' : 'train_signs_imgb', model])
  }
  parts.push(...solids())
  await store('train', parts)
  await send('SourceArt/Away/train_print.png', await new Promise<Blob>((r) => sheet!.toBlob((b) => r(b!), 'image/png')))
  await log('sheet', sheet!.width, sheet!.height)
}
async function metro() {
  const root = new T.Group()
  runningLines(root, new T.MeshLambertMaterial())(1200, false)
  const rows = new Map<number, string>([[3, 'tube'], [2, 'steel'], [18, 'lining']])
  const ring: Model = new Map()
  for (const m of root.children as T.InstancedMesh[]) {
    const one = new T.Mesh(m.geometry, m.material)
    one.name = m.name
    take(ring, one, (f, mesh, painted) => (painted ? null : [rows.get(f) ?? 'lining', f === 2 ? 0.7 : 0.1]))
  }
  const scene = new T.Scene()
  property(scene)
  const parts: [string, Model][] = [['metro_ring', ring]]
  scene.children.forEach((g, i) => { g.rotation.y = 0; g.position.set(0, 0, 0); parts.push(['lost_' + i, take(new Map(), g, () => ['body', 0.35])]) })
  await store('metro', parts)
}
async function mountain() {
  const m = new T.MeshLambertMaterial(), pane = new T.Group(), parts: [string, Model][] = []
  lift(pane, m).update(new T.Vector3(), 0 as any)
  const car = pane.children[0] as T.Group
  const [swing, bogie] = car.children, body = swing.children[0]
  const solid: Key = (f, mesh, painted) => (painted ? null : f === 3 ? ['tube', 1] : (mesh.material as any).transparent ? ['glass', 1] : ['body', f === 2 ? 0.7 : 0.25])
  const bare = (o: T.Object3D) => { o.removeFromParent(); o.position.set(0, 0, 0); o.rotation.set(0, 0, 0); return o }
  const doors = body.children.filter((c) => c.name === 'Ușă')
  parts.push(['cabin_door_0', take(new Map(), bare(doors[0]), solid)], ['cabin_carriage', take(new Map(), bare(bogie), solid)])
  bare(doors[1])
  bare(body)
  parts.push(['cabin_body', take(new Map(), body, (f, mesh, p) => (mesh.name === 'Geam' ? null : solid(f, mesh, p)))], ['cabin_glass', take(new Map(), body, (f, mesh) => (mesh.name === 'Geam' ? ['glass', 1] : null))])
  // The A.C.R. frames, with their silk hung flat: the material waves it.
  const scene = new T.Scene(), draw = specials(scene)
  const run = { start: 1000, end: 2000, s: 1000, gates: [1100, 1200, 2000], tape: [], countdown: 3 }
  draw({ time: 0, life: { mountain: { rally: run } } } as any)
  const root = scene.children[0]
  for (const [i, name] of ['rally_start', 'rally_finish', 'rally_post'].entries()) {
    const g = bare(root.children.filter((c) => true)[0]) as T.Group
    g.visible = true
    let flag: T.Mesh | undefined
    parts.push([name, take(new Map(), g, (f, mesh) => { if ((mesh.material as any).map) { flag = mesh; return ['silk_' + name, 0.1] } return ['body', 0.3] })])
    if (flag) await send('SourceArt/Away/' + name + '.png', await new Promise<Blob>((r) => ((flag!.material as any).map.image as HTMLCanvasElement).toBlob((b) => r(b!), 'image/png')))
    void i
  }
  const thing = (name: string, o: T.Object3D) => parts.push([name, take(new Map(), o, (f, mesh) => ['body', f >= 0 && f <= 1 ? f : (mesh.material as any).metalness ?? 0.2])])
  thing('arrow', new T.Mesh(arrowGeometry(), m))
  thing('bow', (makeBow() as any).root ?? (makeBow() as any))
  thing('spray', (makeSpray() as any).root ?? (makeSpray() as any))
  for (const kind of ['rescue', 'cheese'] as const) thing('load_' + kind, new T.Mesh(parcelGeometry(kind), m))
  await store('mountain', parts)
}
async function animals() {
  const b = bear(), near = b.root.children.find((o) => o.name === 'Urs') as T.SkinnedMesh
  const g = near.geometry.clone(), c = g.attributes.color, polish = g.attributes.polish, paint = new Uint8Array(c.count * 4)
  for (let i = 0; i < c.count; i++) paint.set([byte(c.getX(i)), byte(c.getY(i)), byte(c.getZ(i)), Math.round(255 * Math.min(1, polish.getX(i)))], i * 4)
  g.setAttribute('color', new T.BufferAttribute(paint, 4, true))
  g.deleteAttribute('polish')
  g.deleteAttribute('belt')
  const mesh = new T.SkinnedMesh(g, new T.MeshStandardMaterial({ name: 'fur', vertexColors: true, side: T.DoubleSide }))
  mesh.name = 'bear'
  const scene = new T.Scene(), bones = near.skeleton.bones
  scene.add(bones[0], mesh)
  mesh.bind(new T.Skeleton(bones, near.skeleton.boneInverses), new T.Matrix4())
  const file = (await new GLTFExporter().parseAsync(scene, { binary: true })) as ArrayBuffer
  await send('SourceArt/Away/bear.glb', file)
  await log('bear', g.index!.count / 3, 'triangles', bones.map((x) => x.name).join(' '))
  await send('Data/away/bear.json', JSON.stringify({ space: 'ref-m-yup-negz', about: 'Rest pose of the bear, each joint relative to its parent.', bones: bones.map((x) => ({ name: x.name, parent: bones.indexOf(x.parent as T.Bone), at: x.position.toArray().map((v) => +v.toFixed(4)) })) }, null, 1) + '\n')
}
/** The rowing boat with its oars, the marks of the courses, the ball and the key in the sand. */
async function coast() {
  const material = new T.MeshLambertMaterial(), city = { material } as any, parts: [string, Model][] = []
  const plain: Key = (f, mesh) => ((mesh.material as any).map || (mesh.material as any).side === T.BackSide ? null : f === 3 ? ['tube', 1] : ['body', f === 2 ? 0.7 : f >= 0 && f <= 1 ? f : 0.2])
  const bare = (o: T.Object3D) => { o.removeFromParent(); o.position.set(0, 0, 0); o.rotation.set(0, 0, 0); o.scale.setScalar(1); return o }
  const dock = new T.Group()
  rowingBoat(dock, material)
  const boat = dock.children[0], oars = boat.children.filter((c) => c.name.startsWith('Ram'))
  parts.push(['oar', take(new Map(), bare(oars[0]), plain)])
  bare(oars[1])
  parts.push(['boat', take(new Map(), bare(boat), plain)])
  const sea = new T.Scene(), draw = waterline(sea, city)
  // The third part of the scene needs a real game. The marks are there before it is asked.
  try { draw({ life: { aquatics: { active: true, trial: 'swimTime', time: 0 } } } as any, { position: new T.Vector3() } as any) } catch { }
  const marks = sea.getObjectByName('Probele nautice')!.children
  parts.push(['buoy_left', take(new Map(), bare(marks[0]), plain)], ['buoy_right', take(new Map(), bare(marks.find((c) => c.name === 'Geamandură')!), plain)])
  const shore = new T.Scene()
  court(shore, city)
  const ball = shore.getObjectByName('Contur / volei')!.parent!
  parts.push(['volleyball', take(new Map(), bare(ball), plain)])
  const place = new T.Scene()
  try { resortScenes(place, city) } catch (e) { await log('resort', String(e)) }
  const key = place.getObjectByName('Forum • 208')
  if (key) parts.push(['key', take(new Map(), bare(key), plain)])
  // Flat marks on the sand and the lamp over the next buoys. The game gives them their colour.
  const glow: Key = () => ['tube', 1]
  parts.push(['ring', take(new Map(), new T.Mesh(new T.RingGeometry(0.88, 1, 48).rotateX(-Math.PI / 2), material), glow)], ['lamp', take(new Map(), new T.Mesh(new T.OctahedronGeometry(0.245, 0), material), glow)])
  await store('coast', parts)
}
const field = { x: -2520, z: -2620, step: 5, w: 400, d: 464 }
async function data() {
  const round = (v: any): any => typeof v === 'number' ? +v.toFixed(4) : Array.isArray(v) ? v.map(round) : v && typeof v === 'object' ? Object.fromEntries(Object.entries(v).map(([k, x]) => [k, round(x)])) : v
  await send('Data/away/train.json', JSON.stringify({ space: 'ref-m-yup-negz', about: 'One train, its nose towards -Z and the floor at 0. Turn it round for the other track.', halfBody: trainHalfBody, halfWidth: trainHalfWidth, door: trainDoorWidth, pitch: trainPitch, rail: trainRail, cars: round(trainCars) }) + '\n')
  await send('Data/away/mountain.json', JSON.stringify({ space: 'ref-m-yup-negz', about: 'Where the bears sleep and the ground they can walk on. heights: int16 pairs, decimetres of ground and of water over it, rows along x from the first corner.', heights: { file: 'away/mountain-heights.bin', x: field.x, z: field.z, step: field.step, w: field.w, d: field.d }, tunnel, dam: { start: arch.start, end: arch.end }, terraces: round(terraces), dens: dens().map((d) => [+d.x.toFixed(2), +d.z.toFixed(2), d.id]) }) + '\n')
  const ground = new Int16Array(field.w * field.d * 2), clip = (v: number) => Math.round(10 * Math.max(-3000, Math.min(3000, v)))
  for (let j = 0; j < field.d; j++)
    for (let i = 0; i < field.w; i++) {
      const x = field.x + i * field.step, z = field.z + j * field.step
      ground.set([clip(elevation(x, z)), clip(passDepth(x, z))], (j * field.w + i) * 2)
    }
  await send('Data/away/mountain-heights.bin', ground)
  await log('dens', dens().length)
  await send('Data/away/cable.json', JSON.stringify({ space: 'ref-m-yup-negz', about: 'The rope of the cable car from the waterfall (first) to the lake, with its two tracks gauge metres left and right. The floor of a cabin hangs grip metres below. crossing: how far a cabin is along the rope after each hundredth of the ride.', gauge, grip, seconds: 46, rope: Array.from({ length: 201 }, (_, i) => { const p = lineAt(i / 200); return [+p.x.toFixed(3), +rope(i / 200).toFixed(3), +p.z.toFixed(3)] }), crossing: Array.from({ length: 101 }, (_, i) => +crossing(i / 100).toFixed(5)) }) + '\n')
  const bay = { x: 836, z: 626, step: 2, w: 224, d: 266 }, sound = new Int16Array(bay.w * bay.d * 4), cm = (v: number) => Math.round(100 * Math.max(-300, Math.min(300, v)))
  for (let j = 0; j < bay.d; j++)
    for (let i = 0; i < bay.w; i++) {
      const x = bay.x + i * bay.step, z = bay.z + j * bay.step
      sound.set([cm(seaDepth(x, z)), cm(lakeDepth(x, z)), cm(hullDistance(x, z, true)), cm(hullDistance(x, z, false))], (j * bay.w + i) * 4)
    }
  await send('Data/away/coast-water.bin', sound)
  await send('Data/away/coast.json', JSON.stringify({ space: 'ref-m-yup-negz', about: 'Water at Costinești. water: four int16 for each point in centimetres: depth of the sea and of the lake, and the room to the nearest hull in each.', water: { file: 'away/coast-water.bin', ...bay }, guests: round(shoreGuests), balls: round(balls) }) + '\n')
}

try {
  await document.fonts.load('900 40px "Barlow Condensed"')
  for (const [name, run] of Object.entries({ train, metro, mountain, animals, coast, data })) if (!only || only.split(',').includes(name)) await run()
  await fetch('/__done')
} catch (e) {
  await log(String((e as Error).stack))
  await fetch('/__done?error=' + encodeURIComponent(String(e)))
}
