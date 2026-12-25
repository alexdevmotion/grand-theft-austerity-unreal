// Number plates and tyre lettering for the fleet, drawn from scratch.
//   node Tools/ref-export/vehicles-prints.mjs
// Reads Local/vehicles/ref/<slug>.json, writes Local/vehicles/prints/*.png
import { mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs'
import { resolve } from 'node:path'
import { createCanvas, GlobalFonts } from './vehicles-canvas.mjs'

const root = resolve(import.meta.dirname, '../..')
const ref = resolve(root, 'Local/vehicles/ref'), out = resolve(root, 'Local/vehicles/prints')
mkdirSync(out, { recursive: true })
const have = (names) => names.find((n) => GlobalFonts.has(n)) ?? 'sans-serif'
const narrow = have(['DIN Condensed', 'DIN Alternate', 'Arial Narrow'])
const stencil = have(['DIN Alternate', 'Helvetica Neue', 'Arial'])
let seed = 7
const random = () => ((seed = (seed * 16807) % 2147483647) - 1) / 2147483646
const save = (name, c) => writeFileSync(resolve(out, `${name}.png`), c.toBuffer('image/png'))

function fit(ctx, text, family, x, y, w, h, weight = 'bold') {
  ctx.font = `${weight} 100px "${family}"`
  const m = ctx.measureText(text)
  const tall = m.actualBoundingBoxAscent + m.actualBoundingBoxDescent
  const s = Math.min(h / tall, (w / m.width) * 1.25)
  ctx.save()
  ctx.translate(x + w / 2, y + h / 2)
  ctx.scale(Math.min(s, w / m.width), s)
  ctx.fillText(text, -m.width / 2, (m.actualBoundingBoxAscent - m.actualBoundingBoxDescent) / 2)
  ctx.restore()
}

function wear(ctx, w, h, grime) {
  // Bolt rust, road film along the bottom edge and stone chips.
  const film = ctx.createLinearGradient(0, h * 0.25, 0, h)
  film.addColorStop(0, 'rgba(96,82,60,0)')
  film.addColorStop(1, `rgba(96,82,60,${0.38 * grime})`)
  ctx.fillStyle = film
  ctx.fillRect(0, 0, w, h)
  for (let i = 0; i < 130 * grime; i++) {
    const r = 0.6 + random() ** 4 * 4
    ctx.fillStyle = random() < 0.4 ? 'rgba(120,70,40,.55)' : 'rgba(70,64,54,.35)'
    ctx.beginPath()
    ctx.ellipse(random() * w, h * random() ** 0.6, r * 1.3, r, random() * 3, 0, 7)
    ctx.fill()
  }
  for (const x of [0.17, 0.83]) {
    const g = ctx.createLinearGradient(0, h * 0.2, 0, h * 0.9)
    g.addColorStop(0, `rgba(122,66,30,${0.5 * grime})`)
    g.addColorStop(1, 'rgba(122,66,30,0)')
    ctx.fillStyle = g
    ctx.fillRect(x * w - 5, h * 0.2, 10, h * 0.7)
  }
}

function plate(text, modern, grime) {
  const w = 1040, h = 240
  const c = createCanvas(w, h), ctx = c.getContext('2d')
  ctx.fillStyle = modern ? '#efefe9' : '#e9e4d3'
  ctx.fillRect(0, 0, w, h)
  ctx.lineWidth = 7
  ctx.strokeStyle = '#17171a'
  ctx.beginPath()
  ctx.roundRect(8, 8, w - 16, h - 16, 18)
  ctx.stroke()
  let x = 34
  if (modern) {
    // The blue band with its ring of stars and the country code.
    ctx.fillStyle = '#17459b'
    ctx.beginPath()
    ctx.roundRect(12, 12, 92, h - 24, [14, 0, 0, 14])
    ctx.fill()
    ctx.fillStyle = '#f2cf32'
    for (let i = 0; i < 12; i++) {
      const a = (i / 12) * Math.PI * 2, cx = 58 + Math.sin(a) * 27, cy = 76 - Math.cos(a) * 27
      ctx.beginPath()
      for (let k = 0; k < 10; k++) {
        const r = k % 2 ? 2.6 : 6.4, b = (k / 10) * Math.PI * 2
        ctx.lineTo(cx + Math.sin(b) * r, cy - Math.cos(b) * r)
      }
      ctx.fill()
    }
    ctx.fillStyle = '#f4f4f0'
    fit(ctx, 'RO', stencil, 30, 158, 56, 40)
    x = 124
  }
  // Pressed characters: a light edge above, a dark one below, then the paint.
  const box = [x, 42, w - x - 34, h - 84]
  ctx.save()
  ctx.translate(0, 4)
  ctx.fillStyle = 'rgba(60,54,44,.5)'
  fit(ctx, text, narrow, ...box)
  ctx.translate(0, -7)
  ctx.fillStyle = 'rgba(255,255,255,.9)'
  fit(ctx, text, narrow, ...box)
  ctx.restore()
  ctx.fillStyle = '#131316'
  fit(ctx, text, narrow, ...box)
  wear(ctx, w, h, grime)
  return c
}

for (const file of readdirSync(ref).filter((f) => f.endsWith('.json'))) {
  const head = JSON.parse(readFileSync(resolve(ref, file), 'utf8')), slug = file.slice(0, -5)
  seed = 7 + slug.length * 131 + slug.charCodeAt(slug.length - 1)
  // The classics never lost their old numbers.
  const now = String(head.plate), then = String(head.plate1989)
  save(`${slug}-plate`, plate(now, !/^\d/.test(now), 0.75))
  save(`${slug}-plate1989`, plate(then, !/^\d/.test(then), 0.45))
}

const sizes = { road: '165 SR 13', sport: '205/55 VR 15', mud: '6.50 - 16 C  M+S', truck: '11.00 R 20' }
for (const [kind, size] of Object.entries(sizes)) {
  const w = 1536, h = 128
  const c = createCanvas(w, h), ctx = c.getContext('2d')
  ctx.clearRect(0, 0, w, h)
  for (const [dx, dy, tone] of [[2, 3, '#0b0b0c'], [-1.5, -2, '#4b4c4d'], [0, 0, '#2b2c2d']]) {
    ctx.fillStyle = tone
    ctx.save()
    ctx.translate(dx, dy)
    fit(ctx, 'FLOREȘTI', stencil, 20, 22, 470, 84, '900')
    fit(ctx, size, stencil, 590, 30, 470, 66)
    fit(ctx, 'RADIAL  •  FABRICAT ÎN ROMÂNIA', stencil, 1110, 44, 400, 34)
    ctx.restore()
  }
  save(`tyre-${kind}`, c)
}
// ------------------------------------------------- things people leave in cars
function sheet(name, w, h, draw) {
  const c = createCanvas(w, h), ctx = c.getContext('2d')
  draw(ctx, w, h)
  save(name, c)
}
const serif = have(['Georgia', 'Times New Roman', 'Times'])

for (const [name, top, bottom] of [['gate4', '1 3', '2 4'], ['gate5', '1 3 5', '2 4 R']])
  sheet(name, 128, 128, (ctx, w, h) => {
    ctx.fillStyle = '#15110f'
    ctx.beginPath()
    ctx.arc(64, 64, 64, 0, 7)
    ctx.fill()
    ctx.strokeStyle = ctx.fillStyle = '#ece6d4'
    ctx.lineWidth = 4
    const cols = top.split(' ').length, step = cols === 2 ? 34 : 26
    ctx.beginPath()
    for (let i = 0; i < cols; i++) {
      const x = 64 + (i - (cols - 1) / 2) * step
      ctx.moveTo(x, 42)
      ctx.lineTo(x, 86)
      fit(ctx, top.split(' ')[i], stencil, x - 9, 18, 18, 19)
      fit(ctx, bottom.split(' ')[i], stencil, x - 9, 91, 18, 19)
    }
    ctx.moveTo(64 - ((cols - 1) / 2) * step, 64)
    ctx.lineTo(64 + ((cols - 1) / 2) * step, 64)
    ctx.stroke()
  })

sheet('water', 1024, 256, (ctx, w, h) => {
  ctx.fillStyle = '#e9eef0'
  ctx.fillRect(0, 0, w, h)
  for (const x of [0, 512]) {
    ctx.fillStyle = '#1d5fa6'
    ctx.beginPath()
    ctx.moveTo(x, 256)
    ctx.lineTo(x + 110, 120)
    ctx.lineTo(x + 190, 190)
    ctx.lineTo(x + 300, 70)
    ctx.lineTo(x + 420, 200)
    ctx.lineTo(x + 512, 130)
    ctx.lineTo(x + 512, 256)
    ctx.fill()
    ctx.fillStyle = '#123f74'
    fit(ctx, 'IZVORUL', stencil, x + 40, 22, 300, 62, '900')
    ctx.fillStyle = '#b5302a'
    fit(ctx, 'apă de masă  2 L', stencil, x + 350, 34, 140, 28)
    ctx.fillStyle = '#ffffff'
    fit(ctx, 'plată • carbogazoasă • depinde', stencil, x + 60, 214, 380, 24)
  }
})

sheet('meter', 512, 512, (ctx) => {
  ctx.translate(256, 256)
  ctx.fillStyle = '#f5e8cb'
  ctx.beginPath()
  ctx.arc(0, 0, 256, 0, 7)
  ctx.fill()
  ctx.strokeStyle = ctx.fillStyle = '#191d1b'
  for (let i = 0; i < 100; i++) {
    const a = (i / 100) * Math.PI * 2, r = i % 10 ? 226 : 212
    ctx.lineWidth = i % 10 ? 2 : 5
    ctx.beginPath()
    ctx.moveTo(Math.sin(a) * r, -Math.cos(a) * r)
    ctx.lineTo(Math.sin(a) * 240, -Math.cos(a) * 240)
    ctx.stroke()
    if (!(i % 10)) fit(ctx, String(i / 10), stencil, Math.sin(a) * 190 - 14, -Math.cos(a) * 190 - 15, 28, 30)
  }
  fit(ctx, 'APOMETRU', stencil, -88, -152, 176, 30, '900')
  fit(ctx, 'Scara B', serif, -60, -112, 120, 26, 'italic')
  const digits = '000734'
  for (let i = 0; i < 6; i++) {
    ctx.fillStyle = i === 5 ? '#b92820' : '#191d1b'
    ctx.fillRect(-151 + i * 51, -74, 46, 66)
    ctx.fillStyle = '#fff3d6'
    fit(ctx, digits[i], narrow, -143 + i * 51, -64, 30, 46)
  }
  ctx.fillStyle = '#191d1b'
  fit(ctx, 'm³', serif, 158, -58, 34, 36)
  fit(ctx, 'Qn 1,5   clasa B   1988', stencil, -96, 116, 192, 20)
  fit(ctx, 'REPUBLICA SOCIALISTĂ ROMÂNIA', stencil, -104, 142, 208, 16)
})

sheet('tree', 256, 392, (ctx, w, h) => {
  // Our own cardboard fir: three tiers and a stub.
  ctx.fillStyle = '#d9d2bd'
  ctx.fillRect(0, 0, w, h)
  ctx.fillStyle = '#1f7a3a'
  for (const [y, r, d] of [[0, 62, 120], [78, 92, 150], [172, 122, 170]]) {
    ctx.beginPath()
    ctx.moveTo(128, y)
    ctx.lineTo(128 + r, y + d)
    ctx.lineTo(128 - r, y + d)
    ctx.fill()
  }
  ctx.fillStyle = '#5d4027'
  ctx.fillRect(108, 340, 40, 40)
  ctx.fillStyle = '#f6efd9'
  fit(ctx, 'BRAD', stencil, 62, 210, 132, 50, '900')
  fit(ctx, 'miros de nou', stencil, 60, 272, 136, 26)
})

sheet('smokes', 256, 392, (ctx, w, h) => {
  ctx.fillStyle = '#d8c9a4'
  ctx.fillRect(0, 0, w, h)
  ctx.fillStyle = '#a42a1f'
  ctx.fillRect(0, 0, w, 96)
  ctx.fillRect(0, 330, w, 62)
  ctx.fillStyle = '#f3ead0'
  fit(ctx, 'ZORILE', serif, 24, 24, 208, 52)
  ctx.fillStyle = '#3b2a1c'
  ctx.beginPath()
  ctx.moveTo(20, 300)
  ctx.lineTo(90, 170)
  ctx.lineTo(130, 230)
  ctx.lineTo(180, 140)
  ctx.lineTo(236, 300)
  ctx.fill()
  ctx.fillStyle = '#f3ead0'
  fit(ctx, '20 țigarete fără filtru', stencil, 26, 346, 204, 28)
})

sheet('cassette', 432, 280, (ctx, w, h) => {
  ctx.fillStyle = '#26272b'
  ctx.fillRect(0, 0, w, h)
  ctx.fillStyle = '#e4dcc3'
  ctx.beginPath()
  ctx.roundRect(28, 24, w - 56, 168, 12)
  ctx.fill()
  ctx.fillStyle = '#c4572a'
  ctx.fillRect(28, 66, w - 56, 20)
  ctx.fillStyle = '#7c2f64'
  ctx.fillRect(28, 86, w - 56, 14)
  ctx.fillStyle = '#26406f'
  fit(ctx, 'Etno — Mare, vol. 3', 'Marker Felt', 48, 32, 300, 30)
  ctx.fillStyle = '#15161a'
  ctx.beginPath()
  ctx.roundRect(112, 110, 208, 62, 31)
  ctx.fill()
  ctx.fillStyle = '#efe9d6'
  for (const x of [146, 286]) {
    ctx.beginPath()
    ctx.arc(x, 141, 22, 0, 7)
    ctx.fill()
  }
  ctx.fillStyle = '#15161a'
  for (const x of [146, 286]) {
    ctx.beginPath()
    ctx.arc(x, 141, 12, 0, 7)
    ctx.fill()
  }
  ctx.fillStyle = '#e4dcc3'
  fit(ctx, 'A   60 min', stencil, 40, 150, 60, 20)
  ctx.fillStyle = '#1b1c20'
  ctx.beginPath()
  ctx.moveTo(96, h)
  ctx.lineTo(112, 208)
  ctx.lineTo(320, 208)
  ctx.lineTo(336, h)
  ctx.fill()
})

sheet('paper', 1024, 704, (ctx, w, h) => {
  ctx.fillStyle = '#d9d3c1'
  ctx.fillRect(0, 0, w, h)
  ctx.fillStyle = '#1c1b19'
  fit(ctx, 'GAZETA SCĂRII', serif, 60, 34, 904, 104)
  ctx.fillRect(40, 156, w - 80, 5)
  fit(ctx, 'APOMETRUL, DISPĂRUT ÎN CEAȚĂ', stencil, 60, 180, 904, 58, '900')
  fit(ctx, 'Administratorul cere restanța. Vecinii cer apă caldă.', serif, 120, 250, 784, 28, 'italic')
  for (let col = 0; col < 4; col++)
    for (let i = 0; i < 27; i++) {
      if (col > 1 && i < 14) continue
      ctx.fillStyle = `rgba(28,27,25,${0.55 + random() * 0.25})`
      ctx.fillRect(44 + col * 240, 304 + i * 14, i % 9 === 8 ? 90 + random() * 80 : 210 + random() * 12, 5)
    }
  const g = ctx.createLinearGradient(520, 300, 520, 490)
  g.addColorStop(0, '#8f8b80')
  g.addColorStop(1, '#4b4943')
  ctx.fillStyle = g
  ctx.fillRect(524, 300, 456, 186)
  ctx.fillStyle = '#26241f'
  for (let i = 0; i < 7; i++) ctx.fillRect(540 + i * 62, 360 + (i % 3) * 18, 48, 126 - (i % 3) * 18)
  ctx.fillStyle = 'rgba(120,100,60,.12)'
  ctx.fillRect(0, h / 2 - 3, w, 6)
})
console.log('prints in', 'Local/vehicles/prints', 'with', narrow, 'and', stencil)
