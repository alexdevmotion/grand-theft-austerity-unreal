import { mkdirSync, writeFileSync } from 'node:fs'
import { dirname } from 'node:path'

export const rate = 48000

/** 16-bit PCM from interleaved floats. */
export function wav(path, samples, channels) {
  const data = Buffer.alloc(44 + samples.length * 2)
  data.write('RIFF', 0); data.writeUInt32LE(36 + samples.length * 2, 4); data.write('WAVEfmt ', 8)
  data.writeUInt32LE(16, 16); data.writeUInt16LE(1, 20); data.writeUInt16LE(channels, 22); data.writeUInt32LE(rate, 24)
  data.writeUInt32LE(rate * channels * 2, 28); data.writeUInt16LE(channels * 2, 32); data.writeUInt16LE(16, 34)
  data.write('data', 36); data.writeUInt32LE(samples.length * 2, 40)
  for (let i = 0; i < samples.length; i++) data.writeInt16LE(Math.max(-32768, Math.min(32767, Math.round(samples[i] * 32767))), 44 + i * 2)
  mkdirSync(dirname(path), { recursive: true })
  writeFileSync(path, data)
}

/** Integrated loudness, ITU-R BS.1770. Clips shorter than one block are measured whole. */
export function loudness(samples, channels) {
  const frames = samples.length / channels
  const power = new Float64Array(frames)
  for (let c = 0; c < channels; c++) {
    let x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, v1 = 0, v2 = 0
    for (let i = 0; i < frames; i++) {
      const x = samples[i * channels + c]
      const y = 1.53512485958697 * x - 2.69169618940638 * x1 + 1.19839281085285 * x2 + 1.69065929318241 * y1 - 0.73248077421585 * y2
      x2 = x1; x1 = x; y2 = y1; y1 = y
      const v = y - 2 * u1 + u2 + 1.99004745483398 * v1 - 0.99007225036621 * v2
      u2 = u1; u1 = y; v2 = v1; v1 = v
      power[i] += v * v
    }
  }
  const block = Math.min(frames, Math.round(rate * 0.4)), hop = Math.max(1, Math.round(rate * 0.1))
  const energies = []
  for (let at = 0; at + block <= frames; at += hop) {
    let sum = 0
    for (let i = at; i < at + block; i++) sum += power[i]
    energies.push(sum / block)
  }
  const lufs = (e) => -0.691 + 10 * Math.log10(Math.max(e, 1e-12))
  const mean = (list) => list.reduce((a, b) => a + b, 0) / Math.max(1, list.length)
  const audible = energies.filter((e) => lufs(e) > -70)
  const gate = lufs(mean(audible)) - 10
  return lufs(mean(audible.filter((e) => lufs(e) > gate)))
}
