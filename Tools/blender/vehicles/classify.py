"""Turn the original's painted primitives into material families and parts."""
import numpy as np

from meshlib import Piece, srgb

VIOLET = 0x604867


def lum(c):
    return (0.3 * ((c >> 16) & 255) + 0.59 * ((c >> 8) & 255) + 0.11 * (c & 255)) / 255


def hue(c):
    r, g, b = (c >> 16) & 255, (c >> 8) & 255, c & 255
    return r, g, b


CABIN = {'runningGear', 'cockpit', 'classic-dashboard', 'classic-fascias', 'period-dashboard', 'period-fascias', 'sport-dashboard',
         'sport-fascias', 'rally-dashboard', 'truck-cockpit', 'aro-cab', 'van-cab', 'keepsake', 'prize', 'holiday'}


def family(p, paint, second=None):
    f, c = p.finish, p.color
    r, g, b = hue(c)
    if f >= 7.5:
        return 'Rim' if lum(c) > 0.3 else 'Steel'
    if f <= -0.95:
        return None
    if f < -0.4:
        return None
    if f >= 3.7:
        return 'BeaconBlue' if b > r else 'BeaconRed'
    if f >= 2.9:
        return 'LensHead'
    if f >= 2.15:
        return 'LensAmber' if r > 1.4 * b and g < 0.86 * r else 'LensReverse'
    if f >= 1.95:
        return 'LensTail' if r > 1.6 * g else 'LensReverse'
    if f >= 1.3:
        return 'LensFog' if r > 2 * b and p.dims[0] > 0.05 and p.dims[1] > 0.05 and not p.files & CABIN else 'Bulb'
    if 0.69 < f < 0.95:
        return 'Glass'
    if 0.19 < f < 0.36:
        if c == paint:
            return 'Paint'
        if c == second:
            return 'PaintB'
        if lum(c) < 0.14:
            return 'Plastic'
        return 'Enamel'
    if f >= 0.36:
        return 'Chrome' if lum(c) > 0.42 and max(r, g, b) - min(r, g, b) < 48 else 'Steel'
    if c == paint and not (p.files & CABIN):
        return 'Paint'
    if p.files & {'runningGear'}:
        return 'Vinyl'
    return 'Plastic' if lum(c) > 0.13 else 'Rubber'


def lens_part(p, fam, eave):
    """Breakable lenses are separate meshes, one per corner and lamp."""
    front = p.mid[2] < 0
    side = 'L' if p.mid[0] < 0 else 'R'
    if fam == 'LensHead':
        return f'LampHead{side}' if front else f'LampRear{side}'
    if fam == 'LensFog':
        return f'LampFog{side}' if front else None
    if fam == 'LensAmber':
        return f'LampIndicatorF{side}' if front else f'LampIndicatorR{side}'
    if fam == 'LensReverse':
        return f'LampReverse{side}' if not front else f'LampHead{side}'
    if fam == 'LensTail':
        return f'LampTail{side}'
    return None
