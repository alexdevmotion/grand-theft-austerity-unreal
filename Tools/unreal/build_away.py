"""Trains, bears, cable cars and the other things that move outside the capital: SourceArt/Away to /Game/Away.

    Tools/ref-export/away.sh          writes SourceArt/Away from the original's models
    Tools/build-content.sh away       imports them
"""
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from import_glb import asset, assign, import_glb, library, say, stale, stamp, texture  # noqa: E402
from graph import Graph, P, S, instance  # noqa: E402

HOME = '/Game/Away'
MATERIALS = HOME + '/Materials'
ART = 'SourceArt/Away/'
THIS = 'Tools/unreal/build_away.py'
# The exporter squeezes bright paint into a byte: half the light, on a curve. This undoes it.
PAINT = 'float3 paint = pow(max(V.rgb, 0), 2.2) * 2;'
# The importer puts one more curve on the paint of a skinned mesh, and leaves that of a static one alone.
# Strokes of fur run from head to tail, everywhere but on his eyes, nose and claws.
HIDE = '''struct FFur {
    float Dot(float3 p) { return frac(sin(dot(p, float3(127.1, 311.7, 74.7))) * 43758.5453); }
    float Soft(float3 p) {
        float3 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f); float2 o = float2(0, 1);
        return lerp(lerp(lerp(Dot(i), Dot(i + o.yxx), f.x), lerp(Dot(i + o.xyx), Dot(i + o.yyx), f.x), f.y),
            lerp(lerp(Dot(i + o.xxy), Dot(i + o.yxy), f.x), lerp(Dot(i + o.xyy), Dot(i + o.yyy), f.x), f.y), f.z);
    }
};
FFur fur; float3 q = At * float3(.07, .62, .62) + 100;
float3 paint = pow(max(V.rgb, 0), 4.84) * 2.4;
paint *= lerp(1, lerp(.45, 1.6, fur.Soft(q) * .6 + fur.Soft(q * 2.3 + 7) * .4), 1 - smoothstep(.1, .25, Gloss));
'''


def painted(name, skinned=False, **more):
    g = Graph(MATERIALS + '/' + name, used_with_skeletal_mesh=skinned, used_with_nanite=not skinned, **more)
    colour = g.node(unreal.MaterialExpressionVertexColor)
    where = {}
    if skinned:
        where['At'] = g.node(unreal.MaterialExpressionVertexInterpolator)
        g.link(g.node(unreal.MaterialExpressionPreSkinnedPosition), where['At'], '')
    out = g.hlsl((HIDE if skinned else PAINT) + 'Rough = lerp(.92, .24, saturate(Gloss * 1.15)); Metal = smoothstep(.62, .9, Gloss) * .85;'
                 'return saturate(paint * Tint.rgb) * Dim;',
                 {'V': colour, 'Gloss': (colour, 'A'), 'Tint': g.vector('Tint', (1, 1, 1, 1)), 'Dim': g.scalar('Dim', 1), **where},
                 {'Base': 3, 'Rough': 1, 'Metal': 1})
    g.out(P.MP_BASE_COLOR, out['Base'])
    g.out(P.MP_ROUGHNESS, out['Rough'])
    g.out(P.MP_METALLIC, out['Metal'])
    return g.done()


def light():
    g = Graph(MATERIALS + '/M_AwayLight', shading_model=unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    out = g.hlsl('return Colour.rgb * Power;', {'Colour': g.vector('Colour', (1, 1, 1, 1)), 'Power': g.scalar('Power', 8)}, {'Glow': 3})
    g.out(P.MP_EMISSIVE_COLOR, out['Glow'])
    g.out(P.MP_BASE_COLOR, g.vector('Glassy', (.6, .6, .58, 1)))
    return g.done()


def glass():
    g = Graph(MATERIALS + '/M_AwayGlass', used_with_nanite=False, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g.out(P.MP_BASE_COLOR, g.vector('Tint', (.035, .05, .048, 1)))
    g.out(P.MP_ROUGHNESS, g.scalar('Rough', .06))
    g.out(P.MP_OPACITY, g.scalar('Opacity', .2))
    g.out(P.MP_SPECULAR, g.scalar('Shine', .6))
    return g.done()


def mist():
    """Balls of spray without an edge: thin where the eye only grazes them, and where they meet the ground."""
    g = Graph(MATERIALS + '/M_AwayMist', used_with_nanite=False, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    g.out(P.MP_BASE_COLOR, g.vector('Tint', (.62, .3, .12, 1)))
    thin = g.hlsl('return Opacity * pow(saturate(dot(normalize(N), normalize(Parameters.CameraVector))), 2.4);',
                  {'N': g.node(unreal.MaterialExpressionVertexNormalWS), 'Opacity': g.scalar('Opacity', .2)}, {'Thin': 1})
    g.out(P.MP_OPACITY, thin['Thin'])
    return g.done()


def print_():
    g = Graph(MATERIALS + '/M_AwayPrint', blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True)
    white = asset('/Engine/EngineResources/WhiteSquareTexture')
    out = g.hlsl('float4 t = Sheet.SampleBias(SheetSampler, At, -.7); Mask = t.a; return t.rgb * lerp(1, 1.5, Lit);',
                 {'Sheet': g.texture('Sheet', white), 'At': g.uv(0), 'Lit': g.scalar('Lit', 0)}, {'Base': 3, 'Mask': 1})
    g.out(P.MP_BASE_COLOR, out['Base'])
    g.out(P.MP_OPACITY_MASK, out['Mask'])
    g.out(P.MP_ROUGHNESS, g.scalar('Rough', .6))
    return g.done()


def silk():
    """The finish banner is a grid. It hangs from its top edge and the wind gets under the rest."""
    g = Graph(MATERIALS + '/M_AwaySilk', two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    white = asset('/Engine/EngineResources/WhiteSquareTexture')
    out = g.hlsl('return Sheet.Sample(SheetSampler, At).rgb;', {'Sheet': g.texture('Sheet', white), 'At': g.uv(0)}, {'Base': 3})
    g.out(P.MP_BASE_COLOR, out['Base'])
    g.out(P.MP_ROUGHNESS, g.scalar('Rough', .8))
    wave = g.hlsl('float free = saturate(At.y); float t = View.GameTime;'
                  'return float3(1, .25, .1) * free * (sin(At.x * 19 + t * 5.1) * 5 + sin(At.x * 7 - t * 3.3) * 7);',
                  {'At': g.uv(0)}, {'Move': 3}, title='wind')
    g.out(P.MP_WORLD_POSITION_OFFSET, wave['Move'])
    return g.done()


def materials():
    body = painted('M_AwayPaint')
    painted('M_AwaySkin', skinned=True)
    lamp, pane, sheet, cloth = light(), glass(), print_(), silk()
    mist()
    make = lambda name, parent, **k: instance(MATERIALS + '/MI_' + name, parent, **k)
    make('body', body)
    make('floor', body, vectors={'Tint': (.82, .8, .78, 1)})
    make('steel', body)
    make('lining', body, scalars={'Dim': .85})
    make('cloth', body, scalars={'Dim': .8})
    make('solid', body)
    make('tube', lamp, vectors={'Colour': (.93, 1, .9, 1)}, scalars={'Power': 9})
    make('doorlamp', lamp, vectors={'Colour': (1, .32, .06, 1)}, scalars={'Power': 6})
    make('headlamp', lamp, vectors={'Colour': (1, .92, .74, 1)}, scalars={'Power': 60})
    make('taillamp', lamp, vectors={'Colour': (1, .03, .015, 1)}, scalars={'Power': 12})
    make('glass', pane)
    make('print', sheet, textures={'Sheet': texture(ART + 'train_print.png', HOME + '/Textures')})
    for name in ('rally_start', 'rally_finish'):
        make('silk_' + name, cloth, textures={'Sheet': texture(ART + name + '.png', HOME + '/Textures')})


def solid(mesh):
    """The drawn triangles are the collision."""
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    library.save_loaded_asset(mesh, only_if_is_dirty=False)


def bring(name, folder, see_through=(), blocks=()):
    path = ART + name + '.glb'
    first = library.list_assets(folder, recursive=False) if library.does_directory_exist(folder) else []
    if first and not stale(str(first[0]).split('.')[0], path, THIS):
        return
    # Without Nanite: in a package its finer levels never arrived for what is made and moved at run time.
    made = import_glb(path, folder, nanite=False)
    assign(made, lambda slot: MATERIALS + '/MI_' + slot)
    for key, mesh in made.items():
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        nanite = mesh.get_editor_property('nanite_settings')
        # An asset that is there already keeps its own setting.
        if nanite.get_editor_property('enabled') or any(k in key for k in see_through):
            nanite.set_editor_property('enabled', False)
            mesh.set_editor_property('nanite_settings', nanite)
            library.save_loaded_asset(mesh, only_if_is_dirty=False)
        if key in blocks or blocks == 'all':
            solid(mesh)
    for path_ in library.list_assets(folder, recursive=False):
        stamp(str(path_).split('.')[0], path, THIS)


def main():
    only = [a for a in sys.argv[1:] if not a.startswith('-')]
    if not only or 'materials' in only:
        materials()
    bring('train', HOME + '/Train', ('glass', 'pane', 'solid', 'gate'), ('train_solid', 'train_gate'))
    bring('metro', HOME + '/Metro')
    bring('mountain', HOME + '/Mountain', ('glass',), ('cabin_body', 'rally_start', 'rally_finish'))
    bring('coast', HOME + '/Coast')
    bear = HOME + '/Bear'
    if stale(bear + '/bear', ART + 'bear.glb', THIS):
        made = import_glb(ART + 'bear.glb', bear, skeletal=True, nanite=False)
        assign(made, lambda slot: MATERIALS + '/M_AwaySkin')
        for v in made.values():
            if isinstance(v, unreal.SkeletalMesh) and v.get_name() != 'bear':
                library.rename_asset(v.get_path_name().split('.')[0], bear + '/bear')
        library.save_directory(bear, only_if_is_dirty=True)
        stamp(bear + '/bear', ART + 'bear.glb', THIS)
        say('bear', library.list_assets(bear, recursive=False))
    say('away content is ready')


main()
