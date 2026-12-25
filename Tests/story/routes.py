"""Plans walks round the world's collision boxes and drives along its lanes, in the original's metres."""
import heapq, json, math, os

class World:
    def __init__(self, root):
        read = lambda name: json.load(open(os.path.join(root, 'Data/world', name)))
        self.anchors, self.roads = read('anchors.json'), read('roads.json')
        self.boxes = read('collision.json')['fixed']
        self.lanes = {l['id']: l for l in self.roads['lanes']}
        self.next = {}
        for t in self.roads['turns']:
            if t.get('turn') != 'uturn': self.next.setdefault(t['from'], []).append((t['to'], t['pts']))

    def solid(self, x0, x1, z0, z1, floor=0.0, pad=0.45):
        found = []
        for b in self.boxes:
            x, y, z, w, h, d, yaw = b[:7]
            if y > floor + 1.7 or y + h < floor + 0.35: continue
            r = math.hypot(w, d) / 2 + pad
            if x + r < x0 or x - r > x1 or z + r < z0 or z - r > z1: continue
            found.append((x, z, w / 2 + pad, d / 2 + pad, math.cos(yaw), math.sin(yaw)))
        return found

    @staticmethod
    def hit(found, x, z):
        for bx, bz, w, d, c, s in found:
            dx, dz = x - bx, z - bz
            if abs(dx * c - dz * s) < w and abs(dx * s + dz * c) < d: return True
        return False

    def walk(self, a, b, floor=0.0, pad=0.45, near=0.6, step=0.4, margin=30):
        x0, x1 = min(a[0], b[0]) - margin, max(a[0], b[0]) + margin
        z0, z1 = min(a[1], b[1]) - margin, max(a[1], b[1]) + margin
        found = self.solid(x0, x1, z0, z1, floor, pad)
        cell = lambda p: (round((p[0] - x0) / step), round((p[1] - z0) / step))
        at = lambda c: (x0 + c[0] * step, z0 + c[1] * step)
        start, seen, came = cell(a), {}, {}
        cache = {}
        def free(c):
            if c not in cache: cache[c] = not self.hit(found, *at(c))
            return cache[c]
        cost = {start: 0}; heap = [(math.dist(a, b), start)]; best = None
        while heap:
            _, c = heapq.heappop(heap)
            if c in seen: continue
            seen[c] = 1
            p = at(c)
            if math.dist(p, b) <= near: best = c; break
            for i in (-1, 0, 1):
                for j in (-1, 0, 1):
                    n = (c[0] + i, c[1] + j)
                    if n == c or n in seen: continue
                    q = at(n)
                    if not (x0 < q[0] < x1 and z0 < q[1] < z1): continue
                    if not free(n) and math.dist(q, a) > 1.2: continue
                    g = cost[c] + math.hypot(i, j) * step
                    if g < cost.get(n, 1e9):
                        cost[n] = g; came[n] = c
                        heapq.heappush(heap, (g + math.dist(q, b), n))
        if best is None: return None
        way = [best]
        while way[-1] != start: way.append(came[way[-1]])
        way = [at(c) for c in reversed(way)]
        out, i = [], 0
        while i < len(way) - 1:
            j = len(way) - 1
            while j > i + 1 and any(self.hit(found, way[i][0] + (way[j][0] - way[i][0]) * k / 40, way[i][1] + (way[j][1] - way[i][1]) * k / 40) for k in range(1, 40)): j -= 1
            out.append(way[j]); i = j
        return out

    def nearest(self, p, heading=None):
        best = (1e9, None, 0)
        for id, l in self.lanes.items():
            pts = l['pts']
            for i, q in enumerate(pts):
                n, m = pts[min(i + 1, len(pts) - 1)], pts[max(i - 1, 0)]
                d = math.dist((q[0], q[-1]), p)
                if heading is not None:
                    dx, dz = n[0] - m[0], n[-1] - m[-1]; r = math.hypot(dx, dz) or 1
                    d += 6 * (1 - (dx * heading[0] + dz * heading[1]) / r)
                if d < best[0]: best = (d, id, i)
        return best

    def drive(self, a, b, heading=None):
        _, first, i = self.nearest(a, heading); _, last, j = self.nearest(b)
        length = lambda pts: sum(math.dist((p[0], p[-1]), (q[0], q[-1])) for p, q in zip(pts, pts[1:]))
        if first == last and i < j: return [(p[0], p[-1]) for p in self.lanes[first]['pts'][i:j + 1]]
        cost, came, heap, done = {first: 0}, {}, [(0, first)], set()
        while heap:
            g, l = heapq.heappop(heap)
            if l in done: continue
            done.add(l)
            if l == last and l in came: break
            for n, pts in self.next.get(l, []):
                h = g + length(pts) + length(self.lanes[n]['pts'])
                if h < cost.get(n, 1e9) or (n == last and n not in came): cost[n] = h; came[n] = (l, pts); heapq.heappush(heap, (h, n))
        if last not in came: return None
        way, l = [], last
        while True:
            way.append(l)
            if l == first and len(way) > 1 or l not in came: break
            l = came[l][0]
        way.reverse()
        pts = [(p[0], p[-1]) for p in self.lanes[first]['pts'][i:]]
        for l in way[1:]:
            pts += [(p[0], p[-1]) for p in came[l][1]]
            lane = [(p[0], p[-1]) for p in self.lanes[l]['pts']]
            pts += lane[:j + 1] if l == last else lane
        out = [pts[0]]
        for p in pts[1:]:
            if math.dist(p, out[-1]) > 0.5: out.append(p)
        return out
