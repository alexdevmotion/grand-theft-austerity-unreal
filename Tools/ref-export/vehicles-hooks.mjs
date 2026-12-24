// Load the original's TypeScript with exact line numbers and swap in the
// instrumented workshop tools. Nothing is written back to the reference.
import { registerHooks, stripTypeScriptTypes } from 'node:module'
import { readFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'

const patches = [
  [/vehicles\/fabrication\.ts$/, (s) => s
    .replace('constructor(readonly detailed = true) {\n    super()', 'constructor(detailed = true) {\n    super(); this.detailed = detailed')
    .replace('export function tube(', 'export function tube(f, c, points, radius, finish = trim, sides = 6) { return globalThis.__tube(f, c, points, radius, finish, sides) }\nfunction flatTube(')],
  // The people area owns the driver's body.
  [/vehicles\/driver-legs\.ts$/, (s) => s
    .replace('export function driverLegs(f: Coach, style: number) {', 'export function driverLegs(f: Coach, style: number) { return () => {};')],
]

const asset = /\.(webp|png|jpe?g|svg|bin|glb|mp3|ogg|wav|woff2?|css)(\?.*)?$/
registerHooks({
  resolve(specifier, context, next) {
    if (asset.test(specifier)) return { url: 'data:text/javascript,export default ""', shortCircuit: true }
    return next(specifier, context)
  },
  load(url, context, next) {
    if (!url.startsWith('file:') || !url.endsWith('.ts')) return next(url, context)
    let source = readFileSync(fileURLToPath(url), 'utf8')
    for (const [match, edit] of patches) if (match.test(url)) source = edit(source)
    let code
    try {
      code = stripTypeScriptTypes(source, { mode: 'strip' })
    } catch {
      code = stripTypeScriptTypes(source, { mode: 'transform' })
    }
    return { format: 'module', source: code, shortCircuit: true }
  },
})
