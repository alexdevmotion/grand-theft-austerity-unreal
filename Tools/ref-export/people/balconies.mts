// Where neighbours can step out and watch: every open balcony of the flats, read from the original's own drawing calls.
// usage: tsx balconies.mts <reference checkout> <out.json>
import { writeFile } from 'node:fs/promises'
import { join } from 'node:path'
import { pathToFileURL } from 'node:url'

const [reference, out] = process.argv.slice(2)
const load = (path: string) => import(pathToFileURL(join(reference, path)).href)
const { Batch } = await load('src/city/batch.ts')
const { residences } = await load('src/city/capital/balconies.ts')

/** x, floor, z in the original's metres, the way out in radians (0 faces −Z), and the free width. */
const spots: number[][] = []
const round = (v: number) => Math.round(v * 100) / 100
const add = (g: any, u: number, y: number, z: number, width: number) =>
  spots.push([round(g.x + u * g.c + z * g.s), round(y), round(g.z - u * g.s + z * g.c), round(Math.atan2(-g.s, -g.c)), round(width)])

const quad = Batch.prototype.quad
Batch.prototype.quad = function (a: number[], b: number[], c: number[], d: number[], tint: any, tile: any, shade: number) {
  // Only a balcony floor is a lone slab 1.55 deep in this shade.
  if (shade === 0.54 && a[1] === c[1] && Math.abs(c[2] - b[2] - 1.55) < 1e-6) add(this, (a[0] + b[0]) / 2, a[1], a[2] + 1.02, b[0] - a[0])
  return quad.call(this, a, b, c, d, tint, tile, shade)
}
// Glazed-in ones have their parapet in several sections. Nobody can lean out of those.
const glazed = new Set<number[]>()
let sections = 0
const panel = Batch.prototype.panel
Batch.prototype.panel = function (x: number, y: number, z: number, w: number, h: number, ...rest: any[]) {
  const last = spots.at(-1)
  if (last && h === 1.02 && Math.abs(y - 0.51 - last[1]) < 0.006) {
    if (++sections > 1) glazed.add(last)
  } else sections = 0
  return panel.call(this, x, y, z, w, h, ...rest)
}
residences((_name: string, draw: any) => draw(new Batch(), true))
spots.splice(0, spots.length, ...spots.filter((s) => !glazed.has(s)))
const flats = spots.length
// Ilie's own stair in Obor: two columns of balconies on the yard side.
const own = new Batch().frame(187, 50, Math.PI / 2)
for (let floor = 0; floor < 8; floor++) for (const side of [-1, 1]) add(own, side * 8.4, 4 + 3.2 * floor + 0.304, 0.72, 4.3)

await writeFile(
  out,
  '{"space":"ref-m-yup-negz","about":"Open balconies: [x, floor y, z, yaw, width]. yaw is radians about +Y, 0 faces -Z.","balconies":[\n' +
    spots.map((s) => JSON.stringify(s)).join(',\n') + '\n]}\n',
)
console.log(`${flats} balconies on the flats, ${spots.length - flats} on Ilie's stair`)
