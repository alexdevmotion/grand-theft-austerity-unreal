#!/usr/bin/env node
/**
 * Loudness of a recorded take, segment by segment and bus by bus.
 *
 *   node Tools/audio/measure.mjs Saved/Audio/<take> [--every]
 *
 * Levels are K-weighted dB relative to full scale (ITU-R BS.1770, ungated), the peak is in dBFS. A dot is silence.
 */
import { existsSync, readFileSync } from 'node:fs'
import { basename, join } from 'node:path'

const folder = process.argv[2]
const buses = ['output', 'voices', 'music', 'radio', 'effects', 'engines', 'ambience', 'reverb']

function read(path) {
  const b = readFileSync(path)
  let at = 12, format, data
  while (at + 8 <= b.length) {
    const id = b.toString('latin1', at, at + 4), size = b.readUInt32LE(at + 4)
    if (id === 'fmt ') format = { channels: b.readUInt16LE(at + 10), rate: b.readUInt32LE(at + 12), bits: b.readUInt16LE(at + 22) }
    if (id === 'data') data = b.subarray(at + 8, at + 8 + size)
    at += 8 + size + (size & 1)
  }
  const step = format.bits / 8, frames = Math.floor(data.length / step / format.channels)
  const tracks = Array.from({ length: format.channels }, () => new Float32Array(frames))
  for (let i = 0; i < frames; i++)
    for (let c = 0; c < format.channels; c++) tracks[c][i] = step === 2 ? data.readInt16LE((i * format.channels + c) * 2) / 32768 : data.readFloatLE((i * format.channels + c) * 4)
  return { rate: format.rate, tracks }
}
/** The two filters of BS.1770, for any sample rate. */
function weigh(track, rate) {
  const out = Float32Array.from(track)
  const run = (b0, b1, b2, a1, a2) => {
    let x1 = 0, x2 = 0, y1 = 0, y2 = 0
    for (let i = 0; i < out.length; i++) {
      const x = out[i], y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
      x2 = x1; x1 = x; y2 = y1; y1 = y; out[i] = y
    }
  }
  let K = Math.tan((Math.PI * 1681.974450955533) / rate), Q = 0.7071752369554196
  const Vh = 10 ** (3.999843853973347 / 20), Vb = Vh ** 0.4996667741545416
  let a0 = 1 + K / Q + K * K
  run((Vh + (Vb * K) / Q + K * K) / a0, (2 * (K * K - Vh)) / a0, (Vh - (Vb * K) / Q + K * K) / a0, (2 * (K * K - 1)) / a0, (1 - K / Q + K * K) / a0)
  K = Math.tan((Math.PI * 38.13547087602444) / rate); Q = 0.5003270373238773
  a0 = 1 + K / Q + K * K
  run(1, -2, 1, (2 * (K * K - 1)) / a0, (1 - K / Q + K * K) / a0)
  return out
}

const marks = readFileSync(join(folder, 'marks.tsv'), 'utf8').trim().split('\n').filter(Boolean).map((l) => l.split('\t')).map(([t, name]) => ({ t: +t, name }))
const wavs = {}
for (const bus of buses) {
  const path = join(folder, bus + '.wav')
  if (!existsSync(path)) continue
  const { rate, tracks } = read(path)
  wavs[bus] = { rate, tracks, heavy: tracks.map((t) => weigh(t, rate)), seconds: tracks[0].length / rate }
}
const first = Object.values(wavs)[0]
if (!first) { console.log(basename(folder) + ': no recordings'); process.exit(1) }
const every = process.argv.includes('--every')
const edges = every
  ? Array.from({ length: Math.ceil(first.seconds) }, (_, i) => ({ t: i, name: String(i) }))
  : marks[0]?.t > 0.2 ? [{ t: 0, name: 'start' }, ...marks] : marks
console.log(`\n${basename(folder)}: ${first.seconds.toFixed(1)} s, ${first.rate} Hz`)
console.log('from'.padStart(6), 'what'.padEnd(26), ...buses.map((b) => b.padStart(8)), '    peak')
for (let i = 0; i < edges.length; i++) {
  const from = edges[i].t, to = edges[i + 1]?.t ?? first.seconds
  const cells = buses.map((bus) => {
    const w = wavs[bus]
    if (!w) return '-'
    let sum = 0, n = 0
    for (const t of w.heavy) for (let k = Math.floor(from * w.rate); k < Math.min(t.length, to * w.rate); k++, n++) sum += t[k] * t[k]
    const db = n ? -0.691 + 10 * Math.log10((sum / n) * w.heavy.length + 1e-12) : -120
    return db < -75 ? '.' : db.toFixed(1)
  })
  let peak = 0
  for (const t of wavs.output?.tracks ?? []) for (let k = Math.floor(from * first.rate); k < Math.min(t.length, to * first.rate); k++) peak = Math.max(peak, Math.abs(t[k]))
  console.log(from.toFixed(1).padStart(6), edges[i].name.slice(0, 26).padEnd(26), ...cells.map((c) => c.padStart(8)), (20 * Math.log10(peak + 1e-9)).toFixed(1).padStart(8))
}
