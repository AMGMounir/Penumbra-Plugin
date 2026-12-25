// AE space: +x right, +y down, +z away from viewer. RGB is straight (unpremultiplied).
#pragma once
#include <math.h>

struct V3 { float x, y, z; };
inline V3 operator+(V3 a, V3 b){ return {a.x+b.x, a.y+b.y, a.z+b.z}; }
inline V3 operator-(V3 a, V3 b){ return {a.x-b.x, a.y-b.y, a.z-b.z}; }
inline V3 operator*(V3 a, float s){ return {a.x*s, a.y*s, a.z*s}; }
inline V3 mul(V3 a, V3 b){ return {a.x*b.x, a.y*b.y, a.z*b.z}; }
inline float dot(V3 a, V3 b){ return a.x*b.x + a.y*b.y + a.z*b.z; }
inline V3 norm(V3 a){ float l = sqrtf(dot(a,a)); return l > 1e-6f ? a*(1/l) : V3{0,0,-1}; }

enum LightType { LT_PARALLEL, LT_POINT, LT_SPOT };
enum Falloff { FALL_NONE, FALL_SMOOTH, FALL_INVSQ };
struct Light {
  LightType type; Falloff falloff;
  V3 pos, poi, color;
  float intensity, radius, falloffDist, coneDeg, feather; // feather 0..1
};
struct Material { float ambient, diffuse, specular, roughness; };

inline float clamp01(float v){ return v < 0 ? 0 : v > 1 ? 1 : v; }
inline float toLinear(float c){ return c <= 0.04045f ? c/12.92f : powf((c+0.055f)/1.055f, 2.4f); }
inline float toSRGB(float c){ return c <= 0.0031308f ? c*12.92f : 1.055f*powf(c, 1/2.4f)-0.055f; }

// Map is OpenGL style: R right, G up, B toward viewer.
inline V3 decodeNormal(V3 m, bool fx, bool fy, bool fz){
  V3 n = { m.x*2-1, -(m.y*2-1), -(m.z*2-1) };
  if (fx) n.x = -n.x;
  if (fy) n.y = -n.y;
  if (fz) n.z = -n.z;
  return norm(n);
}
// depth: 1 = near, 0 = far
inline V3 surfacePoint(float x, float y, float depth, float scale){ return {x, y, (1-depth)*scale}; }

inline float attenuation(const Light& l, float d){
  if (l.falloff == FALL_SMOOTH) {
    float t = clamp01((d - l.radius) / fmaxf(l.falloffDist, 1e-3f));
    return 1 - t*t*(3 - 2*t);
  }
  if (l.falloff == FALL_INVSQ) { float r = l.radius / fmaxf(fmaxf(d, l.radius), 1e-3f); return r*r; }
  return 1;
}
inline float spotFactor(const Light& l, V3 toLight){
  float c = dot(toLight*-1, norm(l.poi - l.pos));
  float half = l.coneDeg * 0.5f * 0.01745329252f;
  float outer = cosf(half), inner = cosf(half * (1 - l.feather));
  if (inner - outer < 1e-5f) return c >= outer ? 1.f : 0.f;
  float t = clamp01((c - outer) / (inner - outer));
  return t*t*(3 - 2*t);
}

// Screen-space cast shadow: 1 = lit, 0 = blocked. depthAt(x, y) returns 1 = near, 0 = far,
// in the same pixel units as P. Only surfaces visible in the frame can cast.
template <class Depth>
inline float shadowRay(const Depth& depthAt, V3 P, V3 target, float scale,
                       int width, int height, int steps, float bias, float thickness, float fade = 0, float fadeDist = 1){
  V3 d = target - P;
  for (int i = 1; i <= steps; ++i) {
    float t = (float)i / steps;
    V3 p = P + d*(t*t); // denser samples near the surface
    if (p.x < 0 || p.y < 0 || p.x > width-1 || p.y > height-1) break;
    float behind = p.z - (1 - depthAt(p.x, p.y))*scale;
    if (behind > bias && behind < thickness) return fade * clamp01(sqrtf(dot(d, d))*t*t / fmaxf(fadeDist, 1));
  }
  return 1;
}
// softness = size of the light in pixels; 0 gives a hard shadow.
template <class Depth>
inline float shadow(const Depth& depthAt, V3 P, const Light& l, float softness, float scale,
                    int width, int height, int steps, float bias, float thickness, float fade = 0, float fadeDist = 1){
  V3 target = l.type == LT_PARALLEL ? P + norm(l.pos - l.poi)*(float)(width + height) : l.pos;
  if (softness <= 0) return shadowRay(depthAt, P, target, scale, width, height, steps, bias, thickness, fade, fadeDist);
  const float o[4][2] = {{-1,-.3f},{.3f,-1},{1,.3f},{-.3f,1}};
  float sum = 0;
  for (int i = 0; i < 4; ++i)
    sum += shadowRay(depthAt, P, target + V3{o[i][0]*softness, o[i][1]*softness, 0}, scale,
                     width, height, steps, bias, thickness, fade, fadeDist);
  return sum * 0.25f;
}

// base must be linear; result is linear and unclamped.
inline V3 shade(V3 base, V3 P, V3 N, const Light* lights, int count, const Material& m, const float* visibility = 0){
  V3 diff = {m.ambient, m.ambient, m.ambient}, spec = {0,0,0};
  const V3 view = {0,0,-1};
  float shininess = powf(2.f, 10*(1 - clamp01(m.roughness)) + 1);
  for (int i = 0; i < count; ++i) {
    const Light& l = lights[i];
    V3 delta = l.pos - (l.type == LT_PARALLEL ? l.poi : P);
    V3 L = norm(delta);
    float a = l.intensity;
    if (l.type != LT_PARALLEL) a *= attenuation(l, sqrtf(dot(delta, delta)));
    if (l.type == LT_SPOT) a *= spotFactor(l, L);
    if (visibility) a *= visibility[i];
    float nl = fmaxf(dot(N, L), 0);
    diff = diff + l.color * (a * nl * m.diffuse);
    if (nl > 0) spec = spec + l.color * (a * m.specular * powf(fmaxf(dot(N, norm(L + view)), 0), shininess));
  }
  return mul(base, diff) + spec;
}
