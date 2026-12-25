"""Small printed sheets, one per car, cut out of the reference's big atlas."""
import numpy as np

from meshlib import REF, ROOT

ART = ROOT / 'SourceArt/Vehicles'
PAD = 6
_atlas = {}


def atlas(name):
    """The atlas as bytes, top row first. Cached, because the big one is 96 megapixels."""
    if name not in _atlas:
        store = REF / (name.split('.')[0] + '.npy')
        if not store.exists() or store.stat().st_mtime < (REF / name).stat().st_mtime:
            import bpy
            im = bpy.data.images.load(str(REF / name))
            im.colorspace_settings.name = 'Non-Color'
            w, h = im.size
            px = np.empty(w * h * 4, np.float32)
            im.pixels.foreach_get(px)
            np.save(store, (px.reshape(h, w, 4)[::-1] * 255 + 0.5).astype(np.uint8))
            bpy.data.images.remove(im)
        _atlas[name] = np.load(store, mmap_mode='r')
    return _atlas[name]


def write(path, px):
    """RGBA bytes, top row first, to PNG."""
    import bpy
    h, w = px.shape[:2]
    im = bpy.data.images.new('sheet', w, h, alpha=True)
    im.alpha_mode = 'CHANNEL_PACKED'
    im.pixels.foreach_set((px[::-1].astype(np.float32) / 255).ravel())
    path.parent.mkdir(parents=True, exist_ok=True)
    im.filepath_raw = str(path)
    im.file_format = 'PNG'
    im.save()
    bpy.data.images.remove(im)


def picture(name):
    """A drawing from Tools/ref-export/vehicles-prints.mjs, as bytes."""
    import bpy
    im = bpy.data.images.load(str(REF.parent / 'prints' / f'{name}.png'))
    im.colorspace_settings.name = 'Non-Color'
    w, h = im.size
    px = np.empty(w * h * 4, np.float32)
    im.pixels.foreach_get(px)
    bpy.data.images.remove(im)
    return (px.reshape(h, w, 4)[::-1] * 255 + 0.5).astype(np.uint8)


class Sheet:
    def __init__(self, slug, name):
        self.slug, self.name = slug, name
        self.boxes, self.seen = [], {}

    def add(self, source, piece):
        """Reserve the pixels a piece uses. Returns a handle for `place`."""
        a = atlas(source)
        h, w = a.shape[:2]
        uv = piece.uv.reshape(-1, 2)
        lo, hi = uv.min(0), uv.max(0)
        x0, x1 = int(np.floor(lo[0] * w)), int(np.ceil(hi[0] * w))
        y0, y1 = int(np.floor((1 - hi[1]) * h)), int(np.ceil((1 - lo[1]) * h))
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(max(x1, x0 + 1), w), min(max(y1, y0 + 1), h)
        key = (source, x0, y0, x1, y1)
        if key not in self.seen:
            self.seen[key] = len(self.boxes)
            self.boxes.append(dict(src=a, w=w, h=h, x0=x0, y0=y0, x1=x1, y1=y1))
        return self.seen[key]

    def custom(self, pixels):
        """A sheet of our own, such as a number plate."""
        h, w = pixels.shape[:2]
        self.boxes.append(dict(src=pixels, w=w, h=h, x0=0, y0=0, x1=w, y1=h))
        return len(self.boxes) - 1

    def pack(self, limit=2048):
        if not self.boxes:
            return
        order = sorted(range(len(self.boxes)), key=lambda i: self.boxes[i]['y0'] - self.boxes[i]['y1'])
        area = sum((b['x1'] - b['x0'] + 2 * PAD) * (b['y1'] - b['y0'] + 2 * PAD) for b in self.boxes)
        wide = max(b['x1'] - b['x0'] for b in self.boxes) + 2 * PAD
        side = 256
        while side < wide or side * side < area * 1.05:
            side *= 2
        side = max(side, 256)
        x = y = row = 0
        for i in order:
            b = self.boxes[i]
            w, h = b['x1'] - b['x0'] + 2 * PAD, b['y1'] - b['y0'] + 2 * PAD
            if x + w > side:
                x, y, row = 0, y + row, 0
            b['at'] = (x + PAD, y + PAD)
            x, row = x + w, max(row, h)
        tall = 64
        while tall < y + row:
            tall *= 2
        out = np.zeros((tall, side, 4), np.uint8)
        for b in self.boxes:
            px, py = b['at']
            cut = np.asarray(b['src'][b['y0']:b['y1'], b['x0']:b['x1']])
            cut = np.pad(cut, ((PAD, PAD), (PAD, PAD), (0, 0)), 'edge')
            out[py - PAD:py - PAD + cut.shape[0], px - PAD:px - PAD + cut.shape[1]] = cut
        # Letters fade to the ink colour around them, not to black.
        a = out[..., 3:]
        if (a == 0).any() and (a > 0).any():
            clear = a[..., 0] == 0
            rgb = out[..., :3].astype(np.float32)
            weight = (a > 0).astype(np.float32)
            acc, w = rgb * weight, weight.copy()
            for shift in (1, 2, 4):
                for ax in (0, 1):
                    acc = acc + np.roll(acc, shift, ax) + np.roll(acc, -shift, ax)
                    w = w + np.roll(w, shift, ax) + np.roll(w, -shift, ax)
            out[..., :3][clear] = np.clip(acc / np.maximum(w, 1e-6), 0, 255)[clear].astype(np.uint8)
        self.size = (side, tall)
        path = ART / self.slug / f'{self.name}.png'
        write(path, out)
        import materials
        materials.IMAGES[f'Print:{self.name}'] = materials.IMAGES[f'Dial:{self.name}'] = path

    def place(self, piece, handle):
        b = self.boxes[handle]
        W, H = self.size
        uv = piece.uv
        px = uv[..., 0] * b['w'] - b['x0'] + b['at'][0]
        py = (1 - uv[..., 1]) * b['h'] - b['y0'] + b['at'][1]
        piece.uv = np.stack([px / W, 1 - py / H], -1)
