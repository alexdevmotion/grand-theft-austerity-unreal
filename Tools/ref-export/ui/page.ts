// Runs inside the original's own Vite. Draws the parts of the interface that the original paints on canvases,
// collects the words of its menus, and lays the artwork of SourceArt/UI/art.html out for bake.mjs to photograph.
import survey from '/src/city/survey.bin?url'
import relief from '/src/carpati/relief.bin?url'
import mainSource from '/src/main.ts?raw'
import arrivalSource from '/src/arrival.ts?raw'
import hudSource from '/src/combat/hud.ts?raw'
import indexSource from '/index.html?raw'
import { preloadTerrain } from '/src/fringe.ts'
import { preloadRelief } from '/src/carpati/sheet.ts'
import { basemap } from '/src/cartography.ts'
import { feeds } from '/src/render/protocol.ts'
import { channelArt } from '/src/render/channel.ts'
import { emblem } from '/src/achievements/emblems.ts'
import { district } from '/src/world.ts'
import creditsSource from '/src/credits.ts?raw'
import briefingSource from '/src/plan/briefing.ts?raw'
import { groups, groupSize, ids, medals, target } from '/src/achievements/profile.ts'
import { outings, routes, symbols, mapStops } from '/src/life/places.ts'
import { challenges, venues } from '/src/night/venues.ts'
import { jobs, papers, tapes, offices } from '/src/plan/districts.ts'
import { drives, garageName, garageOrder } from '/src/fleet.ts'
import garageSource from '/src/garage.ts?raw'
import { cast } from '/src/cast.ts'
import { mapSpan } from '/src/trails.ts'
import { perimeterLimit } from '/src/fringe.ts'
import { passLimit } from '/src/carpati.ts'

const send = (path: string, body: BodyInit) => fetch('/__write?path=' + encodeURIComponent(path), { method: 'POST', body })
const blob = (c: HTMLCanvasElement) => new Promise<Blob>((r) => c.toBlob((b) => r(b!), 'image/png'))
const literal = (source: string, name: string) => {
  const at = source.indexOf('const ' + name)
  const open = source.indexOf('{', source.indexOf('=', at))
  let depth = 0, end = open
  do { const ch = source[end++]; if (ch === '{') depth++; if (ch === '}') depth-- } while (depth)
  return new Function('cast', 'return ' + source.slice(open, end))(cast)
}

/** The two lists of the garage that are private there. */
const logbook = (name: string): string[] => {
  const open = garageSource.indexOf('[', garageSource.indexOf('const ' + name + ' ='))
  return new Function('return ' + garageSource.slice(open, garageSource.indexOf('\n]', open) + 2))()
}

async function maps() {
  const collision = await (await fetch('/@repo/Data/world/collision.json')).json()
  const solids = collision.fixed.map(([x, y, z, w, h, d, yaw, , floor]: any[]) => ({ x, z, w, d, yaw, floor: floor || undefined, height: y + h }))
  const sheet = basemap(solids)
  const crop = async (name: string, size: number, x0: number, z0: number, span: number) => {
    const c = document.createElement('canvas')
    c.width = c.height = size
    const pen = c.getContext('2d')!
    pen.imageSmoothingQuality = 'high'
    const k = sheet.width / mapSpan
    pen.drawImage(sheet, (x0 + passLimit) * k, (z0 + passLimit) * k, span * k, span * k, 0, 0, size, size)
    await send('SourceArt/UI/art/' + name + '.png', await blob(c))
    return { texture: name, x: x0, z: z0, span }
  }
  return [
    await crop('map_land', 4096, -passLimit, -passLimit, mapSpan),
    await crop('map_city', 4096, -820, -820, 1640),
    await crop('map_ring', 4096, -perimeterLimit, -perimeterLimit, 2 * perimeterLimit),
  ]
}

async function pictures() {
  // Canal 0's idents and programme cards, four across: the plan is met, then the plan is met for one entrance only.
  await document.fonts.load('900 40px "Barlow Condensed"')
  await document.fonts.load('800 40px Barlow')
  for (const block of [false, true]) await send(`SourceArt/UI/art/channels_${block ? 'block' : 'city'}.png`, await blob(channelArt(block).image as HTMLCanvasElement))
  const c = document.createElement('canvas')
  c.width = 1024; c.height = 576
  const pen = c.getContext('2d')!
  const names = ['meeting', 'changing', 'pool'] as const
  for (const [i, name] of names.entries()) {
    // The pool and the dripping microphone move. Eight frames loop closely enough at the feed's own 12 frames a second.
    const frames = i === 1 ? 1 : 8
    for (let f = 0; f < frames; f++) {
      pen.setTransform(2, 0, 0, 2, 0, 0)
      feeds[i](pen, f * (i === 2 ? 0.476 : 0.149))
      await send(`SourceArt/UI/art/feed_${name}${frames > 1 ? '_' + f : ''}.png`, await blob(c))
    }
  }
}

function dress() {
  const ns = 'http://www.w3.org/2000/svg'
  const add = (parent: Element, tag: string, set: Record<string, string | number>) => {
    const n = document.createElementNS(ns, tag)
    for (const [k, v] of Object.entries(set)) n.setAttribute(k, String(v))
    parent.append(n)
    return n
  }
  const ridge = document.getElementById('ridge')!
  for (let i = 0; i < 48; i++) add(ridge, 'path', { d: 'M0-84V-70', transform: `rotate(${i * 7.5})` })

  // Cast-iron handwheel, white enamel so that each circuit gets its own colour.
  const wheel = document.getElementById('wheelArt')!
  wheel.innerHTML = `<defs><radialGradient id="cast" gradientUnits="userSpaceOnUse" cx="-60" cy="-90" r="330"><stop offset="0" stop-color="#fff"/><stop offset=".4" stop-color="#dcdcd8"/><stop offset="1" stop-color="#787874"/></radialGradient>
    <mask id="holes"><rect x="-200" y="-200" width="400" height="400" fill="#fff"/></mask></defs><g id="wshadow" fill="none" stroke="#000" stroke-opacity=".5" filter="url(#soft4)" transform="translate(7 13)"><circle r="158" stroke-width="34"/></g>`
  const spokes = add(wheel, 'g', { fill: 'url(#cast)' })
  for (let i = 0; i < 5; i++) add(spokes, 'path', { d: 'M-15-40Q-9-100-18-150H18Q9-100 15-40Z', transform: `rotate(${i * 72})` })
  add(wheel, 'circle', { r: 158, fill: 'none', stroke: '#3c3c3a', 'stroke-width': 38 })
  add(wheel, 'circle', { r: 158, fill: 'none', stroke: 'url(#cast)', 'stroke-width': 33 })
  add(wheel, 'circle', { r: 166, fill: 'none', stroke: '#fff', 'stroke-opacity': 0.5, 'stroke-width': 4 })
  for (let i = 0; i < 20; i++) add(wheel, 'circle', { cx: 0, cy: -158, r: 6, fill: '#0003', transform: `rotate(${i * 18 + 9})` })
  add(wheel, 'circle', { r: 48, fill: 'url(#cast)', stroke: '#3c3c3a', 'stroke-width': 3 })
  add(wheel, 'path', { d: 'M-19-19H19V19H-19Z', fill: 'url(#steel)', stroke: '#222', 'stroke-width': 3 })

  const gauge = document.getElementById('gaugeArt')!
  for (let i = 0; i <= 50; i++) add(gauge, 'path', { d: `M0-108V${i % 5 ? -100 : -90}`, stroke: '#2a2620', 'stroke-width': i % 5 ? 1.6 : 3.4, transform: `rotate(${-135 + i * 5.4})` })

  const paint = (id: string, draw: (c: CanvasRenderingContext2D, w: number, h: number) => void) => {
    const c = document.getElementById(id) as HTMLCanvasElement
    draw(c.getContext('2d')!, c.width, c.height)
  }
  let seed = 7
  const random = () => ((seed = (seed * 16807) % 2147483647) / 2147483647)
  paint('snowArt', (c, w, h) => {
    const image = c.createImageData(w, h)
    for (let y = 0; y < h; y++)
      for (let x = 0; x < w; x += 2) {
        const v = random() > 0.5 ? 235 * random() : 30 * random()
        for (const dx of [0, 1]) image.data.set([v, v, v, 255], ((y * w + x + dx) << 2))
      }
    c.putImageData(image, 0, 0)
  })
  paint('terrazzoArt', (c, w, h) => {
    c.fillStyle = '#8d8a7e'
    c.fillRect(0, 0, w, h)
    for (let i = 0; i < 2600; i++) {
      c.fillStyle = ['#d9d2bd', '#4f4a42', '#b9a98a', '#73342a', '#e9e4d3', '#5e6d67'][Math.floor(random() * 6)]
      c.beginPath()
      c.ellipse(random() * w, random() * h, 1 + random() * 4, 1 + random() * 3, random() * 3, 0, 7)
      c.fill()
    }
  })

  const icons = document.getElementById('icons')!
  const icon = (name: string, inner: string, box = '0 0 24 24', extra = '') => {
    const cell = document.createElement('div')
    cell.dataset.art = 'icon_' + name
    cell.dataset.scale = '2'
    cell.className = 'icon'
    cell.innerHTML = `<svg viewBox="${box}" ${extra}>${inner}</svg>`
    icons.append(cell)
  }
  const page = new DOMParser().parseFromString(indexSource, 'text/html')
  for (const id of ['start', 'new', 'lifeMenu', 'nightMenu', 'garage', 'streetJobs', 'endDrive', 'achievements', 'controls', 'settings'])
    icon(id.toLowerCase(), page.querySelector('#' + id + ' svg')!.innerHTML.replaceAll('currentColor', '#fff'))
  icon('telejurnal', page.querySelector('#bulletin svg')!.innerHTML, '0 0 30 25')
  icon('sound', page.querySelector('#soundPrompt svg')!.innerHTML)
  const kit = [...hudSource.matchAll(/^ {2}'(<(?:path|circle)[^\n]*)',$/gm)].map((m) => m[1])
  ;['fists', 'pulse', 'scatter', 'arc', 'spanner', 'pistol', 'bow', 'spray'].forEach((name, i) => icon(name, kit[i]))
  icon('camera', '<path d="M3 8h4l2-3h6l2 3h4v11H3Z"/><circle cx="12" cy="13" r="3.6"/>')
  icon('map', '<path d="m3 6 6-2 6 2 6-2v14l-6 2-6-2-6 2ZM9 4v14m6-12v14"/>')
  icon('bag', '<path d="M4 9h16l-1.4 11H5.4ZM8 9c0-7 8-7 8 0M8 13v2m8-2v2"/>')
  icon('credits', '<path d="M6 3h9l4 4v14H6ZM15 3v4h4M9 12h7m-7 4h7M9 8h3"/>')
  icon('quit', '<path d="M12 3v9M6.5 6.5a8 8 0 1 0 11 0"/>')
  icon('ear', '<path d="M7 9a5.5 5.5 0 0 1 11 0c0 4-4 4.500-4 8a3.500 3.500 0 0 1-6 2M10 9a2.500 2.500 0 0 1 5 0c0 2-2 2-2 4"/>')
  icon('house', '<path d="M3 11 12 4l9 7M5 10v10h14V10M10 20v-6h4v6"/>')
  icon('drop', '<path fill="#fff" d="M12 2.500c4 5.500 6.500 8.500 6.500 12a6.500 6.500 0 0 1-13 0c0-3.500 2.500-6.500 6.500-12Z"/>')
  icon('star', '<path fill="#fff" stroke="none" d="m12 1.800 2.500 7.500h7.900l-6.400 4.700 2.400 7.600-6.400-4.700-6.400 4.700 2.400-7.600-6.400-4.700h7.900Z"/>')
  icon('cross', '<path fill="#fff" stroke="none" d="M8.500 2h7v6.500H22v7h-6.500V22h-7v-6.500H2v-7h6.500Z"/>')
  icon('player', '<path fill="#fff" stroke="none" d="m12 1 8 20-8-4.200L4 21Z"/>')
  icon('chevron', '<path stroke-width="3.400" d="m8 4 8 8-8 8"/>')
  icon('fuel', '<path d="M4 21V4h10v17M3 21h12M6.500 7h5v4h-5ZM14 12h2.500v6a1.700 1.700 0 0 0 3.500 0V9l-3-3"/>')
  icon('wrench', '<path d="M15 3a5 5 0 0 0-5.800 6.400L2.800 16a3.300 3.300 0 0 0 4.700 4.700l6.600-6.600A5.500 5.500 0 0 0 21 7.300l-3.600 3.500-4-4L17 3.200z"/>')
  icon('skull', '<path d="M12 3a8 8 0 0 0-5 14v3h10v-3a8 8 0 0 0-5-14ZM9 11.500h.1m5.800 0h.1M10 20v-2m4 2v-2"/>')
  // Map glyphs are 24-unit solids centred on 0, 0.
  for (const [name, path] of Object.entries(symbols)) icon('mark_' + name, `<path fill="#fff" stroke="none" fill-rule="evenodd" d="${path}"/>`, '-14 -14 28 28')
  for (const id of ids) {
    const cell = document.createElement('div')
    cell.dataset.art = 'medal_' + id
    cell.dataset.scale = '2'
    cell.style.cssText = 'width:80px;height:80px;font-size:80px'
    cell.innerHTML = emblem(id)
    icons.append(cell)
  }
}

/** Which district each 16 m square belongs to, run-length encoded a row at a time from the north-west corner. */
function quarters() {
  const step = 16
  const [x, z, side] = [-2560, -2560, 241]
  const names: string[] = []
  const rows = Array.from({ length: side }, (_, row) => {
    const runs: number[] = []
    for (let column = 0; column < side; column++) {
      const name = district({ x: x + (column + 0.5) * step, z: z + (row + 0.5) * step })
      let at = names.indexOf(name)
      if (at < 0) at = names.push(name) - 1
      if (runs.length && runs[runs.length - 2] === at) runs[runs.length - 1]++
      else runs.push(at, 1)
    }
    return runs
  })
  return { x, z, step, names, rows }
}

function words() {
  const page = new DOMParser().parseFromString(indexSource, 'text/html')
  const cards = arrivalSource
  const assignment = literal(briefingSource, 'assignment')
  return {
    about: 'Written by Tools/ref-export/ui/bake.mjs from the original. Do not edit by hand.',
    dateline: page.querySelector('#dateline')!.textContent,
    headlines: literal(mainSource, 'headlines'),
    bulletins: literal(mainSource, 'bulletins'),
    ending: { block: 'Scara B are apă caldă. Scara A are prosoape.', city: 'S-a dat apă la toată lumea. Se caută vinovatul.' },
    credits: literal(creditsSource, 'thanks'),
    help: literal(cards, 'help'),
    outings: outings.map((id) => ({ id, ...pick(routes[id], ['title', 'label', 'guide', 'hint', 'location', 'goal', 'style']) })),
    night: challenges.map((id) => ({ id, ...pick(venues[id], ['title', 'site', 'sport', 'sub', 'keys', 'style']), goal: xz(venues[id].goal) })),
    jobs: jobs.map((id) => ({ id, ...papers[id], ...xz(offices[id].goal), type: assignment[id].type, ...(offices[id].car && { style: assignment[id].style }) })),
    tapes: tapes.map((t) => ({ id: t.id, n: t.n, label: t.label, clue: t.clue, voice: t.voice, transcript: t.transcript, near: xz(t.near) })),
    drives,
    garage: garageOrder.map((style) => ({ style, name: garageName(style), kind: logbook('body')[style], note: logbook('notes')[style] })),
    medals: groups.map((group, i) => ({
      group,
      medals: ids.slice(i * groupSize, (i + 1) * groupSize).map((id) => ({ id, total: target(id), ...pick(medals[id], ['title', 'goal', 'hint']) })),
    })),
    stops: mapStops.map((s: any) => ({ key: s.key, label: s.label, name: s.name, mark: s.mark, zoom: s.zoom, ...xz(s) })),
  }
}
const xz = (p: any) => ({ x: +p.x.toFixed(2), z: +p.z.toFixed(2) })
const pick = (o: any, keys: string[]) => Object.fromEntries(keys.filter((k) => o[k] !== undefined).map((k) => [k, typeof o[k]?.x === 'number' ? xz(o[k]) : o[k]]))

try {
  await Promise.all([preloadTerrain(survey), preloadRelief(relief), document.fonts.load('900 40px "Barlow Condensed"')])
  const only = new URL(location.href).searchParams.get('only')
  if (!only || only === 'maps') await send('Data/ui/map.json', JSON.stringify({ space: 'ref-m-yup-negz', about: 'North is -z. x and z are the north-west corner of a sheet in metres, span its side.', sheets: await maps(), districts: quarters() }) + '\n')
  if (!only || only === 'feeds') await pictures()
  if (!only || only === 'words') await send('Data/ui/menus.json', JSON.stringify(words(), null, 1) + '\n')
  const art = await (await fetch('/@ui/art.html')).text()
  document.body.innerHTML = art
  // The game's own page is dark. The art has to keep its transparency.
  document.documentElement.style.background = document.body.style.background = 'transparent'
  dress()
  await document.fonts.ready
  await Promise.all(['16px Big', '900 16px Big', '16px Hand', '16px Typed'].map((f) => document.fonts.load(f)))
  ;(window as any).ready = true
} catch (e) {
  ;(window as any).failed = String((e as Error).stack ?? e)
}
