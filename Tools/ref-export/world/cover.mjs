// The highest roof over every spot of București and the coast as a 16-bit picture, so that rain does not fall through ceilings.
// 2048² over x and z from -1152 to 1152 m. White is 128 m.
import { readFileSync, writeFileSync } from 'node:fs'
import { deflateSync, crc32 } from 'node:zlib'
import { join } from 'node:path'
import { root } from './ref.mjs'

const px = 2048, span = 1152
const { side, half, tiles } = JSON.parse(readFileSync(join(root, 'Saved/export/cover.json'), 'utf8'))
const raw = readFileSync(join(root, 'Saved/export/cover.bin')), top = new Float32Array(raw.buffer, raw.byteOffset, raw.length / 4)
const high = new Uint16Array(px * px)
tiles.forEach((k, n) => {
  const i = Math.floor(k / 1024) - 512, j = (k % 1024) - 512
  for (let b = 0; b < side; b++) for (let a = 0; a < side; a++) {
    const y = top[n * side * side + b * side + a], u = Math.floor((((i * side + a + 0.5) * half + span) / (2 * span)) * px), v = Math.floor((((j * side + b + 0.5) * half + span) / (2 * span)) * px)
    if (y > 0 && u >= 0 && v >= 0 && u < px && v < px) high[v * px + u] = Math.max(high[v * px + u], Math.min(65535, (y / 128) * 65535))
  }
})
const rows = Buffer.alloc(px * (px * 2 + 1))
for (let v = 0; v < px; v++) for (let u = 0; u < px; u++) rows.writeUInt16BE(high[v * px + u], v * (px * 2 + 1) + 1 + u * 2)
const chunk = (type, data) => { const body = Buffer.concat([Buffer.from(type), data]), out = Buffer.alloc(body.length + 8); out.writeUInt32BE(data.length); body.copy(out, 4); out.writeUInt32BE(crc32(body), body.length + 4); return out }
const head = Buffer.alloc(13)
head.writeUInt32BE(px, 0); head.writeUInt32BE(px, 4); head.set([16, 0, 0, 0, 0], 8)
const png = Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', head), chunk('IDAT', deflateSync(rows, { level: 9 })), chunk('IEND', Buffer.alloc(0))])
writeFileSync(join(root, 'SourceArt/World/kit/cover.png'), png)
console.log('cover.png', Math.round(png.length / 1e3) + ' kB')
