import { homedir } from 'node:os'
import { join, resolve } from 'node:path'
import { mkdirSync, writeFileSync } from 'node:fs'
import { pathToFileURL } from 'node:url'

/** The working copy of the original. Never the player's own checkout. */
export const reference = process.env.GTA_REFERENCE ?? join(homedir(), 'pers/toolchains/gta-reference')
export const root = resolve(import.meta.dirname, '../../..')
export const load = (path) => import(pathToFileURL(join(reference, 'src', path)).href)
export const space = 'ref-m-yup-negz'

export const round = (value, places = 4) => {
  if (typeof value === 'number') return Number.isInteger(value) ? value : +value.toFixed(places)
  if (Array.isArray(value)) return value.map((v) => round(v, places))
  if (value && typeof value === 'object')
    return Object.fromEntries(Object.entries(value).map(([k, v]) => [k, round(v, places)]))
  return value
}

/** One array item per line, so a diff shows which road or prop changed. */
function text(value, depth = 0) {
  const pad = ' '.repeat(depth)
  if (Array.isArray(value) && value.length && typeof value[0] === 'object')
    return '[\n' + value.map((v) => pad + ' ' + JSON.stringify(v)).join(',\n') + '\n' + pad + ']'
  if (value && typeof value === 'object' && !Array.isArray(value) && depth < 2)
    return (
      '{\n' +
      Object.entries(value)
        .filter(([, v]) => v !== undefined)
        .map(([k, v]) => pad + ' ' + JSON.stringify(k) + ': ' + text(v, depth + 1))
        .join(',\n') +
      '\n' + pad + '}'
    )
  return JSON.stringify(value)
}

export function save(name, data, places = 4) {
  const file = join(root, 'Data/world', name)
  mkdirSync(join(file, '..'), { recursive: true })
  writeFileSync(file, text(round({ space, ...data }, places)) + '\n')
  console.log('wrote Data/world/' + name)
}
