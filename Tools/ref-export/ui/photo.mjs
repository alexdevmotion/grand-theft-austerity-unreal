// The Fotoclub assignments: what to photograph, from where, and how much of it must be in the frame.
//   GTA_REFERENCE=<original checkout> node Tools/ref-export/ui/photo.mjs
import { createRequire } from 'node:module'
import { writeFileSync } from 'node:fs'
import { homedir } from 'node:os'
import { join, resolve } from 'node:path'
import { pathToFileURL } from 'node:url'

const root = resolve(import.meta.dirname, '../../..')
const game = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
const { createServer } = await import(pathToFileURL(createRequire(join(game, 'package.json')).resolve('vite')))
const vite = await createServer({ root: game, appType: 'custom', logLevel: 'error', optimizeDeps: { noDiscovery: true }, server: { middlewareMode: true, watch: null, hmr: false, ws: false } })
const { subjects, travelSubjects } = await vite.ssrLoadModule('/src/photo/subjects.ts')
const round = (n) => Math.round(n * 100) / 100
const line = (s, where) => ({
  id: s.id, name: s.name, where, slot: s.i, pin: [round(s.pin.x), round(s.pin.z)],
  at: [round(s.point.x), round(s.point.y), round(s.point.z)], span: s.span, depth: s.depth, range: s.range,
})
const all = [...subjects.map((s) => line(s, 'Take the bus to ' + s.name)), ...travelSubjects.map((s) => line(s, s.where))]
await vite.close()
writeFileSync(join(root, 'Data/ui/photo.json'), JSON.stringify({
  space: 'ref-m-yup-negz',
  about: 'Fotoclub assignments. pin is where to stand, at is the middle of the façade, span its size. Slots 0 to 7 are București, 12 to 19 mountains and sea, 8 to 11 the four personal frames.',
  subjects: all,
}, null, 1) + '\n')
console.log(all.length, 'assignments')
process.exit(0)
