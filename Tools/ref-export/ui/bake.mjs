// node Tools/ref-export/ui/bake.mjs [maps|feeds|words|art] [name ...]
// Serves the original through its own Vite, runs page.ts in headless Chrome and photographs SourceArt/UI/art.html.
// It also turns the original's key art and prints into JPEG. Unreal cannot import WebP.
import { spawn, execFileSync } from 'node:child_process'
import { createRequire } from 'node:module'
import { createReadStream, createWriteStream, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, writeFileSync } from 'node:fs'
import { homedir, tmpdir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { pathToFileURL } from 'node:url'

const reference = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
const root = resolve(import.meta.dirname, '../../..')
const out = join(root, 'SourceArt/UI/art')
const [only = '', ...names] = process.argv.slice(2)
const port = Number(process.env.PORT ?? 5311)
mkdirSync(out, { recursive: true })

if (!only || only === 'prints') {
  const webp = [
    ['materials/apometru', 'key_apometru'], ['materials/blackout', 'key_blackout'], ['materials/cota', 'key_cota'],
    ['materials/capital/decembrie', 'key_decembrie'], ['materials/capital/posters', 'posters'],
    ...readdirSync(join(reference, 'src/life/prints')).map((f) => ['life/prints/' + f.replace('.webp', ''), 'life_' + f.replace('.webp', '')]),
    ...readdirSync(join(reference, 'src/night/prints')).map((f) => ['night/prints/' + f.replace('.webp', ''), 'night_' + f.replace('.webp', '')]),
    ...readdirSync(join(reference, 'src/plan/posters')).map((f) => ['plan/posters/' + f.replace('.webp', ''), 'job_' + f.replace('.webp', '')]),
    ...readdirSync(join(reference, 'src/plan/stills')).map((f) => ['plan/stills/' + f.replace('.webp', ''), 'tape_' + f.replace('.webp', '')]),
  ]
  for (const [from, to] of webp) execFileSync('sips', ['-s', 'format', 'jpeg', '-s', 'formatOptions', '92', join(reference, 'src', from + '.webp'), '--out', join(out, to + '.jpg')], { stdio: 'ignore' })
  console.log(webp.length + ' prints')
  if (only) process.exit()
}

const require = createRequire(join(reference, 'package.json'))
const vite = await import(pathToFileURL(join(dirname(require.resolve('vite/package.json')), 'dist/node/index.js')).href)
const scratch = mkdtempSync(join(tmpdir(), 'austerity-ui-'))
const server = await vite.createServer({
  configFile: false,
  root: reference,
  cacheDir: join(scratch, 'vite'),
  logLevel: 'warn',
  server: { port, strictPort: true, hmr: false, watch: null, fs: { allow: [reference, root] } },
  resolve: { alias: [
    { find: /^three\/addons\//, replacement: join(reference, 'node_modules/three/examples/jsm') + '/' },
    { find: /^three$/, replacement: join(reference, 'node_modules/three/build/three.module.js') },
  ] },
  optimizeDeps: { exclude: ['three'], entries: [] },
  plugins: [{
    name: 'austerity-ui',
    enforce: 'pre',
    // Two functions are private in the original. The pool's captions are drawn by the game, so they stay sharp.
    transform(code, id) {
      const file = id.split('?')[0]
      if (id.includes('?raw')) return
      if (file.endsWith('/src/cartography.ts'))
        return code.replace('function basemap(', 'export function basemap(').replace('image.width = image.height = 3328', 'image.width = image.height = 13312')
      if (file.endsWith('/src/render/channel.ts'))
        return code.replace('sheet.width = 2048', 'sheet.width = 4096').replace('sheet.height = 3 * 384', 'sheet.height = 6 * 384').replace('setTransform(1, 0, 0, 1, (n % 4) * 512, Math.floor(n / 4) * 384)', 'setTransform(2, 0, 0, 2, (n % 4) * 1024, Math.floor(n / 4) * 768)')
      if (file.endsWith('/src/render/protocol.ts')) return code + '\nexport const feeds = [conference, lockers, pool]\n'
    },
    configureServer(server) {
      server.middlewares.use((req, res, next) => {
        const url = new URL(req.url, 'http://localhost')
        const file = (path) => (existsSync(path) ? createReadStream(path).pipe(res) : res.writeHead(404).end())
        if (url.pathname === '/__bake') {
          res.setHeader('Content-Type', 'text/html')
          res.end(`<!doctype html><meta charset="utf-8"><link rel="stylesheet" href="/src/base.css"><link rel="stylesheet" href="/src/achievements/cabinet.css"><div id="hud"></div><canvas id="world"></canvas><script type="module" src="/@fs${import.meta.dirname}/page.ts"></script>`)
        } else if (url.pathname.startsWith('/@fonts/')) file(join(root, 'Data/ui/fonts', url.pathname.slice(8)))
        else if (url.pathname.startsWith('/@ui/')) file(join(root, 'SourceArt/UI', url.pathname.slice(5)))
        else if (url.pathname.startsWith('/@repo/')) file(join(root, url.pathname.slice(7)))
        else if (url.pathname === '/__write') {
          const path = resolve(root, url.searchParams.get('path'))
          if (!path.startsWith(root + '/')) return res.writeHead(403).end()
          mkdirSync(dirname(path), { recursive: true })
          req.pipe(createWriteStream(path)).on('finish', () => { console.log(url.searchParams.get('path')); res.end() })
        } else next()
      })
    },
  }],
})
await server.listen()

const chrome = spawn(process.env.CHROME ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome', [
  '--headless=new', '--no-first-run', '--mute-audio', '--window-size=2700,1600', '--remote-debugging-port=0',
  `--user-data-dir=${join(scratch, 'profile')}`, 'about:blank',
], { stdio: 'ignore' })
const close = async (code) => { chrome.kill(); await server.close(); process.exit(code) }
const portFile = join(scratch, 'profile/DevToolsActivePort')
for (let i = 0; !existsSync(portFile); i++) { if (i > 100) await close(1); await new Promise((r) => setTimeout(r, 100)) }
const debug = readFileSync(portFile, 'utf8').split('\n')[0]
const page = (await (await fetch(`http://127.0.0.1:${debug}/json`)).json()).find((t) => t.type === 'page')
const socket = new WebSocket(page.webSocketDebuggerUrl)
await new Promise((r) => (socket.onopen = r))
let id = 0
const waiting = new Map()
socket.onmessage = ({ data }) => { const m = JSON.parse(data); if (m.id) { waiting.get(m.id)?.(m); waiting.delete(m.id) } else if (m.method === 'Runtime.exceptionThrown') console.error(m.params.exceptionDetails.exception?.description) }
const call = (method, params = {}) => new Promise((r, no) => { waiting.set(++id, (m) => (m.error ? no(Error(method + ' ' + m.error.message)) : r(m.result))); socket.send(JSON.stringify({ id, method, params })) })
const value = async (expression) => (await call('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true })).result.value
await call('Runtime.enable')
await call('Page.enable')
await call('Page.navigate', { url: `http://localhost:${port}/__bake?only=${only}` })
for (let i = 0; ; i++) {
  await new Promise((r) => setTimeout(r, 500))
  const failed = await value('window.failed')
  if (failed || i > 600) { console.error(failed ?? 'timed out'); await close(1) }
  if (await value('window.ready')) break
}
if (!only || only === 'art') {
  await call('Emulation.setDefaultBackgroundColorOverride', { color: { r: 0, g: 0, b: 0, a: 0 } })
  const boxes = await value(`[...document.querySelectorAll('[data-art]')].map(n => { const r = n.getBoundingClientRect(); return { name: n.dataset.art, scale: +n.dataset.scale, x: r.x + scrollX, y: r.y + scrollY, width: r.width, height: r.height } })`)
  let count = 0
  for (const { name, scale, ...clip } of boxes) {
    if (names.length && !names.some((n) => name.startsWith(n))) continue
    const { data } = await call('Page.captureScreenshot', { format: 'png', captureBeyondViewport: true, clip: { ...clip, scale } })
    writeFileSync(join(out, name + '.png'), Buffer.from(data, 'base64'))
    count++
  }
  console.log(count + ' pieces of art')
}
await close(0)
