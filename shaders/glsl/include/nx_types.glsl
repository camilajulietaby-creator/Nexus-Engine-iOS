// NEXUS ENGINE - Vulkan GLSL 450: shared structs, resource declarations and helpers (single source, no duplicated layouts).
// Mirrors platform/ios/App/ShaderCommon.h and engine/render/GpuTypes.h. Every member is a vec4 / mat4 / uvec4 row so std140 == std430 == the C++ layout.
// Descriptor mapping (see shaders/glsl/README.md): set 0 = vertex-stage buffers (binding = Metal vertex buffer slot), set 1 = fragment-stage buffers (binding = fragment
// buffer slot), set 2 = fragment textures (binding = texture slot), set 3 = fragment samplers (binding = sampler slot). Compute: set 0, binding = buffer slot.
#ifndef NX_TYPES_GLSL
#define NX_TYPES_GLSL

#if defined(GL_VERTEX_SHADER) || defined(GL_COMPUTE_SHADER)
#define NX_SET_BUF 0
#else
#define NX_SET_BUF 1
#endif
#define NX_SET_TEX 2
#define NX_SET_SMP 3

const uint kBufVertices = 0u, kBufFrame = 1u, kBufInstances = 2u, kBufMaterials = 3u, kBufProbes = 4u, kBufLights = 5u, kBufShadowViews = 6u, kBufShadowView = 7u, kBufSkinVerts = 8u, kBufBones = 9u;
const uint kTexDFG = 6u, kTexShadowAtlas = 7u, kTexLocalProbe = 8u, kTexSkyProbe = 9u, kTexSSAO = 10u, kTexSkyMap = 11u, kTexPlanar = 12u, kTexRefract = 13u;

struct FrameUniforms {
  mat4 viewProj, view, proj, invViewProj, prevViewProj, invProj;
  vec4 cameraPos;      // xyz, w = near
  vec4 cameraParams;   // far, time, render width, render height
  vec4 sunDir;         // toward the sun, w = disk size
  vec4 sunColor;       // rgb, w = sky intensity
  vec4 skyZenith;      // rgb, w = ambient intensity
  vec4 skyHorizon;     // rgb, w = 1 if equirect sky map bound
  vec4 groundColor;    // rgb, w = sky probe mip count (0 = analytic ambient)
  vec4 fogColor;       // rgb, w = density
  vec4 fogParams;      // height falloff, height offset, start distance, max opacity
  uvec4 counts;        // directional lights, total lights, shadow filter (0 off,1 hard,2 pcf3x3,3 poisson), frame
  vec4 cascadeSplits;
  vec4 shadowParams;   // 1/atlas size, filter radius (texels), cascade blend, max distance
  vec4 aoParams;       // ssao on, specular occlusion, probe intensity, -
  vec4 renderParams;   // 1/w, 1/h, -, -
  vec4 cloudParams;    // cloud coverage, cloud darkness, cloud drift time (s), star intensity
  vec4 moonDir;        // toward the moon, w = intensity (0 = none)
  vec4 windParams;     // cos(direction), sin(direction), global strength, speed
  vec4 waterParams;    // planar reflection bound, refraction bound, reflection strength, refraction strength
  vec4 waterRipples[8];// interaction ripples (x, z, age, amplitude)
  vec4 waterCaustics;  // enabled, water level (world y), strength, -
};
struct InstanceGPU { mat4 model; mat4 normalMat; uvec4 meta; uvec4 lights; };   // meta: material, tangent sign bits, count|probe<<8, flags
struct MaterialParams { vec4 baseColor; vec4 emissive; vec4 mrsn; vec4 aoClip; vec4 uvTransform; uvec4 flags; };
struct LightGPU { vec4 positionRange, directionType, color, spot, shadow; };
struct ShadowViewGPU { mat4 viewProj; vec4 atlasRect; vec4 params; };
struct ProbeGPU { vec4 position, boxMin, boxMax; };

const uint kPackedORM = 1u, kNormalGreenDown = 2u, kUnlit = 4u, kHasNormalMap = 8u, kMetalRoughGB = 128u, kWater = 256u, kSplat = 512u;
const uint kSlotBase = 0u, kSlotNormal = 1u, kSlotMetal = 2u, kSlotRough = 3u, kSlotAO = 4u, kSlotEmissive = 5u;
const float kPI = 3.14159265358979;
const float kMinRoughness = 0.045;

// ---- MSL -> GLSL helpers
float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec2 saturate(vec2 x) { return clamp(x, vec2(0.0), vec2(1.0)); }
vec3 saturate(vec3 x) { return clamp(x, vec3(0.0), vec3(1.0)); }
vec4 saturate(vec4 x) { return clamp(x, vec4(0.0), vec4(1.0)); }
float fmodf(float x, float y) { return x - y * trunc(x / y); }   // MSL fmod (truncating), GLSL mod() floors

// ---- frame uniforms: always at slot kBufFrame (1) of the stage's buffer set (vertex: set 0, fragment: set 1, compute: unused)
#ifndef NX_NO_FRAME
layout(std140, set = NX_SET_BUF, binding = 1) uniform NxFrameBlock { FrameUniforms f; };
#endif

// ---------------------------------------------------------------- BRDF (engine/render/BRDF.h)
float D_GGX(float NoH, float a) { float a2 = a * a; float d = (NoH * a2 - NoH) * NoH + 1.0; return a2 / (kPI * d * d); }
float V_SmithGGXCorrelated(float NoV, float NoL, float a) {
  float a2 = a * a;
  float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
  float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
  return 0.5 / max(gv + gl, 1e-5);
}
vec3 F_Schlick(vec3 f0, float VoH) { float p = pow(1.0 - VoH, 5.0); return f0 + (1.0 - f0) * p; }
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 linearToSRGB(vec3 c) { return mix(1.055 * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055, c * 12.92, lessThanEqual(c, vec3(0.0031308))); }
vec3 srgbToLinear(vec3 c) { return mix(pow((c + 0.055) / 1.055, vec3(2.4)), c / 12.92, lessThanEqual(c, vec3(0.04045))); }
float ign(vec2 pixel) { return fract(52.9829189 * fract(dot(pixel, vec2(0.06711056, 0.00583715)))); }   // interleaved gradient noise

// ---------------------------------------------------------------- lights (engine/render/Lighting.h)
float distanceAttenuation(float d, float range) {
  if (d >= range) return 0.0;
  float x = d / range; float w = saturate(1.0 - x * x * x * x); return (w * w) / (d * d + 1.0);
}
float spotAttenuation(float cosAngle, float cosOuter, float invDelta) { float t = saturate((cosAngle - cosOuter) * invDelta); return t * t; }
uint cubeFace(vec3 d) {
  vec3 a = abs(d);
  if (a.x >= a.y && a.x >= a.z) return d.x >= 0.0 ? 0u : 1u;
  if (a.y >= a.z) return d.y >= 0.0 ? 2u : 3u;
  return d.z >= 0.0 ? 4u : 5u;
}
vec3 cubeDir(uint face, vec2 uv) {
  vec2 st = uv * 2.0 - 1.0;
  vec3 fw, r, u;
  switch (face) {
    case 0u: fw = vec3(1, 0, 0);  r = vec3(0, 0, -1); u = vec3(0, 1, 0);  break;
    case 1u: fw = vec3(-1, 0, 0); r = vec3(0, 0, 1);  u = vec3(0, 1, 0);  break;
    case 2u: fw = vec3(0, 1, 0);  r = vec3(1, 0, 0);  u = vec3(0, 0, -1); break;
    case 3u: fw = vec3(0, -1, 0); r = vec3(1, 0, 0);  u = vec3(0, 0, 1);  break;
    case 4u: fw = vec3(0, 0, 1);  r = vec3(1, 0, 0);  u = vec3(0, 1, 0);  break;
    default: fw = vec3(0, 0, -1); r = vec3(-1, 0, 0); u = vec3(0, 1, 0); break;
  }
  return normalize(fw + st.x * r - st.y * u);
}
vec2 octEncode(vec3 n) {
  n /= (abs(n.x) + abs(n.y) + abs(n.z));
  vec2 e = n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * mix(vec2(-1.0), vec2(1.0), greaterThanEqual(n.xy, vec2(0.0)));
  return e * 0.5 + 0.5;
}
vec3 octDecode(vec2 e) {
  e = e * 2.0 - 1.0; vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
  float t = saturate(-n.z); n.xy += mix(vec2(t), vec2(-t), greaterThanEqual(n.xy, vec2(0.0)));
  return normalize(n);
}

// ---------------------------------------------------------------- vertex wind (same function in depth pre-pass and main pass)
#if defined(GL_VERTEX_SHADER) && !defined(NX_NO_FRAME)
vec3 nxWindOffset(vec3 localPos, mat4 model, uint metaW) {
  if ((metaW & 2u) == 0u || f.windParams.z <= 0.0) return vec3(0.0);
  float amount = float((metaW >> 16) & 255u) * (1.0 / 64.0);
  float h = max(localPos.y, 0.0) * length(model[1].xyz);
  vec3 root = model[3].xyz; float t = f.cameraParams.y * f.windParams.w;
  float gust = sin(t * 1.7 + dot(root.xz, vec2(0.35, 0.21))) * 0.6 + sin(t * 3.1 + root.x * 0.9 + root.z * 0.7) * 0.4;
  float bend = min(h * h * 0.012, 0.25 * h) * f.windParams.z * amount * (0.6 + 0.4 * gust);
  float flutter = sin(t * 7.0 + localPos.x * 5.0 + localPos.z * 4.0) * 0.015 * h * f.windParams.z * amount;
  return vec3(f.windParams.x * bend - f.windParams.y * flutter, 0.0, f.windParams.y * bend + f.windParams.x * flutter);
}
#endif
#endif
