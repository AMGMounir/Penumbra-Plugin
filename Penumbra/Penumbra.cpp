#define _CRT_SECURE_NO_WARNINGS // wcscat and _wfopen
#include "AEConfig.h"
#include "entry.h"
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectCBSuites.h"
#include "AE_EffectPixelFormat.h"
#include "AE_Macros.h"
#include "Param_Utils.h"
#include "AEGP_SuiteHandler.h"
#include "penumbra_core.h"
#include "PenumbraScript.h"
#include <stdio.h>
#include <vector>
#include <algorithm>
#include <string>
#include <windows.h>

// Parameter order. Never reorder once projects use the effect.
// Each shadow slot has the same block of parameters.
enum { S_TOPIC, S_SOURCE, S_LAYER, S_MODE, S_POS, S_SIZE, S_ROT, S_DIST, S_STRENGTH, S_SOFT, S_SPEED, S_END, SLOT_SIZE };
enum { SHADOWS = 4 };
enum { P_INPUT, P_MAPS_TOPIC, P_GENERATE, P_SMOOTH, P_REUSE, P_DELETE, P_DEPTH, P_NORMAL, P_GPU, P_MAPS_END, P_LIGHT_TOPIC, P_TYPE, P_POS, P_TARGET, P_COLOR, P_INTENSITY,
  P_FALLOFF, P_RADIUS, P_FALLDIST, P_CONE, P_FEATHER, P_LIGHT_END, P_SURF_TOPIC, P_SCALE, P_NSMOOTH, P_AMBIENT, P_DIFFUSE,
  P_SPEC, P_ROUGH, P_FLIPX, P_FLIPY, P_FLIPZ, P_SURF_END,
  P_SH_TOPIC, P_SCENE_TOPIC, P_SCENE, P_SCENEDARK, P_SCENESOFT, P_SCENEFALL,
  P_SCENEFALLDIST, P_SCENE_END, P_ADD_TOPIC, P_SLOT0,
  P_ADD_END = P_SLOT0 + SHADOWS * SLOT_SIZE, P_SH_END, P_BLEND, P_VIEW, P_COUNT };
static int slotParam(int slot, int what) { return P_SLOT0 + slot * SLOT_SIZE + what; }

#define OUT_FLAGS  (PF_OutFlag_DEEP_COLOR_AWARE | PF_OutFlag_NON_PARAM_VARY) // animated patterns change over time
#define OUT_FLAGS2 (PF_OutFlag2_SUPPORTS_SMART_RENDER | PF_OutFlag2_FLOAT_COLOR_AWARE | PF_OutFlag2_SUPPORTS_THREADED_RENDERING)

// Saved-project IDs from before the Generate Maps group existed.
#define OLD(i) ((i) <= P_NORMAL ? (i) - 1 : (i) - 3)
static PF_Err ParamsSetup(PF_InData* in_data, PF_OutData* out_data) {
  PF_ParamDef def;
#define SLIDER(name, lo, hi, dflt, id) AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX(name, lo, hi, lo, hi, dflt, PF_Precision_TENTHS, 0, 0, id)
#define LAYER(name, id)   AEFX_CLR_STRUCT(def); PF_ADD_LAYER(name, PF_LayerDefault_NONE, id)
#define POINT2(name, x, y, id) AEFX_CLR_STRUCT(def); PF_ADD_POINT(name, x, y, FALSE, id)
#define CHECK(name, dflt, id) AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX(name, dflt, 0, id)
#define TOPIC(name, id)   AEFX_CLR_STRUCT(def); PF_ADD_TOPIC(name, id)
#define END(id)           AEFX_CLR_STRUCT(def); PF_END_TOPIC(id)
  TOPIC("Generate Maps", 320);
  AEFX_CLR_STRUCT(def); PF_ADD_BUTTON("Maps", "Generate Maps", 0, PF_ParamFlag_SUPERVISE, OLD(P_GENERATE));
  AEFX_CLR_STRUCT(def); PF_ADD_FLOAT_SLIDERX("Temporal Smoothing", 0, 0.9, 0, 0.9, 0.5, PF_Precision_HUNDREDTHS, 0, PF_ParamFlag_CANNOT_TIME_VARY, OLD(P_SMOOTH));
  AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Reuse Rendered Clip", TRUE, PF_ParamFlag_CANNOT_TIME_VARY, OLD(P_REUSE));
  AEFX_CLR_STRUCT(def); PF_ADD_CHECKBOXX("Delete Files If Cancelled", FALSE, PF_ParamFlag_CANNOT_TIME_VARY, OLD(P_DELETE));
  LAYER("Depth Map", OLD(P_DEPTH));
  LAYER("Normal Map", OLD(P_NORMAL));
  AEFX_CLR_STRUCT(def); def.flags = PF_ParamFlag_CANNOT_TIME_VARY;
  PF_ADD_POPUP("Use GPU", 3, 3, "OFF|ON|ON if GPU supported, CPU otherwise", 340);
  END(321);
  TOPIC("Light", OLD(P_LIGHT_TOPIC));
  AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Light Type", 3, 1, "Point|Spot|Parallel", OLD(P_TYPE));
  AEFX_CLR_STRUCT(def); PF_ADD_POINT_3D("Light Position", 25, 25, -45, OLD(P_POS)); // negative Z = toward the viewer
  AEFX_CLR_STRUCT(def); PF_ADD_POINT_3D("Light Target", 50, 50, 28, 330);
  AEFX_CLR_STRUCT(def); PF_ADD_COLOR("Color", 255, 235, 210, OLD(P_COLOR));
  SLIDER("Intensity", 0, 1000, 100, OLD(P_INTENSITY));
  AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Falloff", 3, 1, "None|Smooth|Inverse Square", OLD(P_FALLOFF));
  SLIDER("Radius", 0, 5000, 500, OLD(P_RADIUS));
  SLIDER("Falloff Distance", 1, 5000, 1000, OLD(P_FALLDIST));
  SLIDER("Cone Angle", 1, 179, 60, OLD(P_CONE));
  SLIDER("Cone Feather", 0, 100, 50, OLD(P_FEATHER));
  END(OLD(P_LIGHT_END));
  TOPIC("Surface", OLD(P_SURF_TOPIC));
  SLIDER("Depth Scale", 0, 3000, 600, OLD(P_SCALE));
  SLIDER("Normal Smoothing", 0, 50, 2, OLD(P_NSMOOTH));
  SLIDER("Ambient", 0, 200, 70, OLD(P_AMBIENT));
  SLIDER("Diffuse", 0, 400, 100, OLD(P_DIFFUSE));
  SLIDER("Specular", 0, 200, 10, OLD(P_SPEC));
  SLIDER("Roughness", 0, 100, 50, OLD(P_ROUGH));
  CHECK("Flip Normal X", FALSE, OLD(P_FLIPX));
  CHECK("Flip Normal Y", FALSE, OLD(P_FLIPY));
  CHECK("Flip Normal Z", FALSE, OLD(P_FLIPZ));
  END(OLD(P_SURF_END));
  TOPIC("Shadows", 300);
  TOPIC("Scene Shadow", 301);
  CHECK("Scene Shadows", FALSE, 82);
  SLIDER("Scene Shadow Darkness", 0, 300, 100, 303);
  SLIDER("Scene Shadow Softness", 0, 200, 20, 83);
  SLIDER("Scene Shadow Falloff", 0, 100, 0, 306);
  SLIDER("Falloff Length", 1, 5000, 500, 307);
  END(308);
  TOPIC("Additional Shadows", 309);
  for (int k = 0; k < SHADOWS; ++k) {
    char name[32];
#define NAMED(suffix) snprintf(name, sizeof(name), "Shadow %d%s", k + 1, suffix)
// Saved-project IDs. Slot 1 gets fresh ones: its old range was used by earlier controls.
#define ID(what) ((k ? 30 + k * 13 : 200) + ((what) >= S_LAYER ? (what) + 1 : (what)))
    NAMED(""); AEFX_CLR_STRUCT(def); def.flags = PF_ParamFlag_START_COLLAPSED; PF_ADD_TOPIC(name, ID(S_TOPIC));
    NAMED(" Source"); AEFX_CLR_STRUCT(def); def.flags = PF_ParamFlag_CANNOT_TIME_VARY;
    PF_ADD_POPUP(name, 6, 1, "Off|My Layer|Blinds|Window|Leaves|Caustics", ID(S_SOURCE));
    NAMED(" Layer"); AEFX_CLR_STRUCT(def); def.flags = PF_ParamFlag_SUPERVISE; PF_ADD_LAYER(name, PF_LayerDefault_NONE, ID(S_LAYER));
    NAMED(" Mask From"); AEFX_CLR_STRUCT(def); PF_ADD_POPUP(name, 2, 1, "Shape (alpha)|Dark Areas", ID(S_MODE));
    NAMED(" Position"); POINT2(name, 50, 50, ID(S_POS));
    NAMED(" Size"); SLIDER(name, 1, 400, 100, ID(S_SIZE));
    NAMED(" Rotation"); SLIDER(name, -180, 180, 0, ID(S_ROT));
    NAMED(" Distance"); SLIDER(name, 1, 95, 40, ID(S_DIST));
    NAMED(" Strength"); SLIDER(name, 0, 100, 90, ID(S_STRENGTH));
    NAMED(" Softness"); SLIDER(name, 0, 200, 8, ID(S_SOFT));
    NAMED(" Speed"); SLIDER(name, 0, 500, 100, ID(S_SPEED));
    END(ID(S_END));
  }
  END(310);
  END(311);
  AEFX_CLR_STRUCT(def); PF_ADD_POPUP("Blending Mode", 17, 1, "Linear Light (Default)|Gamma|Add|Screen|Multiply|Overlay|Soft Light|Hard Light|Lighten|Darken|"
    "Color Dodge|Color Burn|Vivid Light|Pin Light|Difference|Color|Luminosity", 322);
  AEFX_CLR_STRUCT(def); PF_ADD_POPUP("View", 3, 1, "Final|Depth|Normals", 85);
  out_data->num_params = P_COUNT;
  return PF_Err_NONE;
}

struct Image { PF_EffectWorld* world; PF_PixelFormat format; PF_LRect rect; float refW, refH; };
enum { IMAGES = 3 + SHADOWS }; // input, depth, normal, one per shadow
struct PreData { PF_LRect rect[IMAGES]; float refW[IMAGES], refH[IMAGES]; };
// A float copy of a map or mask, so it can be blurred smoothly.
struct Plane { std::vector<float> v; int w = 0, h = 0; };
// Three box blurs in each direction come close to a Gaussian, with no banding at any radius.
static void blur(Plane& p, int r) {
  if (r < 1) return;
  std::vector<float> line;
  for (int pass = 0; pass < 6; ++pass) {
    bool across = pass % 2 == 0;
    int n = across ? p.w : p.h, lines = across ? p.h : p.w, step = across ? 1 : p.w;
    line.resize(n);
    for (int l = 0; l < lines; ++l) {
      float* d = &p.v[across ? l * p.w : l];
      for (int i = 0; i < n; ++i) line[i] = d[i * step];
      auto at = [&](int i) { return line[i < 0 ? 0 : i >= n ? n - 1 : i]; };
      double sum = 0;
      for (int i = -r; i <= r; ++i) sum += at(i);
      for (int i = 0; i < n; ++i) {
        d[i * step] = (float)(sum / (2 * r + 1));
        sum += at(i + r + 1) - at(i - r);
      }
    }
  }
}
static float read(const Plane& p, float x, float y) {
  if (x < 0 || y < 0 || x > p.w - 1 || y > p.h - 1) return 0;
  int x0 = (int)x, y0 = (int)y, x1 = x0 + 1 < p.w ? x0 + 1 : x0, y1 = y0 + 1 < p.h ? y0 + 1 : y0;
  float fx = x - x0, fy = y - y0;
  float a = p.v[y0*p.w + x0] * (1 - fx) + p.v[y0*p.w + x1] * fx;
  float b = p.v[y1*p.w + x0] * (1 - fx) + p.v[y1*p.w + x1] * fx;
  return a * (1 - fy) + b * fy;
}

struct Card { bool on; V3 center; float w, h, strength, cs, sn; Plane mask; int pad; };
struct Ctx {
  Image in, depth, normal, gobo[SHADOWS]; PF_EffectWorld* out; PF_PixelFormat outFormat;
  Light light; Material mat; float dsx, dsy, width, height, scale;
  bool flipX, flipY, flipZ, linear, scene; int view; float sceneSoft;
  float sceneDark, sceneFade, sceneFadeDist;
  int blend;
  V3 shadowFrom, shadowDir; Card card[SHADOWS];
  const Plane* normals; // 3 planes, or NULL
};

// out = A, R, G, B in 0..1 (32-bit may exceed 1)
static void load(const Image& im, int x, int y, float out[4]) {
  const char* row = (const char*)im.world->data + y * im.world->rowbytes;
  if (im.format == PF_PixelFormat_ARGB128) {
    const PF_PixelFloat& p = ((const PF_PixelFloat*)row)[x];
    out[0] = p.alpha; out[1] = p.red; out[2] = p.green; out[3] = p.blue;
  } else if (im.format == PF_PixelFormat_ARGB64) {
    const PF_Pixel16& p = ((const PF_Pixel16*)row)[x];
    const float k = 1.0f / PF_MAX_CHAN16;
    out[0] = p.alpha*k; out[1] = p.red*k; out[2] = p.green*k; out[3] = p.blue*k;
  } else {
    const PF_Pixel8& p = ((const PF_Pixel8*)row)[x];
    const float k = 1.0f / 255;
    out[0] = p.alpha*k; out[1] = p.red*k; out[2] = p.green*k; out[3] = p.blue*k;
  }
}
// u, v in 0..1 across the whole layer. Returns false outside it.
static bool sample(const Ctx& c, const Image& im, float u, float v, float out[4]) {
  out[0] = out[1] = out[2] = out[3] = 0;
  if (!im.world || !im.world->data || u < 0 || v < 0 || u > 1 || v > 1) return false;
  float x = u * im.refW * c.dsx - 0.5f - im.rect.left, y = v * im.refH * c.dsy - 0.5f - im.rect.top;
  int x0 = (int)floorf(x), y0 = (int)floorf(y);
  float fx = x - x0, fy = y - y0;
  for (int j = 0; j < 2; ++j)
    for (int i = 0; i < 2; ++i) {
      int px = x0 + i, py = y0 + j;
      px = px < 0 ? 0 : px >= im.world->width ? im.world->width - 1 : px;
      py = py < 0 ? 0 : py >= im.world->height ? im.world->height - 1 : py;
      float s[4], w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
      load(im, px, py, s);
      for (int k = 0; k < 4; ++k) out[k] += s[k] * w;
    }
  return true;
}
static float depthAt(const Ctx& c, float x, float y) {
  float s[4];
  return sample(c, c.depth, x / c.width, y / c.height, s) ? s[1] : 0.5f;
}

// Each shadow is a flat card between the light and the subject. The ray from each
// pixel to the light hits it at a place that depends on depth, so the shadow wraps the shape.
static float cardShadow(const Ctx& c, const Card& k, V3 P) {
  V3 d = c.light.type == LT_PARALLEL ? c.shadowDir : c.shadowFrom - P;
  if (fabsf(d.z) < 1e-3f) return 1;
  float s = (k.center.z - P.z) / d.z;
  if (s <= 0 || (c.light.type != LT_PARALLEL && s >= 1)) return 1;
  V3 q = P + d * s;
  float dx = q.x - k.center.x, dy = q.y - k.center.y;
  float u = (dx*k.cs + dy*k.sn) / k.w + 0.5f, v = (dy*k.cs - dx*k.sn) / k.h + 0.5f;
  float alpha = read(k.mask, u * (k.mask.w - 2*k.pad) - 0.5f + k.pad, v * (k.mask.h - 2*k.pad) - 0.5f + k.pad);
  return 1 - clamp01(alpha) * k.strength;
}

static float hashf(int a, int b) {
  unsigned h = (unsigned)a * 374761393u + (unsigned)b * 668265263u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return (float)((h ^ (h >> 16)) & 0xffffff) / 16777216.f;
}
// Built-in presets, drawn into the mask (1 = blocks the light). t is in seconds.
static void pattern(Plane& m, int pad, int w, int h, int kind, float t) {
  auto put = [&](int x, int y, float a) { m.v[(size_t)(y + pad) * m.w + x + pad] = a; };
  if (kind == 5) { // leaves: swaying ellipses
    for (int i = 0; i < 170; ++i) {
      float sway = sinf(t * 1.3f + hashf(i, 5) * 6.283f);
      float cx = hashf(i, 1) * w + sway * 0.008f * w, cy = hashf(i, 2) * h + sway * 0.004f * w;
      float ang = hashf(i, 3) * 6.283f + sway * 0.15f, ra = w * (0.025f + 0.025f * hashf(i, 4)), rb = ra * 0.45f;
      float cs = cosf(ang), sn = sinf(ang);
      for (int y = (int)(cy - ra); y <= (int)(cy + ra); ++y)
        for (int x = (int)(cx - ra); x <= (int)(cx + ra); ++x) {
          if (x < 0 || y < 0 || x >= w || y >= h) continue;
          float a = ((x-cx)*cs + (y-cy)*sn) / ra, b = ((y-cy)*cs - (x-cx)*sn) / rb;
          if (a*a + b*b <= 1) put(x, y, 1);
        }
    }
    return;
  }
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      float u = (x + 0.5f) / w, v = (y + 0.5f) / h, a = 0;
      if (kind == 3) { // blinds
        float f = v * 9 + 0.06f * sinf(t * 0.8f);
        a = f - floorf(f) < 0.5f ? 1.f : 0.f;
      } else if (kind == 4) { // window frame: 2 x 3 panes
        float fu = u * 2 - floorf(u * 2), fv = v * 3 - floorf(v * 3);
        a = (fu < 0.06f || fu > 0.94f || fv < 0.08f || fv > 0.92f) ? 1.f : 0.f;
      } else { // caustics: bright lines where moving cells meet
        float px = u * 7, py = v * 7 * h / w, d1 = 9, d2 = 9;
        int ix = (int)floorf(px), iy = (int)floorf(py);
        for (int j = -1; j <= 1; ++j)
          for (int i = -1; i <= 1; ++i) {
            float ox = ix + i + 0.5f + 0.4f * sinf(t * 1.5f + 6.283f * hashf(ix+i, iy+j));
            float oy = iy + j + 0.5f + 0.4f * cosf(t * 1.5f + 6.283f * hashf(iy+j, ix+i + 91));
            float d = sqrtf((ox-px)*(ox-px) + (oy-py)*(oy-py));
            if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d;
          }
        a = clamp01((d2 - d1) * 3);
      }
      put(x, y, a);
    }
}

static float blendChannel(int mode, float a, float b) {
  float k = clamp01(b), x = clamp01(a);
  auto burn = [](float x, float k) { return k <= 0 ? 0 : 1 - fminf(1, (1 - x) / k); };
  auto dodge = [](float x, float k) { return k >= 1 ? 1 : fminf(1, x / (1 - k)); };
  switch (mode) {
    case 3: return a + b;                                               // Add
    case 4: return 1 - (1 - x) * (1 - k);                               // Screen
    case 5: return a * b;                                               // Multiply
    case 6: return x < 0.5f ? 2*x*k : 1 - 2*(1-x)*(1-k);                // Overlay
    case 8: return k < 0.5f ? 2*x*k : 1 - 2*(1-x)*(1-k);                // Hard Light
    case 9: return fmaxf(a, b);                                         // Lighten
    case 10: return fminf(a, b);                                        // Darken
    case 11: return dodge(x, k);
    case 12: return burn(x, k);
    case 13: return k < 0.5f ? burn(x, 2*k) : dodge(x, 2*k - 1);        // Vivid Light
    case 14: return k < 0.5f ? fminf(x, 2*k) : fmaxf(x, 2*k - 1);       // Pin Light
    case 15: return fabsf(x - k);                                       // Difference
    default: return k <= 0.5f ? x - (1 - 2*k)*x*(1 - x) : x + (2*k - 1)*(sqrtf(x) - x); // Soft Light
  }
}
static float lum(V3 v) { return 0.3f*v.x + 0.59f*v.y + 0.11f*v.z; }
// Colour of one picture at the brightness of another (the Color and Luminosity modes).
static V3 withLum(V3 colour, float target) {
  float d = target - lum(colour);
  return { clamp01(colour.x + d), clamp01(colour.y + d), clamp01(colour.z + d) };
}

static PF_Err renderRow(void* refcon, A_long, A_long y, A_long) {
  const Ctx& c = *(const Ctx*)refcon;
  char* row = (char*)c.out->data + y * c.out->rowbytes;
  for (int x = 0; x < c.out->width; ++x) {
    float lx = x + c.in.rect.left + 0.5f, ly = y + c.in.rect.top + 0.5f;
    float src[4] = {0,0,0,0}, m[4];
    if (x < c.in.world->width && y < c.in.world->height) load(c.in, x, y, src);
    float a = src[0], inv = a > 1e-5f ? 1 / a : 0;
    V3 base = { src[1]*inv, src[2]*inv, src[3]*inv };
    if (c.linear) base = { toLinear(base.x), toLinear(base.y), toLinear(base.z) };

    float depth = depthAt(c, lx, ly);
    V3 P = surfacePoint(lx, ly, depth, c.scale), N = {0,0,-1};
    bool has = sample(c, c.normal, lx / c.width, ly / c.height, m);
    if (has && c.normals)
      for (int k = 0; k < 3; ++k) m[k + 1] = read(c.normals[k], lx - 0.5f, ly - 0.5f);
    if (has)
      N = decodeNormal({m[1], m[2], m[3]}, c.flipX, c.flipY, c.flipZ);

    float vis = 1;
    for (const Card& k : c.card)
      if (k.on) vis *= cardShadow(c, k, P);
    float sceneVis = 1;
    if (c.scene && c.depth.world)
      sceneVis = shadow([&c](float sx, float sy) { return depthAt(c, sx, sy); }, P, c.light, c.sceneSoft, c.scale,
                    (int)c.width, (int)c.height, 32, 0.02f * c.scale, 0.3f * c.scale, c.sceneFade, c.sceneFadeDist);
    // Up to 100 the shadow removes the light; beyond that it also darkens the picture.
    vis *= 1 - (1 - sceneVis) * fminf(c.sceneDark, 1);
    float darken = 1 - (1 - sceneVis) * clamp01((c.sceneDark - 1) / 2);

    V3 r;
    bool encode = c.linear;
    if (c.view == 2) { r = {depth, depth, depth}; encode = false; }
    else if (c.view == 3) { r = {N.x*0.5f+0.5f, -N.y*0.5f+0.5f, -N.z*0.5f+0.5f}; encode = false; }
    else r = shade(base, P, N, &c.light, 1, c.mat, &vis) * darken;
    if (c.view == 1 && c.blend >= 3) { // blend a light pass over the untouched footage
      Material m2 = c.mat;
      if (c.blend == 3 || c.blend == 4 || c.blend == 11) m2.ambient = 0; // only the new light
      V3 l = shade({1, 1, 1}, P, N, &c.light, 1, m2, &vis);
      l = { toSRGB(fmaxf(l.x, 0)), toSRGB(fmaxf(l.y, 0)), toSRGB(fmaxf(l.z, 0)) };
      V3 a = { src[1]*inv, src[2]*inv, src[3]*inv };
      if (c.blend == 16) r = withLum(l, lum(a));
      else if (c.blend == 17) r = withLum(a, lum(l));
      else r = { blendChannel(c.blend, a.x, l.x), blendChannel(c.blend, a.y, l.y), blendChannel(c.blend, a.z, l.z) };
      r = r * darken;
      encode = false;
    }
    r = { fmaxf(r.x, 0), fmaxf(r.y, 0), fmaxf(r.z, 0) };
    if (encode) r = { toSRGB(r.x), toSRGB(r.y), toSRGB(r.z) };

    if (c.outFormat == PF_PixelFormat_ARGB128) {
      PF_PixelFloat& p = ((PF_PixelFloat*)row)[x];
      p.alpha = a; p.red = r.x*a; p.green = r.y*a; p.blue = r.z*a;
    } else if (c.outFormat == PF_PixelFormat_ARGB64) {
      PF_Pixel16& p = ((PF_Pixel16*)row)[x];
      const float k = (float)PF_MAX_CHAN16;
      p.alpha = (A_u_short)(clamp01(a)*k + .5f); p.red = (A_u_short)(clamp01(r.x*a)*k + .5f);
      p.green = (A_u_short)(clamp01(r.y*a)*k + .5f); p.blue = (A_u_short)(clamp01(r.z*a)*k + .5f);
    } else {
      PF_Pixel8& p = ((PF_Pixel8*)row)[x];
      p.alpha = (A_u_char)(clamp01(a)*255 + .5f); p.red = (A_u_char)(clamp01(r.x*a)*255 + .5f);
      p.green = (A_u_char)(clamp01(r.y*a)*255 + .5f); p.blue = (A_u_char)(clamp01(r.z*a)*255 + .5f);
    }
  }
  return PF_Err_NONE;
}

static int layerParam(int i) {
  return i == 0 ? P_INPUT : i == 1 ? P_DEPTH : i == 2 ? P_NORMAL : slotParam(i - 3, S_LAYER);
}
static void deletePreData(void* p) { delete (PreData*)p; }

static PF_Err PreRender(PF_InData* in_data, PF_PreRenderExtra* extra) {
  PF_Err err = PF_Err_NONE;
  PreData* pre = new PreData();
  extra->output->pre_render_data = pre;
  extra->output->delete_pre_render_data_func = deletePreData;
  for (int i = 0; i < IMAGES && !err; ++i) {
    PF_RenderRequest req = extra->input->output_request;
    req.rect.left = req.rect.top = -30000; req.rect.right = req.rect.bottom = 30000; // whole layer
    req.preserve_rgb_of_zero_alpha = FALSE;
    PF_CheckoutResult res;
    AEFX_CLR_STRUCT(res);
    ERR(extra->cb->checkout_layer(in_data->effect_ref, layerParam(i), layerParam(i), &req, in_data->current_time,
                                  in_data->time_step, in_data->time_scale, &res));
    pre->rect[i] = res.result_rect;
    pre->refW[i] = (float)res.ref_width; pre->refH[i] = (float)res.ref_height;
    if (i == 0) {
      extra->output->result_rect = res.result_rect;
      extra->output->max_result_rect = res.max_result_rect;
      extra->output->flags |= PF_RenderOutputFlag_RETURNS_EXTRA_PIXELS;
    }
  }
  return err;
}

static PF_Err SmartRender(PF_InData* in_data, PF_OutData* out_data, PF_SmartRenderExtra* extra) {
  PF_Err err = PF_Err_NONE;
  const PreData* pre = (const PreData*)extra->input->pre_render_data;
  AEGP_SuiteHandler suites(in_data->pica_basicP);
  PF_WorldSuite2* worlds = NULL;
  ERR(in_data->pica_basicP->AcquireSuite(kPFWorldSuite, kPFWorldSuiteVersion2, (const void**)&worlds));
  if (err) return err;

  Ctx c{};
  Image* images[IMAGES] = { &c.in, &c.depth, &c.normal };
  for (int k = 0; k < SHADOWS; ++k) images[3 + k] = &c.gobo[k];
  for (int i = 0; i < IMAGES && !err; ++i) {
    ERR(extra->cb->checkout_layer_pixels(in_data->effect_ref, layerParam(i), &images[i]->world));
    images[i]->rect = pre->rect[i]; images[i]->refW = pre->refW[i]; images[i]->refH = pre->refH[i];
    if (!err && images[i]->world && images[i]->world->data)
      ERR(worlds->PF_GetPixelFormat(images[i]->world, &images[i]->format));
    else images[i]->world = NULL;
  }
  ERR(extra->cb->checkout_output(in_data->effect_ref, &c.out));
  if (!err && c.out && c.in.world) ERR(worlds->PF_GetPixelFormat(c.out, &c.outFormat));

  PF_ParamDef p[P_COUNT];
  AEFX_CLR_STRUCT(p);
  for (int i = P_TYPE; i < P_COUNT && !err; ++i) {
    if (i == P_LIGHT_END || i == P_SURF_TOPIC || i == P_SURF_END || i == P_SH_TOPIC ||
        i == P_SCENE_TOPIC || i == P_MAPS_END || i == P_SCENE_END || i == P_ADD_TOPIC || i == P_ADD_END || i == P_SH_END) continue;
    if (i >= P_SLOT0 && i < P_ADD_END) {
      int what = (i - P_SLOT0) % SLOT_SIZE;
      if (what == S_TOPIC || what == S_LAYER || what == S_END) continue;
    }
    ERR(PF_CHECKOUT_PARAM(in_data, i, in_data->current_time, in_data->time_step, in_data->time_scale, &p[i]));
    if (!err) {
      PF_ParamDef copy = p[i];
      ERR(PF_CHECKIN_PARAM(in_data, &copy));
    }
  }

  if (!err && c.out && c.in.world) {
    auto num = [&p](int i) { return (float)p[i].u.fs_d.value; };
    auto on = [&p](int i) { return p[i].u.bd.value != 0; };
    auto px = [&p](int i) { return (float)FIX_2_FLOAT(p[i].u.td.x_value); };
    auto py = [&p](int i) { return (float)FIX_2_FLOAT(p[i].u.td.y_value); };
    c.dsx = (float)in_data->downsample_x.num / in_data->downsample_x.den;
    c.dsy = (float)in_data->downsample_y.num / in_data->downsample_y.den;
    c.width = c.in.refW * c.dsx; c.height = c.in.refH * c.dsy;
    c.scale = num(P_SCALE) * c.dsx;
    c.linear = p[P_BLEND].u.pd.value != 2; c.view = p[P_VIEW].u.pd.value;
    c.flipX = on(P_FLIPX); c.flipY = on(P_FLIPY); c.flipZ = on(P_FLIPZ);
    c.scene = on(P_SCENE); c.sceneSoft = num(P_SCENESOFT) * c.dsx;
    c.sceneDark = num(P_SCENEDARK) / 100;
    c.sceneFade = num(P_SCENEFALL) / 100; c.sceneFadeDist = num(P_SCENEFALLDIST) * c.dsx;
    c.blend = p[P_BLEND].u.pd.value;


    Light& l = c.light;
    int type = p[P_TYPE].u.pd.value;
    l.type = type == 2 ? LT_SPOT : type == 3 ? LT_PARALLEL : LT_POINT;
    l.falloff = (Falloff)(p[P_FALLOFF].u.pd.value - 1);
    l.pos = { (float)p[P_POS].u.point3d_d.x_value, (float)p[P_POS].u.point3d_d.y_value, (float)p[P_POS].u.point3d_d.z_value };
    l.poi = { (float)p[P_TARGET].u.point3d_d.x_value, (float)p[P_TARGET].u.point3d_d.y_value, (float)p[P_TARGET].u.point3d_d.z_value };
    PF_Pixel col = p[P_COLOR].u.cd.value;
    l.color = { col.red/255.f, col.green/255.f, col.blue/255.f };
    if (c.linear) l.color = { toLinear(l.color.x), toLinear(l.color.y), toLinear(l.color.z) };
    l.intensity = num(P_INTENSITY) / 100;
    l.radius = num(P_RADIUS) * c.dsx; l.falloffDist = num(P_FALLDIST) * c.dsx;
    l.coneDeg = num(P_CONE); l.feather = num(P_FEATHER) / 100;
    c.mat = { num(P_AMBIENT)/100, num(P_DIFFUSE)/100, num(P_SPEC)/100, num(P_ROUGH)/100 };

    // Cards sit in front of the nearest surface (z = 0), so every pixel can receive them.
    float minFront = 0.25f * c.scale + 1;
    c.shadowFrom = l.pos;
    c.shadowFrom.z = fminf(l.pos.z, -minFront);
    c.shadowDir = l.pos - l.poi;
    c.shadowDir.z = fminf(c.shadowDir.z, -minFront);
    float seconds = (float)((double)in_data->current_time / in_data->time_scale);
    for (int n = 0; n < SHADOWS; ++n) {
      Card& k = c.card[n];
      int source = p[slotParam(n, S_SOURCE)].u.pd.value;
      auto val = [&](int what) { return num(slotParam(n, what)); };
      const Image& img = c.gobo[n];
      k.strength = val(S_STRENGTH) / 100;
      if (source == 1 || k.strength <= 0 || (source == 2 && !img.world)) continue;

      // Position and Size say where the shadow lands, on whatever surface is there.
      float sx = px(slotParam(n, S_POS)), sy = py(slotParam(n, S_POS));
      V3 spot = surfacePoint(sx, sy, depthAt(c, sx, sy), c.scale);
      V3 toLight = l.type == LT_PARALLEL ? c.shadowDir : c.shadowFrom - spot;
      float cardZ = l.type == LT_PARALLEL ? -1.f : c.shadowFrom.z * val(S_DIST) / 100;
      float along = (cardZ - spot.z) / toLight.z;
      float shrink = l.type == LT_PARALLEL ? 1 : 1 - along;
      k.center = spot + toLight * along;
      float aspect = source == 2 && img.refW > 0 ? img.refH / img.refW : c.height / c.width;
      k.w = val(S_SIZE) / 100 * c.width * shrink;
      k.h = k.w * aspect;
      float angle = val(S_ROT) * 0.01745329252f;
      k.cs = cosf(angle); k.sn = sinf(angle);

      int gw = source == 2 ? (int)(img.refW * c.dsx) : (int)(c.width < 960 ? c.width : 960);
      int gh = source == 2 ? (int)(img.refH * c.dsy) : (int)(gw * aspect);
      if (gw < 1 || gh < 1 || k.w <= 0) continue;
      int r = (int)(val(S_SOFT) * c.dsx * shrink / k.w * gw * 0.5f + 0.5f);
      r = r > gw / 4 ? gw / 4 : r;
      k.pad = 3 * r + 1; // room for the soft edge to spread past the image
      k.mask.w = gw + 2 * k.pad; k.mask.h = gh + 2 * k.pad;
      k.mask.v.assign((size_t)k.mask.w * k.mask.h, 0);
      if (source == 2) {
        bool dark = p[slotParam(n, S_MODE)].u.pd.value == 2;
        float s[4];
        for (int y = 0; y < gh; ++y)
          for (int x = 0; x < gw; ++x) {
            sample(c, img, (x + 0.5f) / gw, (y + 0.5f) / gh, s);
            float a = dark ? s[0] - (0.2126f*s[1] + 0.7152f*s[2] + 0.0722f*s[3]) : s[0]; // colours are premultiplied
            k.mask.v[(size_t)(y + k.pad) * k.mask.w + x + k.pad] = a;
          }
      } else {
        pattern(k.mask, k.pad, gw, gh, source, seconds * val(S_SPEED) / 100);
      }
      blur(k.mask, r);
      k.on = true;
    }

    Plane normals[3];
    int nr = (int)(num(P_NSMOOTH) * c.dsx + 0.5f), w = (int)c.width, h = (int)c.height;
    if (!err && nr > 0 && c.normal.world && w > 0 && h > 0) {
      for (int k = 0; k < 3; ++k) { normals[k].w = w; normals[k].h = h; normals[k].v.resize((size_t)w * h); }
      float s[4];
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
          sample(c, c.normal, (x + 0.5f) / w, (y + 0.5f) / h, s);
          for (int k = 0; k < 3; ++k) normals[k].v[(size_t)y * w + x] = s[k + 1];
        }
      for (int k = 0; k < 3; ++k) blur(normals[k], nr);
      c.normals = normals;
    }
    ERR(suites.Iterate8Suite1()->iterate_generic(c.out->height, &c, renderRow));
  }
  in_data->pica_basicP->ReleaseSuite(kPFWorldSuite, kPFWorldSuiteVersion2);
  return err;
}

// The effect cannot run the models itself: it hands the job to the open Penumbra panel.
static void runScript(PF_InData* in_data, const char* script) {
  AEGP_SuiteHandler suites(in_data->pica_basicP);
  static AEGP_PluginID id = 0;
  if (!id) suites.UtilitySuite3()->AEGP_RegisterWithAEGP(NULL, "Penumbra", &id);
  suites.UtilitySuite6()->AEGP_ExecuteScript(id, script, FALSE, NULL, NULL);
}
// The script is inside the .aex. It is unpacked to the temp folder and loaded hidden.
static void runEngine(PF_InData* in_data, const char* call) {
  wchar_t path[MAX_PATH + 32] = L"";
  GetTempPathW(MAX_PATH, path);
  wcscat(path, L"Penumbra_engine.jsx");
  if (FILE* f = _wfopen(path, L"wb")) {
    fwrite(kPenumbraScript, 1, sizeof(kPenumbraScript), f);
    fclose(f);
  }
  std::string script =
    "if (!$.global.penumbraFromEffect) { $.global.penumbraHeadless = true;"
    "$.evalFile(new File(Folder.temp.fsName + '/Penumbra_engine.jsx')); $.global.penumbraHeadless = false; }"
    "if ($.global.penumbraFromEffect) {" + std::string(call) + "}";
  runScript(in_data, script.c_str());
}

static void generateMaps(PF_InData* in_data, PF_ParamDef* params[]) {
  char call[256];
  snprintf(call, sizeof(call), "app.scheduleTask('$.global.penumbraFromEffect(%s,%s,%.2f,%d)', 100, false);",
    params[P_REUSE]->u.bd.value ? "true" : "false",
    params[P_DELETE]->u.bd.value ? "true" : "false", params[P_SMOOTH]->u.fs_d.value, (int)params[P_GPU]->u.pd.value);
  runEngine(in_data, call);
}

extern "C" DllExport PF_Err PluginDataEntryFunction2(PF_PluginDataPtr inPtr, PF_PluginDataCB2 inPluginDataCallBackPtr,
    SPBasicSuite*, const char*, const char*) {
  PF_Err result = PF_Err_INVALID_CALLBACK;
  result = PF_REGISTER_EFFECT_EXT2(inPtr, inPluginDataCallBackPtr, "Penumbra", "Penumbra", "Penumbra",
                                   AE_RESERVED_INFO, "EffectMain", "https://www.adobe.com");
  return result;
}

extern "C" DllExport PF_Err EffectMain(PF_Cmd cmd, PF_InData* in_data, PF_OutData* out_data,
    PF_ParamDef* params[], PF_LayerDef* output, void* extra) {
  PF_Err err = PF_Err_NONE;
  try {
    switch (cmd) {
      case PF_Cmd_GLOBAL_SETUP:
        out_data->my_version = PF_VERSION(1, 0, 0, PF_Stage_DEVELOP, 13);
        out_data->out_flags = OUT_FLAGS;
        out_data->out_flags2 = OUT_FLAGS2;
        break;
      case PF_Cmd_USER_CHANGED_PARAM:
        if (((PF_UserChangedParamExtra*)extra)->param_index == P_GENERATE) generateMaps(in_data, params);
        {
          int changed = ((PF_UserChangedParamExtra*)extra)->param_index;
          if (changed >= P_SLOT0 && changed < P_ADD_END) {
            int slot = (changed - P_SLOT0) / SLOT_SIZE, what = (changed - P_SLOT0) % SLOT_SIZE;
            if (what == S_LAYER) { // picking a layer switches the slot to it
              params[slotParam(slot, S_SOURCE)]->u.pd.value = 2;
              params[slotParam(slot, S_SOURCE)]->uu.change_flags = PF_ChangeFlag_CHANGED_VALUE;
            }
          }
        }
        break;
      case PF_Cmd_PARAMS_SETUP: err = ParamsSetup(in_data, out_data); break;
      case PF_Cmd_SMART_PRE_RENDER: err = PreRender(in_data, (PF_PreRenderExtra*)extra); break;
      case PF_Cmd_SMART_RENDER: err = SmartRender(in_data, out_data, (PF_SmartRenderExtra*)extra); break;
      default: break;
    }
  } catch (PF_Err& thrown) { err = thrown; }
    catch (...) { err = PF_Err_INTERNAL_STRUCT_DAMAGED; }
  return err;
}
