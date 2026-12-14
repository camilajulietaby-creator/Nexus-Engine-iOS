#version 450
#extension GL_GOOGLE_include_directive : require
// fs_volfog: volumetric fog ray-march. Params = VolFogParams, frame, textures 0 = colour, 1 = depth.
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxVolFogParams { float density, anisotropy, maxDistance, heightFalloff; float heightOffset, intensity, noiseAmount, noiseScale; vec4 tint; uint steps, pad0, pad1, pad2; vec4 texel; } p;
layout(set = 2, binding = 0) uniform texture2D tColor;
layout(set = 2, binding = 1) uniform texture2D tDepth;
float vfHash(vec3 q) { q = fract(q * 0.3183099 + 0.1); q *= 17.0; return fract(q.x * q.y * q.z * (q.x + q.y + q.z)); }
float vfNoise(vec3 x) {
  vec3 i = floor(x), fr = fract(x); fr = fr * fr * (3.0 - 2.0 * fr);
  return mix(mix(mix(vfHash(i), vfHash(i + vec3(1, 0, 0)), fr.x), mix(vfHash(i + vec3(0, 1, 0)), vfHash(i + vec3(1, 1, 0)), fr.x), fr.y),
             mix(mix(vfHash(i + vec3(0, 0, 1)), vfHash(i + vec3(1, 0, 1)), fr.x), mix(vfHash(i + vec3(0, 1, 1)), vfHash(i + vec3(1, 1, 1)), fr.x), fr.y), fr.z);
}
void main() {
  vec3 scene = SAMP(tColor, vUV).rgb; float d = SAMP(tDepth, vUV).r;
  vec4 w = f.invViewProj * vec4(vUV.x * 2.0 - 1.0, 1.0 - vUV.y * 2.0, d, 1.0); vec3 P = w.xyz / w.w;
  vec3 ro = f.cameraPos.xyz; vec3 rd = P - ro; float len = length(rd); if (len < 1e-4) { outColor = vec4(scene, 1.0); return; } rd /= len;
  len = min(len, p.maxDistance); uint n = max(p.steps, 4u); float dt = len / float(n);
  float jitter = ign(FRAMEPX + float(f.counts.w & 63u) * 5.588);
  float cosT = dot(rd, f.sunDir.xyz); float g = p.anisotropy;
  float phase = (1.0 - g * g) / (4.0 * kPI * pow(max(1.0 + g * g - 2.0 * g * cosT, 1e-3), 1.5));
  vec3 scatter = vec3(0.0); float trans = 1.0; float k = max(p.heightFalloff, 1e-4);
  for (uint i = 0u; i < n; i++) {
    float t = (float(i) + jitter) * dt; vec3 q = ro + rd * t;
    float dens = p.density * exp(-k * max(q.y - p.heightOffset, 0.0));
    if (p.noiseAmount > 0.0) dens *= mix(1.0, vfNoise(q * p.noiseScale + vec3(f.cameraParams.y * 0.02, 0.0, 0.0)) * 2.0, p.noiseAmount);
    float ext = max(dens, 0.0) * dt; float stepT = exp(-ext);
    vec3 inscatter = (f.sunColor.rgb * phase * 4.0 * kPI * 0.25 + f.skyZenith.rgb * f.skyZenith.w * 0.25) * p.tint.rgb * p.intensity;
    scatter += trans * (1.0 - stepT) * inscatter; trans *= stepT;
  }
  outColor = vec4(scene * trans + scatter, 1.0);
}
