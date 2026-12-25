// Squeeze the exported geometry for Git: x.glb becomes x.glb.gz, a fifth of the size. build_world.py unpacks it again.
import { existsSync, readFileSync, readdirSync, rmSync, statSync, utimesSync, writeFileSync } from 'node:fs'
import { join } from 'node:path'
import { crc32, gzipSync } from 'node:zlib'
import { root } from './ref.mjs'

const home = join(root, 'SourceArt/World')
let bytes = 0, fresh = 0
for (const name of readdirSync(home, { recursive: true }).sort()) {
  const at = join(home, name)
  if (name.endsWith('.glb.gz') && !existsSync(at.slice(0, -3))) rmSync(at)
  if (!name.endsWith('.glb')) continue
  const data = readFileSync(at), packed = at + '.gz'
  // A gzip file ends with the checksum of what is inside.
  if (!existsSync(packed) || readFileSync(packed).readUInt32LE(readFileSync(packed).length - 8) !== crc32(data)) {
    writeFileSync(packed, gzipSync(data, { level: 9 }))
    utimesSync(packed, statSync(at).atime, statSync(at).mtime)
    fresh++
  }
  bytes += readFileSync(packed).length
}
console.log(fresh + ' files packed, ' + Math.round(bytes / 1e6) + ' MB in all')
