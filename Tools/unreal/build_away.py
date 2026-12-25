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
# The exporter squeezes bright paint into a byte. This undoes it, and the importer's own curve.
PAINT = ('float3 l = select(V.rgb <= .04045, V.rgb / 12.92, pow((V.rgb + .055) / 1.055, 2.4));'
         'float3 paint = pow(max(l, 0), 2.2) * 2; float gloss = V.a;')


def painted(name, skinned=False, **more):
    g = Graph(MATERIALS + '/' + name, used_with_skeletal_mesh=skinned, used_with_nanite=not skinned, **more)
    out = g.hlsl(PAINT + 'Rough = lerp(.92, .24, saturate(gloss * 1.15)); Metal = smoothstep(.62, .9, gloss) * .85;'
                 'return saturate(paint * Tint.rgb) * Dim;',
                 {'V': g.node(unreal.MaterialExpressionVertexColor), 'Tint': g.vector('Tint', (1, 1, 1, 1)), 'Dim': g.scalar('Dim', 1)},
                 {'Base': 3, 'Rough': 1, 'Metal': 1})
    # The skinned importer keeps the colour's channels apart, so take all four together.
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
    made = import_glb(path, folder, nanite=True)
    assign(made, lambda slot: MATERIALS + '/MI_' + slot)
    unreal_mesh = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for key, mesh in made.items():
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        if any(k in key for k in see_through):
            settings = unreal_mesh.get_nanite_settings(mesh)
            settings.set_editor_property('enabled', False)
            unreal_mesh.set_nanite_settings(mesh, settings, apply_changes=True)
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
        say('bear', {k: v.get_class().get_name() for k, v in made.items()})
        for k, v in made.items():
            if isinstance(v, unreal.SkeletalMesh):
                say('bear mesh', k, v.get_bounds().box_extent, v.get_bounds().origin)
    say('away content is ready')


main()
