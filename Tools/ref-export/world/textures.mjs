// Fetch the CC0 surface scans the world uses from Poly Haven, 2K JPEG, checked against the published MD5.
import { createHash } from 'node:crypto'
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { root } from './ref.mjs'

export const scans = {
  asphalt: 'asphalt_04', paving: 'concrete_pavement_02', render: 'grey_plaster_03', concrete: 'concrete_wall_008', brick: 'red_brick_03',
  metal: 'rusty_painted_metal', boards: 'weathered_planks', timber: 'wood_table_001', mud: 'brown_mud_leaves_01', grass: 'withered_grass',
  sand: 'coast_sand_01', gravel: 'gravel_road', snow: 'snow_02', rock: 'rock_face_03', forest: 'forest_leaves_03', quay: 'stone_block_wall', bark: 'bark_brown_02',
}
const out = join(root, 'SourceArt/World/surfaces')
mkdirSync(out, { recursive: true })
const get = async (url) => { const r = await fetch(url, { headers: { 'User-Agent': 'Mozilla/5.0' } }); if (!r.ok) throw new Error(r.status + ' ' + url); return r }
await Promise.all(Object.entries(scans).map(async ([role, id]) => {
  const files = await (await get('https://api.polyhaven.com/files/' + id)).json()
  for (const [kind, key] of [['diff', 'Diffuse'], ['nor', 'nor_dx'], ['arm', 'arm']]) {
    const at = join(out, role + '_' + kind + '.jpg'), f = files[key]['2k'].jpg
    const sum = (b) => createHash('md5').update(b).digest('hex')
    if (existsSync(at) && sum(readFileSync(at)) === f.md5) continue
    const data = Buffer.from(await (await get(f.url)).arrayBuffer())
    if (sum(data) !== f.md5) throw new Error('Bad checksum for ' + f.url)
    writeFileSync(at, data)
  }
  console.log(role, id)
}))
