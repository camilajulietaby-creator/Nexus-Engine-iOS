// NEXUS ENGINE - shared Metal declarations (Stage 3.2). Mirrors engine/render/GpuTypes.h, Lighting.h, Material.h.
// UNVERIFIED until compiled by `xcrun metal` (CI job / platform/macos/MetalRenderTests); no Metal toolchain on Linux.
#pragma once
#include <metal_stdlib>
using namespace metal;

struct FrameUniforms {
  float4x4 viewProj, view, proj, invViewProj, prevViewProj, invProj;
  float4 cameraPos;     // xyz, w = near
  float4 cameraParams;  // far, time, render width, render height
  float4 sunDir;        // toward the sun, w = disk size
  float4 sunColor;      // rgb, w = sky intensity
  float4 skyZenith;     // rgb, w = ambient intensity
  float4 skyHorizon;    // rgb, w = 1 if equirect sky map bound
  float4 groundColor;   // rgb, w = sky probe mip count (0 = analytic ambient)
  float4 fogColor;      // rgb, w = density
  float4 fogParams;     // height falloff, height offset, start distance, max opacity
  uint4  counts;        // directional lights, total lights, shadow filter (0 off,1 hard,2 pcf3x3,3 poisson), frame
  float4 cascadeSplits;
  float4 shadowParams;  // 1/atlas size, filter radius (texels), cascade blend, max distance
  float4 aoParams;      // ssao on, specular occlusion, probe intensity, -
  float4 renderParams;  // 1/w, 1/h, -, -
  float4 cloudParams;   // Stage 9.4: cloud coverage, cloud darkness, cloud drift time (s), star intensity
  float4 moonDir;       // Stage 9.4: toward the moon, w = intensity (0 = none)
  float4 windParams;    // Stage 9.4: cos(direction), sin(direction), global strength, speed
  float4 waterParams;   // Stage 9.5: planar reflection bound, refraction bound, reflection strength, refraction strength
  float4 waterRipples[8];   // Water phase 3: interaction ripples (x, z, age, amplitude)
  float4 waterCaustics;     // Water phase 4: enabled, water level (world y), strength, -
};
// Stage 9.4 vertex wind (UNVERIFIED, no Metal toolchain here). meta.w bit 1 = sway, bits 16..23 = amount * 64. The same function MUST run in the depth pre-pass and the main pass (the lighting
// pass depth-tests against the pre-pass) -- the shadow pass does not get frame uniforms and keeps the rest pose (documented limitation).
inline float3 nxWindOffset(float3 localPos, float4x4 model, uint metaW, constant FrameUniforms& f) {
  if ((metaW & 2u) == 0u || f.windParams.z <= 0.0) return float3(0.0);
  const float amount = float((metaW >> 16) & 255u) * (1.0 / 64.0);
  const float h = max(localPos.y, 0.0) * length(model[1].xyz);                         // height above the root in world metres
  const float3 root = model[3].xyz; const float t = f.cameraParams.y * f.windParams.w;
  const float gust = sin(t * 1.7 + dot(root.xz, float2(0.35, 0.21))) * 0.6 + sin(t * 3.1 + root.x * 0.9 + root.z * 0.7) * 0.4;
  const float bend = min(h * h * 0.012, 0.25 * h) * f.windParams.z * amount * (0.6 + 0.4 * gust);
  const float flutter = sin(t * 7.0 + localPos.x * 5.0 + localPos.z * 4.0) * 0.015 * h * f.windParams.z * amount;   // small leaf flutter, perpendicular to the wind
  return float3(f.windParams.x * bend - f.windParams.y * flutter, 0.0, f.windParams.y * bend + f.windParams.x * flutter);
}
struct InstanceGPU { float4x4 model; float4x4 normalMat; uint4 meta; uint4 lights; };   // meta: material, tangent sign bits, count|probe<<8, flags
struct MaterialParams { float4 baseColor; float4 emissive; float4 mrsn; float4 aoClip; float4 uvTransform; uint4 flags; };
struct LightGPU { float4 positionRange, directionType, color, spot, shadow; };
struct ShadowViewGPU { float4x4 viewProj; float4 atlasRect; float4 params; };
struct ProbeGPU { float4 position, boxMin, boxMax; };

constant uint kPackedORM = 1u, kNormalGreenDown = 2u, kUnlit = 4u, kHasNormalMap = 8u, kMetalRoughGB = 128u, kWater = 256u, kSplat = 512u;   // kWater: Stage 9.4, UNVERIFIED
enum : uint { kSlotBase = 0, kSlotNormal = 1, kSlotMetal = 2, kSlotRough = 3, kSlotAO = 4, kSlotEmissive = 5 };
constant float kPI = 3.14159265358979;
constant float kMinRoughness = 0.045;

// ---------------------------------------------------------------- BRDF (engine/render/BRDF.h)
static inline float D_GGX(float NoH, float a) { float a2 = a * a; float f = (NoH * a2 - NoH) * NoH + 1.0; return a2 / (kPI * f * f); }
static inline float V_SmithGGXCorrelated(float NoV, float NoL, float a) {
  float a2 = a * a;
  float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
  float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
  return 0.5 / max(gv + gl, 1e-5);
}
static inline float3 F_Schlick(float3 f0, float VoH) { float f = pow(1.0 - VoH, 5.0); return f0 + (1.0 - f0) * f; }
static inline float luminance(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
static inline float3 linearToSRGB(float3 c) { return select(1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055, c * 12.92, c <= 0.0031308); }
static inline float3 srgbToLinear(float3 c) { return select(pow((c + 0.055) / 1.055, 2.4), c / 12.92, c <= 0.04045); }
static inline float ign(float2 pixel) { return fract(52.9829189 * fract(dot(pixel, float2(0.06711056, 0.00583715)))); }   // interleaved gradient noise

// ---------------------------------------------------------------- lights (engine/render/Lighting.h)
static inline float distanceAttenuation(float d, float range) {
  if (d >= range) return 0.0;
  float x = d / range; float w = saturate(1.0 - x * x * x * x); return (w * w) / (d * d + 1.0);
}
static inline float spotAttenuation(float cosAngle, float cosOuter, float invDelta) { float t = saturate((cosAngle - cosOuter) * invDelta); return t * t; }
static inline uint cubeFace(float3 d) {
  float3 a = abs(d);
  if (a.x >= a.y && a.x >= a.z) return d.x >= 0 ? 0u : 1u;
  if (a.y >= a.z) return d.y >= 0 ? 2u : 3u;
  return d.z >= 0 ? 4u : 5u;
}
// Cube face frames (lighting::cubeFaceBasis): direction of face texel uv.
static inline float3 cubeDir(uint face, float2 uv) {
  float2 st = uv * 2.0 - 1.0;
  float3 f, r, u;
  switch (face) {
    case 0: f = float3(1, 0, 0);  r = float3(0, 0, -1); u = float3(0, 1, 0);  break;
    case 1: f = float3(-1, 0, 0); r = float3(0, 0, 1);  u = float3(0, 1, 0);  break;
    case 2: f = float3(0, 1, 0);  r = float3(1, 0, 0);  u = float3(0, 0, -1); break;
    case 3: f = float3(0, -1, 0); r = float3(1, 0, 0);  u = float3(0, 0, 1);  break;
    case 4: f = float3(0, 0, 1);  r = float3(1, 0, 0);  u = float3(0, 1, 0);  break;
    default: f = float3(0, 0, -1); r = float3(-1, 0, 0); u = float3(0, 1, 0); break;
  }
  return normalize(f + st.x * r - st.y * u);
}
// Octahedral normal encoding for the SSR G-buffer (RGBA8).
static inline float2 octEncode(float3 n) {
  n /= (abs(n.x) + abs(n.y) + abs(n.z));
  float2 e = n.z >= 0 ? n.xy : (1.0 - abs(n.yx)) * select(float2(-1.0), float2(1.0), n.xy >= 0.0);
  return e * 0.5 + 0.5;
}
static inline float3 octDecode(float2 e) {
  e = e * 2.0 - 1.0; float3 n = float3(e, 1.0 - abs(e.x) - abs(e.y));
  float t = saturate(-n.z); n.xy += select(float2(t), float2(-t), n.xy >= 0.0);
  return normalize(n);
}

// ---------------------------------------------------------------- sky (engine/render/Sky.h)
static inline float3 equirect(texture2d<float> map, sampler s, float3 d) {
  float u = atan2(d.x, -d.z) / (2.0 * kPI) + 0.5, v = acos(clamp(d.y, -1.0, 1.0)) / kPI;
  return map.sample(s, float2(u, v), level(0)).rgb;   // sRGB texture: already linear
}
// ---- Stage 9.4 procedural sky layers (clouds, moon, stars). UNVERIFIED Metal: never compiled here.
static inline float hash21(float2 p) { p = fract(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
static inline float vnoise2(float2 p) { float2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash21(i), hash21(i + float2(1, 0)), f.x), mix(hash21(i + float2(0, 1)), hash21(i + float2(1, 1)), f.x), f.y); }
static inline float cloudDensity(float2 p, float coverage) {
  float n = 0.0, a = 0.5; for (int i = 0; i < 4; i++) { n += a * vnoise2(p); p = p * 2.03 + 17.0; a *= 0.5; }
  float thr = 1.0 - coverage; return smoothstep(thr - 0.08, thr + 0.22, n);
}
static inline float3 skyLayers(float3 d, float3 col, constant FrameUniforms& f, bool withSun) {
  float day = saturate(f.sunDir.y * 4.0 + 0.3);
  if (withSun && d.y > 0.0) {                                              // stars + moon only in the main view (not in probe captures)
    float night = (1.0 - day) * f.cloudParams.w;
    if (night > 0.0) {                                                     // round little points: a star sits at a jittered spot inside its cell and fades out with distance from it
      float3 q = d * 260.0, cell = floor(q); float h = hash21(cell.xy + cell.z * 7.0);
      if (h > 0.9955) { float3 jit = float3(hash21(cell.yz + 3.1), hash21(cell.zx + 5.7), hash21(cell.xy + 9.3)) * 0.5 + 0.25;
        float r = length(q - (cell + jit)); float rad = 0.10 + 0.16 * hash21(cell.xz + 1.7);
        float tw = 0.75 + 0.25 * sin(f.cloudParams.z * (1.5 + 3.0 * h) + h * 200.0);
        col += smoothstep(rad, 0.0, r) * night * tw * (0.5 + 0.5 * hash21(cell.yz)) * saturate(d.y * 4.0); } }
    if (f.moonDir.w > 0.0) { float cm = dot(d, normalize(f.moonDir.xyz)); float disk = smoothstep(0.99985, 0.99992, cm); col += float3(0.85, 0.9, 1.0) * disk * f.moonDir.w * 6.0 * (1.0 - 0.9 * f.cloudParams.x); }
  }
  float cov = f.cloudParams.x;
  if (cov > 0.01 && d.y > 0.02) {
    float2 uv = d.xz / (d.y + 0.2) * 1.6 + float2(f.cloudParams.z * 0.02, f.cloudParams.z * 0.008);
    float c = cloudDensity(uv, cov) * saturate(d.y * 5.0);
    float lit = saturate(0.35 + 0.65 * saturate(f.sunDir.y + 0.2)) * (1.0 - 0.7 * f.cloudParams.y);
    float3 cc = (f.skyZenith.rgb * 0.8 + f.sunColor.rgb * 0.15) * lit + f.skyHorizon.rgb * 0.2;
    col = mix(col, cc, c * (0.55 + 0.4 * cov));
  }
  return col;
}
// Sun: a physically-shaped disc (limb darkening, warm rim, anti-aliased edge) + inner glow + wide warm halo. f.sunDir.w scales the angular
// radius (0.27 deg x size). The disc is only drawn where the sun disc itself is visible (not in the reflection-probe capture, where it would
// alias into the prefiltered mips: the sun light's representative-point specular covers reflections); the halo is smooth and is always added.
static inline float3 sunLayer(float3 d, constant FrameUniforms& f, float t, bool withDisc) {
  const float cosT = dot(d, f.sunDir.xyz); if (cosT <= 0.0) return float3(0.0);
  const float R = 0.0047 * max(f.sunDir.w, 0.1);                       // angular radius in radians
  const float x = length(cross(d, f.sunDir.xyz)) / R;                  // 0 = centre of the disc, 1 = limb (sin of the angle: stable near 0)
  const float cloud = f.cloudParams.x;
  const float3 warm = float3(1.0, 0.80, 0.58);
  float3 sun = float3(0.0);
  const float glow = exp(-x * 0.9) * 0.55 + exp(-x * 0.18) * 0.16;     // inner glow hugging the disc + broader corona
  const float halo = 0.30 / (1.0 + (x * x) * 0.035);                   // long inverse-square halo (warm)
  sun += mix(float3(1.0), warm, saturate(x * 0.15)) * (glow + halo) * (1.0 - 0.6 * cloud);
  if (withDisc) {
    const float aa = max(fwidth(x), 1e-3);
    const float edge = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, x);
    const float mu = sqrt(saturate(1.0 - x * x));
    const float3 limb = saturate(1.0 - float3(0.42, 0.68, 0.90) * (1.0 - mu));   // blue darkens most at the limb: white-hot centre, golden rim
    sun += limb * edge * 60.0 * (1.0 - 0.95 * cloud);
  }
  const float horizon = withDisc ? smoothstep(-0.0015, 0.0015, t) : saturate(t * 8.0 + 1.0);   // the horizon cuts the disc
  return f.sunColor.rgb * sun * horizon;
}
static inline float3 skyRadiance(float3 d, constant FrameUniforms& f, texture2d<float> map, sampler s, bool withSun) {
  float3 col;
  if (f.skyHorizon.w > 0.5) col = equirect(map, s, d) * f.sunColor.w;
  else {
    float t = d.y;
    col = t >= 0 ? mix(f.skyHorizon.rgb, f.skyZenith.rgb, pow(saturate(t), 0.45))
                 : mix(f.skyHorizon.rgb, f.groundColor.rgb, saturate(-t * 4.0));
    float cosT = dot(d, f.sunDir.xyz);
    const float g = 0.76;                                          // Henyey-Greenstein Mie halo around the sun
    float mie = (1.0 - g * g) / (4.0 * kPI * pow(max(1e-4, 1.0 + g * g - 2.0 * g * cosT), 1.5));
    col += f.sunColor.rgb * mie * 0.025 * saturate(t * 8.0 + 1.0);
    col += sunLayer(d, f, t, withSun);
    col = skyLayers(d, col, f, withSun);
  }
  return col;
}
static inline float3 applyFog(float3 color, float3 P, constant FrameUniforms& f, float alpha) {
  float density = f.fogColor.w; if (density <= 0.0) return color;
  float3 V = P - f.cameraPos.xyz; float dist = length(V); float d = max(0.0, dist - f.fogParams.z);
  if (d <= 0.0) return color;
  float k = max(f.fogParams.x, 1e-4), h0 = f.cameraPos.y - f.fogParams.y, h1 = P.y - f.fogParams.y;
  float dh = k * (h1 - h0);
  float fh = abs(dh) > 1e-4 ? (exp(-k * h0) - exp(-k * h1)) / dh : exp(-k * h0);   // exponential height fog line integral
  float amount = min(1.0 - exp(-density * d * max(fh, 0.0)), f.fogParams.w);
  float3 fogC = f.fogColor.rgb + f.sunColor.rgb * pow(saturate(dot(V / max(dist, 1e-4), f.sunDir.xyz)), 8.0) * 0.15;   // sun in-scatter
  return mix(color, fogC * alpha, amount);
}

struct FSOut { float4 position [[position]]; float2 uv; };
