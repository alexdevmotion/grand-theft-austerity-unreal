"""Master materials and instances of the world. Every mesh section is named after what it is made of, see SECTIONS."""
import json
import os
import re
import unreal
from import_glb import ROOT, asset, library, say, texture
from graph import Graph, P, S, collection, instance

HOME = '/Game/World/Materials'
TEX = '/Game/World/Textures'

# Shared HLSL. Original coordinates: x east, z south, metres.
COMMON = r'''
struct F {
  static float hash(float2 p) { p = frac(p * float2(.1031, .1030)); p += dot(p, p.yx + 33.33); return frac((p.x + p.y) * p.x * 7.13); }
  static float noise(float2 p) {
    float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y);
  }
  static float fbm(float2 p) { return noise(p) * .53 + noise(p * 2.17 + 7.3) * .28 + noise(p * 4.41 + 3.1) * .19; }
  static float3 bump(float4 t, float k) { float2 n = (t.rg * 2 - 1) * k; return normalize(float3(n, sqrt(saturate(1 - dot(n, n))))); }
  static float3 paint(float3 v) { float3 l = v <= .04045 ? v / 12.92 : pow((v + .055) / 1.055, 2.4); return pow(max(l, 0), 2.2) * 2; }
  static float2 ripple(float2 p, float t) {
    float2 c = floor(p), f = frac(p); float2 h = float2(hash(c), hash(c + 17.7)); float2 d = f - (.25 + .5 * h);
    float s = frac(t * (1.1 + .4 * h.x) + h.y * 7); float r = length(d); float w = (r - s * .3) * 60;
    return d / max(r, .01) * sin(w) * exp2(-w * w * .16) * (1 - s);
  }
} f;
'''

SURFACE = COMMON + r'''
float2 uv = Metres / Tile;
if (Turn > .5) uv = uv.yx;
float3 tint = f.paint(Vertex.rgb);
float inside = 1 - Vertex.a;
float4 page = float4(1, 1, 1, 1);
#if SHEET
page = Texture2DSample(Sheet, SheetSampler, Place);
#endif
float3 scan = Texture2DSample(Diffuse, DiffuseSampler, uv).rgb;
float3 mean = max(Texture2DSampleLevel(Diffuse, DiffuseSampler, uv, 12).rgb, .02);
float3 arm = Texture2DSample(Arm, ArmSampler, uv).rgb;
float2 slow = Metres * .11 + Seed * 13.7;
float broad = f.fbm(slow * float2(1, .55));
float3 worn = lerp(float3(1, 1, 1), scan / mean, Detail);
float3 base = tint * page.rgb * worn;
float wall = saturate(1 - abs(Up) * 1.6);
// Rain runs down walls in streaks and leaves them darker for years.
float streak = f.noise(float2(Metres.x * 5.1, Metres.y * .23)) * f.noise(float2(Metres.x * 1.3 + 9, Metres.y * .08));
base *= lerp(1, .78 + .44 * broad, Grime);
base *= 1 - wall * Grime * .42 * smoothstep(.22, .62, streak) * (1 - inside);
float low = saturate(1 - Height / (.5 + broad * .9)) * (1 - inside);
base = lerp(base, base * float3(.42, .37, .31), low * Grime * .8);
float rough = saturate(lerp(.72, arm.g, .85) * RoughScale + .1 * (broad - .5));
float metal = Metallic * (Detail > .01 ? saturate(arm.b * 1.2 + .1) : 1);
float open = 1 - inside;
float wet = saturate(Wetness * open * lerp(.35 + .75 * smoothstep(.2, .55, streak), 1, saturate(Up)));
float porous = saturate(rough * 1.5 - .3) * (1 - metal);
base *= lerp(1, .52, wet * porous);
rough = lerp(rough, lerp(.42, .1, saturate(Up)), wet * .85);
Normal = f.bump(Texture2DSample(Bump, BumpSampler, uv), BumpScale * (1 - .5 * wet));
Rough = rough;
Metal = metal;
float lamp = smoothstep(.55, .95, page.r) * smoothstep(.2, .5, 1 - page.b / max(page.r, .01));
Glow = max(tint - 1, 0) * 40 + tint * page.rgb * (Shine * (.25 + .75 * Night) + Windows * lamp * Night) * Power;
Mask = page.a;
AO = lerp(1, arm.r, Detail);
return min(base, .92);
'''

GROUND = COMMON + r'''
float2 p = float2(World.y, -World.x) * .01;
float far = saturate(length(World - Eye) * .00012);
float broad = f.fbm(p * .21), mid = f.noise(p * 1.7), fine = f.noise(p * 11.3);
float patchy = f.fbm(p * .067 + 31);
float3 n = float3(0, 0, 1);
float3 base; float rough; float ao = 1; float tall = .5;
#if ROAD
  float2 a = p / 3.1, b = float2(p.x * .8 - p.y * .6, p.x * .6 + p.y * .8) / 4.7;
  float w = smoothstep(.42, .58, broad);
  float3 t = lerp(Texture2DSample(TarC, TarCSampler, a).rgb, Texture2DSample(TarC, TarCSampler, b).rgb, w);
  float3 r = lerp(Texture2DSample(TarR, TarRSampler, a).rgb, Texture2DSample(TarR, TarRSampler, b).rgb, w);
  n = f.bump(lerp(Texture2DSample(TarN, TarNSampler, a), Texture2DSample(TarN, TarNSampler, b), w), 1.15);
  tall = t.g;
  // Winter-worn asphalt, close to grey, with square repairs in fresher tar.
  base = lerp(dot(t, .333).xxx, t, .55) * .78;
  rough = r.g; ao = r.r;
  float2 cell = floor(p / float2(5.3, 7.1)); float2 q = frac(p / float2(5.3, 7.1));
  float h = f.hash(cell + 3.7);
  float2 half_ = .12 + .3 * float2(f.hash(cell + 9.1), f.hash(cell + 21.3));
  float2 c = abs(q - .5) - half_;
  float inPatch = step(.72, h) * (1 - smoothstep(0, .012, max(c.x, c.y)));
  float seam = step(.72, h) * (1 - smoothstep(0, .012, abs(max(c.x, c.y))));
  base = lerp(base, base * .55, inPatch); base = lerp(base, base * .3, seam);
  // Cracks follow the ridges of two noise fields.
  float2 wob = p + .5 * float2(mid, fine);
  float crack = max(1 - smoothstep(.0, .012 + far, abs(f.noise(wob * .43) - .5)), 1 - smoothstep(0, .02 + far, abs(f.noise(wob * 1.31 + 5) - .5)) * smoothstep(.5, .7, patchy));
  crack *= (1 - inPatch) * smoothstep(.38, .6, broad) * (1 - saturate(far * 3));
  base *= 1 - .72 * crack; n = normalize(n + float3(0, 0, 0));
  // Tyres polish two paths per lane and leave the crown and gutter dirty.
  float r0 = 8 - Edge;
  float track = max(1 - smoothstep(.12, .42, abs(abs(r0 - 2) - .74)), 1 - smoothstep(.12, .42, abs(abs(r0 - 5.6) - .74)));
  base *= 1 - .13 * track; rough = lerp(rough, rough * .82, track * .7);
  float gutter = 1 - smoothstep(.1, 1.1 + .5 * mid, Edge);
  base = lerp(base, float3(.052, .044, .035) * (.6 + fine * .8), gutter * .62);
  float oil = smoothstep(.71, .8, f.noise(p * .9 + 3)) * smoothstep(.5, .7, f.noise(p * 3.3)) * step(1, Edge);
  base *= 1 - .5 * oil; rough = lerp(rough, .35, oil * .6);
  // Dried road salt.
  float salt = smoothstep(.5, .8, f.fbm(p * .5 + 9) * .7 + .4 * (1 - track) * fine) * (1 - Wetness) * Salt;
  base = lerp(base, float3(.44, .44, .42), salt * .34);
  float low = smoothstep(.56, .66, patchy * .62 + broad * .36 + .10 * gutter + .06 * inPatch - .03);
  float hollow = saturate(low + gutter * smoothstep(.45, .6, mid * .5 + patchy * .5) * .9);
#else
  // Weights: grass, mud, sand over paving.
  float3 k = Vertex.rgb;
  float2 a = p / 2.6;
  float3 t = Texture2DSample(PaveC, PaveCSampler, a).rgb, r = Texture2DSample(PaveR, PaveRSampler, a).rgb;
  n = f.bump(Texture2DSample(PaveN, PaveNSampler, a), 1.1);
  base = lerp(dot(t, .333).xxx, t, .7) * (.62 + .4 * broad); rough = r.g; ao = r.r; tall = t.g;
  float2 g = p / 3.3;
  float3 mudC = Texture2DSample(MudC, MudCSampler, g).rgb;
  float soil = smoothstep(.3, .62, k.g + .5 * (mudC.g * 1.6 - .5) + .3 * (mid - .5)) * step(.02, k.g);
  base = lerp(base, mudC * (.55 + .5 * broad), soil);
  n = normalize(lerp(n, f.bump(Texture2DSample(MudN, MudNSampler, g), 1.2), soil));
  rough = lerp(rough, Texture2DSample(MudR, MudRSampler, g).g, soil);
  float2 h2 = p / 2.9;
  float3 grassC = Texture2DSample(GrassC, GrassCSampler, h2).rgb;
  float turf = smoothstep(.34, .6, k.r + .45 * (grassC.g * 2.2 - .4) + .35 * (mid - .5)) * step(.02, k.r);
  base = lerp(base, grassC * (.6 + .5 * broad), turf);
  n = normalize(lerp(n, f.bump(Texture2DSample(GrassN, GrassNSampler, h2), 1.3), turf));
  rough = lerp(rough, .92, turf);
  float2 s = p / 3.7;
  float3 sandC = Texture2DSample(SandC, SandCSampler, s).rgb;
  float dune = smoothstep(.4, .6, k.b);
  base = lerp(base, sandC * (.8 + .3 * broad), dune);
  n = normalize(lerp(n, f.bump(Texture2DSample(SandN, SandNSampler, s), 1), dune));
  rough = lerp(rough, .9, dune);
  float loose = max(max(soil, turf), dune);
  float gutter = 0;
  float grit = smoothstep(.5, .75, f.fbm(p * .8)) * (1 - loose);
  base *= 1 - .3 * grit;
  // Wet sand and mud at the water.
  float bank = smoothstep(-2.5, .1, Depth + mid * .8);
  base *= 1 - .5 * bank; rough = lerp(rough, .3, bank * .8);
  float hollow = smoothstep(.57, .68, patchy * .6 + broad * .4) * (1 - turf) * (1 - dune) * .9;
#endif
float wet = Wetness;
float film = saturate(wet * (1.15 - .3 * tall));
float puddle = saturate(wet * 1.4 - .15) * smoothstep(.25, .75, hollow + .35 * (.5 - tall) * (hollow > .02 ? 1 : 0));
// Melted snow keeps the deepest hollows wet on a dry day.
puddle = max(puddle, smoothstep(.82, .97, hollow) * .75 * Damp);
base *= lerp(1, .5, film * (1 - .4 * puddle));
base = lerp(base, base * .72, puddle);
rough = lerp(rough, rough * .45 + .1, film);
rough = lerp(rough, .025, puddle);
ao = lerp(ao, 1, puddle);
float3 still = float3(0, 0, 1);
if (Rain > .01 && far < .3) {
  float2 rings = f.ripple(p * 3.1, View.GameTime) + f.ripple(p.yx * 2.3 + 11, View.GameTime + .37);
  still = normalize(float3(rings * .32 * Rain, 1));
}
n = normalize(lerp(n, still, puddle));
n = normalize(float3(n.xy * (1 - .35 * film), n.z));
Normal = n; Rough = saturate(rough); AO = ao; Specular = lerp(.35, .28, puddle);
return saturate(base);
'''

SECTIONS = {
    # section: (scan, metres per repeat, detail, bump, rough, metal, grime, shine, turn)
    'render': ('render', 2.4, .55, .8, 1.0, 0, 1, 0, 0), 'brick': ('brick', 1.9, .9, 1.2, 1.0, 0, .8, 0, 0),
    'metal': ('metal', 1.7, .55, .7, .8, .65, .7, 0, 0), 'light': ('render', 2, 0, 0, .5, 0, 0, 260, 0),
    'ash': ('concrete', 2.3, .9, 1.2, 1.1, 0, 1, 0, 0), 'canvas': ('concrete', 3, .22, .35, .95, 0, .5, 0, 0),
    'fabric': ('render', 1.1, .15, .3, 1.05, 0, .3, 0, 0), 'beacon': ('render', 2, 0, 0, .5, 0, 0, 260, 0),
    'wood': ('timber', 1.3, .5, .6, .9, 0, .4, 0, 0), 'boarding': ('boards', 1.9, .6, .9, 1, 0, .6, 0, 0),
    'vertical': ('boards', 1.9, .6, .9, 1, 0, .6, 0, 1), 'frost': ('snow', 2.4, .35, 1, 1, 0, .15, 0, 0),
    'shingle': ('boards', 1.6, .8, 1, 1, 0, .6, 0, 0), 'conifer': ('forest', 1.7, .5, .6, 1, 0, .2, 0, 0),
    'wallpaper': ('render', 1.4, .2, .25, 1, 0, .35, 0, 0), 'textile': ('render', .6, .2, .3, 1.1, 0, .2, 0, 0),
    'cable': ('render', 2, 0, 0, .7, 0, 0, 0, 0), 'shopfront': ('render', 2.4, .3, .4, .7, 0, .5, 26, 0),
    'neon': ('render', 2, .1, .1, .6, 0, .2, 420, 0), 'floodlit': ('render', 2.4, .5, .8, 1, 0, .8, 7, 0),
    'facade': ('render', 2.4, .5, .8, 1, 0, .8, 0, 0), 'glow': ('render', 2, 0, 0, .5, 0, 0, 220, 0),
    'sign': ('render', 2, .12, .2, .55, 0, .25, 60, 0), 'gloss': ('render', 2, .06, .1, .35, 0, .1, 0, 0),
    'backdrop': ('render', 4, .5, .5, 1, 0, .8, 0, 0), 'evening': ('render', 2, 0, 0, .4, 0, 0, 60, 0),
    'casement': ('render', 2, .1, .1, .3, 0, .4, 12, 0),
}


def scans(role):
    base = 'SourceArt/World/surfaces/' + role
    return (texture(base + '_diff.jpg', TEX, name='T_%s_C' % role), texture(base + '_nor.jpg', TEX, normal=True, name='T_%s_N' % role),
            texture(base + '_arm.jpg', TEX, srgb=False, mask=True, name='T_%s_R' % role))


def shared():
    return collection(HOME + '/MPC_World', {'Rain': 0, 'Wetness': 0, 'Night': 0, 'Power': 1, 'Damp': 1, 'Salt': 1, 'Wind': .3, 'Snow': 0})


def surface(name, sheet, masked, world, defaults):
    g = Graph(HOME + '/' + name, two_sided=True,
              blend_mode=unreal.BlendMode.BLEND_MASKED if masked else unreal.BlendMode.BLEND_OPAQUE)
    C, N, R = defaults
    place = g.node(unreal.MaterialExpressionWorldPosition)
    up = g.node(unreal.MaterialExpressionVertexNormalWS)
    height = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    g.link(place, height, '')
    metres = g.node(unreal.MaterialExpressionDivide, const_b=100.0)
    g.link(height, metres, 'A')
    upz = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    g.link(up, upz, '')
    rgb = g.node(unreal.MaterialExpressionVertexColor)
    vertex = g.node(unreal.MaterialExpressionAppendVector)
    g.link((rgb, ''), vertex, 'A')
    g.link((rgb, 'A'), vertex, 'B')
    inputs = {'Metres': g.uv(0), 'Place': g.uv(1), 'Vertex': vertex, 'Up': upz, 'Height': metres,
              'Diffuse': g.texture('Diffuse', C), 'Bump': g.texture('Bump', N, S.SAMPLERTYPE_NORMAL), 'Arm': g.texture('Arm', R, S.SAMPLERTYPE_MASKS)}
    if sheet:
        inputs['Sheet'] = g.texture('Sheet', C)
    for key, value in {'Tile': 2, 'Detail': .5, 'BumpScale': 1, 'RoughScale': 1, 'Metallic': 0, 'Grime': 1, 'Shine': 0, 'Turn': 0, 'Seed': 0, 'Windows': 0}.items():
        inputs[key] = g.scalar(key, value)
    for key in ('Wetness', 'Night', 'Power'):
        inputs[key] = g.shared(world, key)
    code = SURFACE.replace('#if SHEET', '#if %d' % int(sheet))
    r = g.hlsl(code, inputs, {'Base': 3, 'Normal': 3, 'Rough': 1, 'Metal': 1, 'Glow': 3, 'Mask': 1, 'AO': 1})
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    g.out(P.MP_METALLIC, r['Metal'])
    g.out(P.MP_EMISSIVE_COLOR, r['Glow'])
    g.out(P.MP_AMBIENT_OCCLUSION, r['AO'])
    if masked:
        g.out(P.MP_OPACITY_MASK, r['Mask'])
    return g.done()


def ground(name, road, world):
    g = Graph(HOME + '/' + name)
    place = g.node(unreal.MaterialExpressionWorldPosition)
    eye = g.node(unreal.MaterialExpressionCameraPositionWS)
    near = g.uv(1)
    e = g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    d = g.node(unreal.MaterialExpressionComponentMask, r=False, g=True, b=False, a=False)
    g.link(near, e, '')
    g.link(near, d, '')
    inputs = {'World': place, 'Eye': eye, 'Edge': e, 'Depth': d, 'Vertex': g.node(unreal.MaterialExpressionVertexColor)}
    for role, key in ((('asphalt', 'Tar'),) if road else (('paving', 'Pave'), ('mud', 'Mud'), ('grass', 'Grass'), ('sand', 'Sand'))):
        C, N, R = scans(role)
        inputs[key + 'C'] = g.texture(key + 'C', C)
        inputs[key + 'N'] = g.texture(key + 'N', N, S.SAMPLERTYPE_NORMAL)
        if key in ('Tar', 'Pave', 'Mud'):
            inputs[key + 'R'] = g.texture(key + 'R', R, S.SAMPLERTYPE_MASKS)
    for key in ('Wetness', 'Rain', 'Damp', 'Salt'):
        inputs[key] = g.shared(world, key)
    r = g.hlsl(GROUND.replace('#if ROAD', '#if %d' % int(road)), inputs, {'Base': 3, 'Normal': 3, 'Rough': 1, 'AO': 1, 'Specular': 1}, 'ground')
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    g.out(P.MP_AMBIENT_OCCLUSION, r['AO'])
    g.out(P.MP_SPECULAR, r['Specular'])
    return g.done()


def paint(world):
    """Road paint: thick where nobody drives, worn to specks in the wheel tracks."""
    g = Graph(HOME + '/M_Paint', blend_mode=unreal.BlendMode.BLEND_MASKED)
    inputs = {'World': g.node(unreal.MaterialExpressionWorldPosition), 'Wetness': g.shared(world, 'Wetness'), 'Tint': g.vector('Tint', (.62, .6, .55, 1)), 'Wear': g.scalar('Wear', .5)}
    r = g.hlsl(COMMON + r'''
float2 p = float2(World.y, -World.x) * .01;
float wear = f.fbm(p * 2.3) * .6 + f.noise(p * 23) * .32 + f.noise(p * 71) * .16;
Mask = smoothstep(Wear - .06, Wear + .06, wear + .09) ;
Rough = lerp(.62, .22, Wetness);
return Tint.rgb * (.72 + .4 * f.noise(p * 5)) * lerp(1, .7, Wetness);
''', inputs, {'Base': 3, 'Mask': 1, 'Rough': 1}, 'paint')
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_OPACITY_MASK, r['Mask'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    return g.done()


def simple(name, colour, rough, metal=0, **properties):
    g = Graph(HOME + '/' + name, **properties)
    g.out(P.MP_BASE_COLOR, g.vector('Tint', colour))
    g.out(P.MP_ROUGHNESS, g.scalar('Roughness', rough))
    g.out(P.MP_METALLIC, g.scalar('Metallic', metal))
    return g.done()


def glass(world):
    g = Graph(HOME + '/M_Glass', blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    fres = g.node(unreal.MaterialExpressionFresnel, exponent=4.0, base_reflect_fraction=.06)
    lift = g.node(unreal.MaterialExpressionLinearInterpolate, const_a=.12, const_b=.75)
    g.link(fres, lift, 'Alpha')
    g.out(P.MP_BASE_COLOR, g.vector('Tint', (.03, .04, .04, 1)))
    g.out(P.MP_OPACITY, lift)
    g.out(P.MP_ROUGHNESS, g.scalar('Roughness', .06))
    g.out(P.MP_SPECULAR, g.scalar('Specular', .7))
    return g.done()


def water(world):
    """Dark winter water, opaque so that it keeps full Lumen reflections. Waves are two scrolling normal fields."""
    g = Graph(HOME + '/M_Water')
    near = g.uv(1)
    d = g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    g.link(near, d, '')
    inputs = {'World': g.node(unreal.MaterialExpressionWorldPosition), 'Depth': d, 'Wind': g.shared(world, 'Wind'), 'Rain': g.shared(world, 'Rain'),
              'Swell': g.scalar('Swell', .4), 'Deep': g.vector('Deep', (.008, .02, .024, 1)), 'Shallow': g.vector('Shallow', (.06, .055, .04, 1)), 'Eye': g.node(unreal.MaterialExpressionCameraPositionWS)}
    r = g.hlsl(COMMON + r'''
float2 p = float2(World.y, -World.x) * .01; float t = View.GameTime;
float far = saturate(length(World - Eye) * .00003);
float2 g = 0;
float2 q[4] = { p * .23 + t * float2(.05, .021), p * .71 + t * float2(-.06, .09), p * 2.3 + t * float2(.21, -.13), p * 6.1 + t * float2(-.33, .27) };
float s[4] = { .5, .6, .7, .5 };
for (int i = 0; i < 4; i++) { float h = .06; float a = f.noise(q[i]); g += float2(a - f.noise(q[i] + float2(h, 0)), a - f.noise(q[i] + float2(0, h))) / h * s[i] * (i > 1 ? 1 - far : 1); }
g *= .05 + .12 * Swell * (.5 + Wind);
if (Rain > .01) g += (f.ripple(p * 2.7, t) + f.ripple(p.yx * 2.1 + 5, t + .4)) * .25 * Rain * (1 - far);
Normal = normalize(float3(g, 1));
float foam = Depth < 1 && Depth > -.6 ? smoothstep(.62, .75, f.fbm(p * 1.7 + t * .06) + .2 * (1 - abs(Depth))) : 0;
Rough = lerp(.045 + .1 * far, .6, foam);
return lerp(lerp(Shallow.rgb, Deep.rgb, saturate(Depth * .45)), .45, foam * .6);
''', inputs, {'Base': 3, 'Normal': 3, 'Rough': 1}, 'water')
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    g.out(P.MP_SPECULAR, g.scalar('Specular', .3))
    return g.done()


def sheets():
    out = {}
    folder = os.path.join(ROOT, 'SourceArt/World/sheets')
    for file in sorted(os.listdir(folder)):
        name, _ = os.path.splitext(file)
        out[name] = texture('SourceArt/World/sheets/' + file, TEX + '/Sheets', name='T_sheet_' + name)
    return out


def build(sections):
    """Make every master and one instance for each section name in use."""
    world = shared()
    made = {}
    default = scans('render')
    plain = surface('M_Surface', False, False, world, default)
    printed = surface('M_SurfaceSheet', True, False, world, default)
    cut = surface('M_SurfaceCut', True, True, world, default)
    pages = sheets()
    made['asphalt'] = instance(HOME + '/MI_asphalt', ground('M_Road', True, world))
    made['land'] = instance(HOME + '/MI_land', ground('M_Land', False, world))
    p = paint(world)
    made['paint'] = instance(HOME + '/MI_paint', p)
    made['rail'] = instance(HOME + '/MI_rail', simple('M_Plain', (.3, .29, .28, 1), .28, 1), {'Roughness': .24, 'Metallic': 1}, {'Tint': (.42, .4, .38, 1)})
    made['groove'] = instance(HOME + '/MI_groove', asset(HOME + '/M_Plain'), {'Roughness': .8, 'Metallic': 0}, {'Tint': (.012, .011, .01, 1)})
    made['glass'] = instance(HOME + '/MI_glass', glass(world))
    w = water(world)
    made['river'] = instance(HOME + '/MI_river', w, {'Swell': .25})
    made['lake'] = instance(HOME + '/MI_lake', w, {'Swell': .35})
    made['sea'] = instance(HOME + '/MI_sea', w, {'Swell': 1}, {'Deep': (.006, .022, .03, 1)})
    looks = {role: scans(role) for role in {v[0] for v in SECTIONS.values()} | {'concrete', 'quay', 'rock', 'gravel', 'bark'}}

    def look(role, tile, detail, bump, rough, metal, grime, shine, turn):
        C, N, R = looks[role]
        return {'Tile': tile, 'Detail': detail, 'BumpScale': bump, 'RoughScale': rough, 'Metallic': metal, 'Grime': grime, 'Shine': shine, 'Turn': turn}, {'Diffuse': C, 'Bump': N, 'Arm': R}
    s, t = look('concrete', 1.6, .8, 1, .95, 0, .5, 0, 0)
    made['kerb'] = instance(HOME + '/MI_kerb', plain, s, None, t)
    s, t = look('quay', 3.2, .9, 1.3, 1, 0, .8, 0, 0)
    made['quay'] = instance(HOME + '/MI_quay', plain, s, None, t)
    for name in sections:
        if name in made:
            continue
        parts = name.split('__')
        kind = parts[0]
        page = parts[1] if len(parts) > 1 and parts[1] != 'm' else None
        if kind in ('facade', 'shopfront') and not page:
            page = 'city'
        if kind not in SECTIONS or (page and page not in pages):
            say('no recipe for section', name)
            continue
        s, t = look(*SECTIONS[kind])
        parent = plain
        if page:
            parent = cut if parts[-1] == 'm' else printed
            t['Sheet'] = pages[page]
        if kind in ('facade', 'casement'):
            s['Windows'] = 26
        made[name] = instance(HOME + '/MI_' + name, parent, s, None, t)
    say(len(made), 'materials')
    return made
