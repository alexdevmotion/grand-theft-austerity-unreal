"""Small helpers to write materials as code: parameters in, one HLSL block, properties out."""
import unreal
from import_glb import TOOLS, asset, library

edit = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty
S = unreal.MaterialSamplerType
KIND = {1: unreal.CustomMaterialOutputType.CMOT_FLOAT1, 2: unreal.CustomMaterialOutputType.CMOT_FLOAT2,
        3: unreal.CustomMaterialOutputType.CMOT_FLOAT3, 4: unreal.CustomMaterialOutputType.CMOT_FLOAT4}


class Graph:
    """Wraps one material. Nodes are created off to the left so the graph stays readable in the editor."""

    def __init__(self, path, **properties):
        folder, name = path.rsplit('/', 1)
        self.material = asset(path) or TOOLS.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
        edit.delete_all_material_expressions(self.material)
        for key, value in {'used_with_nanite': True, 'used_with_instanced_static_meshes': True, **properties}.items():
            self.material.set_editor_property(key, value)
        self.row = 0

    def node(self, kind, **properties):
        self.row += 1
        n = edit.create_material_expression(self.material, kind, -1200 - 300 * (self.row % 3), self.row * 90)
        for key, value in properties.items():
            n.set_editor_property(key, value)
        return n

    def scalar(self, name, value, group='World'):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value, group=group)

    def vector(self, name, value, group='World'):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*value), group=group)

    def texture(self, name, default, kind=S.SAMPLERTYPE_COLOR):
        return self.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name=name, texture=default, sampler_type=kind, group='Textures')

    def shared(self, collection, name):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=collection, parameter_name=name)

    def uv(self, index):
        return self.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=index)

    def switch(self, name, on, off, default=False):
        n = self.node(unreal.MaterialExpressionStaticSwitchParameter, parameter_name=name, default_value=default, group='Switches')
        self.link(on, n, 'True')
        self.link(off, n, 'False')
        return n

    def link(self, a, b, pin):
        out = ''
        if isinstance(a, tuple):
            a, out = a
        if not edit.connect_material_expressions(a, out, b, pin):
            raise RuntimeError('cannot connect %s.%s to %s.%s' % (a.get_name(), out, b.get_name(), pin))

    def hlsl(self, code, inputs, outputs, title='surface', includes=()):
        """`inputs` maps names to nodes. The first of `outputs` {name: size} is returned, the rest are written to."""
        names = list(outputs)
        n = self.node(unreal.MaterialExpressionCustom, code=code, description=title, output_type=KIND[outputs[names[0]]])
        pins = []
        for key in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property('input_name', key)
            pins.append(pin)
        n.set_editor_property('inputs', pins)
        extra = []
        for key in names[1:]:
            o = unreal.CustomOutput()
            o.set_editor_property('output_name', key)
            o.set_editor_property('output_type', KIND[outputs[key]])
            extra.append(o)
        n.set_editor_property('additional_outputs', extra)
        if includes:
            n.set_editor_property('include_file_paths', list(includes))
        for key, value in inputs.items():
            self.link(value, n, key)
        result = {names[0]: (n, 'return')} if extra else {names[0]: n}
        for key in names[1:]:
            result[key] = (n, key)
        return result

    def out(self, prop, value):
        name = ''
        if isinstance(value, tuple):
            value, name = value
        if not edit.connect_material_property(value, name, prop):
            raise RuntimeError('cannot connect %s to %s' % (value.get_name(), prop))

    def done(self):
        edit.layout_material_expressions(self.material)
        edit.recompile_material(self.material)
        library.save_loaded_asset(self.material, only_if_is_dirty=False)
        return self.material


def instance(path, parent, scalars=None, vectors=None, textures=None, switches=None, **properties):
    folder, name = path.rsplit('/', 1)
    # Saving one takes half a second and there are hundreds. Leave those alone that already look like this.
    look = repr([parent.get_path_name(), sorted((scalars or {}).items()), sorted((vectors or {}).items()), sorted((k, t.get_path_name()) for k, t in (textures or {}).items()),
                 sorted((switches or {}).items()), sorted((k, str(v)) for k, v in properties.items())])
    m = asset(path)
    if m and str(library.get_metadata_tag(m, 'AusterityLook')) == look:
        return m
    m = m or TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    edit.clear_all_material_instance_parameters(m)
    edit.set_material_instance_parent(m, parent)
    for key, value in (switches or {}).items():
        edit.set_material_instance_static_switch_parameter_value(m, key, value)
    for key, value in (scalars or {}).items():
        edit.set_material_instance_scalar_parameter_value(m, key, value)
    for key, value in (vectors or {}).items():
        edit.set_material_instance_vector_parameter_value(m, key, unreal.LinearColor(*value))
    for key, value in (textures or {}).items():
        edit.set_material_instance_texture_parameter_value(m, key, value)
    for key, value in properties.items():
        m.set_editor_property(key, value)
    edit.update_material_instance(m)
    library.set_metadata_tag(m, 'AusterityLook', look)
    library.save_loaded_asset(m, only_if_is_dirty=False)
    return m


def collection(path, scalars, vectors=None):
    """A material parameter collection. Existing parameters keep their ids so materials stay linked."""
    folder, name = path.rsplit('/', 1)
    c = asset(path) or TOOLS.create_asset(name, folder, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    for key, table, kind in (('scalar_parameters', scalars, unreal.CollectionScalarParameter), ('vector_parameters', vectors or {}, unreal.CollectionVectorParameter)):
        have = {str(p.get_editor_property('parameter_name')): p for p in c.get_editor_property(key)}
        rows = []
        for n, value in table.items():
            p = have.get(n) or kind()
            p.set_editor_property('parameter_name', n)
            p.set_editor_property('default_value', value if key[0] == 's' else unreal.LinearColor(*value))
            rows.append(p)
        c.set_editor_property(key, rows)
    library.save_loaded_asset(c, only_if_is_dirty=False)
    return c
