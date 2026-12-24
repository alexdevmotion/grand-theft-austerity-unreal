import { roadEdge } from '/src/outer.ts'

export const kerb = 0.12
const mod = (a: number, n: number) => ((a % n) + n) % n

/** Signed metres to the edge of the asphalt, negative on the road. The old grid has 16 m streets and rounded corners. */
export function edge(x: number, z: number) {
  const r = Math.max(Math.abs(x), Math.abs(z))
  if (r <= 408) {
    const a = Math.abs(mod(x, 100) - 50) - 40, b = Math.abs(mod(z, 100) - 50) - 40
    const d = Math.hypot(Math.max(a, 0), Math.max(b, 0)) + Math.min(Math.max(a, b), 0) - 2
    return -d
  }
  return Math.min(r - 408, roadEdge(x, z))
}
