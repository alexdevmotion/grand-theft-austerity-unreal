"""Import glTF made in the original's space (metres, +Y up, -Z forward) so that a mesh placed at identity is right.

    from import_glb import import_glb, assign, asset
    meshes = import_glb('SourceArt/World/afi.glb', '/Game/World/Afi')
    assign(meshes, lambda slot: '/Game/World/Materials/MI_' + slot)

Everything about axes lives here: reference (x, y, z) metres becomes Unreal (-z, x, y) centimetres, the same rule as
AusterityAxes. Run with `Tools/ue py <script>`; scripts in this folder can import this module directly.
"""
import hashlib
import os
import time
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary


def say(*text):
    """Print where the noise of the editor log cannot hide it."""
    unreal.log('[austerity] ' + ' '.join(str(t) for t in text))


def source(path):
    return path if os.path.isabs(path) else os.path.join(ROOT, path)


def asset(path):
    """Load an asset or None. Never logs an error for a missing one."""
    return library.load_asset(path) if library.does_asset_exist(path) else None


def stale(path, *files):
    """True when `path` is missing or was made from a different version of `files`. Call `stamp` after making it."""
    made = asset(path)
    return made is None or library.get_metadata_tag(made, 'AusteritySource') not in (_mark(files), _dated(files))


def stamp(path, *files):
    made = asset(path)
    if made:
        library.set_metadata_tag(made, 'AusteritySource', _mark(files))
        library.save_loaded_asset(made)


def _mark(files):
    """By content, so that generated assets stay valid in another worktree or a fresh clone."""
    out = []
    for f in files:
        with open(source(f), 'rb') as data:
            out.append(os.path.basename(f) + ':' + hashlib.md5(data.read()).hexdigest())
    return ' '.join(out)


def _dated(files):
    """The mark of assets made before marks went by content."""
    return ' '.join('%s:%d:%d' % (os.path.basename(f), s.st_size, int(s.st_mtime)) for f, s in ((f, os.stat(source(f))) for f in files))


def pipeline(nanite=True, materials=False, skeletal=False, skeleton=None, physics=False, rotate=True, collision=False,
             animations=False, cards=12, field=1.0):
    p = unreal.InterchangeGenericAssetsPipeline()
    p.set_editor_property('use_source_name_for_asset', False)
    if rotate:
        p.set_editor_property('import_offset_rotation', unreal.Rotator(roll=0, pitch=0, yaw=90))
    common = p.get_editor_property('common_meshes_properties')
    common.set_editor_property('recompute_normals', False)
    common.set_editor_property('recompute_tangents', True)
    common.set_editor_property('use_full_precision_u_vs', True)
    common.set_editor_property('keep_sections_separate', False)
    mesh = p.get_editor_property('mesh_pipeline')
    mesh.set_editor_property('import_static_meshes', not skeletal)
    mesh.set_editor_property('import_skeletal_meshes', skeletal)
    mesh.set_editor_property('combine_static_meshes_behavior', unreal.InterchangeCombineStaticMeshesBehavior.DO_NOT_COMBINE)
    mesh.set_editor_property('build_nanite', nanite)
    mesh.set_editor_property('generate_lightmap_u_vs', False)
    mesh.set_editor_property('collision', collision)
    mesh.set_editor_property('max_lumen_mesh_cards', cards)
    mesh.set_editor_property('distance_field_resolution_scale', field)
    mesh.set_editor_property('create_physics_asset', physics)
    p.get_editor_property('animation_pipeline').set_editor_property('import_animations', animations)
    both = p.get_editor_property('common_skeletal_meshes_and_animations_properties')
    if skeleton:
        both.set_editor_property('skeleton', skeleton)
    m = p.get_editor_property('material_pipeline')
    m.set_editor_property('import_materials', materials)
    if not materials:
        m.get_editor_property('texture_pipeline').set_editor_property('import_textures', False)
    return p


def import_glb(path, folder, save=True, **options):
    """Import every mesh node of a GLB as its own asset named after the node. Returns {asset name: asset}.

    Options: nanite, materials (use the ones in the file; otherwise call `assign`), skeletal, skeleton, physics,
    animations, collision, rotate, cards (flat pieces Lumen may use to light one mesh),
    field (resolution of the distance field, 0 for things too thin to have one).
    """
    start = time.time()
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    data = unreal.InterchangeManager.create_source_data(source(path))
    params = unreal.ImportAssetParameters()
    params.set_editor_property('is_automated', True)
    params.set_editor_property('replace_existing', True)
    params.set_editor_property('override_pipelines', [unreal.SoftObjectPath(_hold(pipeline(**options)))])
    made = {}
    result = manager.import_asset(folder, data, params)
    objects = result if isinstance(result, (list, tuple)) else [result]
    for o in (x for group in objects for x in (group if isinstance(group, (list, tuple, unreal.Array)) else [group])):
        if isinstance(o, unreal.Object):
            made[o.get_name()] = o
    if not made:
        for name in library.list_assets(folder, recursive=False):
            o = library.load_asset(name)
            made[o.get_name()] = o
    if save:
        library.save_directory(folder, only_if_is_dirty=True, recursive=True)
    say('imported', path, 'as', len(made), 'assets in %.1f s' % (time.time() - start))
    return made


_kept = []


def _hold(p):
    """Interchange asks for paths. Keep the transient pipeline alive while it works."""
    _kept.append(p)
    return p.get_path_name()


def assign(meshes, choose, save=True):
    """Set the material of every slot from its imported name. `choose(slot)` returns an asset, a path or None."""
    missing, done = set(), []
    cache = {}
    for mesh in meshes.values():
        if not isinstance(mesh, (unreal.StaticMesh, unreal.SkeletalMesh)):
            continue
        key = 'static_materials' if isinstance(mesh, unreal.StaticMesh) else 'materials'
        slots = mesh.get_editor_property(key)
        out = []
        for slot in slots:
            name = str(slot.get_editor_property('imported_material_slot_name'))
            if name not in cache:
                pick = choose(name)
                cache[name] = asset(pick) if isinstance(pick, str) else pick
                if cache[name] is None:
                    missing.add(name)
            if cache[name]:
                slot.set_editor_property('material_interface', cache[name])
            out.append(slot)
        mesh.set_editor_property(key, out)
        done.append(mesh)
    if save and done:
        # All at once. One by one, each waits for its own build and opens a progress window.
        unreal.EditorLoadingAndSavingUtils.save_packages([m.get_outermost() for m in done], False)
    if missing:
        say('no material for', ', '.join(sorted(missing)))
    return missing


def texture(path, folder, srgb=True, normal=False, mask=False, name=None, virtual=False, size=None, height=False, stream=True):
    """Import one image as a texture, once per version of the file."""
    name = name or 'T_' + os.path.splitext(os.path.basename(path))[0]
    where = folder + '/' + name
    if not stale(where, path):
        t = asset(where)
        if t.get_editor_property('never_stream') == stream and not height:
            t.set_editor_property('never_stream', not stream)
            library.save_loaded_asset(t)
        return t
    task = unreal.AssetImportTask()
    task.set_editor_properties({'filename': source(path), 'destination_path': folder, 'destination_name': name,
                                'automated': True, 'replace_existing': True, 'save': False})
    TOOLS.import_asset_tasks([task])
    t = asset(where)
    if not t:
        raise RuntimeError('could not import ' + path)
    t.set_editor_property('srgb', srgb and not normal and not mask and not height)
    kind = unreal.TextureCompressionSettings
    t.set_editor_property('compression_settings', kind.TC_NORMALMAP if normal else kind.TC_MASKS if mask else kind.TC_DISPLACEMENTMAP if height else kind.TC_DEFAULT)
    if height:
        t.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        t.set_editor_property('never_stream', True)
        t.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
    if normal:
        t.set_editor_property('flip_green_channel', False)
    # Streaming cannot see how large a texture is drawn when only HLSL samples it, and leaves it blurred.
    t.set_editor_property('never_stream', not stream or height)
    if virtual:
        t.set_editor_property('virtual_texture_streaming', True)
    if size:
        t.set_editor_property('max_texture_size', size)
    stamp(where, path)
    return t
