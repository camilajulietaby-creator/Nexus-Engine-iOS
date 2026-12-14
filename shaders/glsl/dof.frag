#version 450
#extension GL_GOOGLE_include_directive : require
// fs_dof: scatter-as-gather disc. Params = DofParams (buffer 0), frame (1), textures 0 = colour, 1 = depth.
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxDofParams { float focusDistance, focusRange, maxBlurPixels, pad; vec4 texel; } p;
layout(set = 2, binding = 0) uniform texture2D tColor;
layout(set = 2, binding = 1) uniform texture2D tDepth;
float cocAt(vec2 uv) { return clamp((linearDepth(SAMP(tDepth, uv).r) - p.focusDistance) / p.focusRange, -1.0, 1.0) * p.maxBlurPixels; }
void main() {
  float c0 = abs(cocAt(vUV)); vec3 sum = SAMP(tColor, vUV).rgb; float w = 1.0;
  const uint N = 24u; const float golden = 2.39996323;
  for (uint i = 0u; i < N; i++) {
    float r = sqrt((float(i) + 0.5) / float(N)) * p.maxBlurPixels, a = float(i) * golden;
    vec2 uv = vUV + vec2(cos(a), sin(a)) * r * p.texel.xy;
    float cs = abs(cocAt(uv));
    float wt = saturate(min(cs, max(c0, cs * 0.5)) - r + 1.0);
    sum += SAMP(tColor, uv).rgb * wt; w += wt;
  }
  outColor = vec4(sum / w, 1.0);
}
