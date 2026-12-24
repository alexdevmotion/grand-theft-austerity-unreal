// A document with just enough canvas for the original's sign writers, drawn
// at several times the browser's resolution.
import { createRequire } from 'node:module'
import { resolve } from 'node:path'

const home = process.env.VEHICLES_NODE ?? resolve(import.meta.dirname, '../../Local/vehicles-node')
const require = createRequire(resolve(home, 'package.json'))
const { createCanvas, GlobalFonts } = require('@napi-rs/canvas')
export { createCanvas, GlobalFonts }

export function install(scale, fonts = []) {
  for (const [path, family] of fonts) GlobalFonts.registerFromPath(path, family)
  class Sheet {
    #w = 300
    #h = 150
    real = null
    ctx = null
    get width() { return this.#w }
    set width(v) { this.#w = v; this.real = null }
    get height() { return this.#h }
    set height(v) { this.#h = v; this.real = null }
    getContext() {
      if (this.real) return this.ctx
      this.real = createCanvas(Math.round(this.#w * scale), Math.round(this.#h * scale))
      const ctx = this.real.getContext('2d')
      ctx.scale(scale, scale)
      const draw = ctx.drawImage.bind(ctx)
      ctx.drawImage = (image, ...a) => {
        if (!(image instanceof Sheet)) return draw(image, ...a)
        if (a.length === 8) return draw(image.real, a[0] * scale, a[1] * scale, a[2] * scale, a[3] * scale, a[4], a[5], a[6], a[7])
        return draw(image.real, a[0], a[1], a[2] ?? image.width, a[3] ?? image.height)
      }
      this.ctx = ctx
      return ctx
    }
  }
  globalThis.document = { createElement: () => new Sheet(), fonts: { load: async () => [], ready: Promise.resolve() } }
}
