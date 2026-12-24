// Serve the original through its own Vite, open the exporter page in headless Chrome and store what it sends back.
import { spawn } from 'node:child_process'
import { createRequire } from 'node:module'
import { createWriteStream, existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync } from 'node:fs'
import { dirname, join, resolve } from 'node:path'
import { tmpdir } from 'node:os'
import { pathToFileURL } from 'node:url'
import { reference, root } from './ref.mjs'

const port = Number(process.env.PORT ?? 5201)
const mode = process.argv[2] ?? 'all'
const require = createRequire(join(reference, 'package.json'))
const vite = await import(pathToFileURL(join(dirname(require.resolve('vite/package.json')), 'dist/node/index.js')).href)
const here = import.meta.dirname
const scratch = mkdtempSync(join(tmpdir(), 'austerity-export-'))
let finish
const done = new Promise((r) => (finish = r))

/** The original bakes fake sunlight into its boxes and keeps no record of which paint went where. Undo one, add the other. */
function adapt(code, id) {
  // Its indoor lamps live in a closure. Keep a copy where the exporter can read it.
  if (id.endsWith('/src/render/life/lamps.ts'))
    return code.replace('return (p: Point, lights', 'Object.assign(globalThis, { indoorLamps: { fixtures, ring, living, candles, screen: [screen], spans } })\n  return (p: Point, lights')
  if (id.endsWith('/src/city/batch.ts'))
    return code
      .replace(/, blank, 0\.(8|53|73|48|26)\)/g, ', blank)')
      .replace("private finish: number[] = []", "private finish: number[] = []\n  private paint: number[] = []\n  static emitted = new WeakMap<object, { paint: number[]; blank: Tile }>()")
      .replace('this.finish.push(loose, loose, this.surface, this.surface)', 'this.finish.push(loose, loose, this.surface, this.surface)\n    this.paint.push(tile === blank ? 0 : 1, this.surface)')
      .replace("const mesh = new T.Mesh(geo, material)", "const mesh = new T.Mesh(geo, material)\n    Batch.emitted.set(geo, { paint: this.paint, blank })\n    mesh.userData.spans = this.spans")
}

if (mode === 'all')
  for (const [folder, stale] of [['regions', /^(city_|metro|mountain_ridge)/], ['sheets', /./]])
    for (const f of existsSync(join(root, 'SourceArt/World', folder)) ? readdirSync(join(root, 'SourceArt/World', folder)) : []) if (stale.test(f)) rmSync(join(root, 'SourceArt/World', folder, f))

const server = await vite.createServer({
  configFile: false,
  root: reference,
  cacheDir: join(scratch, 'vite'),
  logLevel: 'warn',
  server: { port, strictPort: true, hmr: false, watch: null, fs: { allow: [reference, root] } },
  resolve: {
    alias: [
      { find: /^three\/addons\//, replacement: join(reference, 'node_modules/three/examples/jsm') + '/' },
      { find: /^three$/, replacement: join(reference, 'node_modules/three/build/three.module.js') },
    ],
  },
  optimizeDeps: { exclude: ['three'], entries: [] },
  plugins: [
    {
      name: 'austerity-export',
      enforce: 'pre',
      transform: (code, id) => adapt(code, id.split('?')[0]),
      configureServer(server) {
        server.middlewares.use((req, res, next) => {
          const url = new URL(req.url, 'http://localhost')
          if (url.pathname === '/__export') {
            res.setHeader('Content-Type', 'text/html')
            res.end(`<!doctype html><meta charset="utf-8"><link rel="stylesheet" href="/src/base.css"><script>onerror=(m,f,l)=>{fetch('/__done?error='+encodeURIComponent(m+' '+f+':'+l))};onunhandledrejection=(e)=>onerror(e.reason?.stack??e.reason)</script><div id="hud"></div><canvas id="world"></canvas><script type="module" src="/@fs${here}/page.ts"></script>`)
          } else if (url.pathname === '/__write') {
            const file = resolve(root, url.searchParams.get('path'))
            if (!file.startsWith(root + '/')) return res.writeHead(403).end()
            mkdirSync(dirname(file), { recursive: true })
            req.pipe(createWriteStream(file)).on('finish', () => res.end('ok'))
          } else if (url.pathname === '/__log') {
            let body = ''
            req.on('data', (d) => (body += d)).on('end', () => { console.log(body); res.end() })
          } else if (url.pathname === '/__done') {
            res.end()
            finish(url.searchParams.get('error'))
          } else next()
        })
      },
    },
  ],
})
await server.listen()
const chrome = spawn(process.env.CHROME ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', [
  '--headless=new', '--no-first-run', '--disable-extensions', '--mute-audio', '--window-size=1280,720', '--use-angle=metal',
  '--js-flags=--max-old-space-size=8192', `--user-data-dir=${join(scratch, 'profile')}`, `http://localhost:${port}/__export?mode=${mode}`,
], { stdio: 'ignore' })
const timer = setTimeout(() => finish('timed out'), Number(process.env.EXPORT_TIMEOUT ?? 900) * 1000)
const error = await done
clearTimeout(timer)
chrome.kill()
await server.close()
await new Promise((r) => setTimeout(r, 400))
rmSync(scratch, { recursive: true, force: true, maxRetries: 5 })
if (error) { console.error('Export failed: ' + error); process.exit(1) }
process.exit(0)
