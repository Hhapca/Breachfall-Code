"""Builds the test range, L_TestRange: a small house for the automatic tests, never part of the game (Config/DefaultGame.ini
leaves it out, the menu does not know it). Nothing in it is there to be looked at: flat paints and plain blocks, in /Game/Prova.
What matters is what the tests use: walls that break, doors, windows, hatches, boards, ropes, lamps with their switches, cover
where the furniture was, the four rooms with their bombs, cameras, openings for the drones, starts and rounds of the bots.

It also makes what the menu and the code borrow (base()), only when it is missing or with BF_BASE=1 (tools/level.ps1 -All):
physical materials (footstep and impact sounds depend on them), M_BF_Surface with world-aligned projection, anti-tiling and
grime, paint and glowing materials, the sound library, five models of the hangar.
And it lends its functions to the scripts of the refuges, which import it as a library.

Run it with tools/level.ps1 (UnrealEditor-Cmd -run=pythonscript). Everything it creates comes from
assets_src/ (see assets_src/registry.json for sources and licences).
"""
import json
import math
import os
import re
import traceback

import unreal

ROOT = os.environ.get('BF_ROOT') or os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
if re.match(r'^[A-Za-z]:$', ROOT):
    ROOT += '\\'  # "B:" alone would be a drive-relative path
SRC = os.path.join(ROOT, 'assets_src', 'polyhaven')
SOUND_SRC = os.path.join(ROOT, 'assets_src', 'sounds')
REGISTRY = json.load(open(os.path.join(ROOT, 'assets_src', 'registry.json'), encoding='utf-8'))['assets']
REPORT = os.environ.get('BF_REPORT')

AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

MAP_PATH = '/Game/Maps/L_TestRange'
GAME = '/Game'  # where materials, textures and models go; build_rifugio.py uses these functions with a folder of its own

# surface names declared in Config/DefaultEngine.ini [/Script/Engine.PhysicsSettings]
SURFACES = ['Concrete', 'Wood', 'Tile', 'Metal', 'Grass', 'Gravel', 'Glass', 'Asphalt', 'Brick', 'Plaster']

# texture set -> (physical surface, anti-tiling 0..1, large-scale variation, grime in corners)
# anti-tiling stays off on regular patterns (bricks, tiles, planks, slabs): shifting them would
# break the courses and joints
TEXTURES = {
    'painted_plaster_wall':    ('Plaster', 1.0, 0.05, 0.55),
    'concrete_floor_worn_001': ('Concrete', 1.0, 0.14, 0.50),
    'concrete_pavement':       ('Concrete', 0.0, 0.10, 0.40),
}
# colour corrections of some scans
TINTS = {}
PROPS = ['steel_frame_shelves_01', 'Barrel_01', 'wooden_crate_02', 'trashbag', 'power_box_01']  # the hangar of the menu

report = {'ok': False, 'steps': [], 'warnings': [], 'textures': {}, 'materials': [], 'props': {}, 'actors': 0,
          'shots': [], 'sounds': 0, 'lamps': [], 'nanite_off': [], 'cameras': []}


def log(msg):
    unreal.log('[BF] ' + msg)
    report['steps'].append(msg)


def warn(msg):
    unreal.log_warning('[BF] ' + msg)
    report['warnings'].append(msg)


def pascal(asset_id):
    return ''.join(p[:1].upper() + p[1:] for p in re.split(r'[_\-\s]+', asset_id) if p)


def dims_mm(asset_id):
    return REGISTRY.get('polyhaven/' + asset_id, {}).get('dimensions_mm') or []


# ---------------------------------------------------------------------------------------------
# import helpers
# ---------------------------------------------------------------------------------------------
def import_file(filename, dest_path, dest_name=''):
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', filename)
    task.set_editor_property('destination_path', dest_path)
    if dest_name:
        task.set_editor_property('destination_name', dest_name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    AT.import_asset_tasks([task])
    objects = []
    try:
        objects = list(task.get_objects())
    except Exception:
        pass
    if not objects:
        objects = [unreal.load_asset(p) for p in EAL.list_assets(dest_path, recursive=True, include_folder=False)]
    return [o for o in objects if o]


def import_texture(asset_id, kind):
    suffix = {'D': 'diff', 'N': 'nor_dx', 'ARM': 'arm'}[kind]
    src = os.path.join(SRC, asset_id, '%s_%s_2k.jpg' % (asset_id, suffix))
    if not os.path.exists(src):
        raise RuntimeError('missing source texture ' + src)
    folder = GAME + '/Textures/' + pascal(asset_id)
    name = 'T_%s_%s' % (pascal(asset_id), kind)
    wanted = folder + '/' + name
    objects = import_file(src, folder, name)
    tex = unreal.load_asset(wanted) if EAL.does_asset_exist(wanted) else None
    if tex is None:
        for o in objects:
            if isinstance(o, unreal.Texture2D) and suffix in o.get_name():
                EAL.rename_asset(o.get_path_name(), wanted)
                tex = unreal.load_asset(wanted)
                break
    if tex is None:
        raise RuntimeError('texture import failed for ' + src)

    if kind == 'N':
        tex.set_editor_property('srgb', False)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property('flip_green_channel', False)  # Poly Haven nor_dx = DirectX, same as Unreal
    elif kind == 'ARM':
        tex.set_editor_property('srgb', False)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
    else:
        tex.set_editor_property('srgb', True)
        tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
    tex.set_editor_property('virtual_texture_streaming', False)
    EAL.save_loaded_asset(tex)
    return tex


# ---------------------------------------------------------------------------------------------
# physical materials
# ---------------------------------------------------------------------------------------------
def build_physical_materials():
    pms = {}
    for name in SURFACES:
        pm = AT.create_asset('PM_' + name, GAME + '/Physics', unreal.PhysicalMaterial, unreal.PhysicalMaterialFactoryNew())
        if not unreal.BFContentLibrary.set_surface_type_by_name(pm, name):
            warn('surface %s is not declared in DefaultEngine.ini' % name)
        EAL.save_loaded_asset(pm)
        pms[name] = pm
    return pms


# ---------------------------------------------------------------------------------------------
# master material: world-aligned PBR surface with anti-tiling, variation and grime
# ---------------------------------------------------------------------------------------------
# Each face is projected along its dominant world axis, oriented so the image is upright and not
# mirrored when seen from outside the face. The derivative vectors of each projection (dP/du, dP/dv)
# turn the DirectX tangent-space normal map into a world-space normal. Anti-tiling follows Inigo
# Quilez's "texture repetition" technique 3: two copies of the texture, shifted by offsets chosen by
# a smooth noise, are cross-faded; explicit gradients keep the mip level right across the seams.
HLSL_COMMON = r'''
struct BFTiling
{
    float Hash21(float2 p)
    {
        p = frac(p * float2(233.34, 851.73));
        p += dot(p, p + 23.45);
        return frac(p.x * p.y);
    }
    float Hash31(float3 p)
    {
        p = frac(p * float3(0.1031, 0.1030, 0.0973));
        p += dot(p, p.yxz + 33.33);
        return frac((p.x + p.y) * p.z);
    }
    float Noise2(float2 p)
    {
        float2 i = floor(p);
        float2 f = frac(p);
        float2 u = f * f * (3.0 - 2.0 * f);
        float a = Hash21(i);
        float b = Hash21(i + float2(1.0, 0.0));
        float c = Hash21(i + float2(0.0, 1.0));
        float d = Hash21(i + float2(1.0, 1.0));
        return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
    }
    float Noise3(float3 p)
    {
        float3 i = floor(p);
        float3 f = frac(p);
        float3 u = f * f * (3.0 - 2.0 * f);
        float a = lerp(lerp(Hash31(i), Hash31(i + float3(1.0, 0.0, 0.0)), u.x),
                       lerp(Hash31(i + float3(0.0, 1.0, 0.0)), Hash31(i + float3(1.0, 1.0, 0.0)), u.x), u.y);
        float b = lerp(lerp(Hash31(i + float3(0.0, 0.0, 1.0)), Hash31(i + float3(1.0, 0.0, 1.0)), u.x),
                       lerp(Hash31(i + float3(0.0, 1.0, 1.0)), Hash31(i + float3(1.0, 1.0, 1.0)), u.x), u.y);
        return lerp(a, b, u.z);
    }
    float4 Sample(Texture2D T, SamplerState S, float2 uv, float2 gx, float2 gy, float amount)
    {
        float l = Noise2(uv * 0.7) * 8.0;
        float ia = floor(l);
        float f = smoothstep(0.25, 0.75, frac(l));
        float2 offA = sin(float2(3.0, 7.0) * ia) * amount;
        float2 offB = sin(float2(3.0, 7.0) * (ia + 1.0)) * amount;
        return lerp(T.SampleGrad(S, uv + offA, gx, gy), T.SampleGrad(S, uv + offB, gx, gy), f);
    }
};
BFTiling bf;
float3 n = normalize(VN);
float3 w = pow(abs(n), 6.0);
w /= max(w.x + w.y + w.z, 1e-5);
float3 s = step(0.0, n) * 2.0 - 1.0;
float3 p = WP / max(Tile, 1.0);
float2 uvX = float2(-s.x * p.y, -p.z);
float2 uvY = float2( s.y * p.x, -p.z);
float2 uvZ = float2( s.z * p.y, -p.x);
float2 gxX = ddx(uvX); float2 gyX = ddy(uvX);
float2 gxY = ddx(uvY); float2 gyY = ddy(uvY);
float2 gxZ = ddx(uvZ); float2 gyZ = ddy(uvZ);
float4 c = 0;
if (w.x > 0.002) c += bf.Sample(Tex, TexSampler, uvX, gxX, gyX, AntiTile) * w.x;
if (w.y > 0.002) c += bf.Sample(Tex, TexSampler, uvY, gxY, gyY, AntiTile) * w.y;
if (w.z > 0.002) c += bf.Sample(Tex, TexSampler, uvZ, gxZ, gyZ, AntiTile) * w.z;
'''

HLSL_COLOR = HLSL_COMMON.replace('BFTiling', 'BFTilingColor') + r'''
float3 col = c.rgb;
float m = bf.Noise3(WP / 380.0) * 0.6 + bf.Noise3(WP / 110.0) * 0.4;
col *= lerp(1.0 - Macro, 1.0 + Macro * 0.5, m);
col *= 1.0 - saturate(G) * 0.55;
return col;
'''

HLSL_ARM = HLSL_COMMON.replace('BFTiling', 'BFTilingArm') + r'''
float g = saturate(G);
return float3(c.r * (1.0 - g * 0.5), saturate(c.g + g * 0.25), c.b);
'''

HLSL_NORMAL = r'''
struct BFTilingNormal
{
    float Hash21(float2 p)
    {
        p = frac(p * float2(233.34, 851.73));
        p += dot(p, p + 23.45);
        return frac(p.x * p.y);
    }
    float Noise2(float2 p)
    {
        float2 i = floor(p);
        float2 f = frac(p);
        float2 u = f * f * (3.0 - 2.0 * f);
        float a = Hash21(i);
        float b = Hash21(i + float2(1.0, 0.0));
        float c = Hash21(i + float2(0.0, 1.0));
        float d = Hash21(i + float2(1.0, 1.0));
        return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
    }
    float2 Sample(Texture2D T, SamplerState S, float2 uv, float2 gx, float2 gy, float amount)
    {
        float l = Noise2(uv * 0.7) * 8.0;
        float ia = floor(l);
        float f = smoothstep(0.25, 0.75, frac(l));
        float2 offA = sin(float2(3.0, 7.0) * ia) * amount;
        float2 offB = sin(float2(3.0, 7.0) * (ia + 1.0)) * amount;
        return lerp(T.SampleGrad(S, uv + offA, gx, gy).rg, T.SampleGrad(S, uv + offB, gx, gy).rg, f);
    }
};
BFTilingNormal bf;
float3 n = normalize(VN);
float3 w = pow(abs(n), 6.0);
w /= max(w.x + w.y + w.z, 1e-5);
float3 s = step(0.0, n) * 2.0 - 1.0;
float3 p = WP / max(Tile, 1.0);
float2 uvX = float2(-s.x * p.y, -p.z);
float2 uvY = float2( s.y * p.x, -p.z);
float2 uvZ = float2( s.z * p.y, -p.x);
float2 gxX = ddx(uvX); float2 gyX = ddy(uvX);
float2 gxY = ddx(uvY); float2 gyY = ddy(uvY);
float2 gxZ = ddx(uvZ); float2 gyZ = ddy(uvZ);
float2 tX = 0;
float2 tY = 0;
float2 tZ = 0;
if (w.x > 0.002) tX = (bf.Sample(Tex, TexSampler, uvX, gxX, gyX, AntiTile) * 2.0 - 1.0) * Strength;
if (w.y > 0.002) tY = (bf.Sample(Tex, TexSampler, uvY, gxY, gyY, AntiTile) * 2.0 - 1.0) * Strength;
if (w.z > 0.002) tZ = (bf.Sample(Tex, TexSampler, uvZ, gxZ, gyZ, AntiTile) * 2.0 - 1.0) * Strength;
float3 dX = float3(0.0, -s.x, 0.0) * tX.x + float3(0.0, 0.0, -1.0) * tX.y;
float3 dY = float3(s.y, 0.0, 0.0) * tY.x + float3(0.0, 0.0, -1.0) * tY.y;
float3 dZ = float3(0.0, s.z, 0.0) * tZ.x + float3(-1.0, 0.0, 0.0) * tZ.y;
return normalize(n + dX * w.x + dY * w.y + dZ * w.z);
'''

# D = distance from a point 20 cm off the surface to the nearest surface: about 20 on an open wall,
# less where another surface is close (corners, wall-floor joints, under furniture)
HLSL_GRIME = r'''
float g = saturate(1.0 - D / 16.0);
return g * g * Amount;
'''


def expr(mat, cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def scalar_param(mat, name, value, x, y):
    e = expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('default_value', value)
    return e


def vector_param(mat, name, rgb, x, y):
    e = expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('default_value', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return e


def constant(mat, value, x, y):
    e = expr(mat, unreal.MaterialExpressionConstant, x, y)
    e.set_editor_property('r', value)
    return e


def constant3(mat, rgb, x, y):
    e = expr(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    e.set_editor_property('constant', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return e


def custom_node(mat, x, y, code, desc, input_names, output=unreal.CustomMaterialOutputType.CMOT_FLOAT3):
    node = expr(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property('code', code)
    node.set_editor_property('description', desc)
    node.set_editor_property('output_type', output)
    inputs = []
    for name in input_names:
        ci = unreal.CustomInput()
        ci.set_editor_property('input_name', name)
        inputs.append(ci)
    node.set_editor_property('inputs', inputs)
    return node


def connect(src, dst, dst_input, src_output=''):
    if not MEL.connect_material_expressions(src, src_output, dst, dst_input):
        raise RuntimeError('cannot connect %s -> %s.%s' % (src.get_name(), dst.get_name(), dst_input))


def to_property(src, prop, src_output=''):
    if not MEL.connect_material_property(src, src_output, prop):
        raise RuntimeError('cannot connect %s -> %s' % (src.get_name(), prop))


def finish_material(mat):
    # wherever the map may put them: instanced parts (the studs of the walls, scattered things) and Nanite meshes.
    # A flag missing in the game shows the engine's grey default material instead (it cannot be added at run time).
    opaque = mat.get_editor_property('blend_mode') in (unreal.BlendMode.BLEND_OPAQUE, unreal.BlendMode.BLEND_MASKED)
    for flag in ('used_with_instanced_static_meshes', 'used_with_nanite') if opaque else ('used_with_instanced_static_meshes',):
        try:
            mat.set_editor_property(flag, True)
        except Exception as e:
            warn('%s: %s not set: %s' % (mat.get_name(), flag, e))
    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    return mat


def build_master_material(default_set):
    mat = AT.create_asset('M_BF_Surface', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('tangent_space_normal', False)  # the graph outputs a world-space normal

    wp = expr(mat, unreal.MaterialExpressionWorldPosition, -1800, -100)
    vn = expr(mat, unreal.MaterialExpressionVertexNormalWS, -1800, 50)
    tile = scalar_param(mat, 'TileSize', 200.0, -1800, 200)
    strength = scalar_param(mat, 'NormalStrength', 1.0, -1800, 300)
    rough_scale = scalar_param(mat, 'RoughnessScale', 1.0, -1800, 400)
    anti = scalar_param(mat, 'AntiTile', 1.0, -1800, 500)
    macro = scalar_param(mat, 'MacroAmount', 0.1, -1800, 600)
    grime_amount = scalar_param(mat, 'GrimeAmount', 0.5, -1800, 700)
    tint = vector_param(mat, 'Tint', (1.0, 1.0, 1.0), -1800, 800)

    def texture(name, tex, sampler, y):
        e = expr(mat, unreal.MaterialExpressionTextureObjectParameter, -1800, y)
        e.set_editor_property('parameter_name', name)
        e.set_editor_property('texture', tex)
        e.set_editor_property('sampler_type', sampler)
        return e

    t_base = texture('BaseColorMap', default_set['D'], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 950)
    t_norm = texture('NormalMap', default_set['N'], unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 1150)
    t_arm = texture('ARMMap', default_set['ARM'], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, 1350)

    # grime probe: global distance field sampled 20 cm in front of the surface
    lift = constant(mat, 20.0, -1500, -300)
    offset = expr(mat, unreal.MaterialExpressionMultiply, -1300, -300)
    connect(vn, offset, 'A')
    connect(lift, offset, 'B')
    probe = expr(mat, unreal.MaterialExpressionAdd, -1100, -300)
    connect(wp, probe, 'A')
    connect(offset, probe, 'B')
    dtns = expr(mat, unreal.MaterialExpressionDistanceToNearestSurface, -900, -300)
    connect(probe, dtns, '')  # its only input; its name depends on the position origin type
    c_grime = custom_node(mat, -700, -300, HLSL_GRIME, 'Grime in corners', ['D', 'Amount'],
                          unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    connect(dtns, c_grime, 'D')
    connect(grime_amount, c_grime, 'Amount')

    c_base = custom_node(mat, -900, 0, HLSL_COLOR, 'World-aligned base color, no tiling',
                         ['Tex', 'WP', 'VN', 'Tile', 'AntiTile', 'Macro', 'G'])
    c_norm = custom_node(mat, -900, 300, HLSL_NORMAL, 'World-aligned normal (world space)',
                         ['Tex', 'WP', 'VN', 'Tile', 'AntiTile', 'Strength'])
    c_arm = custom_node(mat, -900, 600, HLSL_ARM, 'World-aligned AO/Roughness/Metal',
                        ['Tex', 'WP', 'VN', 'Tile', 'AntiTile', 'G'])

    for node, tex in ((c_base, t_base), (c_norm, t_norm), (c_arm, t_arm)):
        connect(tex, node, 'Tex')
        connect(wp, node, 'WP')
        connect(vn, node, 'VN')
        connect(tile, node, 'Tile')
        connect(anti, node, 'AntiTile')
    connect(macro, c_base, 'Macro')
    connect(c_grime, c_base, 'G')
    connect(c_grime, c_arm, 'G')
    connect(strength, c_norm, 'Strength')

    base_mul = expr(mat, unreal.MaterialExpressionMultiply, -400, 0)
    connect(c_base, base_mul, 'A')
    connect(tint, base_mul, 'B')
    to_property(base_mul, unreal.MaterialProperty.MP_BASE_COLOR)
    to_property(c_norm, unreal.MaterialProperty.MP_NORMAL)

    def mask(r, g, b, y):
        e = expr(mat, unreal.MaterialExpressionComponentMask, -500, y)
        e.set_editor_property('r', r)
        e.set_editor_property('g', g)
        e.set_editor_property('b', b)
        e.set_editor_property('a', False)
        connect(c_arm, e, '')
        return e

    ao = mask(True, False, False, 600)
    rough = mask(False, True, False, 700)
    metal = mask(False, False, True, 800)
    rough_mul = expr(mat, unreal.MaterialExpressionMultiply, -300, 700)
    connect(rough, rough_mul, 'A')
    connect(rough_scale, rough_mul, 'B')
    to_property(ao, unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    to_property(rough_mul, unreal.MaterialProperty.MP_ROUGHNESS)
    to_property(metal, unreal.MaterialProperty.MP_METALLIC)
    return finish_material(mat)


def build_instance(master, asset_id, tex_set, pms):
    surface, anti, macro, grime = TEXTURES[asset_id]
    name = 'MI_' + pascal(asset_id)
    mi = AT.create_asset(name, GAME + '/Materials/Surfaces', unreal.MaterialInstanceConstant,
                         unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, master)
    MEL.set_material_instance_texture_parameter_value(mi, 'BaseColorMap', tex_set['D'])
    MEL.set_material_instance_texture_parameter_value(mi, 'NormalMap', tex_set['N'])
    MEL.set_material_instance_texture_parameter_value(mi, 'ARMMap', tex_set['ARM'])
    d = dims_mm(asset_id)
    tile_cm = (d[0] / 10.0) if d else 200.0  # registry stores millimetres
    MEL.set_material_instance_scalar_parameter_value(mi, 'TileSize', tile_cm)
    MEL.set_material_instance_scalar_parameter_value(mi, 'AntiTile', anti)
    MEL.set_material_instance_scalar_parameter_value(mi, 'MacroAmount', macro)
    MEL.set_material_instance_scalar_parameter_value(mi, 'GrimeAmount', grime)
    tint = TINTS.get(asset_id)
    if tint:
        MEL.set_material_instance_vector_parameter_value(mi, 'Tint', unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    mi.set_editor_property('phys_material', pms[surface])
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    report['materials'].append({'name': name, 'tile_cm': round(tile_cm, 1), 'surface': surface})
    return mi


# ---------------------------------------------------------------------------------------------
# painted, glass and emissive materials
# ---------------------------------------------------------------------------------------------
def build_paint_material():
    mat = AT.create_asset('M_BF_Paint', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    to_property(vector_param(mat, 'Color', (0.8, 0.8, 0.8), -600, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    to_property(scalar_param(mat, 'Roughness', 0.5, -600, 200), unreal.MaterialProperty.MP_ROUGHNESS)
    to_property(scalar_param(mat, 'Metallic', 0.0, -600, 300), unreal.MaterialProperty.MP_METALLIC)
    return finish_material(mat)


def paint(parent, name, rgb, roughness, metallic=0.0, pm=None):
    mi = AT.create_asset(name, GAME + '/Materials/Paint', unreal.MaterialInstanceConstant,
                         unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    MEL.set_material_instance_vector_parameter_value(mi, 'Color', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    MEL.set_material_instance_scalar_parameter_value(mi, 'Roughness', roughness)
    MEL.set_material_instance_scalar_parameter_value(mi, 'Metallic', metallic)
    if pm:
        mi.set_editor_property('phys_material', pm)
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    report['materials'].append({'name': name})
    return mi


def build_glass_material(pm, name='M_BF_Glass', colour=(0.02, 0.03, 0.03), clear=0.1, aslant=0.65):
    """Clear window glass: almost no diffuse, sharp reflections, more opaque at grazing angles (Fresnel)."""
    mat = AT.create_asset(name, GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('two_sided', True)
    for key, value in (('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING),
                       ('screen_space_reflections', True)):
        try:
            mat.set_editor_property(key, value)
        except Exception as e:
            warn('glass %s not set: %s' % (key, e))
    mat.set_editor_property('phys_material', pm)
    to_property(constant3(mat, colour, -600, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    to_property(constant(mat, 0.03, -600, 150), unreal.MaterialProperty.MP_ROUGHNESS)
    fresnel = expr(mat, unreal.MaterialExpressionFresnel, -800, 300)
    fresnel.set_editor_property('exponent', 4.0)
    fresnel.set_editor_property('base_reflect_fraction', 0.04)
    opacity = expr(mat, unreal.MaterialExpressionLinearInterpolate, -500, 300)
    connect(constant(mat, clear, -800, 400), opacity, 'A')
    connect(constant(mat, aslant, -800, 480), opacity, 'B')
    connect(fresnel, opacity, 'Alpha')
    to_property(opacity, unreal.MaterialProperty.MP_OPACITY)
    return finish_material(mat)


def build_emissive_material():
    """Lamp shade glowing with its bulb: ABFLamp drives Luminance (cd/m2) and Color at run time."""
    mat = AT.create_asset('M_BF_Emissive', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    color = vector_param(mat, 'Color', (1.0, 0.82, 0.62), -800, 0)
    lum = scalar_param(mat, 'Luminance', 6000.0, -800, 150)
    glow = expr(mat, unreal.MaterialExpressionMultiply, -500, 50)
    connect(color, glow, 'A')
    connect(lum, glow, 'B')
    to_property(glow, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    to_property(constant3(mat, (0.85, 0.85, 0.83), -500, 250), unreal.MaterialProperty.MP_BASE_COLOR)
    to_property(constant(mat, 0.3, -500, 350), unreal.MaterialProperty.MP_ROUGHNESS)
    return finish_material(mat)


# ---------------------------------------------------------------------------------------------
# sounds
# ---------------------------------------------------------------------------------------------
def import_sounds():
    sounds = {}
    for pack in sorted(os.listdir(SOUND_SRC)):
        folder = os.path.join(SOUND_SRC, pack)
        if not os.path.isdir(folder):
            continue
        dest = '/Game/Audio/' + pascal(pack)
        for f in sorted(os.listdir(folder)):
            base, ext = os.path.splitext(f)
            if ext.lower() not in ('.wav', '.ogg', '.mp3', '.flac'):
                continue
            name = 'SW_' + pascal(base)
            path = dest + '/' + name
            wave = None
            try:
                import_file(os.path.join(folder, f), dest, name)
                wave = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
            except Exception as e:
                warn('sound %s: %s' % (f, e))
            if isinstance(wave, unreal.SoundWave):
                sounds[pack + '/' + base] = wave
            else:
                warn('sound %s not imported' % f)
    report['sounds'] = len(sounds)
    return sounds


def build_sound_library(snd):
    def pick(pack, *names):
        out = []
        for n in names:
            key = pack + '/' + n
            if key in snd:
                out.append(snd[key])
            else:
                warn('sound %s missing' % key)
        return out

    kenney_steps = pick('rpg_kenney', *['footstep%02d' % i for i in range(10)])
    hits = pick('breaking_rubberduck', *['bfh1_hit_%02d' % i for i in range(1, 14)])
    hard_hits = hits[:6]
    wood_hits = pick('breaking_rubberduck', 'bfh1_wood_hit_01', 'bfh1_wood_hit_02', 'bfh1_wood_hit_03')
    metal_hits = pick('breaking_rubberduck', *['bfh1_metal_hit_%02d' % i for i in range(1, 7)])
    glass_hits = pick('breaking_rubberduck', 'bfh1_glass_hit_01', 'bfh1_glass_hit_02')
    wood_steps = pick('steps_kdd', 'wood01', 'wood02', 'wood03')
    grass_steps = pick('steps_kdd', 'leaves01', 'leaves02', 'mud02')
    gravel_steps = pick('steps_kdd', 'gravel', 'stone01')
    soft = pick('steps_kdd', 'mud02')

    # surface, footsteps, impacts, volume, pitch (first entry = fallback for unknown surfaces)
    table = [
        ('Concrete', kenney_steps, hits, 1.0, 1.0),
        ('Wood', wood_steps, wood_hits, 1.0, 1.0),
        ('Tile', kenney_steps, hard_hits, 0.95, 1.12),
        ('Metal', metal_hits, metal_hits, 0.3, 1.1),
        ('Grass', grass_steps, soft, 0.8, 1.0),
        ('Gravel', gravel_steps, hits[6:] or hits, 1.0, 1.0),
        ('Glass', gravel_steps, glass_hits, 0.8, 1.35),
        ('Asphalt', kenney_steps, hits, 1.0, 0.92),
        ('Brick', kenney_steps, hits, 1.0, 0.96),
        ('Plaster', kenney_steps, hard_hits, 1.0, 1.04),
    ]
    entries = []
    for surface, steps, impacts, volume, pitch in table:
        e = unreal.BFSurfaceSounds()
        e.set_editor_property('surface', surface)
        e.set_editor_property('footsteps', steps)
        e.set_editor_property('impacts', impacts)
        e.set_editor_property('volume', volume)
        e.set_editor_property('pitch', pitch)
        entries.append(e)

    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', unreal.BFSoundLibrary)
    lib = AT.create_asset('DA_SoundLibrary', '/Game/Audio', unreal.BFSoundLibrary, factory)
    lib.set_editor_property('surfaces', entries)

    click = pick('rpg_kenney', 'metalClick')
    switch_on = pick('switch_funnydude', 'light_switch_turn_on') or click
    switch_off = pick('switch_funnydude', 'light_switch_turn_off') or click
    cloth = pick('rpg_kenney', 'cloth1', 'cloth2', 'cloth3', 'cloth4')
    lists = {
        'door_open': pick('rpg_kenney', 'doorOpen_1', 'doorOpen_2'),
        'door_close': pick('rpg_kenney', 'doorClose_1', 'doorClose_2', 'doorClose_3', 'doorClose_4'),
        'door_creak': pick('rpg_kenney', 'creak1', 'creak2', 'creak3'),
        'glass_break': pick('breaking_rubberduck', *['bfh1_glass_breaking_%02d' % i for i in range(1, 7)])
                       + pick('glass_tinyworlds', 'glass_breaking'),
        'glass_debris': pick('breaking_rubberduck', *['bfh1_glass_falling_%02d' % i for i in range(1, 5)]),
        'switch_on': switch_on,
        'switch_off': switch_off,
        'melee_swing': cloth,
        'cloth': cloth,
    }
    for key, value in lists.items():
        lib.set_editor_property(key, value)

    ambience = snd.get('park_thimras/park_ambience_birds_loop')
    if ambience:
        ambience.set_editor_property('looping', True)
        EAL.save_loaded_asset(ambience)
        lib.set_editor_property('ambience_outdoor', ambience)
    else:
        warn('outdoor ambience missing')
    EAL.save_loaded_asset(lib)
    return lib


# ---------------------------------------------------------------------------------------------
# props (glTF, CC0)
# ---------------------------------------------------------------------------------------------
def mesh_bounds(meshes):
    """Union of the bounds (all meshes share the glTF origin: Interchange bakes node transforms)."""
    lo = [1e9, 1e9, 1e9]
    hi = [-1e9, -1e9, -1e9]
    for m in meshes:
        box_ = m.get_bounding_box()
        for i, axis in enumerate('xyz'):
            lo[i] = min(lo[i], getattr(box_.min, axis))
            hi[i] = max(hi[i], getattr(box_.max, axis))
    return lo, hi


TRANSLUCENT_BLENDS = [getattr(unreal.BlendMode, n) for n in (
    'BLEND_TRANSLUCENT', 'BLEND_ADDITIVE', 'BLEND_MODULATE', 'BLEND_ALPHA_COMPOSITE', 'BLEND_ALPHA_HOLDOUT',
    'BLEND_TRANSLUCENT_COLORED_TRANSMITTANCE') if hasattr(unreal.BlendMode, n)]


def blend_mode_of(material):
    """Blend mode of a material or instance, following instance overrides up to the base material."""
    m = material
    while isinstance(m, unreal.MaterialInstance):
        try:
            ov = m.get_editor_property('base_property_overrides')
            if ov.get_editor_property('override_blend_mode'):
                return ov.get_editor_property('blend_mode')
        except Exception:
            pass
        m = m.get_editor_property('parent')
    return m.get_editor_property('blend_mode') if isinstance(m, unreal.Material) else None


def set_nanite(mesh, enabled):
    settings = mesh.get_editor_property('nanite_settings')
    if bool(settings.get_editor_property('enabled')) == enabled:
        return False
    settings.set_editor_property('enabled', enabled)
    try:
        unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).set_nanite_settings(mesh, settings, True)
    except Exception:
        mesh.set_editor_property('nanite_settings', settings)
    EAL.save_loaded_asset(mesh)
    return True


def nanite_whole(mesh):
    """Drawn by Nanite, while bullets, feet and distance fields keep the shape exactly as modelled."""
    settings = mesh.get_editor_property('nanite_settings')
    if settings.get_editor_property('enabled'):
        return False
    settings.set_editor_property('enabled', True)
    settings.set_editor_property('fallback_target', unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
    settings.set_editor_property('fallback_percent_triangles', 1.0)
    mesh.set_editor_property('nanite_settings', settings)
    EAL.save_loaded_asset(mesh)
    return True


def nanite_block(path):
    block = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset('/Engine/BasicShapes/Cube', path)
    nanite_whole(block)
    return block


def gather_blocks():
    """The plain blocks of a map are thousands: drawn one by one, shadows included, they keep the processor busy
    longer than the graphics card. As Nanite they are drawn all together. Glass stays on the classic way."""
    block = nanite_block(GAME + '/Meshes/SM_BF_Blocco')
    done = 0
    for actor in EAS.get_all_level_actors():
        c = actor.static_mesh_component if isinstance(actor, unreal.StaticMeshActor) else None
        if not c or c.static_mesh != CUBE:
            continue
        mat = c.get_material(0)
        if not mat or blend_mode_of(mat) in TRANSLUCENT_BLENDS:
            continue
        c.set_static_mesh(block)
        c.set_material(0, mat)
        done += 1
    log('%d blocks drawn together' % done)


def fix_translucent_nanite(meshes):
    """Nanite draws only opaque and masked materials: a mesh with glass (picture frames, clock,
    street lamp) must use the classic renderer, otherwise its glass covers the picture in black."""
    for m in meshes:
        mats = [sm.get_editor_property('material_interface') for sm in m.get_editor_property('static_materials')]
        if any(mat and blend_mode_of(mat) in TRANSLUCENT_BLENDS for mat in mats):
            if set_nanite(m, False):
                report['nanite_off'].append(m.get_name())


def find_texture(folder, key):
    for path in EAL.list_assets(folder, recursive=True, include_folder=False):
        asset = unreal.load_asset(path)
        if isinstance(asset, unreal.Texture2D) and key in asset.get_name().lower():
            return asset
    raise RuntimeError('no texture with "%s" in %s' % (key, folder))


def import_prop(asset_id):
    folder = os.path.join(SRC, asset_id)
    gltf = [f for f in os.listdir(folder) if f.lower().endswith('.gltf') and not f.startswith('_bf')]
    if not gltf:
        raise RuntimeError('no glTF in ' + folder)
    dest = GAME + '/Props/' + pascal(asset_id)
    import_file(os.path.join(folder, gltf[0]), dest)
    return open_prop(asset_id)


def open_prop(asset_id):
    """A model already in the project: its meshes, bounds and scale."""
    folder = os.path.join(SRC, asset_id)
    gltf = [f for f in os.listdir(folder) if f.lower().endswith('.gltf') and not f.startswith('_bf')]
    dest = GAME + '/Props/' + pascal(asset_id)
    meshes = []
    for path in EAL.list_assets(dest, recursive=True, include_folder=False):
        asset = unreal.load_asset(path)
        if isinstance(asset, unreal.StaticMesh):
            meshes.append(asset)
    if not meshes:
        raise RuntimeError('no static mesh imported from ' + gltf[0])
    fix_translucent_nanite(meshes)

    lo, hi = mesh_bounds(meshes)
    size = [hi[i] - lo[i] for i in range(3)]

    # some sources are not in metres: compare with the real size published by Poly Haven
    scale = 1.0
    d = dims_mm(asset_id)
    if d:
        expected = max(d) / 10.0
        actual = max(size)
        if actual > 0 and not (0.8 < expected / actual < 1.25):
            scale = expected / actual
            warn('%s: source scale off by x%.3f, corrected' % (asset_id, scale))
    report['props'][asset_id] = {'meshes': [m.get_name() for m in meshes],
                                 'size_cm': [round(v * scale, 1) for v in size], 'scale': round(scale, 4)}
    return {'meshes': meshes, 'min_z': lo[2], 'lo': lo, 'hi': hi, 'scale': scale,
            'gltf': os.path.join(folder, gltf[0])}


# ---------------------------------------------------------------------------------------------
# level building helpers (centimetres; X forward/north, Y right/east, Z up)
# ---------------------------------------------------------------------------------------------
CUBE = None
PROP = {}
FT, CT = 15.0, 305.0  # floor top, ceiling bottom


def label(actor, name, folder):
    actor.set_actor_label(name)
    actor.set_folder_path(folder)
    report['actors'] += 1


def box(name, center, size, mat, folder='House'):
    actor = EAS.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center), unreal.Rotator(0.0, 0.0, 0.0))
    smc = actor.static_mesh_component
    smc.set_static_mesh(CUBE)
    smc.set_material(0, mat)
    actor.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
    label(actor, name, folder)
    return actor


def box_span(name, x0, x1, y0, y1, z0, z1, mat, folder='House'):
    return box(name, ((x0 + x1) / 2.0, (y0 + y1) / 2.0, (z0 + z1) / 2.0),
               (abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)), mat, folder)


def wall_box(name, along, a0, a1, t0, t1, z0, z1, mat, folder):
    """Box in wall coordinates: a along the wall, t across it (either order)."""
    if along == 'y':
        return box_span(name, t0, t1, a0, a1, z0, z1, mat, folder)
    return box_span(name, a0, a1, t0, t1, z0, z1, mat, folder)


def wall_point(along, a, t, z):
    return (t, a, z) if along == 'y' else (a, t, z)


def wall(name, along, t0, t1, a0, a1, z0, z1, openings, mat, folder='House/Walls'):
    """Wall whose thickness spans t0..t1 and whose length spans a0..a1 along `along` ('x' or 'y'),
    from z0 to z1, with rectangular openings given as (centre, width, bottom_z, top_z)."""
    pieces = []
    cursor = a0
    for c, width, bottom, top in sorted(openings):
        o0, o1 = c - width / 2.0, c + width / 2.0
        if o0 > cursor:
            pieces.append((cursor, o0, z0, z1))
        if bottom > z0:
            pieces.append((o0, o1, z0, bottom))
        if top < z1:
            pieces.append((o0, o1, top, z1))
        cursor = o1
    if cursor < a1:
        pieces.append((cursor, a1, z0, z1))
    for i, (s, e, lo, hi) in enumerate(pieces):
        wall_box('%s_%02d' % (name, i), along, s, e, t0, t1, lo, hi, mat, folder)


def configure(actor, values):
    """Sets properties with change notifications, so the actor's construction runs again."""
    for key, value in values.items():
        try:
            actor.set_editor_property(key, value, unreal.PropertyAccessChangeNotifyMode.ALWAYS)
        except Exception as e:
            warn('%s.%s not set: %s' % (actor.get_name(), key, e))


def spawn(cls, location, yaw=0.0):
    return EAS.spawn_actor_from_class(cls, unreal.Vector(*location), unreal.Rotator(0.0, 0.0, yaw))


def place_prop(name, prop, x, y, floor_z, yaw, folder='Props'):
    """Spawns every mesh of a prop on the floor at (x, y). Poly Haven models face +Y at yaw 0."""
    scale = prop['scale']
    z = floor_z - prop['min_z'] * scale
    for i, mesh in enumerate(prop['meshes']):
        actor = spawn(unreal.StaticMeshActor, (x, y, z), yaw)
        actor.static_mesh_component.set_static_mesh(mesh)
        actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
        label(actor, name if len(prop['meshes']) == 1 else '%s_%d' % (name, i), folder)


def rotated_bounds(prop, yaw):
    s = prop['scale']
    lo, hi = prop['lo'], prop['hi']
    c, sn = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    xs, ys = [], []
    for x in (lo[0], hi[0]):
        for y in (lo[1], hi[1]):
            xs.append((x * c - y * sn) * s)
            ys.append((x * sn + y * c) * s)
    return min(xs), max(xs), min(ys), max(ys)


def anchor(prop, yaw, x=None, y=None, x_min=None, x_max=None, y_min=None, y_max=None, z_bottom=None, z_center=None):
    """Actor location that puts the prop's rotated bounding box where asked: centred on x / y, or
    with one face on a wall (x_min, x_max, y_min, y_max), standing on z_bottom or centred on z_center."""
    ex0, ex1, ey0, ey1 = rotated_bounds(prop, yaw)
    if x is not None:
        lx = x - (ex0 + ex1) / 2.0
    elif x_min is not None:
        lx = x_min - ex0
    else:
        lx = x_max - ex1
    if y is not None:
        ly = y - (ey0 + ey1) / 2.0
    elif y_min is not None:
        ly = y_min - ey0
    else:
        ly = y_max - ey1
    s = prop['scale']
    if z_center is not None:
        lz = z_center - (prop['lo'][2] + prop['hi'][2]) / 2.0 * s
    else:
        lz = z_bottom - prop['lo'][2] * s
    return lx, ly, lz


def place(name, asset_id, yaw, folder='Props', **where):
    prop = PROP.get(asset_id)
    if not prop:
        return None
    lx, ly, lz = anchor(prop, yaw, **where)
    place_prop(name, prop, lx, ly, lz + prop['min_z'] * prop['scale'], yaw, folder)
    return prop


def prop_height(asset_id):
    prop = PROP.get(asset_id)
    return (prop['hi'][2] - prop['lo'][2]) * prop['scale'] if prop else 0.0


def shot(name, location, target, fov):
    loc = unreal.Vector(*location)
    rot = unreal.MathLibrary.find_look_at_rotation(loc, unreal.Vector(*target))
    cam = EAS.spawn_actor_from_class(unreal.CameraActor, loc, rot)
    comp = cam.get_editor_property('camera_component')
    comp.set_editor_property('field_of_view', fov)
    comp.set_editor_property('constrain_aspect_ratio', False)
    cam.set_editor_property('tags', [unreal.Name('BFShot'), unreal.Name(name)])
    label(cam, 'Shot_' + name, 'Shots')
    report['shots'].append(name)


def set_props(obj, values):
    """Sets each value through the component's Blueprint setter (set_<name>) when it has one,
    otherwise as an editor property. Some light properties are read-only for scripts."""
    for key, value in values.items():
        try:
            setter = getattr(obj, 'set_' + key, None)
            if callable(setter):
                setter(value)
            else:
                obj.set_editor_property(key, value)
        except Exception as e:  # keep building, report what the engine refused
            warn('%s.%s not set: %s' % (obj.get_name(), key, e))


def rect(x0, y0, x1, y1):
    r = unreal.BFRect()
    r.set_editor_property('min', unreal.Vector2D(min(x0, x1), min(y0, y1)))
    r.set_editor_property('max', unreal.Vector2D(max(x0, x1), max(y0, y1)))
    return r


def volume(x0, y0, z0, x1, y1, z1):
    v = unreal.BFVolume()
    v.set_editor_property('min', unreal.Vector(x0, y0, z0))
    v.set_editor_property('max', unreal.Vector(x1, y1, z1))
    return v


# ---------------------------------------------------------------------------------------------
# environment
# ---------------------------------------------------------------------------------------------
def build_environment(plain=False):
    """plain: sun and sky only, for the test range."""
    # afternoon sun from the south-west: it enters the south and west windows
    sun = spawn(unreal.DirectionalLight, (0, 0, 1000))
    sun.set_actor_rotation(unreal.Rotator(0.0, -32.0, 60.0), False)
    comp = sun.get_component_by_class(unreal.DirectionalLightComponent)
    comp.set_mobility(unreal.ComponentMobility.MOVABLE)
    set_props(comp, {'intensity': 80000.0,  # lux: clear-sky afternoon sun
                     'use_temperature': False,  # the sky atmosphere colours it
                     'atmosphere_sun_light': True, 'light_source_angle': 0.5357,
                     'cast_shadows': True, 'volumetric_scattering_intensity': 1.0})
    label(sun, 'Sun', 'Environment')

    sky_light = spawn(unreal.SkyLight, (0, 0, 800))
    slc = sky_light.get_component_by_class(unreal.SkyLightComponent)
    slc.set_mobility(unreal.ComponentMobility.MOVABLE)
    set_props(slc, {'real_time_capture': True, 'intensity': 1.0})
    label(sky_light, 'SkyLight', 'Environment')

    label(spawn(unreal.SkyAtmosphere, (0, 0, 0)), 'SkyAtmosphere', 'Environment')

    if plain:
        return

    # thin haze with volumetric fog: sunlight through the windows becomes visible shafts
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, -100))
    set_props(fog.get_component_by_class(unreal.ExponentialHeightFogComponent),
              {'fog_density': 0.008, 'fog_height_falloff': 0.12, 'volumetric_fog': True,
               'volumetric_fog_scattering_distribution': 0.55, 'volumetric_fog_extinction_scale': 1.4,
               'volumetric_fog_distance': 6000.0})
    label(fog, 'HeightFog', 'Environment')

    cloud_mat = unreal.load_asset('/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst')
    if cloud_mat:
        clouds = spawn(unreal.VolumetricCloud, (0, 0, 0))
        set_props(clouds.get_component_by_class(unreal.VolumetricCloudComponent), {'material': cloud_mat})
        label(clouds, 'VolumetricClouds', 'Environment')

    ppv = spawn(unreal.PostProcessVolume, (0, 0, 0))
    ppv.set_editor_property('unbound', True)
    s = ppv.get_editor_property('settings')
    tweaks = {
        # eye-like exposure, values in EV100 (extended luminance range is on)
        'auto_exposure_method': unreal.AutoExposureMethod.AEM_HISTOGRAM,
        'auto_exposure_min_brightness': 6.0, 'auto_exposure_max_brightness': 15.5,
        'auto_exposure_bias': 0.3, 'auto_exposure_speed_up': 3.0, 'auto_exposure_speed_down': 2.0,
        # local exposure keeps bright windows and dim corners readable, like a real camera
        'local_exposure_highlight_contrast_scale': 0.75, 'local_exposure_shadow_contrast_scale': 0.8,
        'bloom_intensity': 0.35, 'vignette_intensity': 0.28,
        'film_grain_intensity': 0.06, 'scene_fringe_intensity': 0.15,
        # a touch cooler: whites stay white under the warm afternoon sun
        'white_temp': 6000.0,
        # reflections on window glass
        'lumen_front_layer_translucency_reflections': True,
    }
    for key, value in tweaks.items():
        try:
            s.set_editor_property(key, value)
            s.set_editor_property('override_' + key, True)
        except Exception as e:
            warn('post process %s not set: %s' % (key, e))
    ppv.set_editor_property('settings', s)
    label(ppv, 'PostProcess_Global', 'Environment')


# ---------------------------------------------------------------------------------------------
# house details
# ---------------------------------------------------------------------------------------------
def window(name, along, outer, inner, c, width, z0, z1, m):
    """Frame (with a mullion when wide), breakable glass, plastered reveals, a stone sill inside,
    a concrete sill and lintel outside. `outer`/`inner` are the wall faces across the wall."""
    d = 1.0 if inner > outer else -1.0
    depth = abs(inner - outer)

    def T(k):  # coordinate across the wall, k cm in from the outer face
        return outer + d * k

    folder = 'House/Windows'
    a0, a1 = c - width / 2.0, c + width / 2.0
    tc, fw, fd = depth * 0.4, 6.0, 7.0
    f0, f1 = T(tc - fd / 2), T(tc + fd / 2)
    wall_box(name + '_JambL', along, a0, a0 + fw, f0, f1, z0, z1, m['frame'], folder)
    wall_box(name + '_JambR', along, a1 - fw, a1, f0, f1, z0, z1, m['frame'], folder)
    wall_box(name + '_Head', along, a0 + fw, a1 - fw, f0, f1, z1 - fw, z1, m['frame'], folder)
    wall_box(name + '_Rail', along, a0 + fw, a1 - fw, f0, f1, z0, z0 + fw, m['frame'], folder)
    lights = [(a0 + fw, a1 - fw)]
    if width >= 150:
        wall_box(name + '_Mullion', along, c - fw / 2, c + fw / 2, f0, f1, z0 + fw, z1 - fw, m['frame'], folder)
        lights = [(a0 + fw, c - fw / 2), (c + fw / 2, a1 - fw)]
    for i, (l0, l1) in enumerate(lights):
        glass = spawn(unreal.BFBreakableGlass, wall_point(along, (l0 + l1) / 2, T(tc), (z0 + z1) / 2),
                      0.0 if along == 'y' else 90.0)
        configure(glass, {'glass_material': m['glass'], 'thickness': 0.6, 'width': l1 - l0 + 1.0,
                          'height': (z1 - z0) - 2 * fw + 1.0})
        label(glass, '%s_Glass%d' % (name, i), folder)
    r0, r1 = T(tc + fd / 2), T(depth)
    wall_box(name + '_RevealL', along, a0, a0 + 1.2, r0, r1, z0, z1, m['reveal'], folder)
    wall_box(name + '_RevealR', along, a1 - 1.2, a1, r0, r1, z0, z1, m['reveal'], folder)
    wall_box(name + '_RevealTop', along, a0, a1, r0, r1, z1 - 1.2, z1, m['reveal'], folder)
    wall_box(name + '_SillIn', along, a0 - 4, a1 + 4, T(tc + fd / 2), T(depth + 4), z0, z0 + 2.5, m['sill_in'], folder)
    wall_box(name + '_SillOut', along, a0 - 5, a1 + 5, T(-5), T(tc - fd / 2), z0 - 3, z0, m['sill_out'], folder)
    wall_box(name + '_Lintel', along, a0 - 12, a1 + 12, T(-0.6), T(9), z1, z1 + 15, m['sill_out'], folder)


def door_trims(name, along, a0, a1, z_top, lining, faces, mat):
    """Lining inside the opening (across `lining` = (t0, t1)) and 7 cm casings on each face
    listed in `faces` as (face coordinate, direction the casing stands out)."""
    folder = 'House/Doors'
    t0, t1 = lining
    wall_box(name + '_LiningL', along, a0, a0 + 2, t0, t1, FT, z_top, mat, folder)
    wall_box(name + '_LiningR', along, a1 - 2, a1, t0, t1, FT, z_top, mat, folder)
    wall_box(name + '_LiningTop', along, a0, a1, t0, t1, z_top - 2, z_top, mat, folder)
    for i, (tf, out) in enumerate(faces):
        tb = tf + out * 1.5
        wall_box('%s_CasingL%d' % (name, i), along, a0 - 7, a0, tf, tb, FT, z_top + 7, mat, folder)
        wall_box('%s_CasingR%d' % (name, i), along, a1, a1 + 7, tf, tb, FT, z_top + 7, mat, folder)
        wall_box('%s_CasingTop%d' % (name, i), along, a0 - 7, a1 + 7, tf, tb, z_top, z_top + 7, mat, folder)


def baseboard(name, along, face, out, a0, a1, gaps, mat):
    """8 cm skirting along a wall face, interrupted at door casings."""
    cursor, pieces = a0, []
    for g0, g1 in sorted(gaps):
        if g0 > cursor:
            pieces.append((cursor, g0))
        cursor = max(cursor, g1)
    if cursor < a1:
        pieces.append((cursor, a1))
    for i, (s, e) in enumerate(pieces):
        wall_box('%s_%d' % (name, i), along, s, e, face, face + out * 1.2, FT, FT + 8, mat, 'House/Trims')


def door(name, location, yaw, width, height, thickness, leaf, handle, initial=0):
    actor = spawn(unreal.BFDoor, location, yaw)
    configure(actor, {'width': width, 'height': height, 'thickness': thickness, 'leaf_material': leaf,
                      'handle_material': handle, 'initial_state': initial})
    label(actor, name, 'House/Doors')
    return actor


def find_slot(mesh, keys):
    for sm in mesh.get_editor_property('static_materials'):
        slot = str(sm.get_editor_property('material_slot_name'))
        if any(k in slot.lower() for k in keys):
            return slot
    return ''


def ceiling_lamp(name, x, y, lumens, glow):
    """A ball under the ceiling: the light and its switch are what counts."""
    mesh = unreal.load_asset('/Engine/BasicShapes/Sphere')
    slot = find_slot(mesh, ('',))
    lamp = spawn(unreal.BFLamp, (x, y, CT - 60.0))
    configure(lamp, {'fixture_mesh': mesh, 'fixture_scale': 0.3, 'lumens': lumens, 'color_temperature': 2700.0,
                     'radius': 1000.0, 'bulb_offset': unreal.Vector(0.0, 0.0, 0.0),
                     'glow_material': glow, 'glow_slot': slot, 'glow_luminance': 6000.0})
    label(lamp, name, 'House/Lights')
    report['lamps'].append({'name': name, 'glow_slot': slot})
    return lamp


def light_switch(name, location, yaw, lamps, plate):
    sw = spawn(unreal.BFLightSwitch, location, yaw)
    configure(sw, {'plate_material': plate, 'lamps': [l for l in lamps if l]})
    label(sw, name, 'House/Lights')
    return sw


# ---------------------------------------------------------------------------------------------
# mission
# ---------------------------------------------------------------------------------------------
HOLE_W, HOLE_H = 30.0, 26.0  # openings for the drones (cm)


def tilted(name, location, rotation, parts, mat, folder):
    """Boxes (centre, size) given in a frame of their own, which is then placed and turned in the world."""
    frame = unreal.Transform(location=list(location), rotation=unreal.Rotator(*rotation))
    for i, (center, size) in enumerate(parts):
        p = frame.transform_location(unreal.Vector(*center))
        actor = EAS.spawn_actor_from_class(unreal.StaticMeshActor, p, unreal.Rotator(*rotation))
        actor.static_mesh_component.set_static_mesh(CUBE)
        actor.static_mesh_component.set_material(0, mat)
        actor.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
        label(actor, '%s_%d' % (name, i), folder)


def drone_hole(name, along, faces, c, mat):
    """Steel lining and borders of an opening at the foot of a wall; `faces` = the two wall faces (either order)."""
    folder = 'House/DroneHoles'
    t0, t1 = min(faces), max(faces)
    a0, a1, z1 = c - HOLE_W / 2, c + HOLE_W / 2, FT + HOLE_H
    wall_box(name + '_LiningL', along, a0, a0 + 0.8, t0, t1, FT, z1, mat, folder)
    wall_box(name + '_LiningR', along, a1 - 0.8, a1, t0, t1, FT, z1, mat, folder)
    wall_box(name + '_LiningTop', along, a0, a1, t0, t1, z1 - 0.8, z1, mat, folder)
    wall_box(name + '_LiningBottom', along, a0, a1, t0, t1, FT, FT + 0.5, mat, folder)
    for i, (face, out) in enumerate(((t0, -1.0), (t1, 1.0))):
        tb = face + out * 0.8
        wall_box('%s_BorderL%d' % (name, i), along, a0 - 3, a0, face, tb, FT, z1 + 3, mat, folder)
        wall_box('%s_BorderR%d' % (name, i), along, a1, a1 + 3, face, tb, FT, z1 + 3, mat, folder)
        wall_box('%s_BorderTop%d' % (name, i), along, a0, a1, face, tb, z1, z1 + 3, mat, folder)


def grille(name, foot, yaw, lean, mat):
    """The grille that closed the opening, taken off and left against the wall: `foot` is the middle of its lower edge,
    `yaw` the direction away from the wall, `lean` the degrees from the vertical."""
    w, h = 35.0, 31.0
    parts = [((0, 0, 1), (1.2, w, 2)), ((0, 0, h - 1), (1.2, w, 2)),
             ((0, -w / 2 + 1, h / 2), (1.2, 2, h - 4)), ((0, w / 2 - 1, h / 2), (1.2, 2, h - 4))]
    parts += [((0, 0, 4.6 + i * 3.1), (0.5, w - 4, 1.5)) for i in range(8)]
    tilted(name, foot, (0.0, lean, yaw), parts, mat, 'House/DroneHoles')


def ramp(name, top, yaw, run, low, mat):
    """Plank from the ground (height `low`) up to the point `top`; `yaw` is the direction that goes up."""
    rise = top[2] - low
    length, pitch = math.hypot(run, rise), math.degrees(math.atan2(rise, run))
    tilted(name, top, (0.0, pitch, yaw), [((-length / 2, 0, -1.2), (length, 34, 2.4))], mat, 'House/DroneHoles')


def breakable(name, along, t0, t1, a0, a1, rooms, paints, kit):
    """Plasterboard on studs (BFWall) across t0..t1, from a0 to a1 along the wall, in equal sections of at most 1.5 m.
    The front of a section looks towards t1: `rooms` and `paints` are (the side of t0, the side of t1)."""
    n = max(1, int(math.ceil((a1 - a0) / 150.0 - 1e-6)))
    width = (a1 - a0) / float(n)
    tc = (t0 + t1) / 2.0
    for i in range(n):
        ac = a0 + width * (i + 0.5)
        # local X across the wall towards t1, local Y along it
        location, yaw = ((ac, tc, FT), 90.0) if along == 'x' else ((tc, ac, FT), 0.0)
        actor = spawn(unreal.BFWall, location, yaw)
        values = {'width': width, 'height': CT - FT, 'thickness': t1 - t0,
                  'room_back': unreal.Name(rooms[0]), 'room_front': unreal.Name(rooms[1]),
                  'paint_back': paints[0], 'paint_front': paints[1]}
        values.update(kit)
        configure(actor, values)
        label(actor, '%s_%d' % (name, i), 'House/Walls/Breakable')
        report.setdefault('breakable', []).append('%s_%d' % (name, i))


def flat_panel(name, kind, rect_, z0, z1, room, paints, kit, spacing=40.0):
    """A BFWall laid flat in a ceiling (its front up): a stretch with joists, or a hatch. rect_ = (x0, x1, y0, y1)."""
    x0, x1, y0, y1 = rect_
    # turned up by 90 degrees, its local Z runs towards -X
    actor = EAS.spawn_actor_from_class(unreal.BFWall, unreal.Vector(x1, (y0 + y1) / 2.0, (z0 + z1) / 2.0), unreal.Rotator(0.0, 90.0, 0.0))
    values = {'kind': kind, 'width': y1 - y0, 'height': x1 - x0, 'thickness': z1 - z0, 'skin_thickness': 3.0, 'stud_spacing': spacing,
              'can_reinforce': kind == unreal.BFPanel.HATCH, 'room_back': unreal.Name(room),
              'paint_front': paints[0], 'paint_back': paints[1]}
    values.update(kit)
    configure(actor, values)
    label(actor, name, 'House/Roof')


def slab(name, x0, x1, y0, y1, z0, z1, holes, mat, folder='House/Roof'):
    """A flat box with rectangular holes (x0, x1, y0, y1) cut through it."""
    edges = sorted(set([x0, x1] + [h[0] for h in holes] + [h[1] for h in holes]))
    n = 0
    for xa, xb in zip(edges, edges[1:]):
        cursor = y0
        for h in sorted((h for h in holes if h[0] <= xa and h[1] >= xb), key=lambda h: h[2]):
            if h[2] > cursor:
                box_span('%s_%02d' % (name, n), xa, xb, cursor, h[2], z0, z1, mat, folder)
                n += 1
            cursor = h[3]
        if cursor < y1:
            box_span('%s_%02d' % (name, n), xa, xb, cursor, y1, z0, z1, mat, folder)
            n += 1


def barricade(name, along, t, inside, a0, a1, z0, z1, room, back, kit, wood, up, is_window):
    """Boards across an opening, at t across the wall; `inside`: which way the room of the front is (+1, -1)."""
    ac = (a0 + a1) / 2.0
    if along == 'x':
        location, yaw = (ac, t, z0), 90.0 * inside
    else:
        location, yaw = (t, ac, z0), 0.0 if inside > 0 else 180.0
    actor = spawn(unreal.BFWall, location, yaw)
    values = {'kind': unreal.BFPanel.BARRICADE, 'width': a1 - a0, 'height': z1 - z0, 'thickness': 3.4, 'skin_thickness': 1.6,
              'can_reinforce': False, 'starts_up': up, 'window': is_window, 'room_front': unreal.Name(room), 'room_back': unreal.Name(back),
              'paint_front': wood, 'paint_back': wood}
    values.update(kit)
    values['core_material'] = wood
    configure(actor, values)
    label(actor, name, 'House/Barricades')


def rope_wall(name, location, yaw, width, height, mat):
    actor = spawn(unreal.BFRopeWall, location, yaw)
    configure(actor, {'width': width, 'height': height, 'rope_material': mat})
    label(actor, name, 'House/Rope')


def doorway(name, along, t0, t1, a0, a1, mat, trim):
    """An opening without a leaf between two rooms: the solid piece above it, lining and casings."""
    wall_box(name + '_Lintel', along, a0, a1, t0, t1, FT + 210, CT, mat, 'House/Walls')
    door_trims(name, along, a0, a1, FT + 210, (t0, t1), [(t0, -1.0), (t1, 1.0)], trim)


def bomb(room, x, y, yaw):
    actor = spawn(unreal.BFBomb, (x, y, FT), yaw)
    configure(actor, {'room': unreal.Name(room)})
    label(actor, 'Bomb_' + room, 'Gameplay/Objective')
    report.setdefault('bombs', []).append(room)


def pick_camera(location, target, fov):
    """The view behind the screen where the round is prepared."""
    loc = unreal.Vector(*location)
    rot = unreal.MathLibrary.find_look_at_rotation(loc, unreal.Vector(*target))
    cam = EAS.spawn_actor_from_class(unreal.CameraActor, loc, rot)
    comp = cam.get_editor_property('camera_component')
    comp.set_editor_property('field_of_view', fov)
    comp.set_editor_property('constrain_aspect_ratio', False)
    cam.set_editor_property('tags', [unreal.Name('BFPick')])
    label(cam, 'PickView', 'Gameplay')


def start(name, tag, location, yaw):
    actor = spawn(unreal.PlayerStart, location, yaw)
    actor.rename(name)  # the game takes the starts of a side in the order of their names
    if tag:
        actor.set_editor_property('player_start_tag', tag)
    label(actor, name, 'Gameplay/Starts')


def route(name, side, number, points, loop_from=0, drone=False, z=FT):
    """`points`: (x, y) or (x, y, seconds to wait there). There is no path finding: the straight lines must be free."""
    actor = spawn(unreal.BFRoute, (points[0][0], points[0][1], z))
    configure(actor, {'side': side, 'number': number, 'for_drone': drone, 'loop_from': loop_from,
                      'points': [unreal.Vector(q[0], q[1], z) for q in points],
                      'waits': [float(q[2]) if len(q) > 2 else 0.0 for q in points]})
    label(actor, name, 'Gameplay/Routes')


def security_camera(name, order, location, yaw, rest):
    """`yaw`: away from the wall; `rest`: where it looks at first, degrees to the right and up from there."""
    actor = spawn(unreal.BFSecurityCamera, location, yaw)
    configure(actor, {'device_name': unreal.Text(name), 'order': order, 'rest_aim': unreal.Vector2D(*rest)})
    label(actor, 'Camera_%d_%s' % (order, name.replace(' ', '')), 'Gameplay/Cameras')
    report['cameras'].append(name)


def build_mission():
    attack, defense = unreal.BFSide.ATTACK, unreal.BFSide.DEFENSE

    # a bomb in each room; a round arms the two of the site chosen by the defence
    bomb('SOGGIORNO', 530, -430, 75.0)
    bomb('STUDIO', 900, -220, 0.0)
    bomb('LAVANDERIA', 120, 470, -15.0)
    bomb('CUCINA', 760, 520, 25.0)

    # the start without a side is for the map opened on its own (pictures, tests)
    start('PlayerStart_Free', '', (200, -380, FT + 100), 20.0)
    # attackers: two places at each way in (0 the street, 1 the side path, 2 the garden at the back)
    start('Start_Attack_E0_0', 'Attack', (-720, -350, 101), 0.0)
    start('Start_Attack_E0_1', 'Attack', (-720, -440, 101), 0.0)
    start('Start_Attack_E1_0', 'Attack', (-690, 745, 101), 0.0)
    start('Start_Attack_E1_1', 'Attack', (-690, 655, 101), 0.0)
    start('Start_Attack_E2_0', 'Attack', (1540, -230, 100), 180.0)
    start('Start_Attack_E2_1', 'Attack', (1540, -330, 100), 180.0)
    start('Start_Drone_E0_0', 'Drone', (-500, -350, 16), 0.0)
    start('Start_Drone_E0_1', 'Drone', (-500, -430, 16), 0.0)
    start('Start_Drone_E1_0', 'Drone', (-500, 750, 16), 0.0)
    start('Start_Drone_E1_1', 'Drone', (-500, 670, 16), 0.0)
    start('Start_Drone_E2_0', 'Drone', (1350, -230, 16), 180.0)
    start('Start_Drone_E2_1', 'Drone', (1350, -330, 16), 180.0)
    # defenders: two places in each room, one defender in each room of the site
    for room, places in (('SOGGIORNO', ((450, -330, 90.0), (420, 20, -90.0))),
                         ('STUDIO', ((800, -150, 180.0), (720, -40, 0.0))),
                         ('LAVANDERIA', ((380, 450, 180.0), (300, 300, 0.0))),
                         ('CUCINA', ((860, 400, 180.0), (600, 300, 90.0)))):
        for i, (x, y, yaw) in enumerate(places):
            start('Start_Defense_%s_%d' % (room, i), 'Defense', (x, y, FT + 100), yaw)

    security_camera('INGRESSO', 0, (0, -350, 268), 180.0, (0, -24))
    security_camera('SOGGIORNO', 1, (22, 120, 276), 0.0, (-35, -20))
    security_camera('STUDIO', 2, (978, -540, 276), 180.0, (-31, -20))
    security_camera('LAVANDERIA', 3, (22, 560, 276), 0.0, (-40, -22))
    security_camera('CUCINA', 4, (978, 548, 276), 180.0, (22, -22))
    security_camera('LATO EST', 5, (250, 600, 268), 90.0, (0, -26))
    security_camera('RETRO', 6, (1000, 60, 268), 0.0, (0, -22))
    security_camera('LATO OVEST', 7, (660, -600, 268), -90.0, (28, -22))

    # the doorways: SOGGIORNO-STUDIO (626, 40), LAVANDERIA-CUCINA (466, 480), SOGGIORNO-LAVANDERIA (345, 150),
    # STUDIO-CUCINA (the door at 700, 150); the straight lines between the points must be free
    route('Route_Grecale', defense, 0, [(450, -330, 3), (520, -150, 1), (560, 40, 1), (700, 40, 0), (800, -150, 3), (700, 40, 0),
                                        (560, 40, 0), (420, -80, 2)])
    route('Route_Libeccio', defense, 1, [(380, 450, 2), (330, 250, 2), (400, 480, 0), (540, 480, 0), (700, 350, 3), (850, 400, 2),
                                         (540, 480, 0), (400, 480, 0), (150, 330, 2)])
    # both walk up to the house once, then search the rooms in circles
    route('Route_Scirocco', attack, 0, [(-420, -350, 1.5), (-110, -350, 2), (120, -350, 1), (400, -340, 2), (520, -150, 1), (560, 40, 1),
                                        (700, 40, 0), (800, -150, 2), (700, 40, 0), (700, 250, 1.5), (540, 480, 0), (400, 480, 0),
                                        (300, 330, 2), (345, 250, 0), (345, 50, 1), (450, -60, 0)], 4)
    route('Route_Bora', attack, 1, [(-300, 750, 1), (140, 745, 1.5), (250, 700, 2), (250, 500, 1.5), (330, 300, 1), (345, 250, 0),
                                    (345, 50, 1.5), (450, -60, 0), (520, -150, 1), (560, 40, 0), (700, 40, 1.5), (800, -150, 2),
                                    (700, 40, 0), (700, 250, 1), (540, 480, 1), (400, 480, 0)], 4)
    # the first drone enters from the street side, the second goes around the house to the opening at the back
    route('Route_DroneScirocco', attack, 0, [(-200, -375), (-95, -455), (60, -455), (130, -380, 1), (420, -345, 2), (520, -150, 1.5),
                                             (560, 40), (700, 40, 2), (800, -150, 2), (700, 40), (560, 40), (420, 0, 1), (200, 100),
                                             (200, 220, 1.5), (300, 400, 2), (200, 220), (200, 100), (130, -120, 1), (130, -300)], 3, drone=True)
    route('Route_DroneBora', attack, 1, [(-60, 745), (330, 655), (1035, 655), (1060, 470), (945, 470), (940, 385, 1), (760, 385, 2),
                                         (560, 350, 2), (540, 480), (400, 480), (270, 450, 2), (130, 300, 1.5), (300, 320, 1), (400, 480),
                                         (540, 480), (702, 260, 1), (702, 40, 2), (702, 260)], 5, drone=True)

    # the house from above the street, behind the screen of the choices
    pick_camera((-950, -1450, 1050), (520, 0, 60), 55.0)


# ---------------------------------------------------------------------------------------------
def base():
    """What the menu, the code and the tests borrow. Made again from nothing: the menu has to be built again after it."""
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    for folder in ('/Game/Materials', '/Game/Textures', '/Game/Props', '/Game/Audio', '/Game/Physics'):
        if EAL.does_directory_exist(folder):
            EAL.delete_directory(folder)
    pms = build_physical_materials()
    tex_sets = {}
    for asset_id in TEXTURES:
        tex_sets[asset_id] = {k: import_texture(asset_id, k) for k in ('D', 'N', 'ARM')}
        report['textures'][asset_id] = [t.get_name() for t in tex_sets[asset_id].values()]
    master = build_master_material(tex_sets[next(iter(TEXTURES))])
    for asset_id in list(TEXTURES)[1:]:
        build_instance(master, asset_id, tex_sets[asset_id], pms)
    build_paint_material()
    build_emissive_material()
    snd = import_sounds()
    build_sound_library(snd)
    for asset_id in PROPS:
        try:
            import_prop(asset_id)
        except Exception as e:
            warn('prop %s skipped: %s' % (asset_id, e))
    log('base: %d surfaces, %d texture sets, %d sounds, %d models of the hangar' % (len(pms), len(tex_sets), len(snd), len(PROPS)))


def stand(name, x, y, yaw, size, mat, floor, folder='Props'):
    """A block on the floor as big as the piece of furniture that would be there: the same cover, the same way around it."""
    actor = box(name, (x, y, floor + size[2] / 2.0), size, mat, folder)
    actor.set_actor_rotation(unreal.Rotator(0.0, 0.0, yaw), False)
    return actor


def main():
    global CUBE, GAME
    les = unreal.EditorLoadingAndSavingUtils

    # without a UI there is no Content Browser to select imported assets in: selecting them
    # (on by default for Interchange imports) would crash the command-line editor
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.SyncToBrowser 0')

    if os.environ.get('BF_BASE') or not EAL.does_asset_exist('/Game/Materials/M_BF_Paint'):
        base()

    # start from an empty editor world so old content can be deleted safely
    world = les.new_blank_map(False)
    # only this map: /Game/Maps also holds the lobby (build_lobby.py)
    if EAL.does_asset_exist(MAP_PATH):
        EAL.delete_asset(MAP_PATH)
    if EAL.does_directory_exist('/Game/Prova'):
        EAL.delete_directory('/Game/Prova')
    GAME = '/Game/Prova'

    pms = {name: unreal.load_asset('/Game/Physics/PM_' + name) for name in SURFACES}
    paint_master = unreal.load_asset('/Game/Materials/M_BF_Paint')
    glow = unreal.load_asset('/Game/Materials/M_BF_Emissive')
    if not paint_master or not glow or not all(pms.values()):
        raise RuntimeError('the base is missing: run tools/level.ps1 -All')

    def flat(name, rgb, surface, roughness=0.8, metallic=0.0):
        return paint(paint_master, 'MI_Prova_' + name, rgb, roughness, metallic, pms[surface])

    # one paint for each thing that sounds, stops bullets or breaks in a way of its own
    plaster = flat('Intonaco', (0.62, 0.62, 0.60), 'Plaster')
    partition = flat('Parete', (0.55, 0.52, 0.45), 'Plaster')
    ceiling_paint = flat('Soffitto', (0.80, 0.80, 0.78), 'Plaster')
    gypsum = flat('Cartongesso', (0.84, 0.83, 0.80), 'Plaster')
    brick = flat('Mattone', (0.36, 0.17, 0.12), 'Brick')
    concrete = flat('Cemento', (0.38, 0.38, 0.37), 'Concrete')
    tiles = flat('Piastrelle', (0.45, 0.48, 0.50), 'Tile', 0.4)
    lawn = flat('Prato', (0.10, 0.18, 0.07), 'Grass')
    wood = flat('Legno', (0.32, 0.21, 0.12), 'Wood')
    trim = flat('Porta', (0.70, 0.69, 0.66), 'Wood')
    metal = flat('Metallo', (0.40, 0.42, 0.44), 'Metal', 0.5, 1.0)
    dark_steel = flat('Acciaio', (0.075, 0.08, 0.088), 'Metal', 0.5)
    glass = build_glass_material(pms['Glass'])
    log('%d plain materials' % len(report['materials']))

    CUBE = unreal.load_asset('/Engine/BasicShapes/Cube')
    build_environment(plain=True)

    # ---- the ground, and a landing at each door ----
    box_span('Ground', -3500, 3500, -3000, 3000, -20, 0, lawn, 'Exterior')
    box_span('DoorLanding', -35, 0, -420, -280, 0, FT, concrete, 'Exterior')
    box_span('ServiceLanding', 190, 310, 600, 635, 0, FT, concrete, 'Exterior')

    # ---- house: 10 m x 12 m, 2.9 m rooms, 20 cm brick shell + 2 cm plaster, floor raised 15 cm ----
    box_span('FloorSlab', 20, 980, -580, 580, 0, FT, wood)  # inside the brick shell: no wood showing outside
    box('TileFloor', (500, 367, FT + 0.4), (956, 422, 0.8), tiles)
    # the flat roof and the ceiling, with two hatches (living room, kitchen) and two stretches of boards on joists
    hatches = {'SOGGIORNO': (425, 535, -155, -45), 'CUCINA': (525, 635, 275, 385)}
    soft_roofs = {'STUDIO': (700, 900, -215, -35), 'LAVANDERIA': (300, 440, 350, 530)}
    holes = list(hatches.values()) + list(soft_roofs.values())
    slab('RoofSlab', -10, 1010, -610, 610, CT, 331, holes, concrete)
    slab('Ceiling', 22, 978, -578, 578, CT - 1, CT, holes, ceiling_paint)  # flat white paint, like a real ceiling

    def w(c, width, sill, head):
        return (c, width, FT + sill, FT + head)

    south = [w(-350, 100, 0, 210), w(-60, 160, 90, 230), w(380, 120, 100, 220), w(-455, HOLE_W, 0, HOLE_H)]
    north = [w(-300, 160, 90, 230), w(380, 120, 100, 220), w(470, HOLE_W, 0, HOLE_H)]
    west = [w(500, 200, 80, 240)]
    east = [w(600, 160, 90, 230), w(250, 100, 0, 210)]

    wall('Brick_S', 'y', 0, 20, -600, 600, 0, CT, south, brick)
    wall('Brick_N', 'y', 980, 1000, -600, 600, 0, CT, north, brick)
    wall('Brick_W', 'x', -600, -580, 0, 1000, 0, CT, west, brick)
    wall('Brick_E', 'x', 580, 600, 0, 1000, 0, CT, east, brick)
    wall('Plaster_S', 'y', 20, 22, -580, 580, FT, CT, south, plaster)
    wall('Plaster_N', 'y', 978, 980, -580, 580, FT, CT, north, plaster)
    wall('Plaster_W', 'x', -580, -578, 22, 978, FT, CT, west, plaster)
    wall('Plaster_E', 'x', 578, 580, 22, 978, FT, CT, east, plaster)
    # four rooms: SOGGIORNO (x < 620, y < 144), STUDIO (x > 632, y < 144), LAVANDERIA (x < 460, y > 156),
    # CUCINA (x > 472, y > 156). The walls between them are plasterboard that can be broken and reinforced,
    # except the pieces around the openings (door frames, the opening for the drones) and where walls meet.
    # behind the plasterboard, steel studs as in real partitions
    kit = {'core_material': gypsum, 'stud_material': metal, 'steel_material': dark_steel, 'frame_material': dark_steel}
    room_paint = {'SOGGIORNO': partition, 'STUDIO': plaster, 'LAVANDERIA': plaster, 'CUCINA': partition}

    roof_kit = dict(kit, core_material=wood, stud_material=wood)
    for room, r in hatches.items():
        flat_panel('Hatch_%s' % room, unreal.BFPanel.HATCH, r, CT - 1, 331, room, (wood, ceiling_paint), roof_kit)
        # a frame that tells the hatch from the ceiling, below and above
        for z0, z1 in ((CT - 3, CT - 1), (331, 333)):
            for i, (x0, x1, y0, y1) in enumerate(((r[0] - 6, r[0], r[2] - 6, r[3] + 6), (r[1], r[1] + 6, r[2] - 6, r[3] + 6),
                                                  (r[0], r[1], r[2] - 6, r[2]), (r[0], r[1], r[3], r[3] + 6))):
                box_span('Hatch_%s_Frame_%d_%d' % (room, int(z0), i), x0, x1, y0, y1, z0, z1, dark_steel, 'House/Roof')
    for room, r in soft_roofs.items():
        flat_panel('SoftRoof_%s' % room, unreal.BFPanel.FLOOR, r, CT - 1, 331, room, (wood, ceiling_paint), roof_kit)

    # the boards: up from the start on the ways in from outside, to be put up in the doorways inside
    def boards(name, along, t, inside, a0, a1, z0, z1, room, back='None', up=False, is_window=False):
        barricade(name, along, t, inside, a0, a1, z0, z1, room, back, kit, wood, up, is_window)

    for name, along, t, inside, (c, width, z0, z1), room in (
            ('Win_S1', 'y', 17.5, 1, south[1], 'SOGGIORNO'), ('Win_S2', 'y', 17.5, 1, south[2], 'LAVANDERIA'),
            ('Win_N1', 'y', 982.5, -1, north[0], 'STUDIO'), ('Win_N2', 'y', 982.5, -1, north[1], 'CUCINA'),
            ('Win_W', 'x', -582.5, 1, west[0], 'SOGGIORNO'), ('Win_E', 'x', 582.5, -1, east[0], 'CUCINA')):
        boards('Boards_' + name, along, t, inside, c - width / 2.0 + 1.5, c + width / 2.0 - 1.5, z0 + 3, z1 - 2, room, up=True, is_window=True)
    boards('Boards_Front', 'y', 4, 1, -397.5, -302.5, FT + 1, FT + 207, 'SOGGIORNO', up=True)
    boards('Boards_Service', 'x', 596, -1, 202.5, 297.5, FT + 1, FT + 207, 'LAVANDERIA', up=True)
    boards('Boards_Inner', 'x', 146, 1, 657.5, 742.5, FT + 1, FT + 207, 'CUCINA', 'STUDIO')
    boards('Boards_LivLau', 'x', 150, 1, 302.5, 387.5, FT + 1, FT + 207, 'LAVANDERIA', 'SOGGIORNO')
    boards('Boards_LivStu', 'y', 626, 1, -2.5, 82.5, FT + 1, FT + 207, 'STUDIO', 'SOGGIORNO')
    boards('Boards_LauKit', 'y', 466, 1, 437.5, 522.5, FT + 1, FT + 207, 'CUCINA', 'LAVANDERIA')

    # the four sides an attacker can climb: X out of the house, from the ground to the roof
    rope_wall('Rope_South', (0, 0, 0), 180.0, 1180, 331, wood)
    rope_wall('Rope_North', (1000, 0, 0), 0.0, 1180, 331, wood)
    rope_wall('Rope_West', (500, -600, 0), -90.0, 980, 331, wood)
    rope_wall('Rope_East', (500, 600, 0), 90.0, 980, 331, wood)

    def soft(name, along, t0, t1, a0, a1, room0, room1):
        breakable(name, along, t0, t1, a0, a1, (room0, room1), (room_paint[room0], room_paint[room1]), kit)

    # the long partition (along x, y 144..156)
    soft('Part_LivLau_A', 'x', 144, 156, 22, 150, 'SOGGIORNO', 'LAVANDERIA')
    wall('Part_Hole', 'x', 144, 156, 150, 300, FT, CT, [w(200, HOLE_W, 0, HOLE_H)], partition)
    doorway('Door_LivLau', 'x', 144, 156, 300, 390, partition, trim)
    wall('Part_Jamb_A', 'x', 144, 156, 390, 400, FT, CT, [], partition)
    soft('Part_LivLau_B', 'x', 144, 156, 400, 460, 'SOGGIORNO', 'LAVANDERIA')
    wall('Part_Joint_A', 'x', 144, 156, 460, 472, FT, CT, [], partition)
    soft('Part_LivKit', 'x', 144, 156, 472, 620, 'SOGGIORNO', 'CUCINA')
    wall('Part_Joint_B', 'x', 144, 156, 620, 655, FT, CT, [], partition)
    wall_box('InnerDoor_Lintel', 'x', 655, 745, 144, 156, FT + 210, CT, partition, 'House/Walls')
    wall('Part_Jamb_B', 'x', 144, 156, 745, 755, FT, CT, [], partition)
    soft('Part_StuKit', 'x', 144, 156, 755, 978, 'STUDIO', 'CUCINA')
    # SOGGIORNO | STUDIO (along y, x 620..632), with a doorway near the partition
    soft('Wall_LivStu', 'y', 620, 632, -578, -15, 'SOGGIORNO', 'STUDIO')
    wall('Wall_LivStu_Jamb', 'y', 620, 632, -15, -5, FT, CT, [], partition)
    doorway('Door_LivStu', 'y', 620, 632, -5, 85, partition, trim)
    wall('Wall_LivStu_End', 'y', 620, 632, 85, 144, FT, CT, [], partition)
    # LAVANDERIA | CUCINA (along y, x 460..472), with a doorway near the east wall
    soft('Wall_LauKit', 'y', 460, 472, 156, 425, 'LAVANDERIA', 'CUCINA')
    wall('Wall_LauKit_Jamb', 'y', 460, 472, 425, 435, FT, CT, [], partition)
    doorway('Door_LauKit', 'y', 460, 472, 435, 525, partition, trim)
    wall('Wall_LauKit_End', 'y', 460, 472, 525, 578, FT, CT, [], partition)

    # windows: (name, wall axis, outer face, inner face, opening)
    wm = {'frame': wood, 'glass': glass, 'reveal': plaster, 'sill_in': concrete, 'sill_out': concrete}
    for name, along, outer, inner, (c, width, z0, z1) in (
            ('Win_S1', 'y', 0, 22, south[1]), ('Win_S2', 'y', 0, 22, south[2]),
            ('Win_N1', 'y', 1000, 978, north[0]), ('Win_N2', 'y', 1000, 978, north[1]),
            ('Win_W', 'x', -600, -578, west[0]), ('Win_E', 'x', 600, 578, east[0])):
        window(name, along, outer, inner, c, width, z0, z1, wm)

    # doors: lining, casings, a concrete lintel over the front door, working leaves
    door_trims('FrontDoor', 'y', -400, -300, FT + 210, (0, 22), [(22, 1.0)], trim)
    wall_box('FrontDoor_Lintel', 'y', -412, -288, -0.6, 9, FT + 210, FT + 225, concrete, 'House/Doors')
    door_trims('InnerDoor', 'x', 655, 745, FT + 210, (144, 156), [(144, -1.0), (156, 1.0)], trim)
    door('FrontDoor_Leaf', (11, -397, FT + 1), 90.0, 94.0, 206.0, 4.5, trim, metal)
    door('InnerDoor_Leaf', (658, 150, FT + 1), 0.0, 84.0, 206.0, 4.0, trim, metal, initial=-1)
    door_trims('ServiceDoor', 'x', 200, 300, FT + 210, (578, 600), [(578, -1.0)], trim)
    wall_box('ServiceDoor_Lintel', 'x', 188, 312, 591, 600.6, FT + 210, FT + 225, concrete, 'House/Doors')
    door('ServiceDoor_Leaf', (203, 589, FT + 1), 0.0, 94.0, 206.0, 4.5, trim, metal)

    # openings for the drones: two from outside (with a plank) and one between the rooms
    drone_hole('HoleSouth', 'y', (0, 22), -455, metal)
    ramp('HoleSouth_Ramp', (-0.8, -455, FT + 0.5), 0.0, 62, 2, wood)
    drone_hole('HoleNorth', 'y', (978, 1000), 470, metal)
    ramp('HoleNorth_Ramp', (1000.8, 470, FT + 0.5), 180.0, 62, 2, wood)
    drone_hole('HolePartition', 'x', (144, 156), 200, metal)

    # lights: pendant lamps, switches by the doors on the latch side
    lamp_living = ceiling_lamp('Lamp_Living', 300, -150, 1400.0, glow)
    lamp_study = ceiling_lamp('Lamp_Study', 805, -300, 1100.0, glow)
    lamp_utility = ceiling_lamp('Lamp_Utility', 240, 367, 1000.0, glow)
    lamp_kitchen = ceiling_lamp('Lamp_Kitchen', 725, 367, 1100.0, glow)
    light_switch('Switch_Living', (22, -281, FT + 110), 0.0, [lamp_living], trim)
    light_switch('Switch_Study', (638, 144, FT + 110), -90.0, [lamp_study], trim)
    light_switch('Switch_Utility', (180, 578, FT + 110), -90.0, [lamp_utility], trim)
    light_switch('Switch_Kitchen', (540, 578, FT + 110), -90.0, [lamp_kitchen], trim)

    # cover: blocks as big as the furniture that was here (living room y < 144, utility room y > 156)
    stand('Sofa', 805, -541, 0, (181, 82, 71), wood, FT)
    stand('DiningTable', 300, -150, 0, (113, 71, 80), wood, FT)
    stand('Chair_A', 300, -243, 0, (67, 66, 106), wood, FT)
    stand('Chair_B', 300, -57, 0, (67, 66, 106), wood, FT)
    stand('ArmChair', 922, -366, 120, (82, 99, 102), wood, FT)
    stand('SideTable', 805, -245, 0, (55, 45, 100), wood, FT)
    stand('Cabinet', 947, -90, 90, (120, 62, 118), wood, FT)
    stand('Shelves', 100, 186, 0, (110, 50, 214), metal, FT)
    stand('Barrel_Inside', 880, 500, 15, (56, 56, 88), metal, FT + 0.8)
    stand('Crates', 880, 260, 0, (117, 53, 92), wood, FT + 0.8)
    stand('Barrel_Yard', -120, -520, 0, (56, 56, 88), metal, 0.0, 'Exterior')
    stand('Barrel_Yard2', -200, 420, 40, (56, 56, 88), metal, 0.0, 'Exterior')

    # outdoor sound bed, muffled inside the house
    ambience = spawn(unreal.BFAmbience, (500, 0, 200))
    configure(ambience, {'interiors': [volume(0, -600, -50, 1000, 600, 330)]})
    label(ambience, 'Ambience_Outdoor', 'Environment')

    build_mission()
    log('mission: cameras %s' % ', '.join(report['cameras']))

    # cameras for a look at it (tools/screenshot.ps1 -Map '/Game/Maps/L_TestRange')
    shot('01_exterior', (-1150, -1000, 170), (450, -100, 140), 70.0)
    shot('02_living_room', (590, 110, FT + 165), (120, -470, FT + 60), 80.0)
    shot('03_kitchen', (930, 540, FT + 165), (500, 250, FT + 60), 80.0)
    GAME = '/Game'  # the block every map shares, and the walls and doors of the code
    gather_blocks()
    log('level assembled: %d actors, %d shots' % (report['actors'], len(report['shots'])))

    if not les.save_map(world, MAP_PATH):
        raise RuntimeError('save_map failed for ' + MAP_PATH)
    les.save_dirty_packages(True, True)
    log('saved ' + MAP_PATH)
    report['ok'] = True


def run(work):
    """Does the work and always writes the report."""
    try:
        work()
    except Exception:
        report['error'] = traceback.format_exc()
        unreal.log_error('[BF] FAILED\n' + report['error'])
    finally:
        if REPORT:
            with open(REPORT, 'w', encoding='utf-8') as f:
                json.dump(report, f, indent=2)


if __name__ != 'build_test_range':  # imported as a library it only lends its functions
    run(main)
