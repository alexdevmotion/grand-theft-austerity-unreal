// Downloads from Poly Haven (CC0), checked against the published MD5 and kept in Saved/polyhaven.
import { execFileSync } from 'node:child_process'
import { createHash } from 'node:crypto'
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { root } from './ref.mjs'

const cache = join(root, 'Saved/polyhaven')
mkdirSync(cache, { recursive: true })
const sum = (b) => createHash('md5').update(b).digest('hex')
export const get = async (url) => { const r = await fetch(url, { headers: { 'User-Agent': 'Mozilla/5.0' } }); if (!r.ok) throw new Error(r.status + ' ' + url); return Buffer.from(await r.arrayBuffer()) }
export async function file(f) {
  const at = join(cache, f.md5)
  if (existsSync(at)) return readFileSync(at)
  const data = await get(f.url)
  if (sum(data) !== f.md5) throw new Error('Bad checksum for ' + f.url)
  writeFileSync(at, data)
  return data
}
/** Save a picture. JPEGs go down to quality 90: half the size, and Unreal compresses them again anyway. */
export function save(at, data) {
  if (!at.endsWith('.jpg')) return writeFileSync(at, data)
  const raw = join(cache, sum(data) + '.jpg')
  writeFileSync(raw, data)
  execFileSync('sips', ['-s', 'format', 'jpeg', '-s', 'formatOptions', '90', raw, '--out', at], { stdio: 'ignore' })
  rmSync(raw)
}
