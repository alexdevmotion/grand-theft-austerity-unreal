"""Import the interface's artwork into /Game/UI/Art and make the paint of the garage's workshop.

Run with: Tools/ue py Tools/unreal/build_ui.py

Safe to run again: a picture is imported only when its file changed. Fonts are read from Data/ui/fonts as they are.
The pictures come from Tools/ref-export/ui/bake.mjs.
"""
import hashlib
import sys
from pathlib import Path

import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
SOURCE = ROOT / 'SourceArt/UI/art'
FOLDER = '/Game/UI/Art'
# Change this when the settings below change, so that everything is imported again.
RECIPE = '1'
# Shown far smaller than they are, so they need their smaller copies.
MIPS = ('map_', 'icon_', 'medal_')

library = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
done = kept = 0
wanted = set()

for file in sorted(SOURCE.iterdir()):
    if file.suffix not in ('.png', '.jpg'):
        continue
    name = f'T_{file.stem}'
    path = f'{FOLDER}/{name}'
    wanted.add(name)
    mark = RECIPE + hashlib.md5(file.read_bytes()).hexdigest()
    if library.does_asset_exist(path) and library.get_metadata_tag(library.load_asset(path), 'Source') == mark:
        kept += 1
        continue
    task = unreal.AssetImportTask()
    task.filename = str(file)
    task.destination_path = FOLDER
    task.destination_name = name
    task.automated = task.replace_existing = True
    task.save = False
    tools.import_asset_tasks([task])
    texture = library.load_asset(path)
    if not texture:
        raise RuntimeError(f'{file.name} did not import')
    texture.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_UI)
    texture.set_editor_property('never_stream', True)
    texture.set_editor_property('srgb', True)
    # Paper grain and type fall apart in BC1. BC7 keeps them at a quarter of the memory of raw pixels.
    texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7)
    small = file.stem.startswith(MIPS)
    texture.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE if small else unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    library.set_metadata_tag(texture, 'Source', mark)
    library.save_loaded_asset(texture)
    done += 1

for path in library.list_assets(FOLDER, recursive=False):
    if path.rsplit('.', 1)[-1] not in wanted:
        library.delete_asset(path)

unreal.log(f'UI art: {done} imported, {kept} unchanged')


# One material for everything in the workshop. The set is made of boxes in UiWorkshop.cpp, so it is mapped by its place in the
# world: Side 0 lays the picture on the floor and Side 1 on a wall that faces the camera.
WORKSHOP = '''
float2 At = Side < .5 ? float2(World.y - Origin.y, World.x - Origin.x) : float2(World.y - Origin.y, Origin.z - World.z);
float2 uv = At / max(1, Tile);
float3 C = Texture2DSample(Diffuse, DiffuseSampler, uv).rgb;
float3 N = UnpackNormalMap(Texture2DSample(Bump, BumpSampler, uv));
float R = Texture2DSample(Rough, RoughSampler, uv).g;
float Grey = dot(C, float3(.3, .6, .1));
Base = lerp(Tint.rgb, C * Tint.rgb * 3, Textured);
// Oil and tyre marks, darker and smoother where they pool.
float Large = Texture2DSample(Rough, RoughSampler, uv * .17 + .31).g;
float Oil = Side < .5 ? smoothstep(.45, .8, Large) : 0;
Base *= lerp(1, .55, Oil * Textured);
RoughOut = saturate(lerp(Roughness, lerp(Roughness, R, .5), Textured) - .22 * Oil);
if (Signed > .5)
{
	float2 s = At / Span.xy;
	float Paint = all(s > 0) && all(s < 1) ? Texture2DSample(Sign, SignSampler, s).r : 0;
	Base = lerp(Base, float3(.72, .62, .44), Paint * .82);
	RoughOut = lerp(RoughOut, .7, Paint);
}
Normal = normalize(lerp(float3(0, 0, 1), N, .8 * Textured));
return Glow.rgb * Shine;
'''


def workshop():
    sys.path.insert(0, str(ROOT / 'Tools/unreal'))
    from graph import Graph, P, S
    path = '/Game/UI/Workshop/M_Workshop'
    mark = hashlib.md5(WORKSHOP.encode()).hexdigest()
    old = library.load_asset(path) if library.does_asset_exist(path) else None
    if old and library.get_metadata_tag(old, 'Source') == mark:
        return 'unchanged'
    world = '/Game/World/Textures/T_concrete'
    if not library.does_asset_exist(world + '_C'):
        return 'skipped, build the world first'
    g = Graph(path)
    inputs = {'World': g.node(unreal.MaterialExpressionWorldPosition),
              'Diffuse': g.texture('Diffuse', library.load_asset(world + '_C')), 'Bump': g.texture('Bump', library.load_asset(world + '_N'), S.SAMPLERTYPE_NORMAL),
              'Rough': g.texture('Rough', library.load_asset(world + '_R'), S.SAMPLERTYPE_MASKS), 'Sign': g.texture('Sign', library.load_asset(FOLDER + '/T_shutter'))}
    for key, value in {'Tint': (.3, .3, .3, 1), 'Origin': (0, 0, 0, 0), 'Span': (555, 278, 0, 0), 'Glow': (1, .82, .6, 1)}.items():
        inputs[key] = g.vector(key, value)
    for key, value in {'Tile': 300, 'Side': 0, 'Textured': 1, 'Roughness': .6, 'Signed': 0, 'Shine': 0}.items():
        inputs[key] = g.scalar(key, value)
    r = g.hlsl(WORKSHOP, inputs, {'Emit': 3, 'Base': 3, 'Normal': 3, 'RoughOut': 1}, 'workshop')
    g.out(P.MP_EMISSIVE_COLOR, r['Emit'])
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['RoughOut'])
    g.out(P.MP_METALLIC, g.scalar('Metallic', 0))
    material = g.done()
    library.set_metadata_tag(material, 'Source', mark)
    library.save_loaded_asset(material)
    return 'made'


# The cassette in the camcorder, from the original's film shader: 25 fields a second, a sync wobble, a tracking fault that
# climbs the picture, colours that bleed sideways and the lines of a tube.
TAPE = '''
struct FTape {
    static float Luma(float3 C) { return dot(C, float3(.22, .69, .09)); }
    static float Grain(float2 At, float Now) { return frac(52.982 * frac(dot(At, float2(.06711056, .00583715))) + Now * 11.727); }
};
float2 Uv = GetViewportUV(Parameters);
float2 At = Uv;
float Up = 1 - At.y, Field = floor(Clock * 25), Row = floor(Up * 288);
float Error = FTape::Grain(float2(Row, Field), Clock) - .5;
float Band = abs(frac(Up + .067 * Clock) - .5);
float Fault = (1 - smoothstep(.004, .033, Band)) * .68 + 1 - smoothstep(0, .04, Up);
At.x += Amount * (.00085 * sin(Row * .08 + Field * .44) + Error * (.0017 + .021 * Fault));
At.y += Amount * (FTape::Grain(float2(17, Field), Clock) - .5) * .0011;
float2 Bleed = float2(.0036 + .006 * Fault, 0);
#define SEEN(P) SceneTextureLookup(ViewportUVToSceneTextureUV(saturate(P), 14), 14, false).rgb
float3 Clean = Keep.rgb, C = SEEN(At);
float3 Split = float3(SEEN(At + Bleed).r, C.g, SEEN(At - Bleed * 1.6).b);
#undef SEEN
float3 Tv = lerp(C, Split, .5);
Tv = lerp(FTape::Luma(Tv).xxx, Tv, .75) * float3(1.13, 1.01, .92) + float3(.023, .018, .036);
Tv *= .84 + .16 * sin(Up * 1809.5574);
Tv += (FTape::Grain(float2(floor(At.x * 490), Row), Clock) - .5) * (.05 + .21 * Fault) + Fault * .057;
return lerp(Clean, max(Tv, 0), saturate(Amount));
'''


def tape():
    sys.path.insert(0, str(ROOT / 'Tools/unreal'))
    from graph import Graph, P
    path = '/Game/UI/Workshop/M_Tape'
    mark = hashlib.md5(TAPE.encode()).hexdigest()
    old = library.load_asset(path) if library.does_asset_exist(path) else None
    if old and library.get_metadata_tag(old, 'Source') == mark:
        return 'unchanged'
    g = Graph(path, used_with_nanite=False, used_with_instanced_static_meshes=False, material_domain=unreal.MaterialDomain.MD_POST_PROCESS,
              blendable_location=unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    seen = g.node(unreal.MaterialExpressionSceneTexture, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    r = g.hlsl(TAPE, {'Keep': (seen, 'Color'), 'Clock': g.scalar('Clock', 0), 'Amount': g.scalar('Amount', 0)}, {'Emit': 3}, 'tape')
    g.out(P.MP_EMISSIVE_COLOR, r['Emit'])
    material = g.done()
    library.set_metadata_tag(material, 'Source', mark)
    library.save_loaded_asset(material)
    return 'made'


unreal.log('UI workshop: ' + workshop())
unreal.log('UI tape: ' + tape())
