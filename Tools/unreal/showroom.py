"""Stand finished cars in a small map: `Tools/ue py Tools/unreal/showroom.py slug[:look] ... [--views=front34,cockpit] [--wait=5]`.

Looks are dry, wet, dirty, crash and night. Also writes Saved/showroom.json, a list of views for the game:
`Tools/ue game /Game/Vehicles/Showroom/Showroom -ExecCmds="Austerity.Shots Saved/showroom.json"`.
"""
import json
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from import_glb import TOOLS, asset, say, source

library = unreal.EditorAssetLibrary
edit = unreal.MaterialEditingLibrary
FOLDER = '/Game/Vehicles/Showroom'
LOOKS = {
    'dry': ({}, 'dry_day'),
    'wet': (dict(Wetness=1.0, Dirt=0.35), 'wet_dusk'),
    'dirty': (dict(Dirt=1.0, Salt=0.6, Rust=0.7, Fade=0.8), 'dry_day'),
    'crash': (dict(DamageFront=0.85, DamageLeft=0.6, Damage=0.85, Dirt=0.5), 'dry_day'),
    'night': (dict(Headlamps=1.0, Brake=1.0, IndicatorLeft=1.0, Dash=1.0, Wetness=0.7), 'blackout'),
}
OUTSIDE = {
    # azimuth from the nose, height, distance in car lengths, target height, field of view
    'front34': (38, 1.35, 1.45, 0.62, 40), 'rear34': (218, 1.5, 1.45, 0.62, 40), 'side': (90, 1.0, 1.75, 0.68, 38), 'low34': (320, 0.5, 1.15, 0.6, 46),
    'nose': (22, 0.95, 0.82, 0.62, 42), 'tail': (200, 1.0, 0.82, 0.62, 42), 'door': (100, 1.2, 0.6, 0.7, 50),
}
INSIDE = {'cockpit': (0, -10), 'cockpitR': (38, -24), 'cockpitL': (-50, -26), 'cockpitdown': (12, -54), 'cockpitback': (168, -14)}


def ue(p):
    return unreal.Vector(-p[2] * 100, p[0] * 100, p[1] * 100)


def floor():
    m = asset(FOLDER + '/M_Floor')
    if not m:
        m = TOOLS.create_asset('M_Floor', FOLDER, unreal.Material, unreal.MaterialFactoryNew())
        c = edit.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -300, 0)
        c.set_editor_property('constant', unreal.LinearColor(0.13, 0.13, 0.125, 1))
        r = edit.create_material_expression(m, unreal.MaterialExpressionConstant, -300, 200)
        r.set_editor_property('r', 0.72)
        edit.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR)
        edit.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
        edit.recompile_material(m)
        library.save_loaded_asset(m, only_if_is_dirty=False)
    return m


def tuned(material, look, values):
    name = f'{material.get_name()}_{look}'
    path = f'{FOLDER}/{name}'
    mi = asset(path) or TOOLS.create_asset(name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    edit.set_material_instance_parent(mi, material)
    known = {str(n) for n in edit.get_scalar_parameter_names(material)}
    for k, v in values.items():
        if k in known:
            edit.set_material_instance_scalar_parameter_value(mi, k, v)
    edit.update_material_instance(mi)
    library.save_loaded_asset(mi, only_if_is_dirty=False)
    return mi


def view(name, car, base, weather):
    size = car['size']
    if name in INSIDE:
        yaw, pitch = INSIDE[name]
        e = car['eye']['position']
        at = [e[0] + base[0], e[1], e[2] + base[2]]
        return dict(x=at[0], y=at[1], z=at[2], yaw=yaw, pitch=pitch, fov=84, weather=weather)
    az, high, far, aim, fov = OUTSIDE[name]
    k = size['d']
    a = math.radians(az)
    tall = max(1, size['height'] / 1.5)
    at = [base[0] + math.sin(a) * far * k, high * tall, base[2] - math.cos(a) * far * k]
    d = [base[0] - at[0], aim * tall - at[1], base[2] - at[2]]
    return dict(x=at[0], y=at[1], z=at[2], yaw=math.degrees(math.atan2(d[0], -d[2])), pitch=math.degrees(math.atan2(d[1], math.hypot(d[0], d[2]))), fov=fov, weather=weather)


def main(args):
    names = next((a.split('=')[1].split(',') for a in args if a.startswith('--views=')), ['front34', 'rear34', 'cockpit'])
    wait = next((float(a.split('=')[1]) for a in args if a.startswith('--wait=')), 5)
    wanted = [a.partition(':')[::2] for a in args if not a.startswith('-')]
    cars = json.load(open(source('Data/vehicles/meshes.json')))['cars']
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    level = FOLDER + '/Showroom'
    if library.does_asset_exist(level):
        levels.load_level(level)
        for a in actors.get_all_level_actors():
            actors.destroy_actor(a)
    else:
        levels.new_level(level, False)
    unreal.EditorLevelLibrary.get_editor_world().get_world_settings().set_editor_property('default_game_mode', unreal.GameModeBase)

    def mesh_actor(mesh, at, name):
        a = actors.spawn_actor_from_class(unreal.StaticMeshActor, at)
        a.set_actor_label(name)
        c = a.static_mesh_component
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_static_mesh(mesh)
        c.set_collision_profile_name('NoCollision')
        return a, c
    ground, c = mesh_actor(asset('/Engine/BasicShapes/Plane'), unreal.Vector(0, 0, 0), 'Floor')
    ground.set_actor_scale3d(unreal.Vector(400, 400, 1))
    c.set_material(0, floor())
    actors.spawn_actor_from_class(unreal.AusterityWeather, unreal.Vector(0, 0, 0))
    actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 0, 3000))
    views = []
    for i, (slug, look) in enumerate(wanted):
        look = look or 'dry'
        car = cars[slug]
        values, weather = LOOKS[look]
        base = [i * 14.0, 0, 0]
        for part in car['parts']:
            mesh = asset(f"{car['folder']}/{part['mesh']}")
            if not mesh:
                say('no mesh', part['mesh'])
                continue
            p = [part['pivot'][k] + base[k] for k in range(3)]
            a, c = mesh_actor(mesh, ue(p), f"{slug} {look} {part['name']}")
            for s in range(c.get_num_materials()):
                m = c.get_material(s)
                if m and values:
                    c.set_material(s, tuned(m, look, values))
        for v in names:
            views.append(dict(view(v, car, base, weather), name=f'{slug}-{look}-{v}', wait=wait))
    levels.save_current_level()
    json.dump(views, open(source('Saved/showroom.json'), 'w'), indent=1)
    say('showroom:', len(wanted), 'cars,', len(views), 'views')


if __name__ == '__main__':
    main(sys.argv[1:])
