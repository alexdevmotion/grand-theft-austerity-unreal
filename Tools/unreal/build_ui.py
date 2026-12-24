"""Import the interface's artwork into /Game/UI/Art. Run with: Tools/ue py Tools/unreal/build_ui.py

Safe to run again: a picture is imported only when its file changed. Fonts are read from Data/ui/fonts as they are.
The pictures come from Tools/ref-export/ui/bake.mjs.
"""
import hashlib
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
