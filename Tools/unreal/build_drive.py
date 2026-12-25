"""Make what the drive area needs in Content/: the mirror material and the handling course's own map.

Run it with `Tools/build-content.sh drive`. It replaces what it made before.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from graph import Graph, P  # noqa: E402

MAP = '/Game/Maps/Course'


def mirror():
    """The scene behind the car is captured in light units, so an unlit pane shows it at the right brightness."""
    g = Graph('/Game/Drive/M_Mirror', shading_model=unreal.MaterialShadingModel.MSM_UNLIT, used_with_nanite=False,
              used_with_instanced_static_meshes=False)
    image = g.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name='Image',
                   texture=unreal.load_asset('/Engine/EngineResources/Black'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    face = g.hlsl(
        # Old silver: a little green, darker towards the frame.
        'float2 e = abs(UV * 2 - 1); float rim = saturate((max(e.x, e.y) - 0.9) * 8);'
        'return Seen * float3(0.80, 0.86, 0.83) * (1 - 0.55 * rim * rim);',
        {'Seen': image, 'UV': g.uv(0)}, {'face': 3}, 'silver')
    g.out(P.MP_EMISSIVE_COLOR, face['face'])
    g.done()


def course():
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if unreal.EditorAssetLibrary.does_asset_exist(MAP):
        assert levels.load_level(MAP), 'could not open ' + MAP
        for actor in actors.get_all_level_actors():
            actors.destroy_actor(actor)
    else:
        assert levels.new_level(MAP), 'could not create ' + MAP
    yard = actors.spawn_actor_from_class(unreal.AusterityCourse, unreal.Vector(0, 0, 0))
    yard.set_actor_label('Course')
    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-400, -3400, 110))
    start.set_editor_property('player_start_tag', 'course')
    assert levels.save_current_level(), 'could not save ' + MAP


mirror()
course()
unreal.log('[austerity] drive content built')
