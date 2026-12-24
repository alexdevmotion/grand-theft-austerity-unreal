"""Create an empty lit test map at /Game/Maps/Romania when no area has built the real one.

It keeps packaging and the test harness provable on a skeleton checkout. The world area's build script replaces it.
"""
import unreal

MAP = '/Game/Maps/Romania'

if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    unreal.log(f'{MAP} exists, leaving it alone')
else:
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    assert levels.new_level(MAP), f'could not create {MAP}'

    def spawn(kind, location=(0, 0, 0), rotation=(0, 0, 0), label=None):
        actor = actors.spawn_actor_from_class(kind, unreal.Vector(*location), unreal.Rotator(*rotation))
        if label:
            actor.set_actor_label(label)
        return actor

    floor = spawn(unreal.StaticMeshActor, (0, 0, -50), label='FallbackFloor')
    floor.static_mesh_component.set_static_mesh(unreal.load_asset('/Engine/BasicShapes/Cube'))
    floor.set_actor_scale3d(unreal.Vector(4000, 4000, 1))
    sun = spawn(unreal.DirectionalLight, (0, 0, 1000), (0, -25, 40), 'FallbackSun')
    sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sun.light_component.set_editor_property('atmosphere_sun_light', True)
    spawn(unreal.SkyAtmosphere)
    sky = spawn(unreal.SkyLight)
    sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky.light_component.set_editor_property('real_time_capture', True)
    start = spawn(unreal.PlayerStart, (0, 0, 120), label='FallbackStart')
    start.set_editor_property('player_start_tag', 'story')
    assert levels.save_current_level(), 'could not save the fallback map'
    unreal.log(f'Created the fallback {MAP}')
