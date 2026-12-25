"""Master materials for the fleet: paint, metal, soft trim, glass, lamp lenses and print.

Everything works in car space, which the meshes carry in UV1 and UV2, so dirt, rust, rain and dents run across panel
gaps and onto trim without a seam. `docs/data-vehicles.md` lists the parameters.
"""
import unreal

from import_glb import asset, say, stale, stamp, texture, TOOLS

lib = unreal.MaterialEditingLibrary
FOLDER = '/Game/Vehicles/Materials'
VERSION = __file__

COMMON = r'''
struct FCar
{
	float s(float x) { x = saturate(x); return x * x * (3 - 2 * x); }

	// The original's dent field. p in metres: x right, y up, z back. d: front, rear, left, right.
	float3 dent(float3 p, float4 d, float roof, float4 size, out float hit)
	{
		float halfway = size.x, shoulder = size.y, tall = size.z, height = size.w;
		float level = tall > 0.5 ? p.y * 2.46 / height : p.y;
		float az = abs(p.z) / halfway, ax = abs(p.x) / shoulder;
		float fore = p.z < 0 ? d.x : d.y, side = p.x < 0 ? d.z : d.w;
		float nose = s((az - 0.45) / 0.545);
		float flank = s((ax - 0.38) / 0.58) * (1 - s((az - 0.55) / 0.48) * 0.84);
		float belt = (0.76 + 0.24 * s((p.y - 0.18) / 0.21)) * (1 - s((level - (tall > 0.5 ? 1.17 : 0.83)) / (tall > 0.5 ? 1.27 : 0.59)));
		float n = nose * fore;
		float cell = tall > 0.5 ? 0 : s((p.z + 1.191) / 0.31) * (1 - s((p.z - 0.132) / 0.36));
		float clearance = 0.041 + 0.477 * s((0.834 - p.y) / 0.28);
		float sd = flank * side * (1 - cell * (1 - clearance));
		float load = (n + sd) * belt, sx = sign(p.x), sz = sign(p.z);
		float fold = sin(6 * p.x + 2 * p.z + 4 * p.y) + 0.35 * sin(13 * p.x - 6 * p.z - 12 * p.y);
		float crease = 0.761 - 0.057 * p.x * sz;
		float buckle = 1 - min(1, abs(az - crease) * 6);
		buckle = buckle * buckle * (1 - s((ax - 0.64) / 0.36) * 0.85);
		float bumper = 1 - s((p.y - 0.342) / 0.181);
		float lip = s((az - 0.834) / 0.14);
		float shove = (0.265 + 0.086 * (1 - min(1, ax)) + 0.068 * sz * p.x + 0.029 * fold) * n;
		float soft = tall > 0.5 ? 0.84 : 1;
		float3 o;
		o.x = soft * belt * (-sx * sd * (0.176 + 0.039 * fold) + 0.023 * n * fold);
		o.y = soft * (load * (0.028 * fold - 0.028 * p.x * sz)
			+ fore * buckle * belt * s((p.y - 0.6) / 0.194) * (0.176 + 0.059 * sin(p.x * 5))
			- n * lip * bumper * s((fore - 0.33) / 0.53) * (0.106 + 0.089 * sz * p.x));
		o.z = soft * belt * (-sz * shove + 0.035 * sd * fold);
		// A roll flattens the roof and squeezes the pillars out.
		float top = s((p.y / height - 0.6) / 0.4) * roof;
		float wave = 0.8 + 0.2 * sin(p.x * 7 + p.z * 3);
		o.y -= top * height * 0.17 * wave * (0.75 + 0.25 * sin(p.z * 2.1 + 0.6));
		o.x += top * 0.05 * sin(p.y * 9 + p.z);
		hit = saturate(max(max(load * 1.16, flank * side), max(n, top)));
		return o;
	}

	float3 weights(float3 n) { float3 w = pow(abs(n), 5); return w / (w.x + w.y + w.z + 1e-5); }
};
FCar car;
float3 P = Position.xyz;
float3 n0 = normalize(float3(N.y, N.z, -N.x));
float3 w = car.weights(n0);
#define TRI(T, k) (w.x * Texture2DSample(T, T##Sampler, float2(P.z, -P.y) * (k)) + w.y * Texture2DSample(T, T##Sampler, P.xz * (k) + 0.37) + w.z * Texture2DSample(T, T##Sampler, float2(P.x, -P.y) * (k) + 0.71))
float hit;
car.dent(P, Zones, Roof, Dent, hit);
hit = saturate(hit + Damage * 0.15);
float up = saturate(n0.y);
float seam = Tint.a;
float near = saturate(1.4 - Depth / 1400);
float4 cloud = TRI(Grime, 0.61);
float4 fine = TRI(Grime, 2.7);
// Road film rises from the sills, thickens behind the wheels and gathers in the seams.
float film = 1 - car.s((P.y - 0.16) / 0.95);
film = saturate(film * (0.45 + 0.8 * cloud.r) + (cloud.g - 0.45) * 0.5 * (1 - up) + (1 - seam) * 0.45 + up * 0.3 * cloud.r);
float dirt = saturate(Dirt * (film * 1.25 + fine.b * 0.12));
float salt = saturate(Salt * (film * 1.1 - 0.12 + (cloud.g - 0.5) * 0.5) * (0.7 + 0.5 * fine.r));
float3 soil = lerp(float3(0.082, 0.064, 0.044), float3(0.17, 0.14, 0.1), fine.r);
// Rain stands in beads on the flats and runs down the sides.
float wet = saturate(Wetness);
float3 ripple = 0;
float bead = 0;
if (wet > 0.01)
{
	float slide = Time * 0.045;
	float4 a = Texture2DSample(Drops, DropsSampler, float2(P.z, -P.y - slide * 0) * 3.4);
	float4 a2 = Texture2DSample(Drops, DropsSampler, float2(P.z * 4.1, (-P.y - slide) * 1.5) + 0.3);
	float4 b = Texture2DSample(Drops, DropsSampler, P.xz * 3.4 + 0.37);
	float4 c = Texture2DSample(Drops, DropsSampler, float2(P.x, -P.y) * 3.4 + 0.71);
	float2 da = lerp(a.xy, a2.xy, 0.4) * 2 - 1, db = b.xy * 2 - 1, dc = c.xy * 2 - 1;
	ripple = w.x * float3(0, -da.y, da.x) + w.y * float3(db.x, 0, db.y) + w.z * float3(dc.x, -dc.y, 0);
	bead = (w.x * max(a.a, a2.a * 0.6) + w.y * b.a + w.z * c.a) * car.s(wet * 1.6 - 0.1);
	ripple *= car.s(wet * 1.6 - 0.1) * near;
}
'''

# Nothing in the cabin gets rained on. Exposed is 1 outside and 0 inside.
SHELTER = r'''
wet *= Exposed;
bead *= Exposed;
ripple *= Exposed;
dirt *= lerp(0.12, 1, Exposed);
salt *= Exposed;
'''

PAINT = COMMON + SHELTER + r'''
float4 pit = TRI(Rust, 0.83);
float4 pit2 = TRI(Rust, 3.1);
float3 base = lerp(PaintColor, Tint.rgb, UseTint);
float grey = dot(base, float3(0.3, 0.59, 0.11));
float worn = Fade * (0.25 + 0.75 * up) * (0.55 + 0.6 * cloud.r);
base = lerp(base, lerp(grey.xxx, base, 0.72) * 1.18 + 0.012, worn);
base *= 1 + (fine.r - 0.5) * 0.05;
float coat = 1 - 0.7 * worn;
float coatRough = 0.045 + 0.3 * worn + 0.12 * fine.a * near;
float rough = 0.36 + 0.25 * worn;
float metal = Flake * 0.6;
base *= 1 + Flake * (pit2.g - 0.5) * 0.6 * near;
// Old scratches show primer, fresh ones along a dent show steel.
float scar = saturate(max(fine.a, cloud.a) * 1.5 - 0.35) * saturate(0.12 * Fade + hit * 1.1);
// Paint only leaves the steel where it is crushed hard, and there in patches, or a dented flank looks like camouflage.
float crush = car.s((hit - 0.4) / 0.6);
float flakeoff = saturate((pit2.r * 0.55 + pit.b * 0.6 + fine.a * 0.3 - 1.05 + crush * 0.75) * 4) * crush * saturate((cloud.r - 0.55) * 4);
base = lerp(base, float3(0.21, 0.2, 0.19), scar * 0.6);
base = lerp(base, float3(0.36, 0.35, 0.34), flakeoff);
metal = lerp(metal, 0.85, flakeoff);
rough = lerp(rough, 0.45, max(scar, flakeoff));
coat *= 1 - max(scar, flakeoff);
// Rust starts in the seams and along the sills.
float low = 1 - car.s((P.y - 0.2) / 0.5);
float source = pit.r * 0.42 + pit2.r * 0.16 + low * 0.4 * (0.4 + 0.6 * cloud.r) + (1 - seam) * 0.38 + hit * 0.12;
float bloom = saturate((source - (1.18 - RustAmount * 0.72)) * 7) * step(0.004, RustAmount);
float halo = saturate((source - (1.08 - RustAmount * 0.72)) * 6) * step(0.004, RustAmount);
float3 oxide = lerp(float3(0.05, 0.016, 0.008), float3(0.25, 0.082, 0.024), pit2.g * 0.7 + fine.r * 0.4);
base = lerp(base, base * float3(0.86, 0.62, 0.44) + oxide * 0.15, halo * 0.7);
base = lerp(base, oxide, bloom);
rough = lerp(rough, 0.93, bloom);
metal = lerp(metal, 0, bloom);
coat *= 1 - saturate(bloom + halo * 0.35);
// Dust, then salt, then water on top of it all.
base = lerp(base, soil, dirt * 0.86);
base = lerp(base, float3(0.5, 0.49, 0.46), salt * 0.62 * (1 - wet * 0.8));
rough = lerp(rough, 0.95, saturate(dirt + salt));
metal *= 1 - saturate(dirt + salt);
coat *= 1 - saturate(dirt * 0.95 + salt * 0.8);
float porous = saturate(dirt + bloom + salt);
base *= lerp(1, 0.52, wet * porous);
coat = lerp(coat, 1, wet * 0.92);
coatRough = lerp(coatRough, 0.03 + 0.06 * porous, wet);
float3 orange = float3(pit2.a - 0.5, 0, pit2.a - 0.5) * 0;
float3 nn = normalize(n0 + ripple * 0.42 + (bloom * 0.12 + dirt * 0.03) * near * (float3(pit2.g, fine.r, pit2.b) - 0.5));
Metallic = metal;
Specular = 0.5;
Roughness = clamp(rough, 0.05, 1);
Normal = float3(-nn.z, nn.x, nn.y);
Coat = saturate(coat);
CoatRoughness = clamp(coatRough, 0.02, 1);
Occlusion = saturate(seam);
return base;
'''

METAL = COMMON + r'''
float4 pit = TRI(Rust, 1.4);
float4 pit2 = TRI(Rust, 4.7);
float3 base = lerp(MetalColor, Tint.rgb, UseTint);
float metal = Metalness, rough = Rough;
rough = saturate(rough + 0.16 * fine.a * near + 0.08 * cloud.r * Fade);
// Chrome pits: dark pinholes with a brown bloom.
float source = pit.r * 0.4 + pit2.r * 0.25 + (1 - seam) * 0.4 + (1 - car.s((P.y - 0.2) / 0.6)) * 0.2;
float bloom = saturate((source - (1.12 - RustAmount * 0.68)) * 8) * step(0.004, RustAmount);
float speck = saturate((pit2.g * 0.8 + pit2.b * 0.5 + RustAmount * 0.5 - 1.12) * 5) * step(0.004, RustAmount) * near;
float3 oxide = lerp(float3(0.045, 0.015, 0.008), float3(0.21, 0.07, 0.022), pit2.g);
bloom = max(bloom, speck * 0.8);
base = lerp(base, oxide, bloom);
rough = lerp(rough, 0.9, bloom);
metal *= 1 - bloom;
float scar = saturate(max(fine.a, cloud.a) * 1.4 - 0.4) * saturate(hit * 1.8);
rough = lerp(rough, 0.5, scar);
base = lerp(base, base * 0.6, scar);
float cover = saturate(dirt * Exposed * 0.92);
base = lerp(base, soil, cover);
base = lerp(base, float3(0.5, 0.49, 0.46), salt * Exposed * 0.5 * (1 - wet));
rough = lerp(rough, 0.93, saturate(cover + salt * Exposed * 0.5));
metal *= 1 - saturate(cover + salt * Exposed * 0.5);
float w1 = wet * Exposed;
base *= lerp(1, 0.55, w1 * saturate(cover + bloom));
rough = lerp(rough, min(rough, 0.12), w1);
float3 nn = normalize(n0 + ripple * 0.35 * Exposed + bloom * 0.1 * near * (float3(pit2.g, fine.r, pit2.b) - 0.5));
Metallic = metal;
Specular = 0.5;
Roughness = clamp(rough, 0.03, 1);
Normal = float3(-nn.z, nn.x, nn.y);
Occlusion = saturate(seam);
return base;
'''

SOFT = COMMON + r'''
float3 base = Tint.rgb;
float4 d = Texture2DSample(Detail, DetailSampler, UV * DetailTile);
float3 t = float3(d.xy * 2 - 1, 0) * DetailStrength * saturate(1.5 - Depth / 420);
base *= lerp(1, 0.72 + 0.5 * d.a, DetailTint);
float worn = Fade * (0.3 + 0.7 * up) * cloud.r;
float grey = dot(base, float3(0.3, 0.59, 0.11));
base = lerp(base, lerp(grey.xxx, base, 0.7) * 1.25 + 0.008, worn);
float rough = saturate(Rough + (fine.r - 0.5) * 0.14 + 0.1 * worn);
float cover = saturate(dirt * Exposed * 1.05 + (cloud.r - 0.55) * 0.18 * Dirt * (1 - Exposed));
base = lerp(base, soil, cover * 0.9);
base = lerp(base, float3(0.46, 0.45, 0.42), salt * Exposed * 0.7 * (1 - wet));
rough = lerp(rough, 0.97, cover);
float w1 = wet * Exposed;
base *= lerp(1, 0.6, w1 * 0.9);
rough = lerp(rough, 0.16, w1 * 0.85);
// Local axes of the surface, taken from the screen so that the texture grain needs no tangents.
float3 px = ddx(P), py = ddy(P);
float2 ux = ddx(UV), uy = ddy(UV);
float det = ux.x * uy.y - ux.y * uy.x;
float3 T = (px * uy.y - py * ux.y) * sign(det), B = (py * ux.x - px * uy.x) * sign(det);
T = T / max(length(T), 1e-6);
B = B / max(length(B), 1e-6);
float3 nn = normalize(n0 + T * t.x + B * t.y + ripple * 0.3 * Exposed);
Metallic = 0;
Specular = lerp(Shine, 0.5, w1);
Roughness = clamp(rough, 0.04, 1);
Normal = float3(-nn.z, nn.x, nn.y);
Occlusion = saturate(seam);
return base;
'''

GLASS = COMMON + SHELTER + r'''
float3 V = normalize(float3(View.y, View.z, -View.x));
float facing = saturate(abs(dot(V, n0)));
float fres = 0.04 + 0.96 * pow(1 - facing, 5);
float grub = saturate(dirt * 0.5 + Dirt * (cloud.g * 0.16 + fine.r * 0.06) + salt * 0.4 + (1 - seam) * 0.25 * Dirt);
float4 web = Texture2DSample(Cracks, CracksSampler, (abs(n0.x) > 0.6 ? P.zy : P.xy) * 1.15 + 0.21);
float broken = saturate((web.r * 1.2 - 1.1 + hit * 1.25) * 6) * step(0.04, hit);
float body = Body + LensGain * 0.12;
float pane = saturate(body + fres * 0.35 + grub + broken * 0.65 + bead * 0.05);
// Breath on the inside of the glass clears last at the edges.
float mist = saturate(Mist * 1.7 - 0.55 * cloud.r - 0.15) * (1 - LensGain);
pane = saturate(pane + mist * 0.72);
float3 base = (GlassColor * body + soil * 1.6 * grub + float3(0.75, 0.8, 0.8) * broken * 0.6 + float3(0.42, 0.45, 0.47) * mist * 0.72);
float4 pr = Texture2DSample(Prism, PrismSampler, UV * 14);
float3 flute = float3(pr.x * 2 - 1, -(pr.y * 2 - 1), 0) * LensGain;
// A lamp throws its light forwards: blinding from the front, a warm bowl from the side.
float ahead = pow(saturate(abs(V.z)), 10);
float glow = Lit * (0.035 + 0.1 * pr.a + ahead * (0.35 + 0.9 * pr.a));
float3 nn = normalize(n0 + ripple * 0.55 + flute * 0.35 + broken * 0.25 * (web.gba - 0.5));
Specular = 0.5;
Roughness = clamp(0.02 + grub * 0.5 + broken * 0.2 - bead * 0.02, 0.02, 1);
Normal = float3(-nn.z, nn.x, nn.y);
Opacity = lerp(pane, 0.35 + 0.6 * ahead, saturate(Lit * LensGain));
Emissive = GlowColor * glow * LensGain;
return base;
'''

LENS = COMMON + r'''
float4 pr = Texture2DSample(Prism, PrismSampler, UV * 16);
float3 V = normalize(float3(View.y, View.z, -View.x));
float facing = saturate(abs(dot(V, n0)));
float3 base = LensColor * (0.35 + 0.65 * pr.a) * (0.5 + 0.5 * facing);
float cover = saturate(dirt * 0.8 + salt * 0.4);
float4 web = Texture2DSample(Cracks, CracksSampler, P.xy * 4 + 0.4);
base = lerp(base, soil, cover * 0.7);
base = lerp(base, base * 1.6 + 0.05, saturate((web.r - 0.6) * 4) * step(0.2, hit));
float3 flute = float3(pr.x * 2 - 1, -(pr.y * 2 - 1), 0);
float3 nn = normalize(n0 + ripple * 0.4);
Metallic = 0;
Specular = 0.5;
Roughness = 0.24;
Normal = float3(-nn.z, nn.x, nn.y);
Coat = 1 - cover * 0.8;
CoatRoughness = lerp(0.04 + cover * 0.5, 0.03, wet);
Occlusion = saturate(seam);
Emissive = GlowColor * Lit * (0.35 + 1.1 * pr.a * facing) * (1 - cover * 0.5);
return base;
'''

PRINT = COMMON + r'''
float4 ink = Texture2DSample(Sheet, SheetSampler, UV);
float3 base = ink.rgb * lerp(1, Tint.rgb, 0);
float worn = Fade * Exposed * cloud.r * 0.5;
base = lerp(base, dot(base, float3(0.3, 0.59, 0.11)).xxx * 1.1, worn * 0.6);
float cover = saturate(dirt * Exposed);
base = lerp(base, soil, cover * 0.86);
base = lerp(base, float3(0.5, 0.49, 0.46), salt * Exposed * 0.5 * (1 - wet));
float rough = lerp(Rough, 0.94, cover);
float w1 = wet * Exposed;
base *= lerp(1, 0.6, w1 * cover);
rough = lerp(rough, 0.1, w1);
float3 nn = normalize(n0 + ripple * 0.4 * Exposed);
Metallic = 0;
Specular = 0.5;
Roughness = clamp(rough, 0.04, 1);
Normal = float3(-nn.z, nn.x, nn.y);
Occlusion = saturate(seam);
Mask = ink.a;
Emissive = ink.rgb * GlowColor * Lit * (1 - Exposed);
return base;
'''

OFFSET = COMMON.split('FCar car;')[0] + r'''
FCar car;
float hit;
float3 o = car.dent(Position.xyz, Zones, Roof, Dent, hit);
return float3(-o.z, o.x, o.y) * 100;
'''

# Prints lie on panels with other corners, so a dent would let the panel through. They rise a little with it, number plates more.
OFFSET_PRINT = OFFSET.replace('return float3(-o.z', '''float3 n = normalize(N);
float plate = step(0.9, abs(n.x)) * step(Position.y, 1.0);
return n * hit * lerp(0.4, 1.6, plate) + float3(-o.z''')

kF = unreal.CustomMaterialOutputType
MP = unreal.MaterialProperty


class Graph:
    def __init__(self, name, **props):
        self.path = FOLDER + '/' + name
        old = asset(self.path)
        if old:
            self.m = old
            lib.delete_all_material_expressions(old)
        else:
            self.m = TOOLS.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
        for k, v in props.items():
            self.m.set_editor_property(k, v)
        self.y = 0
        self.made = {}

    def node(self, kind, x=-900, **props):
        self.y += 90
        e = lib.create_material_expression(self.m, kind, x, self.y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def scalar(self, name, value=0.0, group='Car'):
        if name not in self.made:
            self.made[name] = self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value, group=group)
        return self.made[name]

    def colour(self, name, value, group='Car'):
        if name not in self.made:
            self.made[name] = self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name,
                                        default_value=unreal.LinearColor(*value), group=group)
        return self.made[name]

    def texture(self, name, tex):
        if name not in self.made:
            linear = not tex.get_editor_property('srgb')
            masks = tex.get_editor_property('compression_settings') == unreal.TextureCompressionSettings.TC_MASKS
            kind = unreal.MaterialSamplerType
            self.made[name] = self.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name=name, texture=tex,
                                        sampler_type=kind.SAMPLERTYPE_MASKS if masks else kind.SAMPLERTYPE_LINEAR_COLOR if linear else kind.SAMPLERTYPE_COLOR)
        return self.made[name]

    def append(self, a, b, pa='', pb=''):
        e = self.node(unreal.MaterialExpressionAppendVector, -700)
        lib.connect_material_expressions(a, pa, e, 'A')
        lib.connect_material_expressions(b, pb, e, 'B')
        return e

    def shared(self):
        """Inputs every program has."""
        if 'shared' in self.made:
            return dict(self.made['shared'])
        uv = [self.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=i) for i in range(3)]
        depth = self.node(unreal.MaterialExpressionComponentMask, -700, r=True, g=False, b=False, a=False)
        lib.connect_material_expressions(uv[2], '', depth, '')
        position = self.append(uv[1], depth)
        zones = self.scalar('DamageFront')
        for k in ('DamageRear', 'DamageLeft', 'DamageRight'):
            zones = self.append(zones, self.scalar(k))
        size = self.scalar('DentHalf', 2.17)
        for k, v in (('DentShoulder', 0.81), ('DentTall', 0.0), ('DentHeight', 1.44)):
            size = self.append(size, self.scalar(k, v))
        tint = self.node(unreal.MaterialExpressionVertexColor)
        # The exporter leaves the sRGB curve on the vertex colours, so that dark trim keeps its shades in eight bits.
        linear = self.node(unreal.MaterialExpressionCustom, -700, code='return float4(pow(max(C.rgb, 0), 2.2), C.a);',
                           output_type=kF.CMOT_FLOAT4, inputs=[_input('C')], description='Tint')
        full = self.append(tint, tint, '', 'A')
        lib.connect_material_expressions(full, '', linear, 'C')
        normal = self.node(unreal.MaterialExpressionVertexNormalWS)
        turn = self.node(unreal.MaterialExpressionTransform, -700, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                         transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
        lib.connect_material_expressions(normal, '', turn, '')
        self.made['shared'] = dict(UV=uv[0], Position=position, Zones=zones, Dent=size, Tint=linear, N=turn,
                                   Roof=self.scalar('DamageRoof'), Damage=self.scalar('Damage'), Wetness=self.scalar('Wetness'),
                                   Dirt=self.scalar('Dirt', 0.25), Salt=self.scalar('Salt', 0.0), Fade=self.scalar('Fade', 0.3),
                                   RustAmount=self.scalar('Rust', 0.2), Time=self.node(unreal.MaterialExpressionTime),
                                   Depth=self.node(unreal.MaterialExpressionPixelDepth))
        return dict(self.made['shared'])

    def view(self):
        v = self.node(unreal.MaterialExpressionCameraVectorWS)
        turn = self.node(unreal.MaterialExpressionTransform, -700, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                         transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
        lib.connect_material_expressions(v, '', turn, '')
        return turn

    def program(self, code, inputs, outputs, name):
        e = self.node(unreal.MaterialExpressionCustom, -350, code=code, output_type=kF.CMOT_FLOAT3, description=name,
                      inputs=[_input(k) for k in inputs], additional_outputs=[_output(k, v) for k, v in outputs.items()])
        for k, source in inputs.items():
            if not lib.connect_material_expressions(source, '', e, k):
                raise RuntimeError(f'{self.path}: could not connect {k}')
        return e

    def link(self, e, out, prop):
        if not lib.connect_material_property(e, out, prop):
            raise RuntimeError(f'{self.path}: no output {out} for {prop}')

    def world(self, e, out, prop):
        """Local vector to world."""
        turn = self.node(unreal.MaterialExpressionTransform, -100, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                         transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        if not lib.connect_material_expressions(e, out, turn, ''):
            raise RuntimeError(f'{self.path}: no output {out}')
        self.link(turn, '', prop)

    def finish(self, dents=True, raised=False):
        if dents:
            s = self.shared()
            keys = ('Position', 'Zones', 'Dent', 'Roof') + (('N',) if raised else ())
            e = self.program(OFFSET_PRINT if raised else OFFSET, {k: s[k] for k in keys}, {}, 'Dent')
            self.world(e, '', MP.MP_WORLD_POSITION_OFFSET)
        lib.recompile_material(self.m)
        unreal.EditorAssetLibrary.save_loaded_asset(self.m, only_if_is_dirty=False)
        stamp(self.path, VERSION)
        return self.m


def _input(name):
    i = unreal.CustomInput()
    i.set_editor_property('input_name', name)
    return i


def _output(name, size):
    o = unreal.CustomOutput()
    o.set_editor_property('output_name', name)
    o.set_editor_property('output_type', {1: kF.CMOT_FLOAT1, 3: kF.CMOT_FLOAT3}[size])
    return o


def build(force=False):
    """Create the shared textures and the master materials. Returns {master name: material}."""
    if not unreal.EditorAssetLibrary.does_directory_exist(FOLDER):
        unreal.EditorAssetLibrary.make_directory(FOLDER)
    names = ('grime', 'rust', 'drops', 'weave', 'grain', 'prism', 'cracks')
    t = {n: texture(f'SourceArt/Vehicles/shared/{n}.png', FOLDER, srgb=False, mask=True, name='T_Car' + n.capitalize()) for n in names}
    masters = ('M_CarPaint', 'M_CarMetal', 'M_CarSoft', 'M_CarGlass', 'M_CarLens', 'M_CarPrint', 'M_CarDial')
    if not force and not any(stale(f'{FOLDER}/{m}', VERSION) for m in masters):
        return {m: asset(f'{FOLDER}/{m}') for m in masters}
    base = dict(tangent_space_normal=False, max_world_position_offset_displacement=80.0, used_with_nanite=True,
                # Distant traffic is drawn as instances. A packaged game cannot add the flag itself and would show the default material.
                used_with_instanced_static_meshes=True)
    solid = dict(Metallic=1, Specular=1, Roughness=1, Normal=3, Occlusion=1)
    made = {}

    def wire(g, e, outputs):
        g.link(e, '', MP.MP_BASE_COLOR)
        for name, prop in (('Metallic', MP.MP_METALLIC), ('Specular', MP.MP_SPECULAR), ('Roughness', MP.MP_ROUGHNESS), ('Occlusion', MP.MP_AMBIENT_OCCLUSION),
                           ('Coat', MP.MP_CUSTOM_DATA0), ('CoatRoughness', MP.MP_CUSTOM_DATA1), ('Opacity', MP.MP_OPACITY), ('Mask', MP.MP_OPACITY_MASK),
                           ('Emissive', MP.MP_EMISSIVE_COLOR)):
            if name in outputs:
                g.link(e, name, prop)
        g.world(e, 'Normal', MP.MP_NORMAL)

    def common(g):
        return dict(g.shared(), Grime=g.texture('Grime', t['grime']), Rust=g.texture('RustMap', t['rust']), Drops=g.texture('Drops', t['drops']))

    def light(g):
        """Brightness of whichever circuit feeds this lens, picked by weights so one master serves every lamp."""
        parts = [(g.scalar(k), g.scalar('From' + k, 0.0, 'Lamp')) for k in ('Headlamps', 'Brake', 'Indicator', 'Reverse', 'Beacon', 'Dash')]
        names = 'ABCDEF'
        # One amber instance serves both sides, so each lens asks which side of the car it is on.
        e = g.node(unreal.MaterialExpressionCustom, -500, output_type=kF.CMOT_FLOAT1, description='Circuit',
                   code='C = max(C, Position.x < 0 ? Left : Right);\nreturn ' + ' + '.join(f'{a} * W{a}' for a in names) + ';',
                   inputs=[_input(p + a) for a in names for p in ('', 'W')] + [_input(n) for n in ('Position', 'Left', 'Right')])
        for k, v in (('Position', g.shared()['Position']), ('Left', g.scalar('IndicatorLeft')), ('Right', g.scalar('IndicatorRight'))):
            lib.connect_material_expressions(v, '', e, k)
        for a, (v, k) in zip(names, parts):
            lib.connect_material_expressions(v, '', e, a)
            lib.connect_material_expressions(k, '', e, 'W' + a)
        return e

    g = Graph('M_CarPaint', shading_model=unreal.MaterialShadingModel.MSM_CLEAR_COAT, **base)
    pick = g.node(unreal.MaterialExpressionLinearInterpolate, -600)
    lib.connect_material_expressions(g.colour('PaintA', (0.45, 0.45, 0.42, 1)), '', pick, 'A')
    lib.connect_material_expressions(g.colour('PaintB', (0.12, 0.06, 0.14, 1)), '', pick, 'B')
    lib.connect_material_expressions(g.scalar('Second', 0.0, 'Slot'), '', pick, 'Alpha')
    out = dict(solid, Coat=1, CoatRoughness=1)
    e = g.program(PAINT, dict(common(g), PaintColor=pick, UseTint=g.scalar('UseTint', 0.0, 'Slot'), Flake=g.scalar('Flake', 0.0),
                               Exposed=g.scalar('Exposed', 1.0, 'Slot')), out, 'Paint')
    wire(g, e, out)
    made['M_CarPaint'] = g.finish()

    g = Graph('M_CarMetal', **base)
    e = g.program(METAL, dict(common(g), MetalColor=g.colour('MetalColor', (0.72, 0.72, 0.71, 1), 'Slot'), UseTint=g.scalar('UseTint', 0.0, 'Slot'),
                              Metalness=g.scalar('Metalness', 1.0, 'Slot'), Rough=g.scalar('Rough', 0.12, 'Slot'), Exposed=g.scalar('Exposed', 1.0, 'Slot')), solid, 'Metal')
    wire(g, e, solid)
    made['M_CarMetal'] = g.finish()

    g = Graph('M_CarSoft', **base)
    e = g.program(SOFT, dict(common(g), Detail=g.texture('Detail', t['grain']), DetailTile=g.scalar('DetailTile', 12.0, 'Slot'),
                             DetailStrength=g.scalar('DetailStrength', 0.3, 'Slot'), DetailTint=g.scalar('DetailTint', 0.0, 'Slot'),
                             Rough=g.scalar('Rough', 0.6, 'Slot'), Shine=g.scalar('Shine', 0.4, 'Slot'), Exposed=g.scalar('Exposed', 0.0, 'Slot')), solid, 'Soft')
    wire(g, e, solid)
    made['M_CarSoft'] = g.finish()

    clear = dict(base, blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE, two_sided=False, used_with_nanite=False,
                 translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    g = Graph('M_CarGlass', **clear)
    out = dict(Specular=1, Roughness=1, Normal=3, Opacity=1, Emissive=3)
    e = g.program(GLASS, dict(common(g), Cracks=g.texture('Cracks', t['cracks']), Prism=g.texture('Prism', t['prism']), View=g.view(), Lit=light(g),
                              GlassColor=g.colour('GlassColor', (0.12, 0.17, 0.15, 1), 'Slot'), Body=g.scalar('Body', 0.09, 'Slot'),
                              LensGain=g.scalar('LensGain', 0.0, 'Slot'), Exposed=g.scalar('Exposed', 1.0, 'Slot'), Mist=g.scalar('Mist'), GlowColor=g.colour('GlowColor', (30, 26, 19, 1), 'Slot')), out, 'Glass')
    wire(g, e, out)
    made['M_CarGlass'] = g.finish()

    g = Graph('M_CarLens', shading_model=unreal.MaterialShadingModel.MSM_CLEAR_COAT, **base)
    out = dict(solid, Coat=1, CoatRoughness=1, Emissive=3)
    e = g.program(LENS, dict(common(g), Cracks=g.texture('Cracks', t['cracks']), Prism=g.texture('Prism', t['prism']), View=g.view(), Lit=light(g),
                             LensColor=g.colour('LensColor', (0.42, 0.008, 0.006, 1), 'Slot'), GlowColor=g.colour('GlowColor', (24, 0.5, 0.3, 1), 'Slot')), out, 'Lens')
    wire(g, e, out)
    made['M_CarLens'] = g.finish()

    blank = asset('/Engine/EngineResources/WhiteSquareTexture')
    for name, mode, props in (('M_CarPrint', 1.0, dict(blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.4, dither_opacity_mask=True)),
                              ('M_CarDial', 0.0, {})):
        g = Graph(name, **dict(base, **props))
        out = dict(solid, Mask=1, Emissive=3)
        e = g.program(PRINT, dict(common(g), Sheet=g.texture('Sheet', blank), Lit=light(g), GlowColor=g.colour('GlowColor', (0.9, 0.75, 0.42, 1), 'Slot'),
                                  Rough=g.scalar('Rough', 0.45, 'Slot'), Exposed=g.scalar('Exposed', mode, 'Slot')), out, name[5:])
        wire(g, e, out if mode else {k: v for k, v in out.items() if k != 'Mask'})
        made[name] = g.finish(raised=name == 'M_CarPrint')
    say('made', len(made), 'vehicle masters')
    return made


# Slot name -> master and the values that make it that slot.
SLOTS = {
    'Paint': ('M_CarPaint', {}),
    'PaintB': ('M_CarPaint', dict(Second=1.0)),
    'Enamel': ('M_CarPaint', dict(UseTint=1.0)),
    'Chrome': ('M_CarMetal', dict(MetalColor=(0.7, 0.7, 0.69), Rough=0.07)),
    'Steel': ('M_CarMetal', dict(UseTint=1.0, Metalness=0.75, Rough=0.42)),
    'Rim': ('M_CarMetal', dict(UseTint=1.0, Metalness=0.35, Rough=0.38)),
    'Reflector': ('M_CarMetal', dict(MetalColor=(0.86, 0.86, 0.84), Rough=0.13, Exposed=0.0)),
    'Mirror': ('M_CarMetal', dict(MetalColor=(0.82, 0.84, 0.86), Rough=0.03, Exposed=0.35)),
    'Rubber': ('M_CarSoft', dict(Rough=0.7, Shine=0.32, Exposed=1.0, DetailStrength=0.1, DetailTile=16.0)),
    'Tyre': ('M_CarSoft', dict(Rough=0.86, Shine=0.25, Exposed=1.0, DetailStrength=0.12, DetailTile=20.0)),
    'Plastic': ('M_CarSoft', dict(Rough=0.5, Shine=0.42, DetailStrength=0.16, DetailTile=11.0)),
    'Vinyl': ('M_CarSoft', dict(Rough=0.48, Shine=0.45, DetailStrength=0.45, DetailTile=9.0, DetailTint=0.25)),
    'Cloth': ('M_CarSoft', dict(Detail='T_CarWeave', Rough=0.95, Shine=0.2, DetailStrength=0.7, DetailTile=11.0, DetailTint=0.7)),
    'Carpet': ('M_CarSoft', dict(Detail='T_CarWeave', Rough=1.0, Shine=0.12, DetailStrength=0.9, DetailTile=5.0, DetailTint=1.0)),
    'Wood': ('M_CarPaint', dict(UseTint=1.0, Exposed=0.0)),
    'Bakelite': ('M_CarSoft', dict(Rough=0.2, Shine=0.5, DetailStrength=0.02)),
    'Under': ('M_CarSoft', dict(Rough=0.92, Shine=0.2, Exposed=1.0, DetailStrength=0.4, DetailTile=6.0)),
    'Shadow': ('M_CarSoft', dict(Rough=1.0, Shine=0.0, DetailStrength=0.0)),
    'Glass': ('M_CarGlass', {}),
    'Water': ('M_CarGlass', dict(Exposed=0.0, GlassColor=(0.16, 0.34, 0.4), Body=0.3)),
    'GlassDark': ('M_CarGlass', dict(GlassColor=(0.02, 0.025, 0.025), Body=0.55)),
    'LensHead': ('M_CarGlass', dict(LensGain=1.0, Body=0.07, GlassColor=(0.6, 0.62, 0.6), FromHeadlamps=1.0, FromReverse=1.0)),
    'LensFog': ('M_CarGlass', dict(LensGain=1.0, Body=0.45, GlassColor=(0.75, 0.42, 0.04), GlowColor=(30, 17, 3), FromHeadlamps=1.0)),
    'LensTail': ('M_CarLens', dict(FromHeadlamps=0.12, FromBrake=1.0)),
    'LensAmber': ('M_CarLens', dict(LensColor=(0.62, 0.17, 0.006), GlowColor=(30, 9, 0.4), FromIndicator=1.0)),
    'LensReverse': ('M_CarLens', dict(LensColor=(0.66, 0.65, 0.61), GlowColor=(20, 19, 16), FromReverse=1.0)),
    'BeaconBlue': ('M_CarLens', dict(LensColor=(0.006, 0.03, 0.5), GlowColor=(0.6, 4, 60), FromBeacon=1.0)),
    'BeaconRed': ('M_CarLens', dict(LensColor=(0.5, 0.006, 0.006), GlowColor=(50, 0.8, 0.5), FromBeacon=1.0)),
    'LampBulb': ('M_CarLens', dict(LensColor=(0.75, 0.68, 0.5), GlowColor=(90, 72, 45), FromHeadlamps=1.0)),
    'Bulb': ('M_CarSoft', dict(Rough=0.25, Shine=0.5, DetailStrength=0.0)),
    'Print': ('M_CarPrint', {}),
    'Dial': ('M_CarDial', dict(FromDash=1.0, Rough=0.5)),
}


def instance(name, folder, slot, extra=None, sheet=None):
    """A material instance for one slot of one car."""
    master, values = SLOTS[slot]
    path = f'{folder}/{name}'
    mi = asset(path) or TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi, asset(f'{FOLDER}/{master}'))
    for k, v in dict(values, **(extra or {})).items():
        if isinstance(v, str):
            lib.set_material_instance_texture_parameter_value(mi, k, asset(f'{FOLDER}/{v}'))
        elif isinstance(v, (tuple, list)):
            lib.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v[:3], 1))
        else:
            lib.set_material_instance_scalar_parameter_value(mi, k, float(v))
    if sheet:
        lib.set_material_instance_texture_parameter_value(mi, 'Sheet', sheet)
    lib.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi, only_if_is_dirty=False)
    return mi
