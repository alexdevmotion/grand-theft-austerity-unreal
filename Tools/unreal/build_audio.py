"""Import every cue in Data/audio/cues.json as a SoundWave under /Game/Audio. Safe to run again.

    Tools/ue py Tools/unreal/build_audio.py [--force] [--public]

Some recordings of the original may be used in a game but not published as files. When they are in Local/Audio, they
are imported. Otherwise, or with --public, the replacements in SourceArt/Audio take the same asset names. See
docs/provenance.md.

Speech and music are streamed Bink. Short effects stay in memory so they start on the frame they are asked for.
Volume groups, reverbs and attenuation are made in C++ (Source/AusterityAudio/Private/AusterityMix.cpp), not here.
"""
import hashlib
import json
import os
import sys

import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OPTIONS = ' '.join(sys.argv) + ' ' + unreal.SystemLibrary.get_command_line()
FORCE = '--force' in OPTIONS
PUBLIC = '--public' in OPTIONS
assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
RECIPE = '3'  # Raise it when the settings below change.


def choose(cue):
    """The local original if it is there, or else the file in the repository."""
    original = cue.get('original')
    if original and not PUBLIC and os.path.exists(os.path.join(ROOT, original['file'])):
        return {**cue, **original}
    return cue


def settings(wave, cue):
    looping = bool(cue['loop'])
    # The whole city can talk at once, so nothing longer than a gesture is decoded into memory.
    long = cue['duration'] > 2.5 or bool(cue['text'])
    wave.set_editor_property('looping', looping)
    wave.set_editor_property('sound_asset_compression_type', unreal.SoundAssetCompressionType.BINK_AUDIO)
    wave.set_editor_property('compression_quality', 70 if cue['group'] in ('music', 'radio') or cue['text'] else 60)
    wave.set_editor_property(
        'loading_behavior',
        unreal.SoundWaveLoadingBehavior.LOAD_ON_DEMAND if long else unreal.SoundWaveLoadingBehavior.RETAIN_ON_LOAD)
    wave.set_editor_property('virtualization_mode', unreal.VirtualizationMode.PLAY_WHEN_SILENT if looping else unreal.VirtualizationMode.DISABLED)


def main():
    with open(os.path.join(ROOT, 'Data/audio/cues.json'), encoding='utf8') as f:
        cues = {name: choose(cue) for name, cue in json.load(f)['cues'].items()}
    replaced = [cue for cue in cues.values() if 'original' in cue]
    originals = sum(cue['origin'] == 'elevenlabs' for cue in replaced)
    done = kept = 0
    missing, pending = [], []
    for cue in cues.values():
        source = os.path.join(ROOT, cue['file'])
        if not os.path.exists(source):
            missing.append(cue)
            continue
        with open(source, 'rb') as f:
            head = f.read(64)
            if head.startswith(b'version https://git-lfs'):
                raise RuntimeError(cue['file'] + ' is a Git LFS pointer. Run git lfs pull.')
            digest = hashlib.sha1(head + f.read()).hexdigest() + '-' + RECIPE
        if not FORCE and assets.does_asset_exist(cue['asset']):
            if assets.get_metadata_tag(assets.load_asset(cue['asset']), 'SourceHash') == digest:
                kept += 1
                continue
        pending.append((cue, source, digest))

    for at in range(0, len(pending), 50):
        batch = pending[at:at + 50]
        tasks = []
        for cue, source, _ in batch:
            task = unreal.AssetImportTask()
            task.filename = source
            task.destination_path, task.destination_name = cue['asset'].rsplit('/', 1)
            task.automated = task.replace_existing = True
            task.save = False
            task.factory = unreal.SoundFactory()
            tasks.append(task)
        tools.import_asset_tasks(tasks)
        for cue, _, digest in batch:
            wave = assets.load_asset(cue['asset'])
            if not wave:
                raise RuntimeError('Import failed: ' + cue['asset'])
            settings(wave, cue)
            assets.set_metadata_tag(wave, 'SourceHash', digest)
            if not assets.save_loaded_asset(wave, False):
                raise RuntimeError('Could not save ' + cue['asset'])
            done += 1
        unreal.log(f'[audio] {done}/{len(pending)}')

    wanted = {cue['asset'] for cue in cues.values()}
    for path in assets.list_assets('/Game/Audio', recursive=True):
        package = path.split('.')[0]
        if package.startswith(('/Game/Audio/Cues/', '/Game/Audio/Recorder/')) and package not in wanted:
            assets.delete_asset(package)
    local = [c for c in missing if c.get('local')]
    if len(local) != len(missing):
        raise RuntimeError('Missing recordings: ' + ', '.join(c['id'] for c in missing if not c.get('local')))
    unreal.log(f'[audio] recordings that stay out of the repository: {originals} of {len(replaced)} from Local/Audio/original, '
               f'{len(replaced) - originals} replacements from SourceArt/Audio')
    unreal.log(f'[audio] imported {done}, unchanged {kept}' + (f', {len(local)} recorder extracts not present' if local else ''))


main()
