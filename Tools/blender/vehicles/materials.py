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
    'Water': ((0.5, 0.72, 0.78), 0.0, 0.03, 'glass'),
    'GlassDark': ((0.1, 0.12, 0.12), 0.0, 0.03, 'glass'),
    'Mirror': ((0.85, 0.87, 0.9), 1.0, 0.02, None),
    'Reflector': ((0.92, 0.92, 0.9), 1.0, 0.12, None),
    'LensHead': ((0.96, 0.97, 0.95), 0.0, 0.05, 'glass'),
    'LensFog': ((1.0, 0.62, 0.1), 0.0, 0.08, 'glass'),
    'LensTail': ((0.62, 0.012, 0.008), 0.0, 0.1, 'lens'),
    'LensAmber': ((0.9, 0.23, 0.01), 0.0, 0.1, 'lens'),
    'LensReverse': ((0.92, 0.9, 0.86), 0.0, 0.1, 'lens'),
    'LampBulb': (None, 0.0, 0.3, 'bulb'),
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
        c = n.new('ShaderNodeVertexColor')
        c.layer_name = 'Color'
        a = n.new('ShaderNodeGamma')
        a.inputs[1].default_value = 2.2
        t.links.new(c.outputs[0], a.inputs[0])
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
            tr.inputs[0].default_value = (*[0.82 + 0.1 * c for c in base], 1) if name == 'Glass' else (0.9, 0.42, 0.03, 1) if name == 'LensFog' else (0.92, 0.93, 0.92, 1) if name == 'LensHead' else (0.55, 0.74, 0.8, 1) if name == 'Water' else (0.25, 0.28, 0.28, 1)
            gl = n.new('ShaderNodeBsdfGlossy')
            gl.inputs['Roughness'].default_value = 0.01
            # Schlick from the facing angle: a Fresnel node would see total reflection from inside a pane.
            lw = n.new('ShaderNodeLayerWeight')
            lw.inputs[0].default_value = 0.5
            power = n.new('ShaderNodeMath')
            power.operation = 'POWER'
            power.inputs[1].default_value = 5
            fr = n.new('ShaderNodeMath')
            fr.operation = 'MULTIPLY_ADD'
            fr.inputs[1].default_value, fr.inputs[2].default_value = 0.96, 0.04
            t.links.new(lw.outputs['Facing'], power.inputs[0])
            t.links.new(power.outputs[0], fr.inputs[0])
            t.links.new(fr.outputs[0], mix.inputs[0])
            t.links.new(tr.outputs[0], mix.inputs[1])
            t.links.new(gl.outputs[0], mix.inputs[2])
            t.links.new(mix.outputs[0], n['Material Output'].inputs[0])
    if extra == 'lens' or name in ('LensHead', 'LensFog'):
        uv = n.new('ShaderNodeUVMap')
        uv.uv_map = 'UV0'
        tex = n.new('ShaderNodeTexWave')
        tex.inputs['Scale'].default_value = 22
        bump = n.new('ShaderNodeBump')
        bump.inputs['Strength'].default_value = 0.6
        bump.inputs['Distance'].default_value = 0.002
        t.links.new(uv.outputs[0], tex.inputs['Vector'])
        t.links.new(tex.outputs['Fac'], bump.inputs['Height'])
        t.links.new(bump.outputs[0], bsdf.inputs['Normal'])
        if extra == 'glass':
            t.links.new(bump.outputs[0], gl.inputs['Normal'])
            t.links.new(bump.outputs[0], lw.inputs['Normal'])
    if extra == 'bulb':
        c = n.new('ShaderNodeVertexColor')
        c.layer_name = 'Color'
        a = n.new('ShaderNodeGamma')
        a.inputs[1].default_value = 2.2
        t.links.new(c.outputs[0], a.inputs[0])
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
