"""Everything the streets draw. The editor has to be able to render, because this compiles materials:

    Tools/ue run -ExecutePythonScript="Tools/unreal/build_streets.py" -unattended -RenderOffscreen

Lamp, beam and coachwork materials, the tram, the bus and the helicopter from SourceArt/Streets, and one light mesh per car for distant
traffic, thinned out of the finished cars with Blender. Each step is skipped while its sources are unchanged.
"""
import glob
import json
import os
import shutil
import subprocess
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from graph import Graph, P, instance
from import_glb import ROOT, asset, assign, import_glb, library, say, source, stale, stamp

HOME = '/Game/Streets'
FORCE = '--force' in sys.argv
WORLD = '/Game/World/Materials/MPC_World'

# Colour, roughness, metal and what glows after dark.
COACH = {
    'Cream': ((.50, .44, .33), .42, 0, 0), 'Jade': ((.03, .15, .125), .4, 0, 0), 'Red': ((.29, .02, .016), .4, 0, 0),
    'Dark': ((.02, .021, .023), .7, 0, 0), 'Metal': ((.24, .25, .26), .45, .8, 0), 'Glass': ((.02, .026, .03), .07, 0, .55),
    'Rubber': ((.012, .012, .012), .85, 0, 0), 'Head': ((.9, .85, .7), .2, 0, 14), 'Tail': ((.45, .01, .008), .25, 0, 3),
    'Board': ((.012, .012, .013), .5, 0, 0), 'Olive': ((.055, .078, .066), .48, 0, 0), 'Orange': ((.6, .22, .04), .5, 0, 0),
}


def lamp():
    """A lit lens, as bright on the picture at noon as at midnight: Glow 1 is paper white. Real nits would drown in daylight or bloom at night."""
    path = HOME + '/M_StreetLamp'
    if not FORCE and not stale(path, 'Tools/unreal/build_streets.py'):
        return
    g = Graph(path, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, used_with_instanced_static_meshes=True)
    out = g.hlsl('return Tint.rgb * Glow / max(Exposure, 1e-5);', {'Tint': g.vector('Color', (1, .8, .5, 1), 'Lamp'), 'Glow': g.scalar('Glow', 4, 'Lamp'),
                                                                 'Exposure': g.node(unreal.MaterialExpressionEyeAdaptation)}, {'light': 3}, 'lamp')
    g.out(P.MP_EMISSIVE_COLOR, out['light'])
    g.done()
    stamp(path, 'Tools/unreal/build_streets.py')


def beam():
    """The helicopter's light in the air. Fades along the cone and where it is seen edge on."""
    path = HOME + '/M_StreetBeam'
    if not FORCE and not stale(path, 'Tools/unreal/build_streets.py'):
        return
    g = Graph(path, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=False)
    inputs = {
        'Tint': g.vector('Color', (.72, .82, 1, 1), 'Beam'), 'Glow': g.scalar('Glow', .16, 'Beam'),
        'Local': g.node(unreal.MaterialExpressionLocalPosition), 'N': g.node(unreal.MaterialExpressionVertexNormalWS),
        'V': g.node(unreal.MaterialExpressionCameraVectorWS), 'Exposure': g.node(unreal.MaterialExpressionEyeAdaptation),
        'Night': g.shared(asset(WORLD), 'Night') if asset(WORLD) else g.scalar('Night', 1, 'Beam'), 'Fade': g.node(unreal.MaterialExpressionDepthFade, fade_distance_default=300.0),
    }
    out = g.hlsl('float along = saturate(.5 - Local.z * .01);\nfloat rim = pow(saturate(abs(dot(normalize(N), V))), 2.2);\n'
                 'return Tint.rgb * Glow * rim * Fade * lerp(1.0, .12, along) * lerp(.12, 1, Night) / max(Exposure, 1e-5);', inputs, {'light': 3}, 'beam')
    g.out(P.MP_EMISSIVE_COLOR, out['light'])
    g.done()
    stamp(path, 'Tools/unreal/build_streets.py')


def blur():
    """What is left of rotor blades at speed."""
    path = HOME + '/M_StreetBlur'
    if not FORCE and not stale(path, 'Tools/unreal/build_streets.py'):
        return
    g = Graph(path, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
    out = g.hlsl('float r = length(Local.xy) * .02;\nveil = .13 * smoothstep(.12, .3, r) * (1 - smoothstep(.985, 1, r) * .5) * (.75 + .5 * smoothstep(.9, .97, r));\n'
                 'return lerp(float3(.012, .013, .015), float3(.2, .09, .02), smoothstep(.92, .96, r) * .5);',
                 {'Local': g.node(unreal.MaterialExpressionLocalPosition)}, {'light': 3, 'veil': 1}, 'blur')
    g.out(P.MP_EMISSIVE_COLOR, out['light'])
    g.out(P.MP_OPACITY, out['veil'])
    g.done()
    stamp(path, 'Tools/unreal/build_streets.py')


def coachwork():
    path = HOME + '/M_StreetCoach'
    if FORCE or stale(path, 'Tools/unreal/build_streets.py'):
        g = Graph(path, used_with_instanced_static_meshes=True, used_with_nanite=True)
        shared = asset(WORLD)
        inputs = {
            'Tint': g.vector('Color', (.5, .5, .5, 1), 'Coach'), 'Rough': g.scalar('Roughness', .5, 'Coach'), 'Metal': g.scalar('Metallic', 0, 'Coach'),
            'Glow': g.scalar('Glow', 0, 'Coach'), 'Place': g.node(unreal.MaterialExpressionLocalPosition), 'N': g.node(unreal.MaterialExpressionVertexNormalWS),
            'Wet': g.shared(shared, 'Wetness') if shared else g.scalar('Wetness', 0, 'Coach'),
            'Night': g.shared(shared, 'Night') if shared else g.scalar('Night', 0, 'Coach'),
        }
        code = r'''
float3 p = Place * .01;
float2 cell = floor(p.xz * 9);
float speck = frac(sin(dot(cell, float2(12.99, 78.23))) * 43758.5);
// Road film: heavy on the skirt, streaks below the windows, dust on the roof.
float skirt = saturate(1 - (p.z - .3) / 1.1);
float streak = frac(sin(floor(p.x * 7) * 91.7) * 4375.5) * saturate(1 - abs(p.z - 1.2) * 1.3);
float dirt = saturate(skirt * (.55 + .3 * speck) + streak * .22 + saturate(N.z) * .18) * (1 - Metal * .5);
float3 base = lerp(Tint.rgb, float3(.075, .06, .043), dirt * .62);
float wet = Wet * saturate(.4 + N.z);
base *= lerp(1, .72, wet * .6);
rough = lerp(lerp(Rough, .82, dirt * .7), .12, wet * .7);
metal = Metal * (1 - dirt * .6);
light = float3(1, .74, .42) * Glow * Night;
return base;
'''
        out = g.hlsl(code, inputs, {'base': 3, 'rough': 1, 'metal': 1, 'light': 3}, 'coachwork')
        g.out(P.MP_BASE_COLOR, out['base'])
        g.out(P.MP_ROUGHNESS, out['rough'])
        g.out(P.MP_METALLIC, out['metal'])
        g.out(P.MP_EMISSIVE_COLOR, out['light'])
        g.done()
        stamp(path, 'Tools/unreal/build_streets.py')
    parent = asset(path)
    for name, (colour, rough, metal, glow) in COACH.items():
        instance(f'{HOME}/MI_Coach_{name}', parent, {'Roughness': rough, 'Metallic': metal, 'Glow': glow}, {'Color': (*colour, 1)})


def coaches():
    for name in ('SM_Tram', 'SM_Bus', 'SM_Helicopter', 'SM_Rotor', 'SM_TailRotor'):
        file = f'SourceArt/Streets/{name}.glb'
        if not FORCE and not stale(f'{HOME}/{name}', file, 'Tools/unreal/build_streets.py'):
            continue
        made = {k: v for k, v in import_glb(file, HOME, save=False).items() if k == name}
        assign(made, lambda slot: f'{HOME}/MI_Coach_{slot}')
        stamp(f'{HOME}/{name}', file, 'Tools/unreal/build_streets.py')


def far():
    """Distant cars. They keep the materials of the real one, except glass, which nobody looks through at 60 m."""
    cars = json.load(open(source('Data/vehicles/meshes.json')))['cars']
    wanted = {}
    for slug, car in cars.items():
        name, glb = 'Cruiser' if slug == 'militia-cruiser' else car['style'], f'SourceArt/Vehicles/{slug}/{slug}.glb'
        if slug.endswith('-prize') or not os.path.exists(source(glb)) or not asset(f"{car['folder']}/{car['parts'][0]['mesh']}"):
            continue
        if FORCE or stale(f'{HOME}/SM_Far_{name}', glb, 'Tools/blender/streets/far.py'):
            wanted[name] = (slug, car, glb)
    blender = shutil.which('blender') or '/Applications/Blender.app/Contents/MacOS/Blender'
    if not wanted:
        return
    if not os.path.exists(blender):
        say('no Blender, so distant cars stay boxes')
        return
    out = source('Saved/Streets/far')
    # Thinning takes longer than the import, so whatever is already newer than its car stays.
    thinned = lambda name: f'{out}/far_{name}.glb'
    age = lambda file: os.path.getmtime(file) if os.path.exists(file) else 0
    late = [f'{name}={slug}' for name, (slug, car, glb) in wanted.items() if age(thinned(name)) < max(age(source(glb)), age(source('Tools/blender/streets/far.py')))]
    if late:
        run = subprocess.run([blender, '-b', '-P', source('Tools/blender/streets/far.py'), '--',
                              source('Data/vehicles/meshes.json'), source('SourceArt/Vehicles'), out, *late], capture_output=True, text=True)
        for line in run.stdout.splitlines():
            if line.startswith('far '):
                say(line)
    for style, (slug, car, glb) in wanted.items():
        file, name = f'{out}/far_{style}.glb', f'SM_Far_{style}'
        if not os.path.exists(file):
            say('no distant mesh for', slug)
            continue
        made = {k: v for k, v in import_glb(file, HOME, save=False).items() if k == name}
        short = slug.replace('-', '_')

        def choose(slot):
            if slot.startswith(('Glass', 'Lens')):
                return f'{HOME}/MI_Coach_Glass'
            own = f"{car['folder']}/MI_{short}_{''.join(c if c.isalnum() else '_' for c in slot)}"
            return own if asset(own) else f'{HOME}/MI_Coach_Dark'

        assign(made, choose)
        stamp(f'{HOME}/{name}', glb, 'Tools/blender/streets/far.py')


lamp()
beam()
blur()
coachwork()
coaches()
far()
say('streets built')
