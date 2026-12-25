"""The campaign's props: one painted material, an instance per paint, and the meshes of SourceArt/Story/props.glb.

    Tools/ue run -ExecutePythonScript="Tools/unreal/build_story.py" -unattended -RenderOffscreen

The meshes come from `blender -b -P Tools/blender/story/props.py -- SourceArt/Story`.
"""
import os
import sys

import unreal

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.path.join(os.path.dirname(os.path.abspath(__file__)), '../blender/story')]
from graph import Graph, P, instance
from import_glb import asset, assign, import_glb, library, say, stale, stamp
from paints import PAINTS

HOME = '/Game/Story'
SELF, TABLE, ART = 'Tools/unreal/build_story.py', 'Tools/blender/story/paints.py', 'SourceArt/Story/props.glb'
FORCE = '--force' in sys.argv
# People, cars and debris meet these. The rest is too small to stop anybody.
SOLID = ('MeterRack', 'ShutterFrame', 'ShutterSlat', 'Trestle', 'BarrierPlank', 'SealPlate', 'ZincTub', 'RiserFrame', 'RiserCover', 'RiserCoverThen', 'Standpipe', 'Pail')

PAINT = r'''
struct Noise {
  float hash(float3 p) { return frac(sin(dot(p, float3(127.1, 311.7, 74.7))) * 43758.5453); }
  float at(float3 p) {
    float3 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
    return lerp(lerp(lerp(hash(i), hash(i + float3(1,0,0)), f.x), lerp(hash(i + float3(0,1,0)), hash(i + float3(1,1,0)), f.x), f.y),
                lerp(lerp(hash(i + float3(0,0,1)), hash(i + float3(1,0,1)), f.x), lerp(hash(i + float3(0,1,1)), hash(i + float3(1,1,1)), f.x), f.y), f.z);
  }
} n;
float3 p = Place * .01;
float broad = n.at(p * 5) * .6 + n.at(p * 17) * .4, fine = n.at(p * 60), grain = n.at(p * 210);
// Open is 1 in the clear and falls in corners. Old hands and weather take the paint off what sticks out.
float worn = smoothstep(.86, 1, Open) * smoothstep(.62, .82, broad * .7 + fine * .4) * Wear * (1 - Metal);
float dirt = saturate((1 - Open) * 1.1 + (broad - .55) * .5) * Wear;
float3 base = Tint.rgb * (.86 + .28 * broad) * (.95 + .1 * grain);
base = lerp(base, float3(.085, .05, .032) * (.7 + .6 * fine), worn * .8);
base = lerp(base, base * .28 + float3(.012, .01, .008), dirt * .75);
float wet = Wet * saturate(.35 + N.z);
base *= lerp(1, .74, wet * .5);
rough = lerp(saturate(Rough + (fine - .5) * .16 + dirt * .3 + worn * .35), .14, wet * .6);
metal = Metal * (1 - dirt * .5);
ao = lerp(1, .35 + .65 * Open, .8);
light = Tint.rgb * Glow;
return base;
'''


def material():
    path = HOME + '/M_Story'
    if FORCE or stale(path, SELF):
        g = Graph(path)
        world = asset('/Game/World/Materials/MPC_World')
        open_ = g.node(unreal.MaterialExpressionVertexColor)
        out = g.hlsl(PAINT, {
            'Tint': g.vector('Color', (.5, .5, .5, 1), 'Paint'), 'Rough': g.scalar('Roughness', .55, 'Paint'), 'Metal': g.scalar('Metallic', 0, 'Paint'),
            'Glow': g.scalar('Glow', 0, 'Paint'), 'Wear': g.scalar('Wear', 1, 'Paint'), 'Open': (open_, 'R'), 'Place': g.node(unreal.MaterialExpressionLocalPosition),
            'N': g.node(unreal.MaterialExpressionVertexNormalWS), 'Wet': g.shared(world, 'Wetness') if world else g.scalar('Wetness', 0, 'Paint'),
        }, {'base': 3, 'rough': 1, 'metal': 1, 'ao': 1, 'light': 3}, 'paint')
        for prop, name in ((P.MP_BASE_COLOR, 'base'), (P.MP_ROUGHNESS, 'rough'), (P.MP_METALLIC, 'metal'), (P.MP_AMBIENT_OCCLUSION, 'ao'), (P.MP_EMISSIVE_COLOR, 'light')):
            g.out(prop, out[name])
        g.done()
        stamp(path, SELF)
    for name, (r, green, b, rough, metal, glow) in PAINTS.items():
        instance(f'{HOME}/MI_Story_{name}', asset(path), {'Roughness': rough, 'Metallic': metal, 'Glow': glow}, {'Color': (r, green, b, 1)})


def meshes():
    if not FORCE and not stale(HOME + '/SM_WaterMeter', ART, SELF):
        return
    made = import_glb(ART, HOME, save=False)
    assign(made, lambda slot: f'{HOME}/MI_Story_{slot}')
    shapes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for name in SOLID:
        mesh = made.get('SM_' + name)
        if mesh and not shapes.get_simple_collision_count(mesh):
            shapes.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    library.save_directory(HOME, only_if_is_dirty=False, recursive=True)
    stamp(HOME + '/SM_WaterMeter', ART, SELF)
    say(len(made), 'props of the campaign')


material()
meshes()
say('story built')
