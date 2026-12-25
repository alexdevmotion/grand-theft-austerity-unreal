"""Import the exported world and build /Game/Maps/Romania. Safe to run again: unchanged files are skipped.

Run it with Tools/build-world.sh [steps] [regions]. That sets WORLD_STEPS (materials,meshes,props,rides,kit,clutter,level) and
WORLD_REGIONS, which limits the import to region files whose name matches.
"""
import gzip
import json
import os
import re
import shutil
import struct
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import unreal
from import_glb import ROOT, asset, assign, import_glb, library, say, stamp, stale
import world_materials

BASE = '/Game/World'
MAP = '/Game/Maps/Romania'
REGIONS = os.path.join(ROOT, 'SourceArt/World/regions')
only = re.compile(os.environ.get('WORLD_REGIONS', '.'))
steps = os.environ.get('WORLD_STEPS', 'materials,meshes,props,rides,kit,clutter,level').split(',')

SURFACES = ['Default', 'Asphalt', 'Paving', 'Concrete', 'Cobbles', 'Gravel', 'Mud', 'Grass', 'Snow', 'Sand', 'Metal', 'Wood', 'Glass', 'Fabric', 'Water', 'Ice', 'Foliage', 'Rock']
FEEL = {'asphalt': 'Asphalt', 'paint': 'Asphalt', 'groove': 'Asphalt', 'rail': 'Metal', 'land': 'Paving', 'kerb': 'Concrete', 'quay': 'Concrete',
        'metal': 'Metal', 'wood': 'Wood', 'boarding': 'Wood', 'vertical': 'Wood', 'shingle': 'Wood', 'fabric': 'Fabric', 'textile': 'Fabric',
        'frost': 'Snow', 'conifer': 'Foliage', 'bark': 'Wood', 'lens': 'Glass', 'glass': 'Glass', 'casement': 'Glass', 'river': 'Water', 'cascade': 'Water', 'lake': 'Water', 'sea': 'Water',
        'pass': 'Asphalt', 'slope': 'Grass', 'rock': 'Rock', 'blade': 'Grass', 'leaf': 'Foliage'}


def unpack():
    """Git holds the geometry as .glb.gz. The newer of the two files wins, so a fresh export is never undone."""
    for folder, _, files_ in os.walk(os.path.join(ROOT, 'SourceArt/World')):
        for f in files_:
            packed = os.path.join(folder, f)
            if not f.endswith('.glb.gz') or (os.path.exists(packed[:-3]) and os.path.getmtime(packed[:-3]) >= os.path.getmtime(packed)):
                continue
            with gzip.open(packed) as data, open(packed[:-3], 'wb') as out:
                shutil.copyfileobj(data, out)


def names_in(path):
    """Mesh and material names from the JSON half of a GLB."""
    with open(path, 'rb') as f:
        f.read(12)
        size = struct.unpack('<II', f.read(8))[0]
        data = json.loads(f.read(size))
    return [n['name'] for n in data['nodes']], [m['name'] for m in data['materials']]


def files():
    # The middle of the city first, so that a run cut short is still worth something.
    return sorted((f for f in os.listdir(REGIONS) if f.endswith('.glb') and only.search(f)), key=lambda f: (f != 'metro.glb', not near(f), not f.startswith('mountain'), f))


def near(f):
    """Is this one of the regions the story walks through?"""
    at = re.search(r'_(-?\d+)_(-?\d+)\.glb$', f)
    return bool(at) and f.startswith(('city', 'ground')) and -2 <= int(at[1]) <= 1 and -1 <= int(at[2]) <= 0


def physical():
    made = {}
    for i, name in enumerate(SURFACES[1:], 1):
        path = BASE + '/Physics/PM_' + name
        m = asset(path)
        if m:
            made[name] = m
            continue
        if not m:
            folder, short = path.rsplit('/', 1)
            m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(short, folder, unreal.PhysicalMaterial, unreal.PhysicalMaterialFactoryNew())
        m.set_editor_property('surface_type', getattr(unreal.PhysicalSurface, 'SURFACE_TYPE%d' % i))
        grip = {'Snow': .35, 'Ice': .12, 'Mud': .5, 'Grass': .55, 'Gravel': .65, 'Sand': .55, 'Metal': .5, 'Glass': .4, 'Water': .1}.get(name, .85)
        m.set_editor_property('friction', grip)
        m.set_editor_property('restitution', .05)
        library.save_loaded_asset(m, only_if_is_dirty=False)
        made[name] = m
    return made


def solid(mesh, walkable):
    """Exact collision for anything fixed. Nanite keeps a full fallback mesh so that collision matches the picture."""
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', True)
    nanite.set_editor_property('fallback_target', unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
    nanite.set_editor_property('fallback_percent_triangles', 1.0)
    mesh.set_editor_property('nanite_settings', nanite)
    body = mesh.get_editor_property('body_setup')
    if body:
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)


def build_materials():
    sections = {'leaf', 'kerb', 'quay', 'bark', 'lens', 'conifer', 'metal', 'rock', 'blade', 'pass', 'slope', 'lake'}
    for f in os.listdir(os.path.join(ROOT, 'SourceArt/World/regions')):
        if f.endswith('.glb'):
            sections |= set(names_in(os.path.join(REGIONS, f))[1])
    sections |= set(names_in(os.path.join(ROOT, 'SourceArt/World/props.glb'))[1])
    sections.discard('collision')
    world_materials.build(sorted(sections))
    feel = physical()
    for name in sections:
        m = asset(world_materials.HOME + '/MI_' + name)
        kind = FEEL.get(name.split('__')[0], 'Concrete')
        if m and m.get_editor_property('phys_material') != feel[kind]:
            m.set_editor_property('phys_material', feel[kind])
            library.save_loaded_asset(m, only_if_is_dirty=False)


def material(slot):
    return world_materials.HOME + '/MI_' + slot


def build_meshes():
    total = files()
    for i, f in enumerate(total):
        path = 'SourceArt/World/regions/' + f
        folder = BASE + '/Regions/' + f[:-4].replace('-', 'm')
        names, _ = names_in(os.path.join(REGIONS, f))
        first = folder + '/' + names[0].replace('-', '_')
        marker = folder + '/' + names[0]
        found = asset(first) or asset(marker)
        if found and not stale(found.get_path_name().split('.')[0], path):
            continue
        # Nanite is switched on together with its fallback settings, so that each mesh is built once.
        # An asset that has the file's own name would turn the import into a re-import of that one asset.
        alias = os.path.join(ROOT, 'Saved/import', 'region__' + f)
        os.makedirs(os.path.dirname(alias), exist_ok=True)
        shutil.copyfile(os.path.join(REGIONS, f), alias)
        meshes = import_glb(alias, folder, save=False, nanite=False, cards=32, field=.03 if f.startswith(('ground', 'mountain', 'pass')) else .55 if near(f) or f == 'metro.glb' else .05)
        for name, mesh in meshes.items():
            if isinstance(mesh, unreal.StaticMesh):
                solid(mesh, name)
        assign(meshes, material, save=True)
        os.remove(alias)
        if len(meshes) < len(names):
            raise RuntimeError('%s has %d pieces and only %d arrived' % (f, len(names), len(meshes)))
        # Pieces of an earlier export must not stay behind in the level.
        for old in library.list_assets(folder, recursive=False):
            if old.split('.')[-1] not in meshes:
                library.delete_asset(old)
        made = asset(first) or asset(marker)
        stamp(made.get_path_name().split('.')[0], path)
        say('%d of %d regions' % (i + 1, len(total)))


def build_props():
    path = 'SourceArt/World/props.glb'
    folder = BASE + '/Props'
    if not stale(folder + '/prop_bin_1', path):
        return
    meshes = import_glb(path, folder, save=False, collision=True)
    assign(meshes, material, save=True)
    stamp(folder + '/prop_bin_1', path)


def build_rides():
    """Moving parts of the Luna Park. AAusterityStreet turns them."""
    path, where = 'SourceArt/World/rides.glb', BASE + '/Rides'
    if not os.path.exists(os.path.join(ROOT, path)) or not stale(where + '/ride_wheel', path):
        return
    assign(import_glb(path, where, save=False, collision=False, field=0.0), material, save=True)
    stamp(where + '/ride_wheel', path)


def build_kit():
    """Lamps, trees and rain from Tools/ref-export/world/kit.mjs."""
    for name, folder, first in (('lamps', 'Lamps', 'lamp_mast'), ('trees', 'Trees', 'tree_1'), ('spruces', 'Trees', 'spruce_1'), ('ground', 'Trees', 'rock_1'), ('weather', 'Weather', 'rain_box')):
        path = 'SourceArt/World/kit/' + name + '.glb'
        where = BASE + '/' + folder
        if not stale(where + '/' + first, path):
            continue
        meshes = import_glb(path, where, save=False, collision=True, nanite=name != 'weather', field=0.0 if name in ('trees', 'lamps', 'weather') else 1.0)
        meshes = {k: m for k, m in meshes.items() if names_in(os.path.join(ROOT, path))[0].count(k)}
        for m in meshes.values():
            if name != 'weather':
                # Twigs must keep their area when Nanite merges them, or distant trees go bald.
                n = m.get_editor_property('nanite_settings')
                n.set_editor_property('shape_preservation', unreal.NaniteShapePreservation.PRESERVE_AREA)
                m.set_editor_property('nanite_settings', n)
        for k, reach in (('fire', unreal.Vector(130, 130, 260)), ('smoke', unreal.Vector(900, 900, 2000))):
            if k in meshes:
                meshes[k].set_editor_property('positive_bounds_extension', reach)
                meshes[k].set_editor_property('negative_bounds_extension', reach)
        assign(meshes, material, save=True)
        stamp(where + '/' + first, path)


def build_clutter():
    """Photo-scanned things from Tools/ref-export/world/clutter.mjs."""
    path, where = 'SourceArt/World/clutter/clutter.glb', BASE + '/Clutter'
    if not stale(where + '/manhole', path):
        return
    meshes = import_glb(path, where, save=False, collision=True)
    looks = world_materials.scanned(sorted({m for m in names_in(os.path.join(ROOT, path))[1] if m != 'collision'}))
    for mesh in meshes.values():
        # Leaves and glass keep their area when Nanite merges triangles.
        n = mesh.get_editor_property('nanite_settings')
        n.set_editor_property('shape_preservation', unreal.NaniteShapePreservation.PRESERVE_AREA)
        mesh.set_editor_property('nanite_settings', n)
    assign(meshes, looks.get, save=True)
    stamp(where + '/manhole', path)


def build_level():
    present = {f[:-4].replace('-', 'm') for f in os.listdir(REGIONS)}
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if library.does_asset_exist(MAP):
        levels.load_level(MAP)
        for a in actors.get_all_level_actors():
            if 'austerity.world' in [str(t) for t in a.tags]:
                actors.destroy_actor(a)
    else:
        levels.new_level(MAP, False)

    def spawn(kind, name, at=unreal.Vector(0, 0, 0), turn=unreal.Rotator(0, 0, 0), folder='World'):
        a = actors.spawn_actor_from_class(kind, at, turn)
        a.set_actor_label(name)
        a.set_folder_path(folder)
        a.set_editor_property('tags', ['austerity.world'])
        return a
    count = 0
    for region in sorted(library.list_assets(BASE + '/Regions', recursive=True)):
        mesh = library.load_asset(region)
        if not isinstance(mesh, unreal.StaticMesh):
            continue
        name = mesh.get_name()
        if name.startswith('metro') or region.split('/')[4] not in present:
            continue
        a = spawn(unreal.StaticMeshActor, name, folder='World/' + region.split('/')[4])
        c = a.static_mesh_component
        c.set_static_mesh(mesh)
        c.set_mobility(unreal.ComponentMobility.STATIC)
        kind = name.split('_')[0]
        if kind in ('soft', 'paint', 'water', 'ridge'):
            c.set_collision_profile_name('NoCollision')
            c.set_editor_property('affect_distance_field_lighting', False)
        if kind in ('paint', 'water', 'ground'):
            c.set_editor_property('cast_shadow', kind == 'ground')
        count += 1
    # The four stations share their running tunnels and island furniture.
    for i, stop in enumerate(json.load(open(os.path.join(ROOT, 'Data/world/transit.json')))['metro']):
        o = stop['origin']
        for part in ('undefined', '2', str(3 + i)):
            mesh = asset(BASE + '/Regions/metro/metro_' + part)
            if mesh:
                a = spawn(unreal.StaticMeshActor, stop['key'] + '_' + part, unreal.Vector(-o['z'] * 100, o['x'] * 100, o['y'] * 100), folder='World/metro')
                a.static_mesh_component.set_static_mesh(mesh)
                a.static_mesh_component.set_mobility(unreal.ComponentMobility.STATIC)
                count += 1
    for kind in ('AusterityWeather', 'AusterityStreet'):
        k = getattr(unreal, kind, None)
        if k:
            a = spawn(k, kind)
            if kind == 'AusterityStreet':
                kit = [library.load_asset(p) for f in ('Props', 'Lamps', 'Trees', 'Clutter', 'Weather', 'Rides') for p in library.list_assets(BASE + '/' + f, recursive=True)]
                a.set_editor_property('kit', [m for m in kit if isinstance(m, unreal.StaticMesh)]) if hasattr(a, 'kit') else say('compile first: the street actor holds no meshes')
        else:
            say('no class', kind)
    anchors = json.load(open(os.path.join(ROOT, 'Data/world/anchors.json')))

    def pose(p, up=1.0):
        return unreal.Vector(-p['z'] * 100, p['x'] * 100, (p.get('y', 0) + up) * 100), unreal.Rotator(0, 0, -p.get('yaw', 0) * 57.29578)
    at, turn = pose(anchors['story']['hero'])
    start = spawn(unreal.PlayerStart, 'Story start', at, turn, 'Starts')
    start.set_editor_property('player_start_tag', 'story')
    for name, tag in (('story', 'continue'), ('story', 'free')):
        s = spawn(unreal.PlayerStart, tag, at, turn, 'Starts')
        s.set_editor_property('player_start_tag', tag)
    levels.save_current_level()
    say(count, 'meshes placed')


unpack()
started = time.time()
for step in steps:
    globals()['build_' + step]()
    say(step, 'done at %.0f s' % (time.time() - started))
say('world built')
