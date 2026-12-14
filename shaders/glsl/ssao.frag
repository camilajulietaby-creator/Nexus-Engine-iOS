#version 450
#extension GL_GOOGLE_include_directive : require
// fs_ssao: hemisphere SSAO, normal from depth, random rotation. Params = SSAOParams (buffer 0), frame (buffer 1), depth = texture 0.
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxSSAOParams { float radius, intensity, power, bias; uint samples, pad0, pad1, pad2; vec4 texel; vec4 kern[16]; } p;
layout(set = 2, binding = 0) uniform texture2D tDepth;
void main() {
  vec2 uv = vUV;
  float d = SAMP(tDepth, uv).r; if (d >= 1.0) { outColor = vec4(1.0); return; }
  vec3 P = viewPosFromDepth(uv, d);
  vec2 t = p.texel.xy;
  vec3 Pr = viewPosFromDepth(uv + vec2(t.x, 0), SAMP(tDepth, uv + vec2(t.x, 0)).r) - P;
  vec3 Pl = P - viewPosFromDepth(uv - vec2(t.x, 0), SAMP(tDepth, uv - vec2(t.x, 0)).r);
  vec3 Pd = viewPosFromDepth(uv + vec2(0, t.y), SAMP(tDepth, uv + vec2(0, t.y)).r) - P;
  vec3 Pu = P - viewPosFromDepth(uv - vec2(0, t.y), SAMP(tDepth, uv - vec2(0, t.y)).r);
  vec3 dx = abs(Pr.z) < abs(Pl.z) ? Pr : Pl, dy = abs(Pd.z) < abs(Pu.z) ? Pd : Pu;
  vec3 N = normalize(cross(dy, dx));
  float ang = ign(FRAMEPX) * 2.0 * kPI; vec3 rnd = vec3(cos(ang), sin(ang), 0.0);
  vec3 T = normalize(rnd - N * dot(rnd, N)), B = cross(N, T);
  float occ = 0.0;
  for (uint i = 0u; i < p.samples; i++) {
    vec3 S = P + (T * p.kern[i].x + B * p.kern[i].y + N * p.kern[i].z) * p.radius;
    vec4 c = f.proj * vec4(S, 1.0); vec2 suv = vec2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5);
    if (any(lessThan(suv, vec2(0.0))) || any(greaterThan(suv, vec2(1.0)))) continue;
    float sceneZ = viewPosFromDepth(suv, SAMP(tDepth, suv).r).z;
    float range = smoothstep(0.0, 1.0, p.radius / max(abs(P.z - sceneZ), 1e-4));
    occ += (sceneZ >= S.z + p.bias ? 1.0 : 0.0) * range;
  }
  float ao = 1.0 - occ / float(max(p.samples, 1u)) * p.intensity;
  outColor = vec4(pow(saturate(ao), p.power));
}
