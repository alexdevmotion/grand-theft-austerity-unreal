// Records the original's pocket and factory with random deals and decisions.
//   cd "$GTA_REFERENCE" && node --experimental-transform-types <this file> > Tests/sim/original/life.txt
import { pathToFileURL } from 'node:url'
const from = (path) => import(pathToFileURL(process.cwd() + '/src/life/' + path))
const { Pocket, items } = await from('pocket.ts')
const { Shift, shipment } = await from('shift.ts')
const { rack } = await from('unirea.ts')

let seed = +(process.argv[2] ?? 1989)
const random = () => (seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296
const upTo = (n) => Math.floor(random() * n)
const n = (x) => +x.toFixed(9)

// action, highest arg, weight, what the original does
const deals = [
  [1, 10, 8, (p, a) => p.buy(items[a])],
  [2, 10, 6, (p, a) => p.eat(items[a])],
  [3, 1, 1, (p) => p.post('', 0, { kit: -1 })],
  [4, 3, 2, (p, a) => p.collect('ration', a)],
  [5, 2, 2, (p, a) => p.collect('fruit', a)],
  [6, 130, 3, (p, a, v) => p.work('Uzina', a, !!v)],
  [7, 1, 2, (p) => p.deliver()],
  [8, 12, 4, (p, a) => p.collectGlass(a)],
  [9, 2, 2, (p, a) => p.returnGlass(!!a)],
  [10, 1, 1, (p) => p.buySpanner()],
  [11, 1, 1, (p) => p.buySignal()],
  [12, 1, 1, (p) => p.findSignal()],
  [13, 1, 2, (p) => p.fireSignal()],
  [14, 8, 2, (p, a, v) => p.wear(rack[a], !!v)],
  [15, 1, 1, (p) => p.household('radio')],
  [16, 1, 1, (p) => p.household('pot')],
  [17, 0, 3, (p, a) => p.saveAtCec(a)],
  [18, 6, 2, (p, a) => p.stampPassbook(a)],
  [19, 4, 1, (p, a) => p.read(a)],
  [20, 8, 1, (p, a) => p.visit(a)],
  [21, 20, 3, (p, a) => p.photograph(a)],
  [22, 4, 1, (p, a, v) => p.reachMetro(a, !!v)],
  [23, 4, 2, (p, a) => p.recoverParcel(a)],
  [24, 4, 2, (p, a) => p.returnParcel(a)],
  [25, 2, 2, (p, a) => p.prepare(!!a)],
  [26, 1, 2, (p) => p.share()],
  [27, 1, 1, (p) => p.feast()],
  [28, 3, 1, (p, a) => p.serve(a)],
  [30, 2, 1, (p, a, v) => p.finishSunday(a, v)],
].flatMap((d) => Array(d[2]).fill(d))

console.log('# pocket: action arg value done | lei savings bag*10 empties collected ration fruit shifts perfect spanner signal flares radio pot packed dinners outfits wearing papers visits prints travel metro returned portions sundays parcel baskets ignat passbook')
for (let life = 0; life < 12; life++) {
  const p = new Pocket()
  console.log('new')
  for (let i = 0; i < 250; i++) {
    const [action, most, , run] = deals[upTo(deals.length)]
    const arg = action === 17 ? [50, 200, -50, -p.book.savings, 1000][upTo(5)] : action === 6 ? 1 + upTo(most) : upTo(most)
    const value = action === 30 ? upTo(232) : upTo(2)
    if (action === 1 && !['bread', 'milk', 'orange', 'oil', 'tinned', 'cake', 'fizz', 'coffee', 'pork', 'kit'].includes(items[arg])) throw arg
    const done = run(p, arg, value)
    const b = p.book
    console.log(
      ['p', action, arg, value, +!!done, b.lei, b.savings, ...items.map((id) => b.bag[id]), b.empties, b.collected, +b.ration, +b.fruit,
        b.shifts, b.checks, +p.hasSpanner, +b.signal, b.flares, +b.radio, +b.pot, +b.packed, b.dinners, b.outfits, rack.indexOf(b.wearing),
        b.papers, b.visits, b.prints, b.travelPrints, b.metro, b.returned, b.portions, b.sundays, b.parcel, b.baskets, +b.ignat, b.passbook].join(' ')
    )
  }
}

console.log('# shift: line sequence, then decisions: verdict steps | index passed correct streak decisions pointer band half net complete')
const dt = 0.0163
for (let s = 0; s < 24; s++) {
  const line = s % 2 ? 'press' : 'inspection'
  const shift = new Shift(line, s)
  console.log(['s', s % 2, s, ...shipment(s).flatMap((x) => [x.diameter, x.holes, n(x.target), n(x.speed)])].join(' '))
  while (!shift.complete) {
    let waited = 0
    const steps = upTo(random() < 0.12 ? 400 : 90)
    for (let i = 0; i < steps; i++) shift.tick(dt)
    // Two thirds of the time do the right thing.
    const well = random() < 0.67
    const p = shift.part
    const verdict = line === 'press' ? 'stamp' : (p.holes === 4 && Math.abs(64 - p.diameter) <= 2) === well ? 'pass' : 'return'
    if (line === 'press' && well) for (let i = 0; i < 400 && !shift.linedUp && !shift.complete; i++) (shift.tick(dt), waited++)
    shift.decide(verdict)
    console.log(
      ['d', steps + waited, ['pass', 'return', 'stamp'].indexOf(verdict), shift.index, shift.passed, shift.correct, shift.streak, shift.decisions,
        n(shift.pointer), n(shift.part.target), n(shift.tolerance), shift.salary.net, +shift.complete].join(' ')
    )
  }
}
