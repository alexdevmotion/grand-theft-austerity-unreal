"""Build /Game/People from SourceArt/People and Data/people/cast.json.

    Tools/ue py Tools/unreal/build_people.py [id ...] [--force]

Idempotent: textures and meshes are skipped while their source is unchanged. Masters and instances are rebuilt when this
file changes. Meshes come in facing +X with a Root bone on the ground.
"""
import hashlib
import json
import os
import sys
import time

import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
ART = os.path.join(ROOT, 'SourceArt/People')
HOME = '/Game/People'
args = [a for a in sys.argv[1:] if not a.startswith('--')]
FORCE = '--force' in sys.argv
library = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary
SELF = hashlib.md5(open(os.path.abspath(__file__), 'rb').read()).hexdigest()[:10]


def say(*text):
    unreal.log('[people] ' + ' '.join(str(t) for t in text))


def digest(*files):
    h = hashlib.md5()
    for f in files:
        h.update(open(f, 'rb').read())
    return h.hexdigest()[:12]


def fresh(path, mark):
    if FORCE or not library.does_asset_exist(path):
        return False
    return library.get_metadata_tag(library.load_asset(path), 'AusteritySource') == mark


def stamp(path, mark):
    made = library.load_asset(path)
    library.set_metadata_tag(made, 'AusteritySource', mark)
    library.save_loaded_asset(made, only_if_is_dirty=False)
    return made


# --- Textures -------------------------------------------------------------------------------------------------------

def texture(file):
    """Kind comes from the name: *_n and *_normal are normals, everything else is colour (with alpha when it has one)."""
    if not file:
        return None
    name = 'T_' + os.path.splitext(file)[0]
    path = f'{HOME}/Textures/{name}'
    source = os.path.join(ART, 'Textures', file)
    normal = name.endswith(('_n', '_normal'))
    mark = digest(source) + '-3'
    if fresh(path, mark):
        return library.load_asset(path)
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = source, f'{HOME}/Textures', name
    task.automated, task.replace_existing, task.save = True, True, False
    tools.import_asset_tasks([task])
    made = library.load_asset(path)
    if not made:
        raise RuntimeError(f'could not import {file}')
    if normal:
        made.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
        made.set_editor_property('srgb', False)
        # The studio paints OpenGL normals (green up).
        made.set_editor_property('flip_green_channel', True)
        made.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_CHARACTER_NORMAL_MAP)
    else:
        # The importer takes blue overalls for a normal map and drops their blue channel.
        made.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
        made.set_editor_property('srgb', True)
        made.set_editor_property('flip_green_channel', False)
        made.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_CHARACTER)
        if '_fuzz' in name or 'hair_' in name:
            # Keep strands from thinning out in the distance.
            made.set_editor_property('do_scale_mips_for_alpha_coverage', True)
            made.set_editor_property('alpha_coverage_thresholds', unreal.Vector4(0, 0, 0, .33))
    return stamp(path, mark)


# --- Masters --------------------------------------------------------------------------------------------------------

class Graph:
    """Just enough sugar to read a material from top to bottom."""

    def __init__(self, name, model=None, blend=None, two_sided=False, **props):
        path = f'{HOME}/Materials/{name}'
        if library.does_asset_exist(path):
            self.m = library.load_asset(path)
            edit.delete_all_material_expressions(self.m)
        else:
            self.m = tools.create_asset(name, f'{HOME}/Materials', unreal.Material, unreal.MaterialFactoryNew())
        self.m.set_editor_property('used_with_skeletal_mesh', True)
        self.m.set_editor_property('used_with_morph_targets', True)
        self.m.set_editor_property('two_sided', two_sided)
        if model:
            self.m.set_editor_property('shading_model', model)
        if blend:
            self.m.set_editor_property('blend_mode', blend)
        for k, v in props.items():
            self.m.set_editor_property(k, v)
        self.y = 0

    def node(self, kind, **props):
        n = edit.create_material_expression(self.m, getattr(unreal, 'MaterialExpression' + kind), -900, self.y)
        self.y += 160
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def scalar(self, name, value):
        return self.node('ScalarParameter', parameter_name=name, default_value=value)

    def colour(self, name, value=(1, 1, 1)):
        return self.node('VectorParameter', parameter_name=name, default_value=unreal.LinearColor(*value, 1))

    def map(self, name, default, normal=False):
        return self.node('TextureSampleParameter2D', parameter_name=name, texture=default,
                         sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    def code(self, text, size=3, **inputs):
        """An HLSL node. Inputs are nodes or (node, output) pairs."""
        n = self.node('Custom', code=text, output_type={
            1: unreal.CustomMaterialOutputType.CMOT_FLOAT1, 2: unreal.CustomMaterialOutputType.CMOT_FLOAT2,
            3: unreal.CustomMaterialOutputType.CMOT_FLOAT3}[size])
        pins = []
        for k in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property('input_name', k)
            pins.append(pin)
        n.set_editor_property('inputs', pins)
        for k, source in inputs.items():
            node, out = source if isinstance(source, tuple) else (source, '')
            if not edit.connect_material_expressions(node, out, n, k):
                raise RuntimeError(f'{self.m.get_name()}: no pin {out} for {k}')
        return n

    def unshadowed(self, source):
        """Opacity that leaves no shadow: lashes and brows would put the whole eye in the dark."""
        node, pin = source
        n = self.node('ShadowReplace')
        edit.connect_material_expressions(node, pin, n, 'Default')
        edit.connect_material_expressions(self.node('Constant', r=0), '', n, 'Shadow')
        return n, ''

    def out(self, prop, source):
        node, pin = source if isinstance(source, tuple) else (source, '')
        if not edit.connect_material_property(node, pin, getattr(unreal.MaterialProperty, 'MP_' + prop)):
            raise RuntimeError(f'{self.m.get_name()}: cannot connect {prop}')

    def finish(self):
        edit.recompile_material(self.m)
        library.save_loaded_asset(self.m, only_if_is_dirty=False)
        return self.m


# Rain darkens cloth and smooths it. Snow sits on whatever faces up and breaks up at the edges.
WEATHER = '''
float up = saturate(Up.z * 1.6 - .35);
float grain = frac(sin(dot(floor(P.xy * .7), float2(12.9898, 78.233))) * 43758.5453);
float snow = saturate((up + grain * .35 - (1.12 - Snow)) * 4) * step(.01, Snow);
'''


def weather(g, colour, rough, absorb=.5):
    """colour and rough after rain and snow, as two nodes."""
    n = dict(Up=g.node('VertexNormalWS'), P=g.node('WorldPosition'), Snow=g.scalar('Snow', 0), Wet=g.scalar('Wet', 0))
    c = g.code(WEATHER + f'return lerp(C * lerp(1, {1 - absorb}, Wet), float3(.82, .86, .92), snow);', C=colour, **n)
    r = g.code(WEATHER + 'return lerp(lerp(R, R * .42 + .02, Wet), .85, snow);', 1, R=rough, **n)
    return c, r


def masters(white, flat, sample):
    """white, flat: neutral textures. sample: any alpha texture, so masked samplers get the right type."""
    made = {}
    model, blend = unreal.MaterialShadingModel, unreal.BlendMode

    g = Graph('M_Person_Cloth', two_sided=True)
    vc = g.node('VertexColor')
    base = g.code('return M * T * V;', M=(g.map('Map', white), 'RGB'), T=g.colour('Tint'), V=vc)
    # Wool and cotton catch light at the edges.
    base = g.code('return B * (1 + Sheen * pow(1 - saturate(F), 3) * .9);', B=base, Sheen=g.scalar('Sheen', .5),
                  F=g.code('return dot(normalize(N), normalize(Parameters.CameraVector));', 1, N=g.node('PixelNormalWS')))
    c, r = weather(g, base, g.scalar('Roughness', .85))
    g.out('BASE_COLOR', c)
    g.out('ROUGHNESS', r)
    # Knits shimmer when their ribs get finer than a pixel, so the relief fades with distance.
    g.out('NORMAL', g.code('float k = Relief * saturate(1.15 - fwidth(UV.x) * 260); return normalize(float3(N.xy * k, max(N.z, .05)));',
                           N=(g.map('Normal', flat, True), 'RGB'), Relief=g.scalar('Relief', .75), UV=g.node('TextureCoordinate')))
    g.out('SPECULAR', g.scalar('Specular', .35))
    made['cloth'] = g.finish()

    profile = f'{HOME}/Materials/SSP_Person'
    if not library.does_asset_exist(profile):
        tools.create_asset('SSP_Person', f'{HOME}/Materials', unreal.SubsurfaceProfile, unreal.SubsurfaceProfileFactory())
    # The default lets red run a centimetre into every shadow, which leaves a burnt edge along the hairline.
    asset = library.load_asset(profile)
    spread = asset.get_editor_property('settings')
    for k, v in dict(scatter_radius=.8, falloff_color=unreal.LinearColor(.8, .44, .37, 1), mean_free_path_distance=1.7,
                     mean_free_path_color=unreal.LinearColor(.62, .19, .14, 1)).items():
        spread.set_editor_property(k, v)
    asset.set_editor_property('settings', spread)
    library.save_loaded_asset(asset, only_if_is_dirty=False)
    g = Graph('M_Person_Skin', model=model.MSM_SUBSURFACE_PROFILE)
    g.m.set_editor_property('subsurface_profile', library.load_asset(profile))
    vc = g.node('VertexColor')
    colour = g.map('Map', white)
    # Alpha marks what the cold turns red: nose, cheeks, ears, knuckles.
    base = g.code('float3 c = M * V * T; return lerp(c, c * float3(1.12, .66, .62), saturate(A * Cold));', M=(colour, 'RGB'),
                  V=vc, A=(vc, 'A'), T=g.colour('Tint'), Cold=g.scalar('Cold', .38))
    # Oily where it flushes, matte on the cheeks, finer than the texture at a distance.
    rough = g.code('return clamp(R + (.42 - dot(M, float3(.3, .5, .2))) * .22 - A * .07, .25, .8);', 1,
                   R=g.scalar('Roughness', .5), M=(colour, 'RGB'), A=(vc, 'A'))
    c, r = weather(g, base, rough, .12)
    g.out('BASE_COLOR', c)
    g.out('ROUGHNESS', r)
    g.out('NORMAL', (g.map('Normal', flat, True), 'RGB'))
    g.out('SPECULAR', g.scalar('Specular', .42))
    g.out('OPACITY', g.scalar('Scatter', .42))
    made['skin'] = g.finish()

    g = Graph('M_Person_Eye')
    g.out('BASE_COLOR', g.code('return M * V * T;', M=(g.map('Map', white), 'RGB'), V=g.node('VertexColor'), T=g.colour('Tint')))
    g.out('ROUGHNESS', g.scalar('Roughness', .35))
    g.out('SPECULAR', g.scalar('Specular', .3))
    made['eye'] = g.finish()

    g = Graph('M_Person_Cornea', blend=blend.BLEND_TRANSLUCENT,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g.out('BASE_COLOR', g.colour('Tint', (0, 0, 0)))
    g.out('ROUGHNESS', g.scalar('Roughness', .06))
    g.out('SPECULAR', g.scalar('Specular', .6))
    g.out('OPACITY', g.scalar('Opacity', .03))
    made['cornea'] = g.finish()

    for name, rough, spec in (('Hair', .55, .22), ('Fuzz', .85, .05)):
        g = Graph(f'M_Person_{name}', blend=blend.BLEND_MASKED, two_sided=True, dither_opacity_mask=True)
        colour = g.map('Map', sample)
        base = g.code('return M * V * T;', M=(colour, 'RGB'), V=g.node('VertexColor'), T=g.colour('Tint'))
        c, r = weather(g, base, g.scalar('Roughness', rough), .35)
        g.out('BASE_COLOR', c)
        g.out('ROUGHNESS', r)
        g.out('SPECULAR', g.scalar('Specular', spec))
        # Lashes are single hairs up close. A higher threshold keeps them from growing into a solid fringe.
        g.out('OPACITY_MASK', g.unshadowed((colour, 'A')) if name == 'Fuzz' else (colour, 'A'))
        g.m.set_editor_property('opacity_mask_clip_value', .55 if name == 'Fuzz' else .33)
        made[name.lower()] = g.finish()

    g = Graph('M_Person_Teeth')
    g.out('BASE_COLOR', g.code('return M * V * T;', M=(g.map('Map', white), 'RGB'), V=g.node('VertexColor'), T=g.colour('Tint', (.75, .72, .68))))
    g.out('ROUGHNESS', g.scalar('Roughness', .28))
    # The dark back of the mouth must not mirror the sky.
    g.out('SPECULAR', g.code('return .35 * saturate(V.r * 1.6 - .12);', 1, V=g.node('VertexColor')))
    made['teeth'] = g.finish()

    for name, metal in (('Trim', 0), ('Metal', 1)):
        # Bags and tools are static meshes with Nanite.
        g = Graph(f'M_Person_{name}', two_sided=True, used_with_nanite=True)
        vc = g.node('VertexColor')
        c, r = weather(g, g.code('return V * T;', V=vc, T=g.colour('Tint')), (vc, 'A'), .4 if not metal else .1)
        g.out('BASE_COLOR', c)
        g.out('ROUGHNESS', r)
        g.out('METALLIC', g.node('Constant', r=metal))
        g.out('SPECULAR', g.scalar('Specular', .4))
        made[name.lower()] = g.finish()

    # Breath in the cold: a soft puff that thins as it grows.
    g = Graph('M_Person_Breath', model=model.MSM_UNLIT, blend=blend.BLEND_TRANSLUCENT, two_sided=True)
    g.out('EMISSIVE_COLOR', g.node('Constant3Vector', constant=unreal.LinearColor(.62, .68, .76, 1)))
    g.out('OPACITY', g.code('''
float2 p = UV * 2 - 1;
float ring = saturate(1 - dot(p, p));
float n = sin(p.x * 5.1 + 2.3 * sin(p.y * 4.3 + T)) * sin(p.y * 6.2 + 1.7 * sin(p.x * 3.9 - T));
return ring * ring * (.62 + .38 * n) * Fade * .34;''', 1, UV=g.node('TextureCoordinate'), Fade=g.scalar('Fade', 1), T=g.node('Time')))
    g.finish()

    # Beams, flares and the lamp on an emitter.
    g = Graph('M_Person_Glow', model=model.MSM_UNLIT, blend=blend.BLEND_ADDITIVE, two_sided=True)
    g.out('EMISSIVE_COLOR', g.code('return C.rgb * Fade * 24;', C=g.colour('Colour'), Fade=g.scalar('Fade', 1)))
    g.finish()

    # Tubes and lamps on the tools, coloured per vertex.
    g = Graph('M_Person_Lamp', model=model.MSM_UNLIT, two_sided=True)
    g.out('EMISSIVE_COLOR', g.code('return V * V * Fade * 9;', V=g.node('VertexColor'), Fade=g.scalar('Fade', 1)))
    made['lamp'] = g.finish()

    # One painted sheet for the crowd copy of a person.
    g = Graph('M_Person_Crowd', two_sided=True)
    # Each passer-by brings his own colours for what is worn above and below the belt. The painted light and dark stay.
    own = {f'{name}': g.node('VectorParameter', parameter_name=name, default_value=unreal.LinearColor(1, 1, 1, 0),
                             use_custom_primitive_data=True, primitive_data_index=index) for name, index in (('Above', 0), ('Below', 4))}
    base = g.code('float3 c = M; float l = dot(c, float3(.3, .59, .11)); c = lerp(c, l * A.rgb, V.r * AOn); return lerp(c, l * B.rgb, V.g * BOn);',
                  M=(g.map('Map', white), 'RGB'), V=g.node('VertexColor'), A=own['Above'], AOn=(own['Above'], 'A'), B=own['Below'], BOn=(own['Below'], 'A'))
    c, r = weather(g, base, g.scalar('Roughness', .78))
    g.out('BASE_COLOR', c)
    g.out('ROUGHNESS', r)
    g.out('SPECULAR', g.scalar('Specular', .3))
    made['crowd'] = g.finish()
    return made


def srgb(code):
    c = [int(code[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    return unreal.LinearColor(*[v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4 for v in c], 1)


def instance(person, spec, masters_by_kind):
    name = f"MI_{person}_{spec['slot']}"
    path = f'{HOME}/Materials/Cast/{name}'
    made = library.load_asset(path) if library.does_asset_exist(path) else tools.create_asset(
        name, f'{HOME}/Materials/Cast', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    edit.set_material_instance_parent(made, masters_by_kind[spec['kind']])
    if spec.get('map'):
        edit.set_material_instance_texture_parameter_value(made, 'Map', texture(spec['map']))
    if spec.get('normal'):
        edit.set_material_instance_texture_parameter_value(made, 'Normal', texture(spec['normal']))
    if spec.get('tint'):
        edit.set_material_instance_vector_parameter_value(made, 'Tint', srgb(spec['tint']))
    if spec.get('roughness') is not None:
        edit.set_material_instance_scalar_parameter_value(made, 'Roughness', spec['roughness'])
    if spec['slot'] == 'Limbs':
        # Hands have no painted mask for where the cold bites.
        edit.set_material_instance_scalar_parameter_value(made, 'Cold', .1)
    for key, value in (spec.get('look') or {}).items():
        edit.set_material_instance_scalar_parameter_value(made, key, value)
    edit.update_material_instance(made)
    library.save_loaded_asset(made, only_if_is_dirty=False)
    return made


# --- Meshes ---------------------------------------------------------------------------------------------------------

_held = []


def pipeline(skeleton, prop=False):
    p = unreal.InterchangeGenericAssetsPipeline()
    # Props are drawn in the wrist's own frame, which the importer turns the same way as the bone. No extra yaw.
    p.set_editor_property('import_offset_rotation', unreal.Rotator(roll=0, pitch=0, yaw=0 if prop else 90))
    p.set_editor_property('use_source_name_for_asset', False)
    common = p.get_editor_property('common_meshes_properties')
    common.set_editor_property('vertex_color_import_option', unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE)
    common.set_editor_property('recompute_normals', False)
    common.set_editor_property('recompute_tangents', True)
    common.set_editor_property('use_full_precision_u_vs', True)
    mesh = p.get_editor_property('mesh_pipeline')
    mesh.set_editor_property('import_static_meshes', prop)
    mesh.set_editor_property('import_skeletal_meshes', not prop)
    mesh.set_editor_property('import_morph_targets', True)
    mesh.set_editor_property('create_physics_asset', False)
    p.get_editor_property('animation_pipeline').set_editor_property('import_animations', False)
    if skeleton:
        p.get_editor_property('common_skeletal_meshes_and_animations_properties').set_editor_property('skeleton', skeleton)
    m = p.get_editor_property('material_pipeline')
    m.set_editor_property('import_materials', False)
    m.get_editor_property('texture_pipeline').set_editor_property('import_textures', False)
    _held.append(p)
    return p


def mesh(name, skeleton):
    """Import SourceArt/People/<name>.glb as SK_<name>. The first one makes the shared skeleton."""
    source = os.path.join(ART, f'{name}.glb')
    path, folder = f'{HOME}/Meshes/SK_{name}', f'{HOME}/Import/{name}'
    mark = digest(source) + '-3'
    if fresh(path, mark):
        return library.load_asset(path)
    if library.does_directory_exist(folder):
        library.delete_directory(folder)
    params = unreal.ImportAssetParameters()
    params.set_editor_property('is_automated', True)
    params.set_editor_property('replace_existing', True)
    params.set_editor_property('override_pipelines', [unreal.SoftObjectPath(pipeline(skeleton).get_path_name())])
    data = unreal.InterchangeManager.create_source_data(source)
    unreal.InterchangeManager.get_interchange_manager_scripted().import_asset(folder, data, params)
    found = None
    for a in library.list_assets(folder, recursive=True):
        o = library.load_asset(a)
        if isinstance(o, unreal.SkeletalMesh):
            found = o
        elif isinstance(o, unreal.Skeleton) and not skeleton:
            library.rename_loaded_asset(o, f'{HOME}/Meshes/SKEL_Person')
    if not found:
        raise RuntimeError(f'{name}.glb gave no skeletal mesh')
    if library.does_asset_exist(path):
        library.delete_asset(path)
    library.rename_loaded_asset(found, path)
    library.delete_directory(folder)
    if name.endswith('_crowd'):
        levels(found, 'Crowd', (1, .35, .12))
    else:
        levels(found, 'Person', (1, .42, .16, .06))
    return stamp(path, mark)


def props(kinds):
    """What a hand holds: SourceArt/People/Props/<name>.glb to SM_<Name>, hung on RightHand without an offset."""
    for file in sorted(os.listdir(os.path.join(ART, 'Props'))):
        if not file.endswith('.glb'):
            continue
        name = 'SM_' + ''.join(w.title() for w in file[:-4].split('_'))
        path, folder = f'{HOME}/Meshes/{name}', f'{HOME}/Import/{name}'
        source = os.path.join(ART, 'Props', file)
        mark = digest(source) + '-1'
        if fresh(path, mark):
            made = library.load_asset(path)
        else:
            if library.does_directory_exist(folder):
                library.delete_directory(folder)
            params = unreal.ImportAssetParameters()
            params.set_editor_property('is_automated', True)
            params.set_editor_property('override_pipelines', [unreal.SoftObjectPath(pipeline(None, True).get_path_name())])
            data = unreal.InterchangeManager.create_source_data(source)
            unreal.InterchangeManager.get_interchange_manager_scripted().import_asset(folder, data, params)
            made = next((o for o in map(library.load_asset, library.list_assets(folder, recursive=True)) if isinstance(o, unreal.StaticMesh)), None)
            if not made:
                raise RuntimeError(f'{file} gave no mesh')
            if library.does_asset_exist(path):
                library.delete_asset(path)
            library.rename_loaded_asset(made, path)
            library.delete_directory(folder)
            stamp(path, mark)
        for i, slot in enumerate(made.static_materials):
            made.set_material(i, kinds[{'Glow': 'lamp'}.get(str(slot.material_slot_name), str(slot.material_slot_name).lower())])
        library.save_loaded_asset(made, only_if_is_dirty=False)
        box = made.get_bounding_box()
        say(name, [str(m.material_slot_name) for m in made.static_materials], box.min.to_tuple(), box.max.to_tuple())


def levels(made, kind, shares):
    """Lighter copies for the distance. Needs the SkeletalReduction plugin."""
    path = f'{HOME}/Meshes/LOD_{kind}'
    plan = library.load_asset(path) if library.does_asset_exist(path) else None
    if not plan:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property('data_asset_class', unreal.SkeletalMeshLODSettings)
        plan = tools.create_asset(f'LOD_{kind}', f'{HOME}/Meshes', unreal.SkeletalMeshLODSettings, factory)
    groups = []
    for i, share in enumerate(shares):
        group = unreal.SkeletalMeshLODGroupSettings()
        group.set_editor_property('screen_size', unreal.PerPlatformFloat((1.0, .3, .12, .05)[i]))
        group.set_editor_property('lod_hysteresis', .02)
        cut = group.get_editor_property('reduction_settings')
        cut.set_editor_property('termination_criterion', unreal.SkeletalMeshTerminationCriterion.SMTC_NUM_OF_TRIANGLES)
        cut.set_editor_property('num_of_triangles_percentage', share)
        cut.set_editor_property('base_lod', 0)
        # Faces stay alive for two levels, then the morphs go.
        cut.set_editor_property('remap_morph_targets', i < 2)
        group.set_editor_property('reduction_settings', cut)
        groups.append(group)
    plan.set_editor_property('lod_groups', groups)
    library.save_loaded_asset(plan)
    again = unreal.EditorSkeletalMeshLibrary
    # The first pass adds the levels, the plan then says how light each one is, the second pass cuts them.
    again.regenerate_lod(made, len(shares))
    made.set_editor_property('lod_settings', plan)
    again.regenerate_lod(made, len(shares))
    counts = [again.get_num_verts(made, i) for i in range(again.get_lod_count(made))]
    say(made.get_name(), 'vertices per level', counts)
    if len(counts) != len(shares) or counts[-1] > counts[0] * .6:
        raise RuntimeError(f'{made.get_name()}: the lighter copies are missing {counts}')


def dress(made, specs):
    """Put the instances on by slot name."""
    by = {s['slot']: s['material'] for s in specs}
    out = []
    for m in made.get_editor_property('materials'):
        slot = str(m.get_editor_property('imported_material_slot_name'))
        if slot not in by:
            say('no material for slot', made.get_name(), slot, 'have', ', '.join(by))
        else:
            m.set_editor_property('material_interface', by[slot])
        out.append(m)
    made.set_editor_property('materials', out)
    library.save_loaded_asset(made, only_if_is_dirty=False)


def main():
    start = time.time()
    table = json.load(open(os.path.join(ROOT, 'Data/people/cast.json')))
    cast = table['people'] + table['wardrobe']
    picked = [p for p in cast if (not args or p['id'] in args) and os.path.exists(os.path.join(ART, f"{p['id']}.glb"))]
    # The registry has not scanned the engine's folders yet, so load these by path.
    white, flat = (unreal.load_object(None, p) for p in ('/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture', '/Engine/EngineMaterials/DefaultNormal.DefaultNormal'))
    sample = texture(next(s['map'] for p in cast for s in p['slots'] if s['kind'] == 'hair'))
    flag = f'{HOME}/Materials/M_Person_Crowd'
    if fresh(flag, SELF):
        kinds = {k: library.load_asset(f'{HOME}/Materials/M_Person_{k.title()}') for k in
                 ('cloth', 'skin', 'eye', 'cornea', 'hair', 'fuzz', 'teeth', 'trim', 'metal', 'lamp', 'crowd')}
    else:
        kinds = masters(white, flat, sample)
        stamp(flag, SELF)
    props(kinds)
    skeleton_path = f'{HOME}/Meshes/SKEL_Person'
    for p in picked:
        skeleton = library.load_asset(skeleton_path) if library.does_asset_exist(skeleton_path) else None
        made = mesh(p['id'], skeleton)
        dress(made, [{**s, 'material': instance(p['id'], s, kinds)} for s in p['slots']])
        box = made.get_bounds()
        say(p['id'], 'ready', 'origin', box.origin.to_tuple(), 'extent', box.box_extent.to_tuple())
        crowd = os.path.join(ART, f"{p['id']}_crowd.glb")
        if os.path.exists(crowd):
            low = mesh(p['id'] + '_crowd', library.load_asset(skeleton_path))
            dress(low, [{'slot': 'Crowd', 'material': instance(p['id'], {'slot': 'Crowd', 'kind': 'crowd', 'map': f"{p['id']}_crowd.jpg"}, kinds)}])
    library.save_directory(HOME, only_if_is_dirty=True, recursive=True)
    say('built', len(picked), 'people in %.0f s' % (time.time() - start))


main()
