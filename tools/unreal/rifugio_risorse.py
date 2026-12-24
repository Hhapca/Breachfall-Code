"""What the refuge is made of: textures, materials, the models of Blender and of Poly Haven, all under /Game/Rifugio.

Used by build_rifugio.py. A file already imported and not changed since is not imported again (the list is in
assets_src/rifugio/_importati.json), so building the level again takes a minute.
"""
import json
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'rifugio')]
import build_test_range as R  # noqa: E402  (the functions of the villa)

GAME = R.GAME = '/Game/Rifugio'
MODELS = os.path.join(R.ROOT, 'assets_src', 'rifugio')
BOOK = os.path.join(MODELS, '_importati.json')
EAL, MEL, AT = R.EAL, R.MEL, R.AT
log, warn = R.log, R.warn


class Reuse:
    """The asset tools, but an asset that is already there is used again (a material is emptied first): who uses it keeps it."""

    def create_asset(self, name, folder, cls, factory):
        path = folder + '/' + name
        if EAL.does_asset_exist(path):
            asset = unreal.load_asset(path)
            if isinstance(asset, unreal.Material):
                MEL.delete_all_material_expressions(asset)
            return asset
        return AT.create_asset(name, folder, cls, factory)

    def __getattr__(self, name):
        return getattr(AT, name)


R.AT = Reuse()

# ---- the walls: a face turned by any angle takes the picture straight along itself ------------------------------------
for key in ('HLSL_COLOR', 'HLSL_ARM', 'HLSL_NORMAL'):
    code = getattr(R, key)
    a, b = 'float2 uvX = float2(-s.x * p.y, -p.z);', 'float3 dX = float3(0.0, -s.x, 0.0) * tX.x'
    assert a in code
    code = code.replace(a, 'float2 h = float2(n.y, -n.x) / max(length(n.xy), 1e-4);\nw.x += w.y;\nw.y = 0.0;\nfloat2 uvX = float2(dot(p.xy, h), -p.z);')
    code = code.replace(b, 'float3 dX = float3(h, 0.0) * tX.x')
    setattr(R, key, code)

# picture -> sound and marks, broken repetition, large stains, dirt in the corners
R.TEXTURES = {
    'rustic_stone_wall': ('Brick', 0.0, 0.16, 0.5), 'stacked_stone_wall': ('Brick', 0.0, 0.14, 0.5), 'dark_wooden_planks': ('Wood', 0.0, 0.10, 0.4),
    'weathered_brown_planks': ('Wood', 0.0, 0.12, 0.4), 'dark_paneled_wood': ('Wood', 0.0, 0.06, 0.4), 'herringbone_parquet': ('Wood', 0.0, 0.08, 0.5),
    'slate_floor': ('Tile', 0.0, 0.10, 0.5), 'rough_wood': ('Wood', 0.0, 0.14, 0.4), 'old_wood_floor': ('Wood', 0.0, 0.10, 0.5),
    'hangar_concrete_floor': ('Concrete', 0.0, 0.12, 0.5), 'dirty_carpet': ('Grass', 1.0, 0.10, 0.3), 'roof_slates_02': ('Wood', 0.0, 0.14, 0.0),
    'rock_face_03': ('Concrete', 1.0, 0.20, 0.3), 'snow_02': ('Gravel', 1.0, 0.05, 0.0), 'snow_field_aerial': ('Gravel', 1.0, 0.05, 0.0),
    'white_plaster_02': ('Plaster', 1.0, 0.05, 0.4), 'painted_plaster_wall': ('Plaster', 1.0, 0.06, 0.5), 'beige_wall_001': ('Plaster', 1.0, 0.06, 0.5),
    'floor_tiles_06': ('Tile', 0.0, 0.06, 0.6), 'concrete_floor_worn_001': ('Concrete', 1.0, 0.14, 0.5), 'red_brick': ('Brick', 0.0, 0.14, 0.6),
    'metal_plate': ('Metal', 0.0, 0.08, 0.4), 'bark_brown_02': ('Wood', 0.0, 0.14, 0.0), 'ash_veneer': ('Wood', 0.0, 0.06, 0.3), 'white_rough_plaster': ('Plaster', 1.0, 0.05, 0.4),
    'brown_leather': ('Wood', 0.0, 0.06, 0.3),
}
TEX, PM, MASTER, M = {}, {}, {}, {}


def picture(asset_id, kind):
    path = '%s/Textures/%s/T_%s_%s' % (GAME, R.pascal(asset_id), R.pascal(asset_id), kind)
    return unreal.load_asset(path) if EAL.does_asset_exist(path) else R.import_texture(asset_id, kind)


def own_picture(name, kind):
    """One of assets_src/rifugio/immagini. kind: D colour, N slopes, ARM, X colour with a cut-out, S slopes with the snow in the blue."""
    src, folder = os.path.join(MODELS, 'immagini', name + '.png'), GAME + '/Textures/Nostre'
    path = '%s/T_%s' % (folder, name)
    book, now = load_book(), stamp(os.path.join(MODELS, 'immagini', name + '.png')) + [2]
    if EAL.does_asset_exist(path) and book.get('_' + name) == now:
        return unreal.load_asset(path)
    task = unreal.AssetImportTask()
    for key, value in (('filename', src), ('destination_path', folder), ('destination_name', 'T_' + name), ('automated', True), ('replace_existing', True), ('save', False)):
        task.set_editor_property(key, value)
    AT.import_asset_tasks([task])
    tex = unreal.load_asset(path)
    C = unreal.TextureCompressionSettings
    tex.set_editor_property('srgb', kind in 'DX')
    tex.set_editor_property('compression_settings', {'D': C.TC_DEFAULT, 'N': C.TC_NORMALMAP, 'ARM': C.TC_MASKS, 'X': C.TC_BC7, 'S': C.TC_BC7}[kind])
    tex.set_editor_property('flip_green_channel', kind == 'N')           # drawn with the green upwards
    tex.set_editor_property('virtual_texture_streaming', False)
    if kind == 'X':
        # far away the needles stay as thick as near
        for key, value in (('do_scale_mips_for_alpha_coverage', True), ('alpha_coverage_thresholds', unreal.Vector4(0.0, 0.0, 0.0, 0.4))):
            try:
                tex.set_editor_property(key, value)
            except Exception as e:
                warn('%s: %s' % (key, e))
    EAL.save_loaded_asset(tex)
    book['_' + name] = now
    save_book(book)
    return tex


def tile_of(asset_id):
    d = R.dims_mm(asset_id)
    return d[0] / 10.0 if d else 200.0


def custom(mat, code, inputs, output=unreal.CustomMaterialOutputType.CMOT_FLOAT3, name='BF'):
    """A piece of shader; inputs: name -> node, or (node, its output)."""
    node = R.custom_node(mat, -500, 0, code, name, list(inputs), output)
    for key, src in inputs.items():
        src, out = src if isinstance(src, tuple) else (src, '')
        R.connect(src, node, key, out)
    return node


def sample(mat, name, tex, uv, kind):
    e = R.expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0)
    e.set_editor_property('parameter_name', name)
    e.set_editor_property('texture', tex)
    e.set_editor_property('sampler_type', {'D': unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 'N': unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
                                           'ARM': unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}[kind])
    if uv:
        R.connect(uv, e, 'UVs')
    return e


NOISE = r'''
struct BFN
{
    float H(float3 p) { p = frac(p * float3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return frac((p.x + p.y) * p.z); }
    float N(float3 p)
    {
        float3 i = floor(p); float3 f = frac(p); float3 u = f * f * (3.0 - 2.0 * f);
        float a = lerp(lerp(H(i), H(i + float3(1, 0, 0)), u.x), lerp(H(i + float3(0, 1, 0)), H(i + float3(1, 1, 0)), u.x), u.y);
        float b = lerp(lerp(H(i + float3(0, 0, 1)), H(i + float3(1, 0, 1)), u.x), lerp(H(i + float3(0, 1, 1)), H(i + float3(1, 1, 1)), u.x), u.y);
        return lerp(a, b, u.z);
    }
};
BFN bn;
'''


WEAR = r'''
float edge = 1.0 - VC.g;                         // 1 where two faces meet
float open = VC.r;                               // 0 in the hollows
float piece = VC.b > 0.985 ? 0.5 : VC.b;         // a number for each board, stone, bar
float3 wm = Mask.rgb;                            // smears, scratches, flakes
float worn = saturate((edge * 0.62 + wm.b * 0.75 - lerp(1.30, 0.52, Wear)) * 7.0) * step(0.001, Wear);
float up = saturate(VN.z * 2.0 - 0.9);
float grime = saturate((1.0 - open) * 1.5 - 0.12) * Grime;
float dust = up * Dust * saturate(0.35 + wm.r * 0.9) * open;
'''


def wear_inputs(mat, uv, wear, dust, grime):
    """What the painted and the raw surfaces share: the colours of the corners, the mask of the wear and how much of each."""
    s = lambda name, value: R.scalar_param(mat, name, value, -1500, 0)
    tile = custom(mat, 'return UV * 100.0 / max(Tile, 1.0);', {'UV': uv, 'Tile': s('WearTile', 140.0)}, unreal.CustomMaterialOutputType.CMOT_FLOAT2, 'metres to wear')
    mask = R.expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -900, 0)
    mask.set_editor_property('parameter_name', 'WearMap')
    mask.set_editor_property('texture', TEX['usura'])
    mask.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    R.connect(tile, mask, 'UVs')
    return {'VC': (R.expr(mat, unreal.MaterialExpressionVertexColor, -1500, 0), ''), 'Mask': (mask, 'RGB'), 'VN': R.expr(mat, unreal.MaterialExpressionVertexNormalWS, -1500, 0),
            'Wear': s('Wear', wear), 'Dust': s('Dust', dust), 'Grime': s('Grime', grime)}


def model_master():
    """For the models of Blender: their picture coordinates are metres, along the grain. Edges are worn, hollows dark, tops dusty;
    each board has a tone of its own. Snow on what looks up, if asked."""
    mat = R.AT.create_asset('M_BF_Model', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    s = lambda name, value: R.scalar_param(mat, name, value, -1500, 0)
    uv0 = R.expr(mat, unreal.MaterialExpressionTextureCoordinate, -1500, 0)
    swap = s('Swap', 0.0)
    uv = custom(mat, 'return (Swap > 0.5 ? UV.yx : UV.xy) * 100.0 / max(Tile, 1.0);', {'UV': uv0, 'Swap': swap, 'Tile': s('TileSize', 200.0)},
                unreal.CustomMaterialOutputType.CMOT_FLOAT2, 'metres to picture')
    wp = R.expr(mat, unreal.MaterialExpressionWorldPosition, -1500, 0)
    w = wear_inputs(mat, uv0, 0.45, 0.25, 0.75)
    vn = w['VN']
    fine = custom(mat, 'return UV * Relief;', {'UV': uv, 'Relief': s('Relief', 1.0)}, unreal.CustomMaterialOutputType.CMOT_FLOAT2, 'weave under a print')
    d, n, arm = (sample(mat, key, TEX['rough_wood'][k], uv if k == 'D' else fine, k) for key, k in (('BaseColorMap', 'D'), ('NormalMap', 'N'), ('ARMMap', 'ARM')))
    snow = custom(mat, NOISE + 'float e = bn.N(WP / 34.0) * 0.6 + bn.N(WP / 9.0) * 0.4;\nreturn saturate((VN.z - lerp(1.05, 0.25, Amount) + (e - 0.5) * 0.7) * 5.0) * step(0.001, Amount);',
                  {'WP': wp, 'VN': vn, 'Amount': s('Snow', 0.0)}, unreal.CustomMaterialOutputType.CMOT_FLOAT1, 'snow on top')
    base = custom(mat, NOISE + WEAR + '''
float m = bn.N(WP / 210.0) * 0.6 + bn.N(WP / 47.0) * 0.4;
float3 c = lerp(dot(D, float3(0.3, 0.59, 0.11)).xxx, D, Keep) * Tint * lerp(1.0 - Macro, 1.0 + Macro * 0.6, m);
float k = (piece - 0.5) * 2.0;
c *= 1.0 + k * Vary;                                                                    // lighter, darker
c *= lerp(float3(1, 1, 1), float3(1.06, 0.99, 0.90), frac(piece * 7.3) * 2.0 - 1.0 > 0 ? Vary * 2.0 : 0.0);   // warmer
c *= lerp(1.0, 0.80 + 0.35 * wm.r, 0.6);
c = lerp(c, c * EdgeTone + 0.012, worn * 0.8);
c *= 1.0 - grime * 0.72;
c = lerp(c, float3(0.24, 0.225, 0.20), dust * 0.55);
return lerp(c, float3(0.80, 0.84, 0.90), Snow);''',
                  dict(w, WP=wp, D=(d, 'RGB'), Tint=R.vector_param(mat, 'Tint', (1, 1, 1), -1500, 0), Macro=s('MacroAmount', 0.12), Keep=s('Saturation', 1.0), Snow=snow,
                       Vary=s('Vary', 0.16), EdgeTone=s('EdgeTone', 1.55)))
    R.to_property(base, unreal.MaterialProperty.MP_BASE_COLOR)
    R.to_property(custom(mat, 'float3 t = Swap > 0.5 ? N.yxz : N;\nreturn normalize(float3(t.xy * Strength * (1.0 - Snow * 0.8), t.z));',
                         {'N': (n, 'RGB'), 'Swap': swap, 'Strength': s('NormalStrength', 1.0), 'Snow': snow}), unreal.MaterialProperty.MP_NORMAL)
    R.to_property(custom(mat, WEAR + '''
float r = A.g * Scale + (wm.r - 0.5) * Smear - wm.g * 0.10 + grime * 0.18 - edge * 0.06;
r = lerp(r, 0.92, dust * 0.8);
return lerp(clamp(r, 0.06, 1.0), 0.75, Snow);''', dict(w, A=(arm, 'RGB'), Scale=s('RoughnessScale', 1.0), Smear=s('Smear', 0.22), Snow=snow),
                         unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_ROUGHNESS)
    R.to_property(custom(mat, 'return A.r * lerp(1.0, VC.r, 0.85);', {'A': (arm, 'RGB'), 'VC': w['VC']}, unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    R.to_property(custom(mat, 'return saturate(A.b * Metal) * (1.0 - Snow);', {'A': (arm, 'RGB'), 'Metal': s('Metal', 0.0), 'Snow': snow}, unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_METALLIC)
    return R.finish_material(mat)


def paint_master():
    """Lacquer, metal, leather, plastic: a colour over what is below, which comes out on the edges and where it has flaked off."""
    mat = R.AT.create_asset('M_BF_Vernice', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    s = lambda name, value: R.scalar_param(mat, name, value, -1500, 0)
    uv0 = R.expr(mat, unreal.MaterialExpressionTextureCoordinate, -1500, 0)
    w = wear_inputs(mat, uv0, 0.35, 0.3, 0.8)
    R.to_property(custom(mat, WEAR + '''
float3 c = Color * (1.0 + (piece - 0.5) * 2.0 * Vary);
c *= lerp(1.0, 0.72 + 0.50 * wm.r, Mottle);
float ring = saturate((edge * 0.62 + wm.b * 0.75 - lerp(1.30, 0.52, Wear)) * 7.0 + 0.8) * step(0.001, Wear) * (1.0 - worn);
c = lerp(c, c * 0.62, ring * 0.35);              // the dark rim around what came off
c = lerp(c, Under * (0.75 + 0.5 * wm.r), worn);
c = lerp(c, c * 1.35 + 0.01, wm.g * 0.35);
c *= 1.0 - grime * 0.75;
return lerp(c, float3(0.22, 0.205, 0.185), dust * 0.6);''', dict(w, Color=R.vector_param(mat, 'Color', (0.8, 0.8, 0.8), -1500, 0), Under=R.vector_param(mat, 'Under', (0.2, 0.15, 0.1), -1500, 0), Vary=s('Vary', 0.08), Mottle=s('Mottle', 0.55))),
                  unreal.MaterialProperty.MP_BASE_COLOR)
    R.to_property(custom(mat, WEAR + '''
float r = Rough + (wm.r - 0.5) * Smear + wm.g * 0.10 + grime * 0.25;
r = lerp(r, UnderRough, worn);
return clamp(lerp(r, 0.92, dust * 0.85), 0.05, 1.0);''', dict(w, Rough=s('Roughness', 0.5), Smear=s('Smear', 0.28), UnderRough=s('UnderRoughness', 0.6)), unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_ROUGHNESS)
    R.to_property(custom(mat, WEAR + 'return lerp(Metal, UnderMetal, worn) * (1.0 - dust * 0.8);', dict(w, Metal=s('Metallic', 0.0), UnderMetal=s('UnderMetallic', 0.0)),
                         unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_METALLIC)
    R.to_property(custom(mat, 'return lerp(1.0, VC.r, 0.85);', {'VC': w['VC']}, unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    return R.finish_material(mat)


# the walls, floors and ceilings: what years do to them, on top of the picture. FLOOR: height over the floor of the storey
AGE = r'''
float3 an = normalize(VN);
float wall = saturate(1.6 - abs(an.z) * 2.6);
float3 q = WP / 160.0;
float3 aw = pow(abs(an), 6.0); aw /= (aw.x + aw.y + aw.z);
float2 al = abs(an.z) > 0.6 ? q.xy : float2(dot(q.xy, float2(an.y, -an.x)), -q.z);
float3 am = AgeMap.SampleGrad(AgeMapSampler, al, ddx(al), ddy(al)).rgb;
float2 al2 = al * 0.31 + 0.37;
float3 am2 = AgeMap.SampleGrad(AgeMapSampler, al2, ddx(al2), ddy(al2)).rgb;
float high = frac((WP.z + 340.4) / 340.0) * 340.0;
float splash = wall * saturate(1.0 - (high - 1.0) / (14.0 + 46.0 * am2.r)) * FloorDirt;            // mops, boots, chairs
float corner = saturate(G);
float drip = wall * saturate((AgeMap.SampleGrad(AgeMapSampler, float2(al.x * 1.9, al.y * 0.07), ddx(al.x) * float2(1.9, 0), ddy(al.x) * float2(1.9, 0)).r - 0.60) * 2.6) * Leak * saturate(am2.r * 3.2 - 1.45) * saturate(am.r * 1.7 - 0.25);
float chip = saturate((am.b * 0.65 + am2.b * 0.45 + splash * 0.12 - lerp(1.02, 0.52, Chips)) * 22.0) * step(0.001, Chips);
'''


# the lower part of a wall; with Grid, square tiles of so many cm: joint, round edge, no two of the same white
GRID = r'''
float below = step(high, PanelTop) * step(0.5, wall); chip *= 1.0 - below; drip *= 1.0 - below;
float2 gq = float2(dot(WP.xy, float2(an.y, -an.x)), high) / max(Grid, 1.0);
float2 gf = frac(gq) - 0.5;
float2 gd = abs(gf);
float gw = min(length(ddx(WP)) + length(ddy(WP)), 6.0) / max(Grid, 1.0);
float tiled = step(1.0, Grid) * below;
float joint = smoothstep(0.482 - gw, 0.492, max(gd.x, gd.y)) * tiled * saturate(1.3 - gw * 4.0) * saturate(0.018 / max(gw, 0.018));
float2 round = sign(gf) * smoothstep(0.43, 0.485, gd) * tiled * saturate(1.0 - gw * 6.0);
float one = frac(sin(dot(floor(gq), float2(12.9898, 78.233))) * 43758.5453);
'''


def surface_master(panel=False):
    """panel: up to PanelTop over each floor another picture (boards, tiles, a coat of paint) takes the place of the plaster.
    Walls, floors and ceilings: the picture seen through the world, then dirt over the floor, drips, flakes, worn lanes."""
    mat = R.AT.create_asset('M_BF_Muro_Zoccolo' if panel else 'M_BF_Muro', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('tangent_space_normal', False)
    s = lambda name, value: R.scalar_param(mat, name, value, -1500, 0)
    wp, vn = R.expr(mat, unreal.MaterialExpressionWorldPosition, -1500, 0), R.expr(mat, unreal.MaterialExpressionVertexNormalWS, -1500, 0)

    def tex(name, t, kind):
        e = R.expr(mat, unreal.MaterialExpressionTextureObjectParameter, -1500, 0)
        e.set_editor_property('parameter_name', name)
        e.set_editor_property('texture', t)
        e.set_editor_property('sampler_type', {'D': unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 'N': unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 'ARM': unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}[kind])
        return e

    probe = custom(mat, 'return WP + VN * 20.0;', {'WP': wp, 'VN': vn})
    near = R.expr(mat, unreal.MaterialExpressionDistanceToNearestSurface, -900, -300)
    R.connect(probe, near, '')
    grime = custom(mat, 'float g = saturate(1.0 - D / 17.0);\nreturn g * g * Amount;', {'D': near, 'Amount': s('GrimeAmount', 0.5)}, unreal.CustomMaterialOutputType.CMOT_FLOAT1, 'dirt in the corners')
    world = {'WP': wp, 'VN': vn, 'Tile': s('TileSize', 200.0), 'AntiTile': s('AntiTile', 0.0)}
    age = {'WP': wp, 'VN': vn, 'G': grime, 'AgeMap': tex('WearMap', TEX['usura'], 'ARM'), 'FloorDirt': s('FloorDirt', 0.5), 'Leak': s('Leak', 0.0), 'Chips': s('Chips', 0.0)}
    zero = R.constant(mat, 0.0, 0, 0)
    arm = custom(mat, R.HLSL_ARM, dict(world, Tex=tex('ARMMap', TEX['rustic_stone_wall']['ARM'], 'ARM'), G=zero))
    colour = custom(mat, R.HLSL_COLOR, dict(world, Tex=tex('BaseColorMap', TEX['rustic_stone_wall']['D'], 'D'), Macro=s('MacroAmount', 0.1), G=zero))
    low = {}
    LOW = ''
    if panel:
        lower = {'WP': wp, 'VN': vn, 'Tile': s('PanelTile', 150.0), 'AntiTile': zero}
        wood = custom(mat, R.HLSL_COLOR, dict(lower, Tex=tex('PanelMap', TEX['rustic_stone_wall']['D'], 'D'), Macro=s('PanelMacro', 0.12), G=zero))
        warm = custom(mat, R.HLSL_ARM, dict(lower, Tex=tex('PanelARM', TEX['rustic_stone_wall']['ARM'], 'ARM'), G=zero))
        slope = custom(mat, R.HLSL_NORMAL, dict(lower, Tex=tex('PanelNormal', TEX['rustic_stone_wall']['N'], 'N'), Strength=s('PanelBump', 1.0)))
        low = {'PanelTop': s('PanelTop', 98.0), 'Grid': s('PanelGrid', 0.0)}
        LOW = GRID
        arm = custom(mat, AGE + LOW + 'float3 b = float3(B.r, B.g * PanelRough, B.b); b = lerp(b, float3(0.9, 0.16 + 0.10 * one + 0.14 * am.r, 0.0), tiled); b = lerp(b, float3(0.55, 0.92, 0.0), joint);\nreturn lerp(A, b, below);', dict(age, **low, A=arm, B=warm, PanelRough=s('PanelRough', 1.0)))
        colour = custom(mat, AGE + LOW + 'C = lerp(C, Pic.SampleLevel(PicSampler, float2(0.5, 0.5), 14).rgb, Even); B = lerp(B, PicB.SampleLevel(PicBSampler, float2(0.5, 0.5), 14).rgb, PanelEven);\nreturn lerp(lerp(dot(C, float3(0.3, 0.59, 0.11)).xxx, C, Keep) * Tint, lerp(dot(B, float3(0.3, 0.59, 0.11)).xxx, B, PanelKeep) * PanelTint * lerp(1.0, 0.86 + 0.16 * one, tiled) * (1.0 - 0.36 * joint), below);',
                        dict(age, **low, Pic=tex('BaseColorMap', TEX['rustic_stone_wall']['D'], 'D'), PicB=tex('PanelMap', TEX['rustic_stone_wall']['D'], 'D'), Even=s('Even', 0.0), PanelEven=s('PanelEven', 0.0), C=colour, B=wood, Keep=s('Saturation', 1.0), Tint=R.vector_param(mat, 'Tint', (1, 1, 1), -1500, 0), PanelKeep=s('PanelKeep', 1.0),
                             PanelTint=R.vector_param(mat, 'PanelTint', (1, 1, 1), -1500, 0)))
    first = 'float3 c = C;\n' if panel else 'C = lerp(C, Pic.SampleLevel(PicSampler, float2(0.5, 0.5), 14).rgb, Even);\nfloat3 c = lerp(dot(C, float3(0.3, 0.59, 0.11)).xxx, C, Keep) * Tint;\n'
    own = {} if panel else {'Pic': tex('BaseColorMap', TEX['rustic_stone_wall']['D'], 'D'), 'Even': s('Even', 0.0), 'Tint': R.vector_param(mat, 'Tint', (1, 1, 1), -1500, 0), 'Keep': s('Saturation', 1.0)}
    base = custom(mat, AGE + LOW + first + '''
c *= lerp(1.0, saturate(A.r * 1.25), 0.65);                       // joints and hollows of the picture
c *= lerp(1.0, 0.80 + 0.36 * am2.r, Mottle);
c = lerp(c, c * 0.62 * float3(1.0, 0.94, 0.84), saturate(am.r * 1.5 - 0.72) * Stain);
c = lerp(c, Below * (0.7 + 0.5 * am.r), chip);
c *= 1.0 - drip * 0.42;
c = lerp(c, c * float3(0.40, 0.36, 0.31), splash * (0.35 + 0.6 * am.r));
c *= 1.0 - corner * 0.62;
return c;''', dict(age, **low, **own, C=colour, A=arm, Below=R.vector_param(mat, 'Below', (0.30, 0.28, 0.25), -1500, 0), Stain=s('Stain', 0.35), Mottle=s('Mottle', 0.75)))
    R.to_property(base, unreal.MaterialProperty.MP_BASE_COLOR)
    normal = custom(mat, R.HLSL_NORMAL, dict(world, Tex=tex('NormalMap', TEX['rustic_stone_wall']['N'], 'N'), Strength=s('NormalStrength', 1.0)))
    if panel:
        normal = custom(mat, AGE + LOW + 'float3 b = lerp(B, normalize(VN), tiled * 0.85);\nb = normalize(b + (float3(an.y, -an.x, 0) * round.x + float3(0, 0, 1) * round.y) * 0.45 + (one - 0.5) * 0.02 * tiled);\nreturn lerp(N, b, below);', dict(age, **low, N=normal, B=slope))
    R.to_property(custom(mat, AGE + '''
float2 e = float2(0.004, 0.0);
float2 gx = ddx(al), gy = ddy(al);
float h0 = am.b, h1 = AgeMap.SampleGrad(AgeMapSampler, al + e.xy, gx, gy).b, h2 = AgeMap.SampleGrad(AgeMapSampler, al + e.yx, gx, gy).b;
float3 tu = abs(an.z) > 0.6 ? float3(1, 0, 0) : float3(an.y, -an.x, 0);
float3 tv = abs(an.z) > 0.6 ? float3(0, 1, 0) : float3(0, 0, -1);
float3 r = N - (tu * (h1 - h0) + tv * (h2 - h0)) * Uneven * 2.2;     // no wall is as flat as a board
return normalize(r);''', dict(age, N=normal, Uneven=s('Uneven', 0.25))), unreal.MaterialProperty.MP_NORMAL)
    R.to_property(custom(mat, AGE + '''
float r = A.g * Scale + (am.r - 0.5) * Smear + (am2.r - 0.5) * Smear * 0.8 + am.g * 0.12;
r = lerp(r, 0.95, saturate(chip + splash * 0.5 + corner * 0.5));
return clamp(r - drip * 0.18, 0.06, 1.0);''', dict(age, A=arm, Scale=s('RoughnessScale', 1.0), Smear=s('Smear', 0.25)), unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_ROUGHNESS)
    R.to_property(custom(mat, 'return A.r * (1.0 - saturate(G) * 0.4);', {'A': arm, 'G': grime}, unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    R.to_property(custom(mat, 'return A.b;', {'A': arm}, unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_METALLIC)
    return R.finish_material(mat)


GROUND = r'''
float3 n = normalize(VN);
float2 uv = WP.xy / Tile;
float soft = bn.N(WP / 900.0) * 0.6 + bn.N(WP / 160.0) * 0.4;
float steep = 1.0 - n.z;
float3 w = pow(abs(n), 4.0); w /= (w.x + w.y + w.z);
float2 rx = WP.yz * float2(1, -1) / RockTile; float2 ry = WP.xz * float2(1, -1) / RockTile; float2 rz = WP.xy / RockTile;
float rock = saturate((steep - Edge + (bn.N(WP / (RockTile * 0.45)) - 0.5) * 0.30 + (bn.N(WP / (RockTile * 0.12)) - 0.5) * 0.16) * 7.0);
'''


def ground_master():
    """The snow of the hill and of the mountains: rock comes out where it is steep."""
    mat = R.AT.create_asset('M_BF_Neve', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('tangent_space_normal', False)
    s = lambda name, value: R.scalar_param(mat, name, value, -1500, 0)
    wp = R.expr(mat, unreal.MaterialExpressionWorldPosition, -1500, 0)
    vn = R.expr(mat, unreal.MaterialExpressionVertexNormalWS, -1500, 0)

    def tex(name, t, kind):
        e = R.expr(mat, unreal.MaterialExpressionTextureObjectParameter, -1500, 0)
        e.set_editor_property('parameter_name', name)
        e.set_editor_property('texture', t)
        e.set_editor_property('sampler_type', {'D': unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, 'N': unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL}[kind])
        return e

    common = {'WP': wp, 'VN': vn, 'Tile': s('TileSize', 200.0), 'RockTile': s('RockTile', 330.0), 'Edge': s('RockFrom', 0.32)}
    # no comma-less trick: the three pictures of a surface are read with the gradients of the pixel, so far away they stay calm
    base = custom(mat, NOISE + GROUND + '''
float3 a = Snow.Sample(SnowSampler, uv).rgb;
float3 b = Snow.Sample(SnowSampler, uv * 0.137 + 0.31).rgb;
float3 snow = (a * 0.55 + b * 0.45) * lerp(0.93, 1.05, soft) * SnowTint;
snow = min(snow, 0.90);
float3 r = Rock.Sample(RockSampler, rx).rgb * w.x + Rock.Sample(RockSampler, ry).rgb * w.y + Rock.Sample(RockSampler, rz).rgb * w.z;
r = lerp(dot(r, float3(0.3, 0.59, 0.11)).xxx, r, 0.25) * RockTint * lerp(0.7, 1.15, soft);
return lerp(snow, r, rock);''', dict(common, Snow=tex('SnowMap', TEX['snow_02']['D'], 'D'), Rock=tex('RockMap', TEX['rock_face_03']['D'], 'D'),
                                     SnowTint=R.vector_param(mat, 'SnowTint', (1.90, 1.95, 2.02), -1500, 0), RockTint=R.vector_param(mat, 'RockTint', (0.62, 0.62, 0.66), -1500, 0)))
    R.to_property(base, unreal.MaterialProperty.MP_BASE_COLOR)
    normal = custom(mat, NOISE + GROUND + '''
float2 t = (Snow.Sample(SnowSampler, uv).rg * 2.0 - 1.0) * 0.8 + (Snow.Sample(SnowSampler, uv * 0.137 + 0.31).rg * 2.0 - 1.0) * 0.7;
float3 s = normalize(n + float3(t.x, t.y, 0.0) * Strength);
float2 qx = Rock.Sample(RockSampler, rx).rg * 2.0 - 1.0; float2 qy = Rock.Sample(RockSampler, ry).rg * 2.0 - 1.0; float2 qz = Rock.Sample(RockSampler, rz).rg * 2.0 - 1.0;
float3 r = normalize(n + (float3(0, qx.x, -qx.y) * w.x + float3(qy.x, 0, -qy.y) * w.y + float3(qz.x, qz.y, 0) * w.z) * 1.3);
return normalize(lerp(s, r, rock));''', dict(common, Snow=tex('SnowNormal', TEX['snow_02']['N'], 'N'), Rock=tex('RockNormal', TEX['rock_face_03']['N'], 'N'), Strength=s('NormalStrength', 1.0)))
    R.to_property(normal, unreal.MaterialProperty.MP_NORMAL)
    R.to_property(custom(mat, NOISE + GROUND + 'return lerp(lerp(0.62, 0.82, soft), 0.85, rock);', common, unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_ROUGHNESS)
    R.to_property(R.constant(mat, 0.35, 0, 0), unreal.MaterialProperty.MP_SPECULAR)
    return R.finish_material(mat)


def ice_master(pm):
    mat = R.AT.create_asset('M_BF_Ghiaccio', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property('phys_material', pm)
    R.to_property(R.constant3(mat, (0.62, 0.78, 0.90), 0, 0), unreal.MaterialProperty.MP_BASE_COLOR)
    R.to_property(R.constant(mat, 0.08, 0, 0), unreal.MaterialProperty.MP_ROUGHNESS)
    f = R.expr(mat, unreal.MaterialExpressionFresnel, 0, 0)
    f.set_editor_property('exponent', 2.0)
    f.set_editor_property('base_reflect_fraction', 0.05)
    o = R.expr(mat, unreal.MaterialExpressionLinearInterpolate, 0, 0)
    R.connect(R.constant(mat, 0.42, 0, 0), o, 'A')
    R.connect(R.constant(mat, 0.92, 0, 0), o, 'B')
    R.connect(f, o, 'Alpha')
    R.to_property(o, unreal.MaterialProperty.MP_OPACITY)
    return R.finish_material(mat)


def foliage_master():
    """Branches of fir, cut out of their picture: light passes through the needles, the snow is there only for who sees them from above."""
    mat = R.AT.create_asset('M_BF_Abete', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property('opacity_mask_clip_value', 0.4)
    mat.set_editor_property('shading_model', getattr(unreal.MaterialShadingModel, 'MSM_TWO_SIDED_FOLIAGE', None) or getattr(unreal.MaterialShadingModel, 'MSM_TWOSIDED_FOLIAGE'))
    wp = R.expr(mat, unreal.MaterialExpressionWorldPosition, -1500, 0)
    side = R.expr(mat, unreal.MaterialExpressionTwoSidedSign, -1500, 0)
    one = R.expr(mat, unreal.MaterialExpressionPerInstanceRandom, -1500, 0)
    d = sample(mat, 'BaseColorMap', own_picture('abete_colore', 'X'), None, 'D')
    n = sample(mat, 'ReliefMap', own_picture('abete_rilievo', 'S'), None, 'D')
    n.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    snow = custom(mat, NOISE + 'float e = bn.N(WP / 70.0) * 0.6 + bn.N(WP / 17.0) * 0.4;\nreturn step(0.0, Side) * smoothstep(0.34, 0.52, S.b * lerp(0.75, 1.15, One) + (e - 0.5) * 0.55 * step(0.02, S.b));',
                  {'WP': wp, 'Side': side, 'S': (n, 'RGB'), 'One': one}, unreal.CustomMaterialOutputType.CMOT_FLOAT1, 'snow on the branches')
    needles = custom(mat, NOISE + 'float m = bn.N(WP / 260.0);\nfloat3 c = lerp(dot(D, float3(0.3, 0.59, 0.11)).xxx, D, 0.72) * lerp(float3(1.05, 1.0, 0.92), float3(0.86, 1.0, 1.06), One) * lerp(0.85, 1.25, m);\nreturn c;',
                     {'WP': wp, 'D': (d, 'RGB'), 'One': one})
    base = custom(mat, 'return lerp(C, float3(0.80, 0.84, 0.90), K);', {'C': needles, 'K': snow})
    R.to_property(base, unreal.MaterialProperty.MP_BASE_COLOR)
    R.to_property(custom(mat, 'return max(A, K);', {'A': (d, 'A'), 'K': snow}, unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_OPACITY_MASK)
    R.to_property(custom(mat, 'float2 t = (S.rg * 2.0 - 1.0) * float2(1.0, -1.0) * (1.0 - 0.85 * K);\nreturn normalize(float3(t * 0.8, 1.0));', {'S': (n, 'RGB'), 'K': snow}), unreal.MaterialProperty.MP_NORMAL)
    R.to_property(custom(mat, 'return lerp(C * float3(0.55, 0.70, 0.34), float3(0.22, 0.26, 0.32), K);', {'C': needles, 'K': snow}), unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    R.to_property(custom(mat, 'return lerp(0.62, 0.80, K);', {'K': snow}, unreal.CustomMaterialOutputType.CMOT_FLOAT1), unreal.MaterialProperty.MP_ROUGHNESS)
    R.to_property(R.constant(mat, 0.25, 0, 0), unreal.MaterialProperty.MP_SPECULAR)
    return R.finish_material(mat)


def flame_material():
    """Tongues of fire: light added to what is behind, brighter where one looks into them, never still."""
    mat = R.AT.create_asset('M_BF_Fiamma', GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('two_sided', False)
    wp = R.expr(mat, unreal.MaterialExpressionWorldPosition, -1500, 0)
    vn = R.expr(mat, unreal.MaterialExpressionVertexNormalWS, -1500, 0)
    eye = R.expr(mat, unreal.MaterialExpressionCameraVectorWS, -1500, 0)
    now = R.expr(mat, unreal.MaterialExpressionTime, -1500, 0)
    fire = custom(mat, NOISE + 'float f = pow(saturate(dot(normalize(Eye), normalize(VN))), 1.6);\nfloat h = saturate((WP.z - 44.0) / 44.0);\n'
                  'float n = bn.N(float3(WP.xy / 7.0, WP.z / 12.0 - T * 3.2)) * 0.65 + bn.N(float3(WP.xy / 3.0, WP.z / 5.0 - T * 6.0)) * 0.35;\n'
                  'float3 c = lerp(float3(1.0, 0.50, 0.14), float3(1.0, 0.16, 0.02), h);\nreturn c * f * lerp(1.0, 0.35, h) * saturate(n * 2.4 - 0.45) * 2600.0;',
                  {'WP': wp, 'VN': vn, 'Eye': eye, 'T': now})
    R.to_property(fire, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    R.to_property(custom(mat, 'float h = saturate((WP.z - 46.0) / 44.0);\nreturn float3(sin(T * 7.0 + WP.y * 0.3 + WP.z * 0.09), cos(T * 5.7 + WP.x * 0.3 + WP.z * 0.12), 0.8 * sin(T * 9.0 + WP.y)) * h * h * 5.0;',
                         {'WP': wp, 'T': now}), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    return R.finish_material(mat)


def screen_material(name='M_BF_Schermo', asset='schermi'):
    """A screen that is on: our picture (rifugio_grafica.py) shines, under a dark pane of glass."""
    mat = R.AT.create_asset(name, GAME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    shown = sample(mat, 'Picture', TEX[asset]['D'], None, 'D')
    glow = custom(mat, 'return P * Luminance;', {'P': (shown, 'RGB'), 'Luminance': R.scalar_param(mat, 'Luminance', 260.0, -1500, 0)})
    R.to_property(glow, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    R.to_property(R.constant3(mat, (0.010, 0.011, 0.012), -500, 250), unreal.MaterialProperty.MP_BASE_COLOR)
    R.to_property(R.constant(mat, 0.16, -500, 350), unreal.MaterialProperty.MP_ROUGHNESS)
    return R.finish_material(mat)


def instance(name, parent, folder, scalars=None, vectors=None, textures=None, surface=None):
    mi = R.AT.create_asset(name, GAME + '/Materials/' + folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for k, t in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, t)
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in (vectors or {}).items():
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1.0))
    if surface:
        mi.set_editor_property('phys_material', PM[surface])
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    return mi


def wall_look(name, asset_id, tint=(1, 1, 1), tile=None, rough=1.0, dirt=None, bump=1.0, colour=None, below=None, **more):
    """A surface for walls, floors and ceilings (boxes). more: FloorDirt, Leak, Chips, Stain, Smear, Uneven, Saturation."""
    surface, anti, macro, grime = R.TEXTURES[asset_id]
    t = TEX[asset_id]
    values = {'TileSize': tile or tile_of(asset_id), 'AntiTile': anti, 'MacroAmount': macro, 'GrimeAmount': grime if dirt is None else dirt, 'RoughnessScale': rough, 'NormalStrength': bump}
    values.update({'FloorDirt': 0.55, 'Leak': 0.0, 'Chips': 0.0, 'Stain': 0.35, 'Smear': 0.25, 'Uneven': 0.25, 'Saturation': 1.0})
    values.update(more)
    M[name] = instance('MI_' + name, MASTER['surface'], 'Superfici', values, {'Tint': tint, 'Below': below or (0.30, 0.28, 0.25)},
                       {'BaseColorMap': TEX[colour or asset_id]['D'], 'NormalMap': t['N'], 'ARMMap': t['ARM']}, surface)
    return M[name]


def panelled(name, asset_id, tint, lower, lower_tint, lower_tile, top=98.0, lower_colour=None, lower_rough=1.0, lower_keep=1.0, lower_bump=1.0, **k):
    """wall_look with another stuff up to `top` over the floor."""
    surface, anti, macro, grime = R.TEXTURES[asset_id]
    t, q = TEX[asset_id], TEX[lower]
    values = {'TileSize': 150.0, 'AntiTile': anti, 'MacroAmount': macro, 'GrimeAmount': 0.55, 'RoughnessScale': 1.0, 'NormalStrength': 1.4, 'FloorDirt': 0.7, 'Leak': 0.0, 'Chips': 0.28, 'Stain': 0.5,
              'Smear': 0.3, 'Uneven': 0.35, 'Saturation': 1.0, 'PanelTop': top, 'PanelTile': lower_tile, 'PanelRough': lower_rough, 'PanelKeep': lower_keep, 'PanelBump': lower_bump, 'PanelMacro': 0.14, 'PanelGrid': 0.0}
    below = k.pop('below', (0.40, 0.37, 0.32))
    values.update(k)
    M[name] = instance('MI_' + name, MASTER['panel'], 'Superfici', values, {'Tint': tint, 'Below': below, 'PanelTint': lower_tint},
                       {'BaseColorMap': t['D'], 'NormalMap': t['N'], 'ARMMap': t['ARM'], 'PanelMap': TEX[lower_colour or lower]['D'], 'PanelNormal': q['N'], 'PanelARM': q['ARM']}, surface)
    return M[name]


def model_look(name, asset_id, tint=(1, 1, 1), tile=None, swap=False, rough=1.0, snow=0.0, keep=1.0, bump=1.0, surface=None, macro=0.12, colour=None, **more):
    """A surface for the models of Blender; the name is the one of the slot. more: Wear, Dust, Grime, Vary, EdgeTone, Smear, WearTile, Metal."""
    t = TEX[asset_id]
    values = {'TileSize': tile or tile_of(asset_id), 'Swap': 1.0 if swap else 0.0, 'RoughnessScale': rough, 'Snow': snow, 'Saturation': keep, 'NormalStrength': bump, 'MacroAmount': macro}
    values.update({'Wear': 0.45, 'Dust': 0.25, 'Grime': 0.75, 'Vary': 0.16, 'EdgeTone': 1.55, 'Smear': 0.22, 'WearTile': 140.0, 'Metal': 0.0})
    values.update(more)
    M[name] = instance('MI_M_' + name, MASTER['model'], 'Modelli', values, {'Tint': tint}, {'BaseColorMap': TEX[colour]['D'] if colour else t['D'], 'NormalMap': t['N'], 'ARMMap': t['ARM']},
                       surface or R.TEXTURES[asset_id][0])
    return M[name]


# what is under a coat: colour, roughness, metal
UNDER = {'ferro': ((0.115, 0.105, 0.098), 0.42, 0.85), 'ruggine': ((0.115, 0.045, 0.018), 0.88, 0.15), 'acciaio': ((0.46, 0.46, 0.47), 0.30, 1.0), 'legno': ((0.26, 0.155, 0.085), 0.78, 0.0),
         'gesso': ((0.42, 0.40, 0.37), 0.9, 0.0), 'stesso': (None, None, None)}


def paint_look(name, rgb, rough, metal=0.0, surface='Wood', under=None, **more):
    """A coat over something: under is one of UNDER. more: Wear, Dust, Grime, Vary, Smear, WearTile."""
    under = under or ('ruggine' if surface == 'Metal' and metal < 0.5 else 'stesso' if metal >= 0.5 or surface in ('Glass', 'Tile') else 'legno')
    c, r, m = UNDER[under]
    if c is None:                               # bare metal, glass: the edges only shine more
        c, r, m = tuple(min(1.0, q * 1.5 + 0.02) for q in rgb), max(0.08, rough * 0.6), metal
    values = {'Roughness': rough, 'Metallic': metal, 'UnderRoughness': r, 'UnderMetallic': m, 'Wear': 0.35, 'Dust': 0.3, 'Grime': 0.8, 'Vary': 0.08, 'Smear': 0.28, 'WearTile': 90.0}
    if surface == 'Glass' or rough < 0.1:
        values.update({'Wear': 0.0, 'Smear': 0.08, 'Dust': 0.1})
    values.update(more)
    M[name] = instance('MI_P_' + name, MASTER['paint'], 'Vernici', values, {'Color': rgb, 'Under': c}, None, surface)
    return M[name]


def materials():
    for name in R.SURFACES:
        PM[name] = R.AT.create_asset('PM_' + name, GAME + '/Physics', unreal.PhysicalMaterial, unreal.PhysicalMaterialFactoryNew())
        unreal.BFContentLibrary.set_surface_type_by_name(PM[name], name)
        EAL.save_loaded_asset(PM[name])
    for a in R.TEXTURES:
        TEX[a] = {k: picture(a, k) for k in ('D', 'N', 'ARM')}
    log('%d pictures' % (3 * len(TEX)))
    # drawn by us (tools/blender/rifugio_trame.py)
    TEX['usura'] = own_picture('usura', 'ARM')
    for a in ('tela', 'lana'):
        TEX[a + '_tr'] = {'D': own_picture(a + '_D', 'D'), 'N': own_picture(a + '_N', 'N'), 'ARM': own_picture(a + '_ARM', 'ARM')}
        R.TEXTURES[a + '_tr'] = ('Grass', 0.0, 0.05, 0.3)
    for a, kind in (('rovere', 'Wood'), ('impiallaccio', 'Wood'), ('multistrato', 'Wood'), ('multistrato_taglio', 'Wood'), ('gres', 'Tile'), ('casseri', 'Concrete')):
        TEX[a] = {'D': own_picture(a + '_D', 'D'), 'N': own_picture(a + '_N', 'N'), 'ARM': own_picture(a + '_ARM', 'ARM')}
        R.TEXTURES[a] = (kind, 0.0, 0.05, 0.35)
    for a in ('coperta_rossa', 'coperta_verde', 'tappeto_rosso', 'tappeto_blu', 'passatoia', 'fogli', 'segnaletica', 'mappa_piste'):
        TEX[a] = {'D': own_picture(a + '_D', 'D')}
    for a, now in (('foto', 'foto_nuove_D'), ('manifesti', 'manifesti_nuovi_D')):          # same cells as the ones they replace
        TEX[a] = {'D': own_picture(now, 'D')}
    MASTER.update(surface=surface_master(), panel=surface_master(True), model=model_master(), ground=ground_master(), ice=ice_master(PM['Glass']), paint=paint_master())
    M['vetro'] = R.build_glass_material(PM['Glass'])
    M['vetro_rotto'] = R.build_glass_material(PM['Glass'], 'M_BF_Glass_Broken', (0.085, 0.150, 0.140), 0.52, 0.95)
    M['bagliore'] = R.build_emissive_material()
    glow = lambda name, rgb, lum: M.__setitem__(name, instance('MI_L_' + name, M['bagliore'], 'Luci', {'Luminance': lum}, {'Color': rgb}))
    glow('brace', (1.0, 0.16, 0.02), 900.0)
    glow('luce', (1.0, 0.90, 0.78), 6000.0)
    glow('luce_calda', (1.0, 0.72, 0.44), 1500.0)
    glow('schermo', (0.06, 0.30, 0.55), 260.0)                    # small lights and figures; the screens one reads are `schermi` and `totem`
    glow('schermo_meteo', (0.05, 0.24, 0.44), 90.0)
    for a, name in (('schermi', 'M_BF_Schermo'), ('totem', 'M_BF_Totem')):
        TEX[a] = {'D': own_picture({'totem': 'totem_meteo_D'}.get(a, a + '_D'), 'D')}
        M[a] = screen_material(name, a)
    M['fiamma'] = flame_material()

    # ---- models
    wood = lambda name, tint, **k: model_look(name, 'rough_wood', tint, swap=True, **k)
    wood('legno', (0.36, 0.235, 0.15), tile=62, keep=0.75, Vary=0.22, Wear=0.5, EdgeTone=1.7)
    wood('legno_chiaro', (0.74, 0.50, 0.31), tile=58, keep=0.8, Vary=0.18, Wear=0.4, EdgeTone=1.25)
    wood('tronco', (0.66, 0.385, 0.215), tile=70, macro=0.25, keep=0.85, Vary=0.24, Dust=0.1)
    wood('legno_testa', (0.80, 0.56, 0.35), tile=34, Vary=0.2, Dust=0.1)
    wood('tronco_bruciato', (0.05, 0.045, 0.04), tile=50, keep=0.2)
    wood('botte', (0.44, 0.265, 0.155), tile=48, Vary=0.24, Wear=0.55)
    wood('noce', (0.30, 0.165, 0.095), tile=80, keep=0.70, rough=0.86, bump=0.35, Vary=0.10, Wear=0.30, EdgeTone=1.9, Dust=0.35, Smear=0.10)      # polished: tables, piano, counter
    wood('miele', (0.70, 0.475, 0.29), tile=74, keep=0.75, rough=0.90, Smear=0.12, bump=0.45, Vary=0.14, Wear=0.35, EdgeTone=1.35)                     # varnished pine: benches, bunks, wainscot
    # barricades: birch plywood, clean on the face, its sheets on the edge and where it snaps. Hatches: the oak of the floor
    model_look('tavola', 'multistrato', (0.92, 0.86, 0.78), tile=150, rough=0.95, bump=0.8, Vary=0.09, Wear=0.12, EdgeTone=1.12, Dust=0.08, Grime=0.5, Smear=0.12)
    model_look('tavola_scura', 'multistrato', (0.62, 0.56, 0.49), tile=120, rough=0.95, bump=0.8, Vary=0.08, Wear=0.15, EdgeTone=1.2, Dust=0.08, Grime=0.5, Smear=0.12)
    model_look('tavola_rotta', 'multistrato_taglio', (1.0, 0.93, 0.82), tile=14, rough=1.0, bump=1.0, Vary=0.05, Wear=0.0, Dust=0.0, Grime=0.2, macro=0.0)
    model_look('botola', 'rovere', (0.88, 0.88, 0.88), tile=200, keep=0.62, rough=0.95, bump=0.8, Vary=0.12, Wear=0.25, EdgeTone=1.3, Dust=0.1, Smear=0.15)
    # the house of today: pale oak, larch, black steel, fair-faced concrete, stoneware, wool, one blue
    model_look('rovere_m', 'impiallaccio', (0.92, 0.92, 0.91), tile=125, keep=0.68, rough=0.92, bump=0.6, Vary=0.10, Wear=0.16, EdgeTone=1.25, Dust=0.10, Smear=0.12)
    model_look('larice', 'impiallaccio', (0.86, 0.80, 0.73), tile=150, keep=0.70, rough=0.98, bump=0.8, Vary=0.14, Wear=0.15, EdgeTone=1.2, Dust=0.08, Smear=0.12)
    model_look('larice_est', 'impiallaccio', (0.60, 0.53, 0.46), tile=140, keep=0.70, rough=1.15, bump=1.2, Vary=0.22, Wear=0.22, EdgeTone=1.25, Dust=0.0, Smear=0.12, macro=0.20)
    model_look('casseri_m', 'casseri', (0.90, 0.90, 0.89), tile=270, bump=0.8, Vary=0.05, Wear=0.12, EdgeTone=1.15, Dust=0.1)
    model_look('gres_m', 'gres', (0.42, 0.43, 0.44), tile=240, rough=0.8, bump=0.3, Vary=0.05, Wear=0.12, EdgeTone=1.35, Dust=0.1)
    model_look('assi', 'weathered_brown_planks', (0.80, 0.68, 0.57), tile=170)
    model_look('scandole', 'roof_slates_02', (0.62, 0.58, 0.55))
    model_look('pietra', 'rock_face_03', (0.60, 0.62, 0.65), tile=105, keep=0.12, macro=0.22, Vary=0.24, Wear=0.3, EdgeTone=1.25, Dust=0.0, Grime=0.9)
    model_look('neve', 'snow_02', (1.85, 1.91, 1.99), tile=1.7 * tile_of('snow_02'), bump=0.4, macro=0.08, Wear=0.0, Dust=0.0, Grime=0.0, Vary=0.0)  # a roof is seen from afar: no marks that come back
    model_look('roccia_scura', 'rock_face_03', (0.52, 0.53, 0.58), tile=200, keep=0.25, macro=0.3, Wear=0.0, Vary=0.0)
    model_look('roccia_suolo', 'rock_face_03', (0.44, 0.43, 0.45), tile=160, keep=0.3, bump=0.7, macro=0.3, Wear=0.0, Vary=0.0)
    model_look('cemento', 'hangar_concrete_floor', (3.0, 3.35, 3.5), tile=170, Wear=0.35, EdgeTone=1.3)
    cloth = lambda name, tint, asset='tela_tr', tile=26, **k: model_look(name, asset, tint, tile=tile, surface='Grass', **dict(dict(Wear=0.0, Dust=0.3, Vary=0.10, Smear=0.05, Grime=0.8, macro=0.10), **k))
    cloth('stoffa', (0.21, 0.045, 0.036))
    cloth('stoffa_verde', (0.060, 0.082, 0.052))
    cloth('stoffa_grigia', (0.13, 0.135, 0.145))
    cloth('tela_cruda', (0.50, 0.44, 0.34))
    cloth('lana', (0.62, 0.56, 0.45), 'lana_tr', 34)
    cloth('lana_grigia', (0.17, 0.17, 0.175), 'lana_tr', 34)
    cloth('coperta_rossa', (1.0, 1.0, 1.0), 'tela_tr', 64, colour='coperta_rossa')
    cloth('coperta_verde', (1.0, 1.0, 1.0), 'tela_tr', 64, colour='coperta_verde')
    model_look('cuoio', 'brown_leather', (0.62, 0.44, 0.33), tile=70, surface='Wood', keep=0.9, Wear=0.35, EdgeTone=1.9, Vary=0.06, Smear=0.3)
    model_look('cuoio_nero', 'brown_leather', (0.10, 0.095, 0.10), tile=60, surface='Wood', keep=0.2, Wear=0.3, EdgeTone=2.4, Vary=0.05, Smear=0.3)
    cloth('giacca_blu', (0.030, 0.070, 0.115))
    cloth('giacca_gialla', (0.40, 0.235, 0.040))
    cloth('tenda', (0.110, 0.125, 0.140), 'lana_tr', 30, Vary=0.05)
    for a in ('tappeto_rosso', 'tappeto_blu', 'passatoia'):                   # one picture for the whole carpet, the weave repeated in it
        cloth(a, (0.86, 0.84, 0.80), 'lana_tr', 100, colour=a, Relief=9.0, bump=1.4, Vary=0.0, Dust=0.15)
    for a, rough in (('foto', 0.35), ('manifesti', 0.8), ('fogli', 0.95), ('segnaletica', 0.45), ('mappa_piste', 0.55)):    # printed paper
        model_look(a, 'tela_tr', (0.86, 0.85, 0.82), tile=100, colour=a, surface='Wood', rough=rough, bump=0.12, Relief=6.0, Wear=0.0, Vary=0.05, Dust=0.0, Grime=0.5, macro=0.0, Smear=0.05)
    model_look('sughero', 'cork' if 'cork' in TEX else 'painted_plaster_wall', (0.36, 0.215, 0.115), tile=40, bump=1.6, Wear=0.0, Vary=0.0)
    model_look('plastico', 'snow_02', (0.72, 0.74, 0.70), tile=60)
    cloth('tessuto_grigio', (0.255, 0.250, 0.240), 'lana_tr', 26, Vary=0.05)
    cloth('tessuto_scuro', (0.070, 0.074, 0.080), 'lana_tr', 26, Vary=0.05)
    cloth('tessuto_blu', (0.026, 0.105, 0.175), 'tela_tr', 22, Vary=0.05)
    P = paint_look
    P('antracite', (0.026, 0.028, 0.031), 0.46, surface='Metal', under='acciaio', Mottle=0.15, Wear=0.12, Vary=0.03, Smear=0.18, Dust=0.18, Grime=0.5)
    P('infisso', (0.030, 0.033, 0.036), 0.42, surface='Metal', under='acciaio', Mottle=0.10, Wear=0.08, Vary=0.0, Smear=0.16, Dust=0.12, Grime=0.4)          # windows: dark aluminium
    P('lamiera_nera', (0.030, 0.033, 0.036), 0.74, surface='Metal', under='stesso', Mottle=0.10, Wear=0.0, Vary=0.02, Smear=0.03, Dust=0.05, Grime=0.3)      # the sheets of the tower: matt
    P('laminato', (0.66, 0.65, 0.62), 0.42, under='stesso', Mottle=0.10, Wear=0.04, Vary=0.02, Smear=0.12, Dust=0.1, Grime=0.5)
    P('segnale', (0.012, 0.170, 0.380), 0.40, surface='Metal', under='stesso', Mottle=0.12, Wear=0.08, Vary=0.02, Smear=0.12)
    P('cassa', (0.050, 0.055, 0.058), 0.62, under='stesso', Mottle=0.25, Wear=0.22, Vary=0.04)
    P('laccato', (0.008, 0.008, 0.009), 0.09, under='stesso', Mottle=0.05, Wear=0.0, Smear=0.10, Dust=0.25)
    wood('azzurro_legno', (0.20, 0.375, 0.47), tile=70, keep=0.4, Wear=0.62, EdgeTone=2.0, Vary=0.12)
    P('azzurro', (0.060, 0.125, 0.170), 0.42, surface='Metal', Wear=0.45)
    P('rosso', (0.215, 0.034, 0.026), 0.40, surface='Metal', Wear=0.45)
    P('verde', (0.040, 0.095, 0.062), 0.44, surface='Metal', Wear=0.45)
    P('giallo', (0.42, 0.265, 0.045), 0.46, surface='Metal', Wear=0.5)
    P('bianco', (0.56, 0.545, 0.50), 0.46, Wear=0.35)
    P('smalto', (0.66, 0.65, 0.61), 0.16, surface='Tile', Wear=0.12, Smear=0.12)
    P('nero', (0.020, 0.020, 0.022), 0.46, under='ferro')
    P('ferro', (0.072, 0.070, 0.070), 0.50, 0.85, 'Metal', under='ruggine', Wear=0.30)
    P('acciaio', (0.50, 0.505, 0.515), 0.47, 1.0, 'Metal', Wear=0.0, Mottle=0.06, Smear=0.04, Vary=0.03, Dust=0.10, Grime=0.5)
    P('ottone', (0.60, 0.41, 0.17), 0.32, 1.0, 'Metal')
    P('rame', (0.60, 0.29, 0.17), 0.34, 1.0, 'Metal')
    P('grigliato', (0.22, 0.225, 0.23), 0.5, 0.9, 'Metal', under='ruggine', Wear=0.4)
    P('fuliggine', (0.012, 0.011, 0.010), 0.95, surface='Brick', Wear=0.0)
    P('gomma', (0.022, 0.022, 0.022), 0.8, under='stesso', Wear=0.1)
    P('corda', (0.30, 0.22, 0.13), 0.9, under='stesso', Wear=0.0)
    P('corda_blu', (0.030, 0.100, 0.200), 0.85, under='stesso', Wear=0.0, Vary=0.2)
    P('corda_rossa', (0.230, 0.035, 0.028), 0.85, under='stesso', Wear=0.0)
    P('arancio', (0.40, 0.125, 0.022), 0.36, surface='Metal', Wear=0.40)
    P('grigio', (0.150, 0.160, 0.165), 0.46, surface='Metal', Wear=0.45)
    P('cartone', (0.300, 0.205, 0.120), 0.88, under='stesso', Wear=0.15, Vary=0.16)
    P('gesso', (0.62, 0.62, 0.58), 0.95, under='stesso', Wear=0.0)
    P('paralume', (0.58, 0.47, 0.31), 0.9, under='stesso', Wear=0.0)
    P('blindato', (0.088, 0.106, 0.116), 0.52, surface='Metal', under='acciaio', Wear=0.50, Vary=0.10, Smear=0.34, Dust=0.25, WearTile=75.0)
    P('blindato_segno', (0.045, 0.215, 0.330), 0.50, surface='Metal', under='acciaio', Wear=0.62, Smear=0.3)
    P('zincato_m', (0.42, 0.435, 0.45), 0.46, 1.0, 'Metal')
    cloth('panno', (0.028, 0.118, 0.070), 'lana_tr', 22)
    P('maiolica', (0.040, 0.135, 0.105), 0.13, surface='Tile', under='gesso', Wear=0.10, Smear=0.10, Vary=0.22)
    P('carta', (0.56, 0.49, 0.36), 0.85, under='stesso', Wear=0.1)
    P('specchio', (0.85, 0.87, 0.88), 0.03, 1.0, 'Glass')
    P('libro_rosso', (0.135, 0.028, 0.022), 0.6, under='stesso', Vary=0.35)
    P('libro_verde', (0.030, 0.070, 0.045), 0.6, under='stesso', Vary=0.35)
    P('libro_blu', (0.028, 0.045, 0.085), 0.6, under='stesso', Vary=0.35)
    P('libro_ocra', (0.21, 0.13, 0.055), 0.62, under='stesso', Vary=0.35)
    P('acqua', (0.012, 0.02, 0.022), 0.04, surface='Tile')
    P('vetro_verde', (0.02, 0.09, 0.035), 0.08, surface='Glass')
    P('vetro_ambra', (0.16, 0.055, 0.012), 0.08, surface='Glass')
    P('vetro_nero', (0.012, 0.015, 0.018), 0.06, surface='Glass')
    P('luce_spenta', (0.75, 0.75, 0.70), 0.15, surface='Glass')
    M['ghiaccio'] = MASTER['ice']
    M['terreno'] = instance('MI_Neve_Terreno', MASTER['ground'], 'Superfici', {'TileSize': 200.0, 'RockTile': 330.0, 'RockFrom': 0.36, 'NormalStrength': 0.8}, surface='Gravel')
    M['montagna'] = instance('MI_Neve_Montagna', MASTER['ground'], 'Superfici', {'TileSize': 4200.0, 'RockTile': 5200.0, 'RockFrom': 0.27, 'NormalStrength': 0.5},
                             {'SnowTint': (1.70, 1.78, 1.92), 'RockTint': (0.42, 0.43, 0.50)}, surface='Gravel')

    # ---- walls, floors, ceilings
    W = wall_look
    plaster = lambda name, tint, **k: W(name, 'painted_plaster_wall', tint, tile=150, **dict(dict(FloorDirt=0.75, Chips=0.30, Stain=0.55, Uneven=0.5, Smear=0.3, bump=1.4), **k))
    W('muro_pietra', 'rustic_stone_wall', (0.98, 1.16, 1.72), tile=210, FloorDirt=0.3)
    W('muro_pietra_int', 'rustic_stone_wall', (0.92, 1.05, 1.42), tile=190)
    W('malta', 'white_rough_plaster', (0.30, 0.285, 0.265), tile=120, FloorDirt=0.3, Leak=0.4)
    plaster('intonaco_est', (0.80, 0.785, 0.755), dirt=0.4, Leak=0.20, Chips=0.0, Stain=0.25, Uneven=0.2, FloorDirt=0.4, bump=0.7, Saturation=0.4, below=(0.27, 0.25, 0.225))
    W('dietro_tronchi', 'dark_wooden_planks', (0.45, 0.36, 0.30))
    # rooms: plaster over boards, tiles or an old coat of paint; the `_alto` ones have nothing below
    raw = 'painted_plaster_wall'
    boards = dict(lower='weathered_brown_planks', lower_tile=128.0, lower_rough=0.80, lower_bump=1.2)
    dark = dict(lower='dark_wooden_planks', lower_tile=128.0, lower_rough=0.85, lower_bump=1.2)
    plaster('intonaco_alto', (0.66, 0.595, 0.49), dirt=0.6)
    panelled('intonaco_caldo', raw, (0.66, 0.595, 0.49), lower_tint=(0.86, 0.71, 0.56), lower_keep=0.75, **boards)
    panelled('intonaco_sala', raw, (0.68, 0.625, 0.535), lower_tint=(1.0, 0.85, 0.71), lower_keep=0.8, **dark)
    panelled('intonaco_rosso', raw, (0.235, 0.085, 0.070), lower_tint=(0.92, 0.77, 0.64), lower_keep=0.8, **dark)
    panelled('intonaco_verde', raw, (0.135, 0.195, 0.165), lower_tint=(0.92, 0.78, 0.65), lower_keep=0.8, **dark)
    panelled('intonaco_blu', raw, (0.185, 0.245, 0.285), lower_tint=(1.10, 0.92, 0.75), lower_keep=0.75, **boards)
    panelled('intonaco', raw, (0.80, 0.775, 0.70), lower=raw, lower_tint=(0.155, 0.235, 0.250), lower_tile=150.0, lower_rough=0.62, top=120.0)
    panelled('intonaco_grigio', raw, (0.52, 0.535, 0.545), lower=raw, lower_tint=(0.120, 0.165, 0.150), lower_tile=150.0, lower_rough=0.62, top=120.0, Chips=0.4, GrimeAmount=0.8)
    panelled('piastrelle_muro', raw, (0.70, 0.68, 0.62), lower='floor_tiles_06', lower_tint=(1.02, 1.07, 1.06), lower_tile=60.0, lower_colour=raw, lower_rough=0.55, top=160.0, Uneven=0.1, PanelGrid=16.0)
    W('boiserie', 'dark_paneled_wood', (0.34, 0.285, 0.24), tile=250, colour='ash_veneer', rough=1.15, Smear=0.16, Saturation=0.75)
    W('boiserie_miele', 'dark_paneled_wood', (0.50, 0.415, 0.33), tile=250, colour='ash_veneer', rough=1.15, Smear=0.16, Saturation=0.70)
    # ---- the rooms as they are today
    smooth = lambda name, tint, **k: W(name, raw, tint, tile=170, **dict(dict(Even=0.82, Mottle=0.16, FloorDirt=0.24, Chips=0.0, Stain=0.05, Uneven=0.08, Smear=0.14, bump=0.35, dirt=0.35, Saturation=0.35, rough=1.0), **k))
    smooth('liscio_bianco', (0.86, 0.85, 0.82))
    smooth('liscio_caldo', (0.74, 0.70, 0.63))
    smooth('liscio_grigio', (0.40, 0.41, 0.415))
    smooth('liscio_scuro', (0.105, 0.112, 0.120))
    smooth('liscio_blu', (0.070, 0.165, 0.235))
    smooth('soffitto_nuovo', (0.90, 0.89, 0.87), FloorDirt=0.0, Stain=0.08, dirt=0.25)
    band = dict(lower=raw, lower_tile=170.0, lower_rough=0.62, lower_bump=0.3, lower_keep=0.35, TileSize=170.0, NormalStrength=0.35, Even=0.82, PanelEven=0.82, Mottle=0.18, FloorDirt=0.35, Chips=0.0, Stain=0.06, Uneven=0.08, Smear=0.16, Saturation=0.35, GrimeAmount=0.4)
    panelled('fascia_blu', raw, (0.82, 0.81, 0.785), lower_tint=(0.050, 0.150, 0.225), top=118.0, **band)
    panelled('fascia_grigia', raw, (0.74, 0.74, 0.73), lower_tint=(0.120, 0.128, 0.136), top=118.0, **band)
    panelled('rivestito_bianco', raw, (0.84, 0.83, 0.81), lower=raw, lower_tint=(0.90, 0.91, 0.90), lower_tile=60.0, lower_rough=0.5, lower_keep=0.2, lower_bump=0.2, top=213.0, PanelGrid=20.0, Even=0.82, PanelEven=0.9, Mottle=0.12, Uneven=0.04, Chips=0.0,
             Stain=0.05, FloorDirt=0.3, NormalStrength=0.35, TileSize=170.0, Smear=0.14, GrimeAmount=0.4, Saturation=0.35)
    modern = dict(Mottle=0.30, FloorDirt=0.25, Stain=0.12, Uneven=0.04, Smear=0.14, dirt=0.35)
    W('casseri_muro', 'casseri', (0.86, 0.86, 0.85), tile=270, **dict(modern, Leak=0.12, bump=0.9, Smear=0.2))
    W('casseri_scuro', 'casseri', (0.52, 0.53, 0.54), tile=270, **dict(modern, Leak=0.2, bump=0.9, Smear=0.2))
    W('rovere_pav', 'rovere', (0.90, 0.90, 0.90), tile=200, rough=0.90, bump=0.8, Saturation=0.62, **dict(modern, FloorDirt=0.0, Stain=0.22, Smear=0.16))
    W('rovere_scuro_pav', 'rovere', (0.40, 0.385, 0.37), tile=200, rough=0.85, bump=0.8, Saturation=0.60, **dict(modern, FloorDirt=0.0, Stain=0.22, Smear=0.16))
    W('gres_pav', 'gres', (0.62, 0.62, 0.61), tile=240, rough=1.05, bump=0.8, **dict(modern, FloorDirt=0.0, Stain=0.3, Smear=0.07))
    W('gres_scuro_pav', 'gres', (0.27, 0.28, 0.29), tile=240, rough=1.05, bump=0.8, **dict(modern, FloorDirt=0.0, Stain=0.3, Smear=0.07))
    W('rovere_muro', 'impiallaccio', (0.90, 0.90, 0.89), tile=170, rough=0.95, bump=0.6, Saturation=0.65, **modern)
    W('rovere_soffitto', 'impiallaccio', (0.86, 0.85, 0.83), tile=170, rough=1.0, bump=0.6, Saturation=0.65, **dict(modern, FloorDirt=0.0))
    W('moquette_blu', 'dirty_carpet', (1.30, 1.55, 1.80), tile=120, Stain=0.0, Mottle=0.2, Uneven=0.05, Saturation=0.25)
    W('fondo_doghe', raw, (0.030, 0.032, 0.035), tile=170, bump=0.2, Saturation=0.2, Stain=0.0, Uneven=0.0, FloorDirt=0.1)
    # the fields between the stiles and rails (real wood: build_rifugio.py, PANELLED)
    W('pannello_miele', 'weathered_brown_planks', (1.50, 1.25, 0.98), tile=120, rough=0.95, Smear=0.16, Saturation=0.68)
    W('pannello_scuro', 'dark_wooden_planks', (1.05, 0.90, 0.76), tile=120, rough=0.9, Smear=0.16, Saturation=0.74)
    W('perline', 'weathered_brown_planks', (0.92, 0.77, 0.62), tile=150, Saturation=0.72, Smear=0.18)
    W('perline_chiare', 'weathered_brown_planks', (1.42, 1.20, 0.97), tile=150, Saturation=0.72, Smear=0.18)
    W('perline_scure', 'dark_wooden_planks', (1.24, 1.08, 0.93), tile=150, Saturation=0.8, Smear=0.18)
    W('mattoni', 'red_brick', (0.66, 0.62, 0.60), tile=160, Saturation=0.7)
    W('cemento_muro', 'concrete_floor_worn_001', (0.72, 0.73, 0.74), tile=210, Leak=0.5, FloorDirt=0.7)
    W('spina_di_pesce', 'herringbone_parquet', (0.62, 0.575, 0.52), rough=2.0, Smear=0.16, Saturation=0.72, Stain=0.5, Uneven=0.1)
    W('assi_vecchie', 'old_wood_floor', (1.38, 1.20, 1.02), tile=170, rough=1.3, Smear=0.18, Saturation=0.8, Stain=0.5, Uneven=0.12)
    W('ardesia', 'slate_floor', (5.0, 10.4, 11.4), rough=1.65, bump=0.9, Smear=0.4, Stain=0.4)
    W('piastrelle', 'floor_tiles_06', (0.70, 0.69, 0.66), tile=110, Smear=0.35, Stain=0.5, Uneven=0.05)
    W('cemento_liscio', 'hangar_concrete_floor', (2.7, 3.0, 3.1), tile=230, rough=1.0, Smear=0.45, Stain=0.7)
    W('moquette', 'dirty_carpet', (0.62, 0.30, 0.25), tile=120, Stain=0.6, Uneven=0.1)
    W('soffitto_legno', 'dark_wooden_planks', (1.48, 1.25, 1.05), tile=150, Leak=0.0, Saturation=0.78)
    plaster('soffitto_bianco', (0.92, 0.88, 0.80), dirt=0.45, Chips=0.22)
    W('roccia_muro', 'rock_face_03', (0.55, 0.55, 0.60), tile=210)
    W('neve_piana', 'snow_02', (1.80, 1.86, 1.95), FloorDirt=0.0, Stain=0.0, dirt=0.0)
    P('telaio', (0.026, 0.028, 0.031), 0.46, surface='Metal', under='acciaio', Mottle=0.0, Wear=0.0, Vary=0.0, Smear=0.0, Dust=0.0, Grime=0.0)          # casings, frames: black steel
    P('cornice_scura', (0.026, 0.028, 0.031), 0.46, surface='Metal', under='acciaio', Mottle=0.1, Wear=0.05, Vary=0.0, Smear=0.18, Dust=0.1, Grime=0.3)
    model_look('cornice_miele', 'impiallaccio', (0.92, 0.92, 0.91), tile=125, keep=0.68, rough=0.92, bump=0.6, Vary=0.08, Wear=0.12, EdgeTone=1.2, Dust=0.05, Smear=0.12)
    P('cornice_chiara', (0.66, 0.65, 0.62), 0.42, under='stesso', Mottle=0.1, Wear=0.03, Vary=0.0, Smear=0.12, Dust=0.1, Grime=0.3)
    P('cornice_grigia', (0.085, 0.092, 0.098), 0.46, under='stesso', Mottle=0.1, Wear=0.04, Vary=0.0, Smear=0.12, Dust=0.1, Grime=0.3)
    W('legno_vivo', 'rough_wood', (0.70, 0.47, 0.29), tile=62)
    W('lamiera', 'metal_plate', (0.48, 0.49, 0.51), tile=120, Smear=0.4)
    P('cartongesso', (0.80, 0.78, 0.74), 0.95, surface='Plaster')
    P('piastra', (0.075, 0.08, 0.088), 0.5, 0.0, 'Metal')
    P('telaio_ferro', (0.040, 0.043, 0.047), 0.48, surface='Metal', under='acciaio', Mottle=0.08, Wear=0.05, Vary=0.0, Smear=0.06, Dust=0.08, Grime=0.3)
    P('zincato', (0.50, 0.52, 0.54), 0.52, 1.0, 'Metal')
    P('fune', (0.06, 0.055, 0.045), 0.8)
    P('porta_blu', (0.030, 0.052, 0.066), 0.44, surface='Metal', under='acciaio', Mottle=0.14, Wear=0.12, Vary=0.02, Smear=0.14, Dust=0.12)
    P('porta_verde', (0.030, 0.034, 0.038), 0.44, surface='Metal', under='acciaio', Mottle=0.14, Wear=0.12, Vary=0.02, Smear=0.14, Dust=0.12)
    model_look('porta_legno', 'impiallaccio', (0.92, 0.92, 0.91), tile=125, keep=0.68, rough=0.92, bump=0.6, Vary=0.05, Wear=0.16, EdgeTone=1.25, Smear=0.12)
    R.TEXTURES['serranda'] = ('Metal', 0.0, 0.05, 0.4)
    TEX['serranda'] = {'D': own_picture('serranda_colore', 'D'), 'N': own_picture('serranda_rilievo', 'N'), 'ARM': own_picture('serranda_arm', 'ARM')}
    W('serranda', 'serranda', (0.30, 0.42, 0.48), tile=240, Uneven=0.1)
    model_look('corteccia', 'bark_brown_02', (0.44, 0.42, 0.41), tile=80, keep=0.35, swap=False, Wear=0.0, Vary=0.1)
    M['abete'] = foliage_master()
    P('ardesia_scura', (0.05, 0.053, 0.06), 0.55, surface='Tile')
    log('%d materials' % len(M))


# ---- models of Blender -------------------------------------------------------------------------------------------------
MESH, INFO = {}, {}


def stamp(path):
    s = os.stat(path)
    return [s.st_size, int(s.st_mtime)]


def load_book():
    return json.load(open(BOOK, encoding='utf-8')) if os.path.exists(BOOK) else {}


def save_book(book):
    json.dump(book, open(BOOK, 'w', encoding='utf-8'), indent=1)


def fbx(path, folder, name, hull=False):
    ui = unreal.FbxImportUI()
    for key, value in (('import_mesh', True), ('import_as_skeletal', False), ('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH), ('automated_import_should_detect_type', False),
                       ('import_materials', False), ('import_textures', False), ('import_animations', False)):
        ui.set_editor_property(key, value)
    data = ui.get_editor_property('static_mesh_import_data')
    for key, value in (('combine_meshes', True), ('auto_generate_collision', hull), ('generate_lightmap_u_vs', False), ('remove_degenerates', True), ('convert_scene', True), ('build_nanite', False),
                       ('vertex_color_import_option', unreal.VertexColorImportOption.REPLACE), ('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ('normal_generation_method', unreal.FBXNormalGenerationMethod.MIKK_T_SPACE)):
        data.set_editor_property(key, value)
    task = unreal.AssetImportTask()
    for key, value in (('filename', path), ('destination_path', folder), ('destination_name', name), ('automated', True), ('replace_existing', True), ('save', False), ('factory', unreal.FbxFactory()), ('options', ui)):
        task.set_editor_property(key, value)
    AT.import_asset_tasks([task])
    mesh = unreal.load_asset(folder + '/' + name)
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError('not imported: ' + path)
    return mesh


def solid(mesh, double=True):
    """Hit exactly as it is seen."""
    body = mesh.get_editor_property('body_setup')
    body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    try:
        body.set_editor_property('double_sided_geometry', double)
    except Exception as e:
        warn('%s: double sided not set: %s' % (mesh.get_name(), e))


def models():
    book, manifest = load_book(), json.load(open(os.path.join(MODELS, 'manifest.json'), encoding='utf-8'))
    INFO.update(manifest)
    folder = GAME + '/Modelli'
    fresh = 0
    for name, info in manifest.items():
        path = os.path.join(MODELS, name + '.fbx')
        now = stamp(path)
        if EAL.does_asset_exist(folder + '/' + name):
            old = unreal.load_asset(folder + '/' + name)
            had = sorted(str(q.get_editor_property('material_slot_name')).split('.')[0] for q in old.get_editor_property('static_materials'))
            same = had == sorted(info['slots'])
            if same and book.get(name) == now:
                MESH[name] = old
                continue
            if not same:                          # over an asset with other slots the importer keeps the old ones: away with it
                del old
                EAL.delete_asset(folder + '/' + name)
        mesh = MESH[name] = fbx(path, folder, name, info['collide'] == 'box')     # what flies and falls has a simple body for the physics
        slots = [str(m.get_editor_property('material_slot_name')) for m in mesh.get_editor_property('static_materials')]
        for i, slot in enumerate(slots):
            key = slot.split('.')[0]
            if key not in M:
                raise RuntimeError('%s: no material for the slot %s' % (name, slot))
            mesh.set_material(i, M[key])
        if info['collide'] not in ('none', 'box'):
            solid(mesh)
        b = mesh.get_bounding_box()
        size = [b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z]
        if max(abs(p - q) for p, q in zip(size, info['min'] + info['max'])) > 2.0:
            warn('%s: imported as %s, drawn as %s' % (name, [round(v) for v in size], info['min'] + info['max']))
        # dense models that nobody bumps into are drawn by Nanite; ice and embers stay on the classic way, being see-through
        if info['collide'] == 'none' and not {'ghiaccio', 'fiamma'} & {s.split('.')[0] for s in slots} and info['triangles'] > 900:
            settings = mesh.get_editor_property('nanite_settings')
            settings.set_editor_property('enabled', True)
            if info.get('tree'):
                try:                              # leaves that shrink with distance would leave the trees bare
                    settings.set_editor_property('shape_preservation', unreal.NaniteShapePreservation.PRESERVE_AREA)
                except Exception as e:
                    warn('%s: %s' % (name, e))
            mesh.set_editor_property('nanite_settings', settings)
        EAL.save_loaded_asset(mesh)
        book[name] = now
        fresh += 1
        if fresh % 20 == 0:
            save_book(book)
    save_book(book)
    # everything solid is drawn by Nanite, all together: one by one, with the shadows of forty lamps, the processor could not keep up
    whole = sum(1 for m in MESH.values() if not any(R.blend_mode_of(s.get_editor_property('material_interface')) in R.TRANSLUCENT_BLENDS for s in m.get_editor_property('static_materials')) and R.nanite_whole(m))
    log('%d models of the refuge, %d imported now, %d passed to Nanite' % (len(MESH), fresh, whole))


# ---- models of Poly Haven ----------------------------------------------------------------------------------------------
# name -> hit exactly as seen (True) or by a simple shape (False)
FURNITURE = {
    'rock_face_01': True, 'rock_face_02': True, 'mountainside': True, 'namaqualand_cliff_02': True, 'boulder_01': True,
    'namaqualand_boulder_04': True, 'tree_stump_01': True, 'wine_barrel_01': False, 'wooden_barrels_01': True, 'wine_bottles_01': None, 'lantern_chandelier_01': None, 'Lantern_01': None,
    'vintage_radio_transceiver': False, 'wooden_bookshelf_worn': True, 'dartboard': None, 'chess_set': None, 'vintage_grandfather_clock_01': False, 'Rockingchair_01': True,
    'wooden_stool_01': True, 'bar_chair_round_01': True, 'barrel_stove': True, 'brass_pot_01': None, 'brass_pan_01': None, 'electric_stove': False, 'metal_tool_chest': False,
    'drill_press_01': True, 'old_tyre': True, 'metal_jerrycan': False, 'portable_generator': True, 'modular_industrial_pipes_01': None, 'wooden_axe': None,
    'old_bed_frame': True, 'GothicBed_01': True, 'painted_wooden_nightstand': False, 'metal_office_desk': True, 'desk_lamp_arm_01': None, 'fancy_picture_frame_01': None,
    'fancy_picture_frame_02': None, 'hanging_industrial_lamp': None, 'caged_hanging_light': None, 'industrial_wall_lamp': None, 'worn_metal_rack': True, 'old_military_crate': False,
    'vintage_suitcase': False, 'wooden_ladder': None, 'korean_fire_extinguisher_01': None, 'throw_pillows_01': None, 'CoffeeTable_01': True, 'Sofa_01': True, 'ArmChair_01': True,
    'painted_wooden_chair_01': True, 'dining_table': True, 'CashRegister_01': None, 'vintage_cabinet_01': False, 'old_military_compressor': True, 'utility_box_01': None, 'binoculars': None,
    # of the villa
    'wooden_crate_02': False, 'book_encyclopedia_set_01': None, 'steel_frame_shelves_01': True, 'wooden_table_02': True, 'side_table_01': True, 'power_box_01': None, 'Television_01': False,
    'painted_wooden_bench': True, 'modern_ceiling_lamp_01': None, 'potted_plant_02': None, 'hanging_picture_frame_01': None, 'hanging_picture_frame_02': None, 'painted_wooden_cabinet': False,
}
SNOWED = ('rock_face_01', 'rock_face_02', 'mountainside', 'namaqualand_cliff_02', 'boulder_01', 'namaqualand_boulder_04', 'tree_stump_01')


def surface_of(asset_id):
    n = asset_id.lower()
    if any(k in n for k in ('rock', 'boulder', 'cliff', 'mountain')):
        return 'Concrete'
    return 'Metal' if any(k in n for k in ('metal', 'steel', 'stove', 'generator', 'compressor', 'brass', 'jerrycan', 'drill', 'extinguisher', 'utility', 'power_box', 'pipes', 'lamp', 'bed_frame', 'radio')) else 'Wood'


def nanite_looks(asset_id, prop):
    """The importer's material does not work with Nanite nor in instances (the game would show grey or a coarse copy): same pictures, our material."""
    changed = 0
    for m in prop['meshes']:
        touched = False
        for i, slot in enumerate(m.get_editor_property('static_materials')):
            old = slot.get_editor_property('material_interface')
            if not isinstance(old, unreal.MaterialInstance) or 'InterchangeAssets' not in old.get_editor_property('parent').get_path_name() or R.blend_mode_of(old) in R.TRANSLUCENT_BLENDS:
                continue
            get = lambda n: MEL.get_material_instance_texture_parameter_value(old, n)
            d, n, a = get('BaseColorTexture'), get('NormalTexture'), get('MetallicRoughnessTexture')
            if not all(isinstance(t, unreal.Texture2D) and 'T_White' not in t.get_name() for t in (d, n, a)):
                continue
            a.set_editor_property('srgb', False)
            if a.get_editor_property('compression_settings') != unreal.TextureCompressionSettings.TC_MASKS:
                a.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
                EAL.save_loaded_asset(a)
            look = instance('MI_S_%s_%s' % (R.pascal(asset_id), old.get_name()), MASTER['model'], 'Oggetti', {'TileSize': 100.0, 'MacroAmount': 0.0, 'Metal': 1.0},
                            {'Tint': (1, 1, 1)}, {'BaseColorMap': d, 'NormalMap': n, 'ARMMap': a}, surface_of(asset_id))
            m.set_material(i, look)
            touched = True
        if touched:
            EAL.save_loaded_asset(m)
            changed += 1
    return changed


def furniture():
    book = load_book()
    fresh, turned, new = 0, 0, set()
    for asset_id, exact in FURNITURE.items():
        try:
            folder = os.path.join(R.SRC, asset_id)
            src = [os.path.join(folder, f) for f in os.listdir(folder) if f.lower().endswith('.gltf') and not f.startswith('_bf')][0]
            now = stamp(src) + [3]
            ready = EAL.does_directory_exist(GAME + '/Props/' + R.pascal(asset_id)) and book.get(asset_id) == now
            prop = R.PROP[asset_id] = R.open_prop(asset_id) if ready else R.import_prop(asset_id)
            if ready:
                turned += nanite_looks(asset_id, prop) if asset_id not in SNOWED else 0
                continue
            for m in prop['meshes']:
                if exact:
                    solid(m)
                elif exact is None:
                    m.get_editor_property('body_setup').set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
                if m.get_num_triangles(0) > 4000 and asset_id not in ('Lantern_01',) and not any(R.blend_mode_of(s.get_editor_property('material_interface')) in R.TRANSLUCENT_BLENDS
                                                                                              for s in m.get_editor_property('static_materials') if s.get_editor_property('material_interface')):
                    R.set_nanite(m, True)
                EAL.save_loaded_asset(m)
            turned += nanite_looks(asset_id, prop) if asset_id not in SNOWED else 0
            EAL.save_directory(GAME + '/Props/' + R.pascal(asset_id), only_if_is_dirty=False, recursive=True)     # its pictures and materials too
            book[asset_id] = now
            new.add(asset_id)
            fresh += 1
        except Exception as e:
            warn('%s left out: %s' % (asset_id, e))
    save_book(book)
    log('%d meshes with a material for Nanite' % turned)
    # rock with snow on it: the picture of the scan, the snow of the ground
    for asset_id in SNOWED:
        if asset_id not in R.PROP:
            continue
        home = GAME + '/Props/' + R.pascal(asset_id)
        try:
            t = {'BaseColorMap': R.find_texture(home, 'diff'), 'NormalMap': R.find_texture(home, 'nor'), 'ARMMap': R.find_texture(home, 'rough')}
        except RuntimeError as e:
            warn('%s stays bare: %s' % (asset_id, e))
            continue
        tint = (0.62, 0.62, 0.66) if asset_id != 'tree_stump_01' else (1, 1, 1)
        look = instance('MI_' + R.pascal(asset_id) + '_Neve', MASTER['model'], 'Rocce', {'TileSize': 100.0, 'Snow': 0.85, 'Saturation': 0.35, 'MacroAmount': 0.1}, {'Tint': tint}, t, 'Concrete')
        for m in R.PROP[asset_id]['meshes'] if asset_id in new or not str(R.PROP[asset_id]['meshes'][0].get_material(0).get_name()).endswith('_Neve') else ():
            for i in range(len(m.get_editor_property('static_materials'))):
                m.set_material(i, look)
            EAL.save_loaded_asset(m)
    log('%d models of furniture and nature, %d imported now' % (len(R.PROP), fresh))
    for k, v in sorted(R.report['props'].items()):
        lo, hi, s = R.PROP[k]['lo'], R.PROP[k]['hi'], R.PROP[k]['scale']
        v['box'] = [round(q * s) for q in lo + hi]


def everything():
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.SyncToBrowser 0')
    materials()
    models()
    furniture()


if __name__ != 'rifugio_risorse':
    def alone():
        everything()
        R.report['ok'] = True
    R.run(alone)
