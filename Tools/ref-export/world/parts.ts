import * as T from 'three'
import { preloadStreets } from '/src/downloads.ts'
import { preloadTerrain } from '/src/fringe.ts'
import { preloadRelief } from '/src/carpati/sheet.ts'
import { preloadRoads } from '/src/trails.ts'
import { preloadPeople } from '/src/models/people.ts'
import { makePerson } from '/src/models.ts'
import relief from '/src/carpati/relief.bin?url'
import survey from '/src/city/survey.bin?url'
import { createCity } from '/src/city.ts'
import { afterHours } from '/src/render/venues.ts'
import { districts } from '/src/render/life/districts.ts'
import { buildLitoral } from '/src/city/litoral/index.ts'
import { buildRange } from '/src/render/carpati/land/index.ts'
import { buildCabins } from '/src/render/carpati/cabins/index.ts'
import { printAtlas } from '/src/render/carpati/cabins/paint.ts'
import { resortScenes } from '/src/render/litoral/resort.ts'
import { obor } from '/src/city/obor.ts'
import { createQueues } from '/src/city/queues.ts'
import { underground } from '/src/city/underground.ts'
import { createHouse } from '/src/house.ts'
import { coldAir } from '/src/render/life/breath.ts'
import { streetLights } from '/src/render/poles.ts'
import { metroStation } from '/src/city/metro/index.ts'
import { stands, officeWalls, projector } from '/src/plan/districts.ts'
import { houseWalls } from '/src/obstacles.ts'
import { grainPixels, grainSize } from '/src/render/pavement.ts'
import sky from '/src/materials/cloudfront.webp?url'

export type Part = { name: string; scene: T.Scene }

/** Build everything Game's constructor builds, but into a separate scene per system. */
export async function build(log: (...t: unknown[]) => unknown) {
  await Promise.all(['900 40px "Barlow Condensed"', '700 40px "Barlow Condensed"', '800 40px Barlow', '600 40px Barlow'].flatMap((f) => [document.fonts.load(f), document.fonts.load(f, 'ȘȚĂ')]))
  await Promise.all([preloadPeople(), preloadStreets(), preloadTerrain(survey), preloadRelief(relief)])
  preloadRoads()
  const grain = new T.DataTexture(grainPixels, grainSize, grainSize)
  const cloud = new T.TextureLoader().load(sky)
  const parts: Part[] = []
  const camera = new T.PerspectiveCamera(56, 16 / 9, 0.1, 4000)
  const part = <R>(name: string, make: (scene: T.Scene) => R): R => {
    const scene = new T.Scene()
    scene.name = name
    parts.push({ name, scene })
    const t = performance.now()
    const result = make(scene)
    void log(name + ' ' + Math.round(performance.now() - t) + ' ms')
    return result
  }
  const city = part('city', (s) => createCity(s, 2))
  part('venues', (s) => afterHours(s, city))
  const breath = coldAir(new T.Scene(), grain)
  part('life', (s) => districts(s, city, camera, breath))
  part('litoral', (s) => buildLitoral(s, city.material as T.MeshLambertMaterial, city.solids, city.overhangs))
  const range = part('range', (s) => {
    const r = buildRange(s, 2)
    // The original builds the mountains on the way up. Stand at the lake until it has finished.
    camera.position.set(-1690, 240, -1800)
    camera.updateMatrixWorld()
    const g = { player: { x: -1690, z: -1800 } } as any
    for (let i = 0; i < 400; i++) if (r.update(g, camera, 2) && i > 2) break
    return r
  })
  const cabins = part('cabins', (s) => buildCabins(s, 2, city.material as T.MeshLambertMaterial, makePerson))
  // The original paints the cabins' sheet when the player first comes near. Without it every window and sign up there is blank.
  let printed: T.CanvasTexture | undefined
  parts.at(-1)!.scene.traverse((o) => {
    const m = (o as T.Mesh).material as T.MeshLambertMaterial | undefined
    if (!m || Array.isArray(m) || m.map || !m.onBeforeCompile?.toString().includes('hutLamp')) return
    m.map = printed ??= new T.CanvasTexture(printAtlas())
    m.map.name = 'cabins'
  })
  for (const area of [range, cabins]) {
    city.solids.push(...area.solids)
    city.overhangs.push(...area.overhangs)
  }
  part('resort', (s) => resortScenes(s, city))
  part('obor', (s) => obor(s))
  const queues = part('queues', (s) => createQueues(s))
  part('underground', (s) => underground(s, stands))
  city.solids.push(...queues.solids, ...officeWalls, projector)
  part('house', (s) => createHouse(s, cloud))
  part('lamps', (s) => streetLights(s))
  const metro = part('metro', (s) => {
    const station = metroStation()
    s.add(station.scene)
    for (let i = 0; i < 4; i++) station.update(i, 0)
    return station
  })
  return { parts, solids: [...city.solids, ...houseWalls], overhangs: city.overhangs, fires: city.fires, metro, city, camera, range }
}
