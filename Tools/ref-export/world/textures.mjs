// Fetch the CC0 surface scans the world uses from Poly Haven, 2K JPEG, checked against the published MD5.
import { mkdirSync } from 'node:fs'
import { join } from 'node:path'
import { file, get, save } from './polyhaven.mjs'
import { root } from './ref.mjs'

export const scans = {
  asphalt: 'asphalt_04', paving: 'concrete_pavement_02', render: 'grey_plaster_03', concrete: 'concrete_wall_008', brick: 'red_brick_03',
  metal: 'rusty_painted_metal', boards: 'weathered_planks', timber: 'wood_table_001', mud: 'brown_mud_leaves_01', grass: 'withered_grass',
  sand: 'coast_sand_01', gravel: 'gravel_road', snow: 'snow_02', rock: 'rock_face_03', forest: 'forest_leaves_03', quay: 'stone_block_wall', bark: 'bark_brown_02',
}
const out = join(root, 'SourceArt/World/surfaces')
mkdirSync(out, { recursive: true })
await Promise.all(Object.entries(scans).map(async ([role, id]) => {
  const files = JSON.parse(await get('https://api.polyhaven.com/files/' + id))
  for (const [kind, key] of [['diff', 'Diffuse'], ['nor', 'nor_dx'], ['arm', 'arm']]) save(join(out, role + '_' + kind + '.jpg'), await file(files[key]['2k'].jpg))
  console.log(role, id)
}))
