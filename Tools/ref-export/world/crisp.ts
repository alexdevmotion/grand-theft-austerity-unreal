// The original paints its atlases on canvases at a size a browser can afford. Everything on them is vector work,
// so painting on a larger sheet gives sharper bricks, posters and lettering for free.
const K = 2
const limit = 4096
const factor = new WeakMap<HTMLCanvasElement, number>()
const size = new WeakMap<HTMLCanvasElement, { width: number; height: number }>()
const proto = HTMLCanvasElement.prototype
const physical = { width: Object.getOwnPropertyDescriptor(proto, 'width')!, height: Object.getOwnPropertyDescriptor(proto, 'height')! }

export const scaleOf = (c: HTMLCanvasElement) => factor.get(c) ?? 1
export const physicalSize = (c: HTMLCanvasElement) => [physical.width.get!.call(c), physical.height.get!.call(c)] as [number, number]
/** Canvases whose pixels are read back or are huge already keep their size. */
const k = (c: HTMLCanvasElement) => (c.id === 'world' ? 1 : K)

for (const side of ['width', 'height'] as const)
  Object.defineProperty(proto, side, {
    get(this: HTMLCanvasElement) { return size.get(this)?.[side] ?? physical[side].get!.call(this) },
    set(this: HTMLCanvasElement, v: number) {
      const s = size.get(this) ?? { width: 300, height: 150 }
      s[side] = v
      size.set(this, s)
      const f = v > limit ? 1 : k(this)
      factor.set(this, f)
      physical[side].set!.call(this, Math.round(v * f))
      const g = drawn.get(this)
      if (g) base(g, f)
    },
  })

const drawn = new WeakMap<HTMLCanvasElement, CanvasRenderingContext2D>()
const G = CanvasRenderingContext2D.prototype
const set = G.setTransform, blur = Object.getOwnPropertyDescriptor(G, 'shadowBlur')!, image = G.drawImage
const base = (g: CanvasRenderingContext2D, f: number) => (set as any).call(g, f, 0, 0, f, 0, 0)
const get = proto.getContext as any
proto.getContext = function (this: HTMLCanvasElement, kind: string, options?: any) {
  const g = get.call(this, kind, options)
  if (kind === '2d' && g && !drawn.has(this)) {
    drawn.set(this, g)
    base(g, scaleOf(this))
  }
  return g
} as any
G.setTransform = function (this: CanvasRenderingContext2D, ...a: any[]) {
  const f = scaleOf(this.canvas)
  if (typeof a[0] === 'object') return (set as any).call(this, new DOMMatrix([f, 0, 0, f, 0, 0]).multiply(a[0]))
  ;(set as any).call(this, ...a.map((v) => v * f))
} as any
G.resetTransform = function (this: CanvasRenderingContext2D) { base(this, scaleOf(this.canvas)) }
Object.defineProperty(G, 'shadowBlur', { get: blur.get, set(this: CanvasRenderingContext2D, v: number) { blur.set!.call(this, v * scaleOf(this.canvas)) } })
G.drawImage = function (this: CanvasRenderingContext2D, img: any, ...a: number[]) {
  const f = img instanceof HTMLCanvasElement ? scaleOf(img) : 1
  if (f === 1) return (image as any).call(this, img, ...a)
  if (a.length === 8) return (image as any).call(this, img, a[0] * f, a[1] * f, a[2] * f, a[3] * f, a[4], a[5], a[6], a[7])
  return (image as any).call(this, img, a[0], a[1], a[2] ?? img.width, a[3] ?? img.height)
} as any
