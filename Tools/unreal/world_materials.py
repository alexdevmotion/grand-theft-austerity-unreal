"""Master materials and instances of the world. Every mesh section is named after what it is made of, see SECTIONS."""
import json
import os
import re
import unreal
from import_glb import ROOT, asset, library, say, texture
from graph import Graph, P, S, collection, instance

HOME = '/Game/World/Materials'
TEX = '/Game/World/Textures'

# Shared HLSL. Original coordinates: x east, z south, metres.
COMMON = r'''
struct F {
  static float hash(float2 p) { p = frac(p * float2(.1031, .1030)); p += dot(p, p.yx + 33.33); return frac((p.x + p.y) * p.x * 7.13); }
  static float noise(float2 p) {
    float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
    return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y);
  }
  static float fbm(float2 p) { return noise(p) * .53 + noise(p * 2.17 + 7.3) * .28 + noise(p * 4.41 + 3.1) * .19; }
  static float3 bump(float4 t, float k) { float2 n = (t.rg * 2 - 1) * k; return normalize(float3(n, sqrt(saturate(1 - dot(n, n))))); }
  // The original lit its walls lavender to fight a warm sky. Real light does not need that, so pale violets go grey and strong colours stay.
  static float3 calm(float3 c) {
    float high = max(c.r, max(c.g, c.b)), sat = (high - min(c.r, min(c.g, c.b))) / max(high, .001);
    c.rb -= max(min(c.r, c.b) - c.g, 0) * .9 * (1 - smoothstep(.45, .75, sat));
    return c;
  }
  static float3 paint(float3 v) {
    float3 l = select(v <= .04045, v / 12.92, pow((v + .055) / 1.055, 2.4));
    return calm(pow(max(l, 0), 2.2) * 2);
  }
  static float2 ripple(float2 p, float t) {
    float2 c = floor(p), f = frac(p); float2 h = float2(hash(c), hash(c + 17.7)); float2 d = f - (.25 + .5 * h);
    float s = frac(t * (1.1 + .4 * h.x) + h.y * 7); float r = length(d); float w = (r - s * .3) * 60;
    return d / max(r, .01) * sin(w) * exp2(-w * w * .16) * (1 - s);
  }
} f;
'''

# Windows are not painted. The original's atlas gives the rhythm of each block; the shader cuts an opening there, sets a frame
# into it and shows a room behind the glass. `Size` is metres per atlas unit along and down the wall.
WINDOW = r"""
struct Opening {
  static float3 room(float3 o, float3 dir, float3 size, float seed, float lamp, out float3 glow) {
    // One box per window. The ray starts at the glass.
    float3 far_ = float3(dir.x > 0 ? size.x : 0, dir.y > 0 ? size.y : 0, size.z);
    float3 t3 = (far_ - o) / select(abs(dir) < 1e-4, float3(1e-4, 1e-4, 1e-4), dir);
    float t = min(t3.x, min(t3.y, t3.z));
    float3 at = o + dir * t;
    float3 wall = lerp(float3(.52, .45, .33), float3(.36, .44, .36), step(.45, F::hash(seed.xx + 3.1)));
    wall = lerp(wall, float3(.5, .34, .3), step(.8, F::hash(seed.xx + 5.7)));
    float3 c = wall;
    if (t == t3.y) c = dir.y > 0 ? float3(.16, .1, .06) : float3(.62, .6, .55);
    else if (t == t3.z) {
      // A sideboard, a rug on the wall and a door make a back wall read as lived in.
      float2 b = at.xy / size.xy; float h = F::hash(seed.xx + 9.3);
      if (b.y > .62 && b.x > h * .5 && b.x < h * .5 + .42) c = float3(.13, .07, .04);
      else if (abs(b.x - .5) < .2 && abs(b.y - .38) < .15 && h > .4) c = lerp(float3(.3, .05, .04), float3(.45, .3, .15), step(.5, frac(b.x * 9)) * step(.5, frac(b.y * 11)));
      else if (b.x > .8 && b.y > .25) c *= .55;
    }
    float3 bulb = float3(size.x * .5, .45, size.z * .5);
    float d2 = dot(at - bulb, at - bulb);
    glow = c * lamp * (1.6 / (.6 + d2));
    float bright = saturate(1 - length((o.xy - float2(size.x * .5, 0)) / size.xy) * .2);
    return c * exp(-t * .62) * .42 * bright;
  }
};
"""

FACADE = r"""
float3 N = normalize(Face);
float3 T = normalize(float3(N.y, -N.x, 0) + 1e-5);
float3 toEye = Eye - World; float dist = length(toEye) * .01; float3 V = normalize(toEye);
float2 sgn = sign(Size + 1e-6), mpp = abs(Size) / Grid;
float3 dir = normalize(float3(-dot(V, T) * sgn.x, V.z * sgn.y, max(dot(V, N), .07)));
float3 toSun = View.AtmosphereLightDirection[0].xyz;
float3 sun = float3(dot(toSun, T) * sgn.x, -toSun.z * sgn.y, max(dot(toSun, N), .05));
float aa = max(dist * .0008, .002);
float2 px = Place * Grid, tile = floor(px / Cell), st = px - tile * Cell;
float2 cell = Cell, lo = 0, hi = 0; float cols = 3, beam = .28, deep = .17, porch = 0, bare = 0, odds = Odds; bool any = true, office = false;
#if CASEMENT
  int kind = (int)tile.x + (int)tile.y * 8;
  lo = float2(17, 17); hi = float2(495, 484);
  cols = kind < 4 ? 3 : 2; beam = kind < 4 ? .27 : 2; deep = .1;
  any = kind < 10;
  if (kind >= 8) { bare = 1; }
#elif EVENING
  // Real timber frames stand in front of these. Vertex: number of the flat, somebody at home, glazed loggia.
  cols = 1; beam = 2; deep = .02; hi = 1; odds = Vertex.g > .5 ? .85 : .16;
#else
  int kind = (int)tile.x + (int)tile.y * 4;
  bool classic = kind < 4; office = kind >= 10; bool social = kind >= 4 && kind < 8;
  cell = float2(1024. / (office ? 9 : classic ? 5 : 6), 1024. / 6);
  any = kind < 12;
#endif
float2 at = floor(st / cell); float2 q = st - at * cell;
float2 centre = Metres + ((at + .5) * cell - st) * mpp * sgn;
float seed = f.hash(floor(centre * 2 + .37) * float2(1.7, 3.1) + floor(dot(World, N) * .004 + .5) * 7.7);
#if BLOCK
  bool loggia = (social && (at.x == 1 || at.x == 4)) || (kind == 8 && at.x == 0);
  float ww = cell.x * (office ? .94 : loggia ? .89 : classic ? .48 : .7), wh = office ? cell.y * .82 : classic ? 107 : 89;
  lo = float2((cell.x - ww) * .5, office ? 9 : 32); hi = lo + float2(ww, wh);
  cols = classic ? 2 : loggia ? 4 : office ? 1 : 3; if (office) { beam = 2; deep = .07; }
  if (loggia) {
    // Half of the balconies were glazed in by their owners.
    if (seed < .45) { lo = float2(3, 14); hi = float2(cell.x - 3, cell.y - 48); deep = .05; cols = 5; beam = .3; }
    else { porch = 1.15; lo = float2(2, 11); hi = float2(cell.x - 2, cell.y - 49); }
  }
#endif
float2 m = q * mpp, a = lo * mpp, z = hi * mpp, whole = cell * mpp;
float2 edge = min(m - a, z - m); float inside_ = min(edge.x, edge.y);
if (any && inside_ > 0 && abs(N.z) < .5) {
#if EVENING
  float3 stone = float3(.3, .28, .25);
#else
  float3 stone = Texture2DSampleLevel(Sheet, SheetSampler, (tile * Cell + at * cell + float2(cell.x * .045, cell.y * .55)) / Grid, 5).rgb * tint;
#endif
  float2 p = m; float shade_ = 1; bool jamb = false; float3 jn = float3(0, 0, 1); float back = porch > 0 ? porch : deep;
  p = m + dir.xy / dir.z * back;
  if (p.x < a.x || p.x > z.x || p.y < a.y || (p.y > z.y && porch == 0)) {
    // The ray met the side of the opening before the window.
    float2 lim = float2(dir.x > 0 ? z.x : a.x, dir.y > 0 ? z.y : a.y);
    float2 t = (lim - m) / select(abs(dir.xy) < 1e-4, float2(1e-4, 1e-4), dir.xy);
    float k = min(t.x, t.y); float3 h3 = float3(m, 0) + dir * k;
    jamb = true; shade_ = 1 - .55 * saturate(h3.z / back);
    jn = t.x < t.y ? float3(-sign(dir.x), 0, .25) : float3(0, -sign(dir.y), .25);
    p = h3.xy;
  }
  // The lintel and the jambs throw a real shadow on what is set back.
  float2 cast = p + sun.xy / sun.z * back; float2 ce = min(cast - a, z - cast);
  float lit_ = smoothstep(-.03, .03, min(ce.x, porch > 0 ? cast.y - a.y : ce.y)) * step(.06, sun.z);
  float3 out_ = stone * .8; float r_ = .85; float3 n_ = jn; float3 g_ = 0; float glassy = 0;
  if (!jamb) {
    n_ = float3(0, 0, 1);
    float2 a2 = a, z2 = z;
    if (porch > 0) { a2 = float2(whole.x * .06, whole.y * .17); z2 = float2(whole.x * .94, whole.y * .97); out_ = stone * .62; }
    float2 e2 = min(p - a2, z2 - p);
    if (min(e2.x, e2.y) > 0) {
      float2 s = z2 - a2, w = p - a2; float colw = s.x / cols;
      float mull = abs(frac(w.x / colw + .5) - .5) * colw;
      float d = min(min(e2.x, e2.y) - .05, min(mull - .026, abs(w.y - s.y * beam) - .02));
      float pane = smoothstep(-aa, aa, d);
      float id = f.hash(float2(floor(w.x / colw) + (w.y > s.y * beam ? 9 : 0), seed * 57));
      float3 paint_ = office ? float3(.05, .05, .055) : seed < .55 ? float3(.44, .4, .33) : seed < .8 ? float3(.16, .09, .05) : float3(.5, .52, .5);
      float chip = smoothstep(.55, .7, f.noise(p * 31 + seed * 90)) * (office ? 0 : .8);
      paint_ = lerp(paint_ * (.7 + .3 * f.noise(p * 9)), float3(.12, .095, .07), chip);
      float on = step(1 - odds, f.hash(float2(seed * 31, 4.1))) * step(.15, Night);
      // A block that has its power back lights up window by window.
      on = max(on, step(f.hash(float2(seed * 17, 2.2)) + .02, Relit.z) * step(length(World.xy - Relit.xy), Relit.w) * step(.15, Night));
      float cold = step(.86, f.hash(float2(seed * 71, 1.3)));
      float3 colour = office ? float3(.8, .95, 1) : lerp(float3(1, .58, .26), float3(.45, .75, 1), cold * .8);
      float flick = cold > 0 && !office ? .55 + .45 * f.noise(float2(View.GameTime * 5, seed * 90)) : 1;
      float candle = step(.93, f.hash(float2(seed * 13, 8.8))) * (.7 + .3 * f.noise(float2(View.GameTime * 6, seed * 40)));
      float3 lamp = colour * on * flick * Windows * Power + float3(1, .42, .12) * candle * (1 - Power) * step(.15, Night) * Windows * .05;
      float3 inner; float3 size = float3(max(s.x + .9, 2.2), max(s.y + .9, 2.5), office ? 6.5 : 3.6);
      float3 seen = Opening::room(float3(w.x + .45, w.y + .35, 0), dir, size, seed, 1, inner);
      float3 g2 = inner * lamp;
      if (office) g2 += lamp * .8 * step(.5, frac((w.x + dir.x / dir.z * 3) * .5)) * step(dir.y, -.05) * .3;
      // Net curtains, drawn to a different width in every flat.
      float cover = 1 - smoothstep(0, .03, min(w.x, s.x - w.x) - s.x * .5 * (id > .5 && !office ? 1.2 : f.hash(float2(seed * 5, 2)) * (office ? .1 : .8)));
      if (bare > 0) cover = 0;
      float fold = .62 + .38 * sin(w.x * 46 + 3 * sin(w.x * 9 + seed * 60)); float3 net = lerp(float3(.55, .52, .45), float3(.42, .33, .25), step(.7, f.hash(float2(seed * 3, 6))));
      seen = lerp(seen, net * fold * .5, cover * .88); g2 = lerp(g2, lamp * net * fold * .34, cover * .8);
      // Wooden roller blinds hang part of the way down.
      float drop = f.hash(float2(seed * 19, 3)) < (office ? .12 : .2) ? s.y * (.25 + .75 * f.hash(float2(seed * 23, 5))) : 0;
      float blind = step(w.y, drop); float slat = frac(w.y / .047);
      if (blind > 0) { seen = lerp(float3(.2, .17, .13), float3(.3, .3, .28), step(.5, id)) * (.45 + .55 * smoothstep(0, .25, slat)); g2 = 0; }
      // Some panes are gone, some of those are boarded over.
      float gone = step(f.hash(float2(id * 91, seed * 3)), office ? .05 : .035) * (1 - blind);
      if (gone > 0) {
        float plank = frac(w.y * 5.3 + w.x * (id - .5)); float board = step(.16, plank) * step(id, .6);
        seen = lerp(seen * .5, float3(.2, .145, .09) * (.6 + .5 * f.noise(float2(w.x * 3, floor(w.y * 5.3) * 7 + w.y * 40))), board); g2 *= 1 - board;
      }
      float dirt = saturate(f.fbm(p * 1.9 + seed * 9) * 1.3 - .35) * (.5 + .5 * smoothstep(s.y * .5, s.y, w.y));
      glassy = pane * (1 - blind) * (1 - gone);
      out_ = lerp(paint_, seen + float3(.05, .045, .038) * dirt * glassy, pane);
      r_ = lerp(.5, lerp(.8, .045 + .22 * dirt, glassy), pane);
      g_ = g2 * pane;
      float3 bend = float3((id - .5) * .022 + (f.noise(w * 2.7 + id * 40) - .5) * .03, (f.hash(float2(id * 7, 2)) - .5) * .02 + (f.noise(w * 2.1 + id * 80) - .5) * .024, 1);
      n_ = lerp(float3((w.x / colw - floor(w.x / colw + .5)) * -2 * (1 - pane), blind * (slat - .5) * -.7, 1), bend, glassy);
    } else if (porch > 0 && p.y > z.y) out_ *= .5;
  }
  float corner = lerp(1, saturate(.35 + inside_ * 5), .5 * (1 - glassy));
  base = out_ * lerp(1, .42, (1 - lit_) * step(.02, toSun.z) * (1 - Night)) * corner * shade_;
  rough = r_; cut = normalize(float3(n_.xy * sgn, n_.z)); hole = 1; gleam = glassy; glint = g_;
}
"""

SHOP = r"""
{
  float3 N = normalize(Face); float3 T = normalize(float3(N.y, -N.x, 0) + 1e-5); float3 V = normalize(Eye - World);
  float2 sgn = sign(Size + 1e-6); float2 st = frac(Place * float2(8, 16)) * float2(512, 256);
  float bay = (st.x - 14) / 96; float x = frac(bay) * 96;
  float show = step(0, bay) * step(bay, 5) * step(10, x) * step(78, st.y) * step(st.y, 227) * (1 - step(105, st.y) * step(st.y, 110));
  float2 slip = float2(-dot(V, T), V.z) / max(dot(V, N), .25) * .38 / max(abs(Size), .01) * sgn;
  float2 from = Place + slip * show; float2 low = floor(Place * float2(8, 16)) / float2(8, 16);
  from = clamp(from, low + float2(16. / 4096, 76. / 4096), low + float2(490. / 4096, 226. / 4096));
  float3 seen = f.calm(Texture2DSampleLevel(Sheet, SheetSampler, from, 1).rgb);
  if (show > 0) { base = seen * .55; rough = .06 + .2 * saturate(f.fbm(Metres * 2) * 1.4 - .5); cut = normalize(float3((f.noise(Metres * 1.7) - .5) * .02, (f.noise(Metres * 1.3 + 7) - .5) * .02, 1)); hole = 1; gleam = 1; glint = seen * seen * 70 * Night * Power; }
  else if (st.y < 70) glint = page.rgb * page.rgb * 90 * Night * Power;
}
"""

SURFACE = COMMON + r'''
float2 uv = Metres / Tile;
if (Turn > .5) uv = uv.yx;
float3 tint = f.paint(Vertex.rgb);
float inside = 1 - Vertex.a;
float4 page = float4(1, 1, 1, 1);
#if SHEET
page = Texture2DSample(Sheet, SheetSampler, Place);
if (Shine < 30) page.rgb = f.calm(page.rgb);
#endif
float3 scan = Texture2DSample(Diffuse, DiffuseSampler, uv).rgb;
float3 mean = max(Texture2DSampleLevel(Diffuse, DiffuseSampler, uv, 12).rgb, .02);
float3 arm = Texture2DSample(Arm, ArmSampler, uv).rgb;
float2 slow = Metres * .11 + Seed * 13.7;
float broad = f.fbm(slow * float2(1, .55));
float3 worn = lerp(float3(1, 1, 1), scan / mean, Detail);
float3 base = tint * page.rgb * worn;
float wall = saturate(1 - abs(Up) * 1.6);
// Rain runs down walls in streaks and leaves them darker for years.
float streak = f.noise(float2(Metres.x * 5.1, Metres.y * .23)) * f.noise(float2(Metres.x * 1.3 + 9, Metres.y * .08));
base *= lerp(1, .78 + .44 * broad, Grime);
base *= 1 - wall * Grime * .42 * smoothstep(.22, .62, streak) * (1 - inside);
float low = saturate(1 - Height / (.5 + broad * .9)) * (1 - inside);
base = lerp(base, base * float3(.42, .37, .31), low * Grime * .8);
float rough = saturate(lerp(.72, arm.g, .85) * RoughScale + .1 * (broad - .5));
float metal = Metallic * (Detail > .01 ? saturate(arm.b * 1.2 + .1) : 1);
float open = 1 - inside;
float wet = saturate(Wetness * open * lerp(.35 + .75 * smoothstep(.2, .55, streak), 1, saturate(Up)));
float3 cut = float3(0, 0, 1), glint = 0; float hole = 0, gleam = 0;
//CUT
float cover = Snow * open * smoothstep(.6, .85, Up) * smoothstep(.3, .46, broad + .1);
base = lerp(base, float3(.68, .71, .75), cover); rough = lerp(rough, .72, cover); metal *= 1 - cover;
float zone = 1;
if (Rows < 1) {
  // The mountain sheet keeps its two window panes in the last column.
  zone = step(.875, Place.x) * step(Rows, Place.y) * step(Place.y, .708);
  if (zone > 0) { base *= .5; rough = .07; gleam = 1; hole = 1; }
}
float porous = saturate(rough * 1.5 - .3) * (1 - metal) * (1 - gleam);
base *= lerp(1, lerp(.7, .5, smoothstep(.4, .62, broad)), wet * porous);
rough = lerp(rough, lerp(.42, lerp(.36, .07, smoothstep(.4, .62, broad)), saturate(Up)), wet * .85 * (1 - hole));
Normal = lerp(f.bump(Texture2DSample(Bump, BumpSampler, uv), BumpScale * (1 - .5 * wet)), cut, hole);
Rough = rough;
Metal = metal;
float lamp = smoothstep(.55, .95, page.r) * smoothstep(.2, .5, 1 - page.b / max(page.r, .01));
Glow = max(tint - 1, 0) * 40 + tint * page.rgb * (Shine * (.25 + .75 * Night) + (Windows * lamp * zone * (1 - Cut) + Lens) * Night) * Power;
if (Cut > .5) Glow = glint;
Specular = lerp(.42, .95, gleam);
Mask = page.a;
AO = lerp(lerp(1, arm.r, Detail), 1, hole);
return min(base, .92);
'''

GROUND = COMMON + r'''
float2 p = float2(World.y, -World.x) * .01;
float far = saturate(length(World - Eye) * .00012);
float broad = f.fbm(p * .21), mid = f.noise(p * 1.7), fine = f.noise(p * 11.3);
float patchy = f.fbm(p * .067 + 31);
float3 n = float3(0, 0, 1);
float3 base; float rough; float ao = 1; float tall = .5;
#if ROAD
  float2 a = p / 3.1, b = float2(p.x * .8 - p.y * .6, p.x * .6 + p.y * .8) / 4.7;
  float w = smoothstep(.42, .58, broad);
  float3 t = lerp(Texture2DSample(TarC, TarCSampler, a).rgb, Texture2DSample(TarC, TarCSampler, b).rgb, w);
  float3 r = lerp(Texture2DSample(TarR, TarRSampler, a).rgb, Texture2DSample(TarR, TarRSampler, b).rgb, w);
  n = f.bump(lerp(Texture2DSample(TarN, TarNSampler, a), Texture2DSample(TarN, TarNSampler, b), w), 1.15);
  tall = t.g;
  // Winter-worn asphalt, close to grey, with square repairs in fresher tar.
  base = lerp(dot(t, .333).xxx, t, .35) * .57;
  rough = r.g; ao = r.r;
  float2 cell = floor(p / float2(5.3, 7.1)); float2 q = frac(p / float2(5.3, 7.1));
  float h = f.hash(cell + 3.7);
  float2 half_ = .12 + .3 * float2(f.hash(cell + 9.1), f.hash(cell + 21.3));
  float2 c = abs(q - .5) - half_;
  float inPatch = step(.72, h) * (1 - smoothstep(0, .012, max(c.x, c.y)));
  float seam = step(.72, h) * (1 - smoothstep(0, .012, abs(max(c.x, c.y))));
  base = lerp(base, base * .55, inPatch); base = lerp(base, base * .3, seam);
  // Cracks follow the ridges of two noise fields.
  float2 wob = p + .5 * float2(mid, fine);
  float crack = max(1 - smoothstep(.0, .012 + far, abs(f.noise(wob * .43) - .5)), 1 - smoothstep(0, .02 + far, abs(f.noise(wob * 1.31 + 5) - .5)) * smoothstep(.5, .7, patchy));
  crack *= (1 - inPatch) * smoothstep(.38, .6, broad) * (1 - saturate(far * 3));
  base *= 1 - .72 * crack; n = normalize(n + float3(0, 0, 0));
//TAIL
#else
  // Weights: grass, mud, sand over paving.
  float3 k = Vertex.rgb;
  float2 a = p / 2.6;
  float3 t = Texture2DSample(PaveC, PaveCSampler, a).rgb, r = Texture2DSample(PaveR, PaveRSampler, a).rgb;
  n = f.bump(Texture2DSample(PaveN, PaveNSampler, a), 1.1);
  base = lerp(dot(t, .333).xxx, t, .4) * (.5 + .4 * broad); rough = r.g; ao = r.r; tall = t.g;
  float2 g = p / 3.3;
  float3 mudC = Texture2DSample(MudC, MudCSampler, g).rgb;
  float soil = smoothstep(.3, .62, k.g + .5 * (mudC.g * 1.6 - .5) + .3 * (mid - .5)) * step(.02, k.g);
  base = lerp(base, mudC * (.55 + .5 * broad), soil);
  n = normalize(lerp(n, f.bump(Texture2DSample(MudN, MudNSampler, g), 1.2), soil));
  rough = lerp(rough, Texture2DSample(MudR, MudRSampler, g).g, soil);
  float2 h2 = p / 2.9;
  float3 grassC = Texture2DSample(GrassC, GrassCSampler, h2).rgb;
  float turf = smoothstep(.34, .6, k.r + .45 * (grassC.g * 2.2 - .4) + .35 * (mid - .5)) * step(.02, k.r);
  base = lerp(base, grassC * (.6 + .5 * broad), turf);
  n = normalize(lerp(n, f.bump(Texture2DSample(GrassN, GrassNSampler, h2), 1.3), turf));
  rough = lerp(rough, .92, turf);
  float2 s = p / 3.7;
  float3 sandC = Texture2DSample(SandC, SandCSampler, s).rgb;
  float dune = smoothstep(.4, .6, k.b);
  base = lerp(base, sandC * (.8 + .3 * broad), dune);
  n = normalize(lerp(n, f.bump(Texture2DSample(SandN, SandNSampler, s), 1), dune));
  rough = lerp(rough, .9, dune);
  float loose = max(max(soil, turf), dune);
  float gutter = 0;
  float grit = smoothstep(.5, .75, f.fbm(p * .8)) * (1 - loose);
  base *= 1 - .3 * grit;
  // Wet sand and mud at the water.
  float bank = smoothstep(-2.5, .1, Depth + mid * .8);
  base *= 1 - .5 * bank; rough = lerp(rough, .3, bank * .8);
  float hollow = smoothstep(.57, .68, patchy * .6 + broad * .4) * (1 - turf) * (1 - dune) * .9;
#endif
float wet = Wetness * Open;
float film = saturate(wet * (1.15 - .3 * tall));
float puddle = saturate(wet * 1.4 - .15) * smoothstep(.25, .75, hollow + .35 * (.5 - tall) * (hollow > .02 ? 1 : 0));
// Melted snow keeps the deepest hollows wet on a dry day.
puddle = max(puddle, smoothstep(.82, .97, hollow) * .75 * Damp) * smoothstep(.2, .8, Open);
base *= lerp(1, .5, film * (1 - .4 * puddle));
base = lerp(base, base * .72, puddle);
rough = lerp(rough, rough * .24 + .05, film);
rough = lerp(rough, .025, puddle);
ao = lerp(ao, 1, puddle);
float3 still = float3(0, 0, 1);
if (Rain > .01 && far < .3) {
  float2 rings = f.ripple(p * 3.1, View.GameTime) + f.ripple(p.yx * 2.3 + 11, View.GameTime + .37);
  still = normalize(float3(rings * .32 * Rain, 1));
}
n = normalize(lerp(n, still, puddle));
n = normalize(float3(n.xy * (1 - .35 * film), n.z));
// Snow settles on pavements first and tyres sweep it off the lanes.
#if ROAD
float settle = -.02 - .32 * track;
#else
float settle = .17;
#endif
float cover = saturate(Snow * Open) * smoothstep(.36, .6, broad * .55 + mid * .25 + .2 * (1 - tall) + settle);
base = lerp(base, float3(.68, .71, .75) * (.84 + .2 * fine), cover); rough = lerp(rough, .72, cover); n = normalize(lerp(n, float3(0, 0, 1), cover * .55)); puddle *= 1 - cover;
Normal = n; Rough = saturate(rough); AO = ao; Specular = lerp(.35, .28, puddle);
return saturate(base);
'''

ROADSIDE = r'''  // Tyres polish two paths per lane and leave the crown and gutter dirty.
  float r0 = 8 - Edge;
  float track = max(1 - smoothstep(.12, .42, abs(abs(r0 - 2) - .74)), 1 - smoothstep(.12, .42, abs(abs(r0 - 5.6) - .74)));
  base *= 1 - .13 * track; rough = lerp(rough, rough * .82, track * .7);
  float gutter = 1 - smoothstep(.1, 1.1 + .5 * mid, Edge);
  base = lerp(base, float3(.052, .044, .035) * (.6 + fine * .8), gutter * .62);
  float oil = smoothstep(.71, .8, f.noise(p * .9 + 3)) * smoothstep(.5, .7, f.noise(p * 3.3)) * step(1, Edge);
  base *= 1 - .5 * oil; rough = lerp(rough, .35, oil * .6);
  // Dried road salt.
  float salt = smoothstep(.5, .8, f.fbm(p * .5 + 9) * .7 + .4 * (1 - track) * fine) * (1 - Wetness) * Salt;
  base = lerp(base, float3(.4, .4, .385), salt * .2);
  float low = smoothstep(.56 - .07 * Wetness, .66 - .05 * Wetness, patchy * .62 + broad * .36 + .10 * gutter + .05 * track + .06 * inPatch - .03);
  float hollow = saturate(low + gutter * smoothstep(.45, .6, mid * .5 + patchy * .5) * .9);
'''

SLOPE = COMMON + r'''
// Mountain ground. Steepness, height and three noise fields choose between turf, forest floor, scree, schist and snow.
float2 p = float2(World.y, -World.x) * .01; float h = World.z * .01;
float3 N = normalize(Face);
float dist = length(World - Eye) * .01, far = saturate(dist / 90), vast = saturate(dist / 700);
float2 turn = float2(p.x * .816 + p.y * .578, p.y * .816 - p.x * .578);
float broad = f.fbm(turn * .029), mid = f.fbm(turn * .119 + 4), fine = f.noise(turn * .64 + 9);
float high = h + 19 * (broad - .5) + 13 * (mid - .5) + 4 * (fine - .5);
float steep = 1 - abs(N.z);
float trees = 1 - smoothstep(127, 220, high);
float cliff = smoothstep(.17, .42, steep + .16 * (mid - .5) + .2 * (fine - .5) + .06 * (1 - trees));
float scree = smoothstep(236, 330, high) * (1 - cliff);
// Rock is laid on three planes so that it never stretches down a face.
float3 w = pow(abs(N), 6); w /= w.x + w.y + w.z;
float2 r1 = float2(p.x, -h) / 6.1, r2 = float2(p.y, -h) / 6.1, r3 = p / 6.1;
float3 rockC = Texture2DSample(RockC, RockCSampler, r1).rgb * w.x + Texture2DSample(RockC, RockCSampler, r2).rgb * w.y + Texture2DSample(RockC, RockCSampler, r3).rgb * w.z;
float3 rockFar = Texture2DSample(RockC, RockCSampler, r1 * .13).rgb * w.x + Texture2DSample(RockC, RockCSampler, r2 * .13).rgb * w.y + Texture2DSample(RockC, RockCSampler, r3 * .13).rgb * w.z;
rockC = lerp(rockC, rockFar, .35 + .45 * far); rockC = lerp(dot(rockC, .333).xxx * float3(.95, 1, 1.05), rockC, .3) * .78;
float4 b1 = Texture2DSample(RockN, RockNSampler, r1), b2 = Texture2DSample(RockN, RockNSampler, r2), b3 = Texture2DSample(RockN, RockNSampler, r3);
float2 g1 = b1.rg * 2 - 1, g2 = b2.rg * 2 - 1, g3 = b3.rg * 2 - 1;
// Back to Unreal axes: north is -z, east is x.
float3 rockN = normalize(N + 1.1 * (w.x * float3(0, g1.x, -g1.y) + w.y * float3(-g2.x, 0, -g2.y) + w.z * float3(-g3.y, g3.x, 0)));
float2 a = p / 2.9, c = turn / 7.3;
float3 turf = lerp(Texture2DSample(GrassC, GrassCSampler, a).rgb, Texture2DSample(GrassC, GrassCSampler, c).rgb, .5) * lerp(float3(.6, .68, .5), float3(.92, .9, .66), mid); turf = lerp(dot(turf, .333).xxx * float3(.95, 1.05, .8), turf, .55);
float3 needles = lerp(Texture2DSample(FloorC, FloorCSampler, a).rgb, Texture2DSample(FloorC, FloorCSampler, c).rgb, .5) * float3(.62, .58, .5);
float3 stones = lerp(Texture2DSample(StoneC, StoneCSampler, p / 3.3).rgb, Texture2DSample(StoneC, StoneCSampler, turn / 9.1).rgb, .45) * (.6 + .5 * fine); stones = lerp(dot(stones, .333).xxx, stones, .4) * .85;
float3 snowC = Texture2DSample(SnowC, SnowCSampler, p / 4.1).rgb;
float3 base = lerp(turf * (.75 + .5 * broad), needles, trees * smoothstep(.3, .6, broad + .3 * (fine - .5)));
base = lerp(base, stones, saturate(scree * .85 + smoothstep(.09, .2, steep) * (1 - trees) * smoothstep(.45, .65, mid)));
float2 gn = (Texture2DSample(GrassN, GrassNSampler, a).rg * 2 - 1) * (1 - .6 * far);
float3 softN = normalize(N + float3(-gn.y, gn.x, 0) * 1.1);
base = lerp(base, rockC * (.75 + .5 * mid), cliff);
float3 n = normalize(lerp(softN, rockN, cliff));
float rough = lerp(.94, .82, cliff);
// The verge: gravel thrown off the road, trodden mud where cars pull over.
float verge = 1 - smoothstep(9.4, 12.5 + 3 * fine, Road);
base = lerp(base, stones * .85, verge); 
float bank = smoothstep(-5 - 5 * mid, -.6, Depth);
base = lerp(base, stones * .7, bank * (1 - cliff * .5));
float film = saturate(Wetness * (.55 + .45 * (1 - cliff * .3)));
float shine = smoothstep(.45, .7, f.noise(float2(turn.x * .9, h * .13) + broad * 3)) * cliff;
base *= lerp(1, .56, film); rough = lerp(rough, rough * .55, film); rough = lerp(rough, .16, film * shine);
float lake = smoothstep(-1.2, .3, Depth); base *= 1 - .5 * lake; rough = lerp(rough, .25, lake);
float line_ = 268 - 40 * Snow;
float firn = smoothstep(line_ - 26, line_ + 46, h + 60 * (broad - .5) + 34 * (mid - .5) + 14 * (fine - .5)) * smoothstep(.62, .84, abs(N.z) + .1 * (fine - .5));
firn = smoothstep(.35, .6, firn + .25 * (snowC.r - .6)) * (1 - verge * .8) * (1 - lake);
base = lerp(base, float3(.72, .75, .79) * (.86 + .2 * mid), firn); rough = lerp(rough, .62, firn); n = normalize(lerp(n, softN * .5 + N, firn * .8));
Normal = n; Rough = rough; AO = lerp(1, .75 + .25 * mid, cliff);
return saturate(base);
'''

PASS = r'''
  // Mountain road: two lanes, a painted edge and a broken centre line, frost patches and gravel in from the verge.
  float reach_ = abs(Edge);
  float track = max(1 - smoothstep(.12, .45, abs(reach_ - 1.86)), 1 - smoothstep(.12, .45, abs(reach_ - 3.95)));
  base *= 1 - .13 * track; rough = lerp(rough, rough * .82, track * .7);
  float dash_ = 1 - smoothstep(1.9, 2.05, abs(frac((Depth + 6) / 12) * 12 - 6));
  float worn_ = smoothstep(.34, .52, f.fbm(p * 2.3) * .7 + f.noise(p * 23) * .36);
  float ink = max(1 - smoothstep(.055, .075, abs(reach_ - 5.43)), dash_ * (1 - smoothstep(.055, .075, reach_))) * worn_;
  base = lerp(base, float3(.6, .585, .53), ink * .85);
  float3 loose_ = Texture2DSample(StoneC, StoneCSampler, p / 2.7).rgb * .8;
  float verge = smoothstep(5.75, 6.05, reach_ + .5 * (mid - .5) + .3 * (fine - .5));
  base = lerp(base, loose_, verge); rough = lerp(rough, .9, verge); n = normalize(lerp(n, float3(0, 0, 1), verge * .3));
  float gutter = 0; float inPatch_ = inPatch * (1 - verge);
  float low = smoothstep(.56, .66, patchy * .62 + broad * .36 + .1 * track + .06 * inPatch_ - .03);
  float hollow = low;
'''

SECTIONS = {
    # section: (scan, metres per repeat, detail, bump, rough, metal, grime, shine, turn)
    'render': ('render', 2.4, .55, .8, 1.0, 0, 1, 0, 0), 'brick': ('brick', 1.9, .9, 1.2, 1.0, 0, .8, 0, 0),
    'metal': ('metal', 1.7, .55, .7, .8, .65, .7, 0, 0), 'light': ('render', 2, 0, 0, .5, 0, 0, 260, 0),
    'ash': ('concrete', 2.3, .9, 1.2, 1.1, 0, 1, 0, 0), 'canvas': ('concrete', 3, .22, .35, .95, 0, .5, 0, 0),
    'fabric': ('render', 1.1, .15, .3, 1.05, 0, .3, 0, 0), 'beacon': ('render', 2, 0, 0, .5, 0, 0, 260, 0),
    'wood': ('timber', 1.3, .5, .6, .9, 0, .4, 0, 0), 'boarding': ('boards', 1.9, .6, .9, 1, 0, .6, 0, 0),
    'vertical': ('boards', 1.9, .6, .9, 1, 0, .6, 0, 1), 'frost': ('snow', 2.4, .35, 1, 1, 0, .15, 0, 0),
    'shingle': ('boards', 1.6, .8, 1, 1, 0, .6, 0, 0), 'conifer': ('forest', 1.7, .5, .6, 1, 0, .2, 0, 0),
    'wallpaper': ('render', 1.4, .2, .25, 1, 0, .35, 0, 0), 'textile': ('render', .6, .2, .3, 1.1, 0, .2, 0, 0),
    'cable': ('render', 2, 0, 0, .7, 0, 0, 0, 0), 'shopfront': ('render', 2.4, .3, .4, .7, 0, .5, 26, 0),
    'neon': ('render', 2, .1, .1, .6, 0, .2, 200, 0), 'floodlit': ('render', 2.4, .5, .8, 1, 0, .8, 7, 0),
    'facade': ('render', 2.4, .5, .8, 1, 0, .8, 0, 0), 'glow': ('render', 2, 0, 0, .5, 0, 0, 220, 0),
    'sign': ('render', 2, .12, .2, .55, 0, .25, 60, 0), 'gloss': ('render', 2, .06, .1, .35, 0, .1, 0, 0),
    'backdrop': ('render', 4, .5, .5, 1, 0, .8, 0, 0), 'evening': ('render', 2, 0, 0, .4, 0, 0, 60, 0),
    'bark': ('bark', 1.1, .85, 1.2, 1.05, 0, .25, 0, 0), 'lens': ('render', 2, 0, 0, .35, 0, 0, 0, 0),
    'rock': ('rock', 1.4, .9, 1.2, 1, 0, .2, 0, 0), 'blade': ('render', 1, 0, 0, 1.1, 0, 0, 0, 0), 'leaf': ('render', 1, 0, 0, .9, 0, 0, 0, 0),
    'casement': ('render', 2, .1, .1, .3, 0, .4, 12, 0),
}


def scans(role):
    base = 'SourceArt/World/surfaces/' + role
    return (texture(base + '_diff.jpg', TEX, name='T_%s_C' % role, stream=False), texture(base + '_nor.jpg', TEX, normal=True, name='T_%s_N' % role, stream=False),
            texture(base + '_arm.jpg', TEX, srgb=False, mask=True, name='T_%s_R' % role, stream=False))


def shared():
    return collection(HOME + '/MPC_World', {'Rain': 0, 'Wetness': 0, 'Night': 0, 'Power': 1, 'Damp': 1, 'Salt': 1, 'Wind': .3, 'Snow': 0}, {'Relit': (0, 0, 0, 0)})


def surface(name, sheet, masked, world, defaults, cut=None):
    g = Graph(HOME + '/' + name, two_sided=not cut,
              blend_mode=unreal.BlendMode.BLEND_MASKED if masked else unreal.BlendMode.BLEND_OPAQUE)
    C, N, R = defaults
    place = g.node(unreal.MaterialExpressionWorldPosition)
    up = g.node(unreal.MaterialExpressionVertexNormalWS)
    height = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    g.link(place, height, '')
    metres = g.node(unreal.MaterialExpressionDivide, const_b=100.0)
    g.link(height, metres, 'A')
    upz = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
    g.link(up, upz, '')
    rgb = g.node(unreal.MaterialExpressionVertexColor)
    vertex = g.node(unreal.MaterialExpressionAppendVector)
    g.link((rgb, ''), vertex, 'A')
    g.link((rgb, 'A'), vertex, 'B')
    inputs = {'Metres': g.uv(0), 'Place': g.uv(1), 'Vertex': vertex, 'Up': upz, 'Height': metres,
              'Diffuse': g.texture('Diffuse', C), 'Bump': g.texture('Bump', N, S.SAMPLERTYPE_NORMAL), 'Arm': g.texture('Arm', R, S.SAMPLERTYPE_MASKS)}
    if sheet:
        inputs['Sheet'] = g.texture('Sheet', C)
    for key, value in {'Tile': 2, 'Detail': .5, 'BumpScale': 1, 'RoughScale': 1, 'Metallic': 0, 'Grime': 1, 'Shine': 0, 'Turn': 0, 'Seed': 0, 'Windows': 0, 'Lens': 0, 'Cut': 1 if cut else 0, 'Odds': .34, 'Rows': 1}.items():
        inputs[key] = g.scalar(key, value)
    for key in ('Wetness', 'Night', 'Power', 'Snow'):
        inputs[key] = g.shared(world, key)
    code = SURFACE.replace('#if SHEET', '#if %d' % int(sheet))
    if cut:
        inputs['Size'] = g.uv(2)
        inputs['Relit'] = g.shared(world, 'Relit')
        inputs['Face'] = up
        inputs['World'] = place
        inputs['Eye'] = g.node(unreal.MaterialExpressionCameraPositionWS)
        body = SHOP if cut == 'shop' else FACADE.replace('#if CASEMENT', '#if %d' % (cut == 'casement')).replace('EVENING', '%d' % (cut == 'evening')).replace('#if BLOCK', '#if %d' % (cut == 'block'))
        grid, cell = {'casement': ('float2(4096, 3072)', '512'), 'evening': ('1', '1')}.get(cut, ('4096', '1024'))
        body = body.replace('Grid', grid).replace('Cell', cell)
        code = code.replace('//CUT', body)
        if cut != 'shop':
            code = code.replace('float2 uv = Metres', WINDOW + 'float2 uv = Metres', 1)
    r = g.hlsl(code, inputs, {'Base': 3, 'Normal': 3, 'Rough': 1, 'Metal': 1, 'Glow': 3, 'Mask': 1, 'AO': 1, 'Specular': 1})
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_SPECULAR, r['Specular'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    g.out(P.MP_METALLIC, r['Metal'])
    g.out(P.MP_EMISSIVE_COLOR, r['Glow'])
    g.out(P.MP_AMBIENT_OCCLUSION, r['AO'])
    if masked:
        g.out(P.MP_OPACITY_MASK, r['Mask'])
    return g.done()


def ground(name, road, world, tail=None):
    g = Graph(HOME + '/' + name)
    place = g.node(unreal.MaterialExpressionWorldPosition)
    eye = g.node(unreal.MaterialExpressionCameraPositionWS)
    near = g.uv(1)
    e = g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    d = g.node(unreal.MaterialExpressionComponentMask, r=False, g=True, b=False, a=False)
    g.link(near, e, '')
    g.link(near, d, '')
    rgb = g.node(unreal.MaterialExpressionVertexColor)
    inputs = {'World': place, 'Eye': eye, 'Edge': e, 'Depth': d, 'Vertex': rgb, 'Open': (rgb, 'A')}
    for role, key in ((('asphalt', 'Tar'),) if road else (('paving', 'Pave'), ('mud', 'Mud'), ('grass', 'Grass'), ('sand', 'Sand'))):
        C, N, R = scans(role)
        inputs[key + 'C'] = g.texture(key + 'C', C)
        inputs[key + 'N'] = g.texture(key + 'N', N, S.SAMPLERTYPE_NORMAL)
        if key in ('Tar', 'Pave', 'Mud'):
            inputs[key + 'R'] = g.texture(key + 'R', R, S.SAMPLERTYPE_MASKS)
    for key in ('Wetness', 'Rain', 'Damp', 'Salt', 'Snow'):
        inputs[key] = g.shared(world, key)
    if tail:
        inputs['StoneC'] = g.texture('StoneC', scans('gravel')[0])
    r = g.hlsl(GROUND.replace('#if ROAD', '#if %d' % int(road)).replace('//TAIL', tail or ROADSIDE), inputs, {'Base': 3, 'Normal': 3, 'Rough': 1, 'AO': 1, 'Specular': 1}, 'ground')
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    g.out(P.MP_AMBIENT_OCCLUSION, r['AO'])
    g.out(P.MP_SPECULAR, r['Specular'])
    return g.done()


def slope(world):
    g = Graph(HOME + '/M_Slope', tangent_space_normal=False)
    near = g.uv(1)
    e = g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    d = g.node(unreal.MaterialExpressionComponentMask, r=False, g=True, b=False, a=False)
    g.link(near, e, '')
    g.link(near, d, '')
    inputs = {'World': g.node(unreal.MaterialExpressionWorldPosition), 'Eye': g.node(unreal.MaterialExpressionCameraPositionWS),
              'Face': g.node(unreal.MaterialExpressionVertexNormalWS), 'Road': e, 'Depth': d}
    for role, key in (('rock', 'Rock'), ('grass', 'Grass'), ('forest', 'Floor'), ('gravel', 'Stone'), ('snow', 'Snow')):
        C, N, R = scans(role)
        inputs[key + 'C'] = g.texture(key + 'C', C)
        if key in ('Rock', 'Grass'):
            inputs[key + 'N'] = g.texture(key + 'N', N, S.SAMPLERTYPE_NORMAL)
    for key in ('Wetness', 'Snow'):
        inputs[key] = g.shared(world, key)
    r = g.hlsl(SLOPE, inputs, {'Base': 3, 'Normal': 3, 'Rough': 1, 'AO': 1}, 'slope')
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    g.out(P.MP_AMBIENT_OCCLUSION, r['AO'])
    g.out(P.MP_SPECULAR, g.scalar('Specular', .35))
    return g.done()


def paint(world):
    """Road paint: thick where nobody drives, worn to specks in the wheel tracks."""
    g = Graph(HOME + '/M_Paint', blend_mode=unreal.BlendMode.BLEND_MASKED)
    inputs = {'World': g.node(unreal.MaterialExpressionWorldPosition), 'Wetness': g.shared(world, 'Wetness'), 'Tint': g.vector('Tint', (.62, .6, .55, 1)), 'Wear': g.scalar('Wear', .5)}
    r = g.hlsl(COMMON + r'''
float2 p = float2(World.y, -World.x) * .01;
float wear = f.fbm(p * 2.3) * .6 + f.noise(p * 23) * .32 + f.noise(p * 71) * .16;
Mask = smoothstep(Wear - .06, Wear + .06, wear + .09) ;
Rough = lerp(.62, .22, Wetness);
return Tint.rgb * (.55 + .4 * f.noise(p * 5) * f.fbm(p * .7) * 1.6) * lerp(1, .7, Wetness);
''', inputs, {'Base': 3, 'Mask': 1, 'Rough': 1}, 'paint')
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_OPACITY_MASK, r['Mask'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    return g.done()


def simple(name, colour, rough, metal=0, **properties):
    g = Graph(HOME + '/' + name, **properties)
    g.out(P.MP_BASE_COLOR, g.vector('Tint', colour))
    g.out(P.MP_ROUGHNESS, g.scalar('Roughness', rough))
    g.out(P.MP_METALLIC, g.scalar('Metallic', metal))
    return g.done()


def glass(world):
    g = Graph(HOME + '/M_Glass', blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    fres = g.node(unreal.MaterialExpressionFresnel, exponent=4.0, base_reflect_fraction=.06)
    lift = g.node(unreal.MaterialExpressionLinearInterpolate, const_a=.12, const_b=.75)
    g.link(fres, lift, 'Alpha')
    g.out(P.MP_BASE_COLOR, g.vector('Tint', (.03, .04, .04, 1)))
    g.out(P.MP_OPACITY, lift)
    g.out(P.MP_ROUGHNESS, g.scalar('Roughness', .06))
    g.out(P.MP_SPECULAR, g.scalar('Specular', .7))
    return g.done()


def water(world):
    """Dark winter water, opaque so that it keeps full Lumen reflections. Waves are two scrolling normal fields."""
    g = Graph(HOME + '/M_Water')
    near = g.uv(1)
    d = g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    g.link(near, d, '')
    inputs = {'World': g.node(unreal.MaterialExpressionWorldPosition), 'Depth': d, 'Wind': g.shared(world, 'Wind'), 'Rain': g.shared(world, 'Rain'),
              'Swell': g.scalar('Swell', .4), 'Deep': g.vector('Deep', (.008, .02, .024, 1)), 'Shallow': g.vector('Shallow', (.06, .055, .04, 1)), 'Eye': g.node(unreal.MaterialExpressionCameraPositionWS)}
    r = g.hlsl(COMMON + r'''
float2 p = float2(World.y, -World.x) * .01; float t = View.GameTime;
float far = saturate(length(World - Eye) * .00003);
float2 g = 0;
float2 q[4] = { p * .23 + t * float2(.05, .021), p * .71 + t * float2(-.06, .09), p * 2.3 + t * float2(.21, -.13), p * 6.1 + t * float2(-.33, .27) };
float s[4] = { .5, .6, .7, .5 };
for (int i = 0; i < 4; i++) { float h = .06; float a = f.noise(q[i]); g += float2(a - f.noise(q[i] + float2(h, 0)), a - f.noise(q[i] + float2(0, h))) / h * s[i] * (i > 1 ? 1 - far : 1); }
g *= .05 + .12 * Swell * (.5 + Wind);
if (Rain > .01) g += (f.ripple(p * 2.7, t) + f.ripple(p.yx * 2.1 + 5, t + .4)) * .25 * Rain * (1 - far);
Normal = normalize(float3(g, 1));
float foam = Depth < 1 && Depth > -.6 ? smoothstep(.62, .75, f.fbm(p * 1.7 + t * .06) + .2 * (1 - abs(Depth))) : 0;
Rough = lerp(.045 + .1 * far, .6, foam);
return lerp(lerp(Shallow.rgb, Deep.rgb, saturate(Depth * .45)), .45, foam * .6);
''', inputs, {'Base': 3, 'Normal': 3, 'Rough': 1}, 'water')
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    g.out(P.MP_SPECULAR, g.scalar('Specular', .3))
    return g.done()


def cascade(world):
    """The fall at Bâlea. `Place` is across the stream (-1 to 1) and down its course in metres, longer where it drops."""
    g = Graph(HOME + '/M_Cascade', blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    r = g.hlsl(COMMON + r'''
float t = View.GameTime * 5.7, c = Place.x, y = Place.y;
float strand = f.noise(float2(c * 6.5, y * .19)), sheet = f.noise(float2(c * 11, y * .62 - t * .55));
float air = f.noise(float2(c * 23, y * 1.9 - t * 1.6)), foam = f.fbm(float2(c * 4.7, y * 1.1 - t));
float crash = 1 - smoothstep(0, .44, abs(frac(y / 24 - .3) - .5));
float white = smoothstep(.3, .74, .24 * sheet + .18 * air + .26 * strand + .24 * foam + .16 * crash);
float edge = 1 - smoothstep(.72, 1.05, abs(c) + .32 * (sheet - .46));
Alpha = saturate(edge * (.34 + .62 * white));
Rough = lerp(.12, .75, white);
Normal = normalize(float3((air - .5) * .5, (sheet - .5) * .5, 1));
return lerp(float3(.03, .075, .08), float3(.78, .84, .87), white);
''', {'Place': g.uv(1)}, {'Base': 3, 'Normal': 3, 'Rough': 1, 'Alpha': 1}, 'cascade')
    g.out(P.MP_BASE_COLOR, r['Base'])
    g.out(P.MP_NORMAL, r['Normal'])
    g.out(P.MP_ROUGHNESS, r['Rough'])
    g.out(P.MP_OPACITY, r['Alpha'])
    return g.done()


def rain(world):
    """Drops are quads that share one point. The shader wraps each point in a box around the camera and stretches it along its fall."""
    g = Graph(HOME + '/M_Rain', blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    vertex = g.node(unreal.MaterialExpressionVertexColor)
    amount, snow = g.scalar('Amount', 1), g.scalar('Snow', 0)
    roofs = texture('SourceArt/World/kit/cover.png', TEX, name='T_cover', height=True)
    inputs = {'Corner': g.uv(0), 'Place': g.uv(1), 'Seed': vertex, 'Amount': amount, 'Snow': snow, 'Wind': g.shared(world, 'Wind'), 'Roofs': g.texture('Roofs', roofs, S.SAMPLERTYPE_LINEAR_GRAYSCALE),
              'Eye': g.node(unreal.MaterialExpressionCameraPositionWS), 'World': g.node(unreal.MaterialExpressionWorldPosition, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)}
    move = g.hlsl(r'''
float3 size = float3(2800, 2800, 1600);
float t = View.GameTime;
float3 fall = lerp(float3(-160 - 260 * Wind, 90 * Wind, -900 - 260 * Seed.g), float3(-70 - 140 * Wind, 40 + 60 * sin(t * .9 + Seed.b * 40), -110 - 70 * Seed.g), Snow);
float3 home = float3(-Place.y, Place.x, Seed.r) * size + Seed.b * 311;
float3 at = home + fall * t;
at = Eye + (frac((at - Eye) / size) - .5) * size;
float3 way = normalize(fall);
float3 view_ = normalize(at - Eye);
float3 side = normalize(cross(way, view_));
float near_ = length(at - Eye);
float wide = lerp(.12 + near_ * .0009, .55 + near_ * .0006, Snow), tall = lerp(13 + 11 * Seed.g, wide * 2, Snow);
// Nothing falls below a roof or underground.
float2 map = (float2(at.y, -at.x) / 100 + 1152) / 2304;
float roof = all(abs(map - .5) < .5) ? Texture2DSampleLevel(Roofs, RoofsSampler, map, 0).r * 12800 : 0;
float show = step(Seed.b, Amount) * step(60, near_) * step(roof, at.z + 20) * step(-3000, at.z);
float3 up = lerp(way, normalize(cross(view_, side)), Snow);
return (at + side * Corner.x * wide * show + up * (Corner.y - .5) * tall * show) - World;
''', inputs, {'Offset': 3}, 'fall')
    g.out(P.MP_WORLD_POSITION_OFFSET, move['Offset'])
    look = g.hlsl(r'''
float edge = 1 - Corner.x * Corner.x;
float body = lerp(edge * sin(saturate(Corner.y) * 3.14159), saturate(1.3 - 2.6 * length(float2(Corner.x * .5, Corner.y - .5))), Snow);
return body * lerp(.3, .75, Snow);
''', {'Corner': g.uv(0), 'Snow': snow}, {'Opacity': 1}, 'drop')
    g.out(P.MP_OPACITY, look['Opacity'])
    g.out(P.MP_BASE_COLOR, g.vector('Tint', (.95, .96, .98, 1)))
    g.out(P.MP_ROUGHNESS, g.scalar('Roughness', .3))
    return g.done()


PUFF = COMMON + r'''
float life = Smoke > .5 ? 11 : .95;
float at_ = View.GameTime / life * lerp(.85, 1.2, Seed.r) + Place.x + frac(dot(World.xy, float2(.0137, .0071)));
float age = frac(at_), turn_ = floor(at_) + Place.y * 71;
'''


def puff(world, smoke):
    """Flames and smoke. Vertices share one point and the shader sends every puff on its way."""
    g = Graph(HOME + ('/M_Smoke' if smoke else '/M_Flame'), two_sided=True, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT if smoke else unreal.BlendMode.BLEND_ADDITIVE,
              shading_model=unreal.MaterialShadingModel.MSM_DEFAULT_LIT if smoke else unreal.MaterialShadingModel.MSM_UNLIT,
              translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    origin = g.node(unreal.MaterialExpressionWorldPosition, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    common = {'Corner': g.uv(0), 'Place': g.uv(1), 'Seed': g.node(unreal.MaterialExpressionVertexColor), 'World': origin, 'Smoke': g.scalar('Smoke', 1 if smoke else 0)}
    move = g.hlsl(PUFF + r'''
float big = length(TransformLocalVectorToWorld(Parameters, float3(0, 0, 1)));
float3 at = 0; float wide, tall;
float a = Seed.r * 6.283 + turn_ * 2.4, t = View.GameTime;
if (Smoke > .5) {
  float rise = pow(age, .8);
  at = float3(cos(a) * 14, sin(a) * 14, 90 + 1500 * rise) + float3(-420 * Wind - 90, 260 * Wind + 60, 0) * pow(age, 1.5);
  at.xy += (float2(f.noise(float2(turn_ * 3.1, age * 4)), f.noise(float2(turn_ * 5.7, age * 4 + 9))) - .5) * 300 * age;
  wide = tall = 26 + 300 * pow(age, .85);
} else {
  float r = 30 * sqrt(Seed.g) * (1 - age * .85);
  at = float3(cos(a) * r, sin(a) * r, 8 + 108 * age * lerp(.45, 1, Place.y) * (1 - .4 * Seed.g));
  at.xy += (float2(f.noise(float2(turn_ * 3.1, t * 2.3)), f.noise(float2(turn_ * 5.7, t * 2.3 + 9))) - .5) * 40 * age + float2(-30, 18) * Wind * age * age;
  wide = 25 * (1 - age * .75); tall = wide * 1.75;
}
float3 look = normalize(Eye - World);
float3 side = normalize(cross(float3(0, 0, 1), look)), up = Smoke > .5 ? cross(look, side) : float3(0, 0, 1);
float2 c = Corner;
if (Smoke > .5) { float w = turn_ * 1.7 + age * lerp(-1.2, 1.2, Place.y), s_ = sin(w), c_ = cos(w); c = float2(c.x * c_ - c.y * s_, c.x * s_ + c.y * c_); }
return (at + side * c.x * wide + up * c.y * tall) * big;
''', {**common, 'Eye': g.node(unreal.MaterialExpressionCameraPositionWS), 'Wind': g.shared(world, 'Wind')}, {'Offset': 3}, 'path')
    g.out(P.MP_WORLD_POSITION_OFFSET, move['Offset'])
    look = g.hlsl(PUFF + r'''
float2 q = Corner;
if (Smoke > .5) {
  float soft_ = saturate(1 - dot(q, q));
  float curl = f.noise(q * 2.1 + turn_ * 7.3 + age * 1.3) * .6 + f.noise(q * 5.3 + turn_ * 3.1 - age * 2) * .4;
  Opacity = smoothstep(0, .8, soft_) * smoothstep(80, 500, length(World - Eye)) * smoothstep(.22, .72, curl + soft_ * .25) * smoothstep(0, .07, age) * pow(1 - age, 1.4) * .5;
  return float3(0, 0, 0);
}
float tongue = 1 - smoothstep(0, 1, length(float2(q.x * lerp(1.05, 2.1, saturate(q.y * .5 + .5)), q.y)));
float lick = f.noise(float2(q.x * 2.3 + turn_ * 5, q.y * 1.7 - View.GameTime * 3.1 + turn_)) * .65 + f.noise(float2(q.x * 5.1, q.y * 3.9 - View.GameTime * 5.3 + turn_ * 3)) * .35;
float body = smoothstep(.12, .62, tongue * 1.25 - (1 - lick) * .62 * (.5 + age));
Opacity = body * smoothstep(0, .12, age) * (1 - smoothstep(.62, 1, age));
float heat = body * (1 - age * .8);
return lerp(float3(1, .16, .02), float3(1, .55, .16), smoothstep(.15, .85, heat)) * Opacity * Heat;
''', {**common, 'Eye': g.node(unreal.MaterialExpressionCameraPositionWS), 'Heat': g.scalar('Heat', 1300)}, {'Glow': 3, 'Opacity': 1}, 'puff')
    if smoke:
        near = g.node(unreal.MaterialExpressionDepthFade, fade_distance_default=70.0)
        g.link(look['Opacity'], near, 'Opacity')
        g.out(P.MP_OPACITY, near)
        g.out(P.MP_BASE_COLOR, g.vector('Tint', (.045, .042, .04, 1)))
    else:
        g.out(P.MP_EMISSIVE_COLOR, look['Glow'])
        g.out(P.MP_OPACITY, look['Opacity'])
    return g.done()


SCAN = r'''
float3 c = Texture2DSample(Diffuse, DiffuseSampler, Uv).rgb, m = Texture2DSample(Arm, ArmSampler, Uv).rgb;
float3 b = Texture2DSample(Bump, BumpSampler, Uv).rgb;
// These scans store green upwards.
float3 n = b.z > .001 ? float3(b.x, -b.y, b.z) : float3(0, 0, 1);
float wet = Wetness * Open, porous = (1 - m.b) * smoothstep(.25, .7, m.g);
float top = saturate(Up * 1.4);
c *= Tint * lerp(1, lerp(.82, .5, porous), wet * (.45 + .55 * top));
Rough = lerp(m.g, lerp(m.g * .5, .1, top * .7), wet * .85);
Metal = m.b; AO = m.r;
Normal = normalize(float3(n.xy * lerp(1, .7, wet * top), n.z));
return c;
'''


def scanned(names):
    """One instance per scanned thing, with its own three textures."""
    world, flat = shared(), scans('render')
    masters = {}
    for masked in (False, True):
        g = Graph(HOME + ('/M_ScanCut' if masked else '/M_Scan'), two_sided=masked, blend_mode=unreal.BlendMode.BLEND_MASKED if masked else unreal.BlendMode.BLEND_OPAQUE)
        up = g.node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False)
        g.link(g.node(unreal.MaterialExpressionVertexNormalWS), up, '')
        image = g.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name='Diffuse', texture=flat[0])
        r = g.hlsl(SCAN, {'Uv': g.uv(0), 'Up': up, 'Diffuse': g.texture('Colour', flat[0]), 'Bump': g.texture('Bump', flat[1], S.SAMPLERTYPE_NORMAL), 'Arm': g.texture('Arm', flat[2], S.SAMPLERTYPE_MASKS),
                          'Wetness': g.shared(world, 'Wetness'), 'Open': g.scalar('Open', 1), 'Tint': g.vector('Tint', (1, 1, 1, 1))}, {'Base': 3, 'Normal': 3, 'Rough': 1, 'Metal': 1, 'AO': 1}, 'scan')
        g.out(P.MP_BASE_COLOR, r['Base'])
        g.out(P.MP_NORMAL, r['Normal'])
        g.out(P.MP_ROUGHNESS, r['Rough'])
        g.out(P.MP_METALLIC, r['Metal'])
        g.out(P.MP_AMBIENT_OCCLUSION, r['AO'])
        if masked:
            g.out(P.MP_OPACITY_MASK, (image, 'A'))
        masters[masked] = g.done()
    folder, out = 'SourceArt/World/clutter/', {}
    files = os.listdir(os.path.join(ROOT, folder))
    for name in names:
        look, masked = name.replace('scan__', '').replace('__m', ''), name.endswith('__m')
        t = {}
        for kind, keys, sort in (('col', ('Colour', 'Diffuse'), {}), ('nor', ('Bump',), {'normal': True}), ('arm', ('Arm',), {'mask': True})):
            file = next((f for f in files if f.startswith(look + '_' + kind + '.')), None)
            if file:
                image = texture(folder + file, TEX + '/Clutter', stream=False, **sort)
                for key in keys:
                    t[key] = image
        out[name] = instance(HOME + '/MI_' + name, masters[masked], None, None, t)
    return out


def sheets():
    out = {}
    folder = os.path.join(ROOT, 'SourceArt/World/sheets')
    for file in sorted(os.listdir(folder)):
        name, _ = os.path.splitext(file)
        out[name] = texture('SourceArt/World/sheets/' + file, TEX + '/Sheets', name='T_sheet_' + name, stream=False)
    return out


def build(sections):
    """Make every master and one instance for each section name in use."""
    world = shared()
    made = {}
    default = scans('render')
    plain = surface('M_Surface', False, False, world, default)
    printed = surface('M_SurfaceSheet', True, False, world, default)
    cut = surface('M_SurfaceCut', True, True, world, default)
    openings = {'facade': surface('M_Facade', True, False, world, default, 'block'), 'casement': surface('M_Casement', True, False, world, default, 'casement'),
                'evening': surface('M_Evening', False, False, world, default, 'evening'),
                'shopfront': surface('M_Shop', True, False, world, default, 'shop')}
    pages = sheets()
    made['asphalt'] = instance(HOME + '/MI_asphalt', ground('M_Road', True, world))
    made['land'] = instance(HOME + '/MI_land', ground('M_Land', False, world))
    made['pass'] = instance(HOME + '/MI_pass', ground('M_Pass', True, world, PASS))
    made['slope'] = instance(HOME + '/MI_slope', slope(world))
    p = paint(world)
    made['paint'] = instance(HOME + '/MI_paint', p)
    made['rail'] = instance(HOME + '/MI_rail', simple('M_Plain', (.3, .29, .28, 1), .28, 1), {'Roughness': .24, 'Metallic': 1}, {'Tint': (.42, .4, .38, 1)})
    made['groove'] = instance(HOME + '/MI_groove', asset(HOME + '/M_Plain'), {'Roughness': .8, 'Metallic': 0}, {'Tint': (.012, .011, .01, 1)})
    made['glass'] = instance(HOME + '/MI_glass', glass(world))
    made['cascade'] = instance(HOME + '/MI_cascade', cascade(world))
    made['rain'] = instance(HOME + '/MI_rain', rain(world))
    made['flame'] = instance(HOME + '/MI_flame', puff(world, False))
    made['smoke'] = instance(HOME + '/MI_smoke', puff(world, True))
    w = water(world)
    made['river'] = instance(HOME + '/MI_river', w, {'Swell': .25})
    made['lake'] = instance(HOME + '/MI_lake', w, {'Swell': .35})
    made['sea'] = instance(HOME + '/MI_sea', w, {'Swell': 1}, {'Deep': (.006, .022, .03, 1)})
    looks = {role: scans(role) for role in {v[0] for v in SECTIONS.values()} | {'concrete', 'quay', 'rock', 'gravel', 'bark'}}

    def look(role, tile, detail, bump, rough, metal, grime, shine, turn):
        C, N, R = looks[role]
        return {'Tile': tile, 'Detail': detail, 'BumpScale': bump, 'RoughScale': rough, 'Metallic': metal, 'Grime': grime, 'Shine': shine, 'Turn': turn}, {'Diffuse': C, 'Bump': N, 'Arm': R}
    s, t = look('concrete', 1.6, .8, 1, .95, 0, .5, 0, 0)
    made['kerb'] = instance(HOME + '/MI_kerb', plain, s, None, t)
    s, t = look('quay', 3.2, .9, 1.3, 1, 0, .8, 0, 0)
    made['quay'] = instance(HOME + '/MI_quay', plain, s, None, t)
    for name in sections:
        if name in made:
            continue
        parts = name.split('__')
        kind = parts[0]
        page = parts[1] if len(parts) > 1 and parts[1] != 'm' else None
        if kind in ('facade', 'shopfront') and not page:
            page = 'city'
        if kind not in SECTIONS or (page and page not in pages):
            say('no recipe for section', name)
            continue
        s, t = look(*SECTIONS[kind])
        parent = plain
        if page:
            parent = cut if parts[-1] == 'm' else printed
            t['Sheet'] = pages[page]
            if kind in openings and (kind != 'casement' or page == 'capital'):
                parent = openings[kind]
        if kind == 'evening':
            parent = openings[kind]
            s['Windows'] = 60
        if page == 'cabins':
            # Rows is where the panes begin on the mountain sheet.
            s['Windows'], s['Rows'] = 34, .375
        if kind == 'lens':
            s['Lens'] = 2600
        if kind in ('facade', 'casement'):
            s['Windows'] = 60
        made[name] = instance(HOME + '/MI_' + name, parent, s, None, t)
    say(len(made), 'materials')
    return made
