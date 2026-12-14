#version 450
#extension GL_GOOGLE_include_directive : require
// fs_prefilter: GGX prefiltering of a captured cube map into one face/mip (split-sum, N = V = R), filtered importance sampling.
#define NX_NO_FRAME
#include "nx_types.glsl"
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
layout(std140, set = 1, binding = 0) uniform NxPrefilterParams { uint face; float roughness; float sourceResolution; uint samples; } p;
layout(set = 2, binding = 0) uniform textureCube src;
layout(set = 3, binding = 0) uniform sampler smp;
float radicalInverse(uint b) {
  b = (b << 16u) | (b >> 16u); b = ((b & 0x55555555u) << 1u) | ((b & 0xAAAAAAAAu) >> 1u); b = ((b & 0x33333333u) << 2u) | ((b & 0xCCCCCCCCu) >> 2u);
  b = ((b & 0x0F0F0F0Fu) << 4u) | ((b & 0xF0F0F0F0u) >> 4u); b = ((b & 0x00FF00FFu) << 8u) | ((b & 0xFF00FF00u) >> 8u); return float(b) * 2.3283064365386963e-10;
}
void main() {
  vec3 N = cubeDir(p.face, vUV);
  if (p.roughness <= 0.0 || p.samples <= 1u) { outColor = vec4(textureLod(samplerCube(src, smp), N, 0.0).rgb, 1.0); return; }
  float a = max(p.roughness * p.roughness, 1e-3);
  vec3 up = abs(N.z) < 0.999 ? vec3(0, 0, 1) : vec3(1, 0, 0);
  vec3 T = normalize(cross(up, N)), B = cross(N, T);
  float saTexel = 4.0 * kPI / (6.0 * p.sourceResolution * p.sourceResolution);
  vec3 sum = vec3(0.0); float w = 0.0;
  for (uint i = 0u; i < p.samples; i++) {
    float u1 = (float(i) + 0.5) / float(p.samples), u2 = radicalInverse(i), phi = 2.0 * kPI * u2;
    float cosT = sqrt((1.0 - u1) / (1.0 + (a * a - 1.0) * u1)), sinT = sqrt(1.0 - cosT * cosT);
    vec3 H = T * (sinT * cos(phi)) + B * (sinT * sin(phi)) + N * cosT;
    vec3 L = 2.0 * dot(N, H) * H - N; float NoL = dot(N, L);
    if (NoL <= 0.0) continue;
    float NoH = saturate(dot(N, H)), pdf = D_GGX(NoH, a) * 0.25;
    float saSample = 1.0 / (float(p.samples) * pdf + 1e-4);
    float lod = max(0.5 * log2(saSample / saTexel) + 1.0, 0.0);
    sum += textureLod(samplerCube(src, smp), L, lod).rgb * NoL; w += NoL;
  }
  outColor = vec4(sum / max(w, 1e-4), 1.0);
}
