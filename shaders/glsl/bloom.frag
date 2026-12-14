#version 450
#extension GL_GOOGLE_include_directive : require
// Bloom: -DNX_PREFILTER = fs_bloom_prefilter, -DNX_DOWN = fs_bloom_down, -DNX_UP = fs_bloom_up. Params = BloomParams (buffer 0). Texture 0 = source / lower, 1 = current (up).
#define NX_NO_FRAME
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxBloomParams { float threshold, knee, scatter, intensity; vec4 texel; } p;
layout(set = 2, binding = 0) uniform texture2D tSrc;
#ifdef NX_UP
layout(set = 2, binding = 1) uniform texture2D tCurrent;
#endif
vec3 S(vec2 uv) { return SAMP(tSrc, uv).rgb; }
vec3 down13(vec2 uv, vec2 tx, bool karis) {
  vec3 a = S(uv + tx * vec2(-2, -2)), b = S(uv + tx * vec2(0, -2)), c = S(uv + tx * vec2(2, -2));
  vec3 d = S(uv + tx * vec2(-1, -1)), e = S(uv + tx * vec2(1, -1));
  vec3 g = S(uv + tx * vec2(-2, 0)), h = S(uv), i = S(uv + tx * vec2(2, 0));
  vec3 j = S(uv + tx * vec2(-1, 1)), k = S(uv + tx * vec2(1, 1));
  vec3 l = S(uv + tx * vec2(-2, 2)), m = S(uv + tx * vec2(0, 2)), n = S(uv + tx * vec2(2, 2));
  if (!karis) return (d + e + j + k) * 0.125 + (a + b + g + h) * 0.03125 + (b + c + h + i) * 0.03125 + (g + h + l + m) * 0.03125 + (h + i + m + n) * 0.03125;
  vec3 g0 = (d + e + j + k) * 0.25, g1 = (a + b + g + h) * 0.25, g2 = (b + c + h + i) * 0.25, g3 = (g + h + l + m) * 0.25, g4 = (h + i + m + n) * 0.25;
  float w0 = 0.5 / (1.0 + luminance(g0)), w1 = 0.125 / (1.0 + luminance(g1)), w2 = 0.125 / (1.0 + luminance(g2)), w3 = 0.125 / (1.0 + luminance(g3)), w4 = 0.125 / (1.0 + luminance(g4));
  return (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
}
void main() {
#if defined(NX_PREFILTER)
  vec3 c = min(down13(vUV, p.texel.xy, true), vec3(6.0e4));
  float br = max(c.r, max(c.g, c.b));
  float rq = clamp(br - p.threshold + p.knee, 0.0, 2.0 * p.knee); rq = rq * rq / (4.0 * p.knee + 1e-5);
  outColor = vec4(c * max(rq, br - p.threshold) / max(br, 1e-5), 1.0);
#elif defined(NX_DOWN)
  outColor = vec4(down13(vUV, p.texel.xy, false), 1.0);
#else
  vec2 t = p.texel.xy;
  vec3 u = S(vUV + vec2(-t.x, -t.y)) + S(vUV + vec2(t.x, -t.y)) + S(vUV + vec2(-t.x, t.y)) + S(vUV + vec2(t.x, t.y))
         + 2.0 * (S(vUV + vec2(0, -t.y)) + S(vUV + vec2(0, t.y)) + S(vUV + vec2(-t.x, 0)) + S(vUV + vec2(t.x, 0)))
         + 4.0 * S(vUV);
  outColor = vec4(mix(SAMP(tCurrent, vUV).rgb, u / 16.0, p.scatter), 1.0);
#endif
}
