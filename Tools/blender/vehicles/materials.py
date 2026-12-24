"""Slot materials. The names are the contract with Unreal, the shading is only
for judging the work in Blender."""
import bpy

from meshlib import srgb

PAINT = {}
IMAGES = {}
# base colour (or None for the vertex tint), metallic, roughness, extra
FAMILIES = {
    'Paint': (None, 0.0, 0.28, 'coat'),
    'PaintB': (None, 0.0, 0.3, 'coat'),
    'Enamel': (None, 0.0, 0.35, 'coat'),
    'Chrome': ((0.78, 0.78, 0.77), 1.0, 0.08, None),
    'Steel': (None, 0.75, 0.42, None),
    'Rim': (None, 0.35, 0.36, None),
    'Rubber': (None, 0.0, 0.72, None),
    'Tyre': (None, 0.0, 0.86, None),
    'Plastic': (None, 0.0, 0.52, None),
    'Vinyl': (None, 0.0, 0.55, 'grain'),
    'Cloth': (None, 0.0, 0.95, 'weave'),
    'Carpet': (None, 0.0, 1.0, 'weave'),
    'Wood': (None, 0.0, 0.3, 'coat'),
    'Bakelite': (None, 0.0, 0.18, 'coat'),
    'Glass': ((0.86, 0.93, 0.9), 0.0, 0.02, 'glass'),
    'GlassDark': ((0.1, 0.12, 0.12), 0.0, 0.03, 'glass'),
    'Mirror': ((0.85, 0.87, 0.9), 1.0, 0.02, None),
    'Reflector': ((0.92, 0.92, 0.9), 1.0, 0.12, None),
    'LensHead': ((0.96, 0.97, 0.95), 0.0, 0.05, 'lens'),
    'LensFog': ((1.0, 0.72, 0.2), 0.0, 0.08, 'lens'),
    'LensTail': ((0.62, 0.012, 0.008), 0.0, 0.1, 'lens'),
    'LensAmber': ((0.9, 0.23, 0.01), 0.0, 0.1, 'lens'),
    'LensReverse': ((0.92, 0.9, 0.86), 0.0, 0.1, 'lens'),
    'Bulb': (None, 0.0, 0.3, 'bulb'),
    'BeaconBlue': ((0.01, 0.06, 0.8), 0.0, 0.08, 'lens'),
    'BeaconRed': ((0.7, 0.01, 0.01), 0.0, 0.08, 'lens'),
    'Under': (None, 0.0, 0.9, None),
    'Shadow': ((0.004, 0.004, 0.004), 0.0, 1.0, None),
}


def material(name):
    """`Family` or `Family:image` for printed surfaces."""
    m = bpy.data.materials.get(name)
    if m:
        return m
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    n = t.nodes
    bsdf = n.get('Principled BSDF')
    if name.startswith('Print') or name.startswith('Dial'):
        path = IMAGES.get(name)
        if path:
            img = n.new('ShaderNodeTexImage')
            img.image = bpy.data.images.load(str(path), check_existing=True)
            uv = n.new('ShaderNodeUVMap')
            uv.uv_map = 'UV0'
            t.links.new(uv.outputs[0], img.inputs[0])
            t.links.new(img.outputs[0], bsdf.inputs['Base Color'])
            if name.startswith('Print') and name.endswith('A'):
                t.links.new(img.outputs[1], bsdf.inputs['Alpha'])
            if name.startswith('Dial'):
                t.links.new(img.outputs[0], bsdf.inputs['Emission Color'])
                bsdf.inputs['Emission Strength'].default_value = 0.35
        bsdf.inputs['Roughness'].default_value = 0.4
        m.use_backface_culling = False
        return m
    base, metal, rough, extra = FAMILIES[name]
    if base is None:
        a = n.new('ShaderNodeVertexColor')
        a.layer_name = 'Color'
        t.links.new(a.outputs[0], bsdf.inputs['Base Color'])
    else:
        bsdf.inputs['Base Color'].default_value = (*base, 1)
    bsdf.inputs['Metallic'].default_value = metal
    bsdf.inputs['Roughness'].default_value = rough
    if extra == 'coat':
        bsdf.inputs['Coat Weight'].default_value = 0.6
        bsdf.inputs['Coat Roughness'].default_value = 0.06
    if extra in ('glass', 'lens'):
        bsdf.inputs['Transmission Weight'].default_value = 1.0 if extra == 'glass' else 0.85
        bsdf.inputs['IOR'].default_value = 1.45 if extra == 'glass' else 1.3
        # Thin panes: a straight-through mix keeps the cabin readable.
        if extra == 'glass':
            mix = n.new('ShaderNodeMixShader')
            tr = n.new('ShaderNodeBsdfTransparent')
            tr.inputs[0].default_value = (*[0.82 + 0.1 * c for c in base], 1) if name == 'Glass' else (0.25, 0.28, 0.28, 1)
            gl = n.new('ShaderNodeBsdfGlossy')
            gl.inputs['Roughness'].default_value = 0.01
            fr = n.new('ShaderNodeFresnel')
            fr.inputs[0].default_value = 1.5
            t.links.new(fr.outputs[0], mix.inputs[0])
            t.links.new(tr.outputs[0], mix.inputs[1])
            t.links.new(gl.outputs[0], mix.inputs[2])
            t.links.new(mix.outputs[0], n['Material Output'].inputs[0])
    if extra == 'bulb':
        a = n.new('ShaderNodeVertexColor')
        a.layer_name = 'Color'
        t.links.new(a.outputs[0], bsdf.inputs['Emission Color'])
        bsdf.inputs['Emission Strength'].default_value = 0.6
    if extra in ('grain', 'weave'):
        uv = n.new('ShaderNodeUVMap')
        uv.uv_map = 'UV0'
        tex = n.new('ShaderNodeTexVoronoi' if extra == 'grain' else 'ShaderNodeTexWave')
        tex.inputs['Scale'].default_value = 420 if extra == 'grain' else 160
        bump = n.new('ShaderNodeBump')
        bump.inputs['Strength'].default_value = 0.25
        bump.inputs['Distance'].default_value = 0.0006
        t.links.new(uv.outputs[0], tex.inputs['Vector'])
        t.links.new(tex.outputs['Distance' if extra == 'grain' else 'Fac'], bump.inputs['Height'])
        t.links.new(bump.outputs[0], bsdf.inputs['Normal'])
    return m
