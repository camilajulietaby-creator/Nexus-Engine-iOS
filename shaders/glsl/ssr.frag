#version 450
#extension GL_GOOGLE_include_directive : require
// fs_ssr: screen-space reflections (view-space march + bisection). Params = SSRParams, frame, textures 0 = colour, 1 = depth, 2 = gbuffer (oct normal rg, roughness b, reflectivity a).
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxSSRParams { float maxDistance, thickness, maxRoughness, intensity; uint steps, pad0, pad1, pad2; vec4 texel; } p;
layout(set = 2, binding = 0) uniform texture2D tColor;
layout(set = 2, binding = 1) uniform texture2D tDepth;
layout(set = 2, binding = 2) uniform texture2D tGBuffer;
void main() {
  vec4 base = SAMP(tColor, vUV); vec4 gb = SAMP(tGBuffer, vUV);
  float d = SAMP(tDepth, vUV).r;
  if (d >= 1.0 || gb.a <= 0.01 || gb.b > p.maxRoughness) { outColor = base; return; }
  vec3 P = viewPosFromDepth(vUV, d), Nw = octDecode(gb.rg), N = normalize((f.view * vec4(Nw, 0.0)).xyz);
  vec3 R = reflect(normalize(P), N);
  if (R.z > 0.6) { outColor = base; return; }
  float stepLen = p.maxDistance / float(p.steps); vec3 pos = P; vec2 hitUV = vec2(0.0); bool hit = false; float tHit = 0.0;
  for (uint i = 1u; i <= p.steps; i++) {
    pos = P + R * (stepLen * float(i) * (0.5 + 0.5 * ign(FRAMEPX)));
    vec4 c = f.proj * vec4(pos, 1.0); vec2 uv = vec2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5);
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) break;
    float sceneZ = viewPosFromDepth(uv, SAMP(tDepth, uv).r).z, diff = sceneZ - pos.z;
    if (diff > 0.0 && diff < p.thickness) {
      vec3 lo = pos - R * stepLen, hi = pos;
      for (int k = 0; k < 4; k++) { vec3 mid = (lo + hi) * 0.5; vec4 mc = f.proj * vec4(mid, 1.0);
        vec2 muv = vec2(mc.x / mc.w * 0.5 + 0.5, 0.5 - mc.y / mc.w * 0.5);
        if (viewPosFromDepth(muv, SAMP(tDepth, muv).r).z > mid.z) hi = mid; else lo = mid; hitUV = muv; }
      hit = true; tHit = float(i) / float(p.steps); break;
    }
  }
  if (!hit) { outColor = base; return; }
  vec2 edge = smoothstep(0.0, 0.1, hitUV) * (1.0 - smoothstep(0.9, 1.0, hitUV));
  float fade = edge.x * edge.y * (1.0 - tHit) * (1.0 - gb.b / p.maxRoughness) * saturate(1.0 - R.z * 1.6);
  vec3 refl = SAMP(tColor, hitUV).rgb;
  outColor = vec4(mix(base.rgb, refl, saturate(gb.a * fade * p.intensity)), base.a);
}
