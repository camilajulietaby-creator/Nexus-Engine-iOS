// NEXUS ENGINE - fullscreen vertex shaders, dynamic sky, reflection-probe capture and GGX prefiltering (Stage 3.2).
// UNVERIFIED until compiled by `xcrun metal` (no Metal toolchain on Linux).
#include "ShaderCommon.h"

// One triangle covering the target; uv (0,0) = top-left texel (Metal texture convention).
vertex FSOut vs_fullscreen(uint vid [[vertex_id]]) {
  float2 p = float2((vid << 1) & 2, vid & 2) * 2.0 - 1.0;
  FSOut o; o.position = float4(p, 0.0, 1.0); o.uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5); return o;
}
// Same triangle on the far plane: drawn after opaque geometry with depth test LessEqual, so only empty pixels shade.
vertex FSOut vs_sky(uint vid [[vertex_id]]) {
  float2 p = float2((vid << 1) & 2, vid & 2) * 2.0 - 1.0;
  FSOut o; o.position = float4(p, 1.0, 1.0); o.uv = float2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5); return o;
}
static float3 viewRay(float2 uv, constant FrameUniforms& f) {
  float4 w = f.invViewProj * float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 1.0, 1.0);
  return normalize(w.xyz / w.w - f.cameraPos.xyz);
}
fragment float4 fs_sky(FSOut in [[stage_in]], constant FrameUniforms& f [[buffer(1)]], texture2d<float> skyMap [[texture(11)]], sampler smp [[sampler(0)]]) {
  float3 d = viewRay(in.uv, f);
  float3 col = skyRadiance(d, f, skyMap, smp, true);
  // the far horizon fades into the fog colour so geometry and sky meet without a seam
  if (f.fogColor.w > 0.0) col = mix(col, f.fogColor.rgb, f.fogParams.w * pow(1.0 - saturate(abs(d.y) * 4.0), 4.0));
  return float4(col, 1.0);
}
// Sky probe capture: no sun disk (it would alias into the prefiltered mips; the sun is a real light already).
fragment float4 fs_sky_capture(FSOut in [[stage_in]], constant FrameUniforms& f [[buffer(1)]], texture2d<float> skyMap [[texture(11)]], sampler smp [[sampler(0)]]) {
  return float4(skyRadiance(viewRay(in.uv, f), f, skyMap, smp, false), 1.0);
}

// GGX prefiltering of a captured cube map into one face/mip of the probe (split-sum, N = V = R), with filtered
// importance sampling: each sample reads the source mip whose texel footprint matches the sample's solid angle.
struct PrefilterParams { uint face; float roughness; float sourceResolution; uint samples; };
static float radicalInverse(uint b) {
  b = (b << 16u) | (b >> 16u); b = ((b & 0x55555555u) << 1u) | ((b & 0xAAAAAAAAu) >> 1u); b = ((b & 0x33333333u) << 2u) | ((b & 0xCCCCCCCCu) >> 2u);
  b = ((b & 0x0F0F0F0Fu) << 4u) | ((b & 0xF0F0F0F0u) >> 4u); b = ((b & 0x00FF00FFu) << 8u) | ((b & 0xFF00FF00u) >> 8u); return float(b) * 2.3283064365386963e-10;
}
fragment float4 fs_prefilter(FSOut in [[stage_in]], constant PrefilterParams& p [[buffer(0)]], texturecube<float> src [[texture(0)]], sampler smp [[sampler(0)]]) {
  float3 N = cubeDir(p.face, in.uv);
  if (p.roughness <= 0.0 || p.samples <= 1) return float4(src.sample(smp, N, level(0)).rgb, 1.0);
  float a = max(p.roughness * p.roughness, 1e-3);
  float3 up = abs(N.z) < 0.999 ? float3(0, 0, 1) : float3(1, 0, 0);
  float3 T = normalize(cross(up, N)), B = cross(N, T);
  float saTexel = 4.0 * kPI / (6.0 * p.sourceResolution * p.sourceResolution);
  float3 sum = 0.0; float w = 0.0;
  for (uint i = 0; i < p.samples; i++) {
    float u1 = (float(i) + 0.5) / float(p.samples), u2 = radicalInverse(i), phi = 2.0 * kPI * u2;
    float cosT = sqrt((1.0 - u1) / (1.0 + (a * a - 1.0) * u1)), sinT = sqrt(1.0 - cosT * cosT);
    float3 H = T * (sinT * cos(phi)) + B * (sinT * sin(phi)) + N * cosT;
    float3 L = 2.0 * dot(N, H) * H - N; float NoL = dot(N, L);
    if (NoL <= 0.0) continue;
    float NoH = saturate(dot(N, H)), pdf = D_GGX(NoH, a) * 0.25;        // NoH/(4 VoH) with V = N
    float saSample = 1.0 / (float(p.samples) * pdf + 1e-4);
    float lod = max(0.5 * log2(saSample / saTexel) + 1.0, 0.0);
    sum += src.sample(smp, L, level(lod)).rgb * NoL; w += NoL;
  }
  return float4(sum / max(w, 1e-4), 1.0);
}
