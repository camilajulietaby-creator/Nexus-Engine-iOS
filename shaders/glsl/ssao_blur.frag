#version 450
#extension GL_GOOGLE_include_directive : require
// fs_ssao_blur: depth-aware 4x4 blur. Params = SSAOParams, frame, textures: 0 = AO, 1 = depth.
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxSSAOParams { float radius, intensity, power, bias; uint samples, pad0, pad1, pad2; vec4 texel; vec4 kern[16]; } p;
layout(set = 2, binding = 0) uniform texture2D tAO;
layout(set = 2, binding = 1) uniform texture2D tDepth;
void main() {
  float zc = linearDepth(SAMP(tDepth, vUV).r); float sum = 0.0, w = 0.0;
  for (int y = -2; y < 2; y++) for (int x = -2; x < 2; x++) {
    vec2 uv = vUV + (vec2(x, y) + 0.5) * p.texel.zw;
    float z = linearDepth(SAMP(tDepth, uv).r); float wt = 1.0 / (1e-3 + abs(z - zc) / max(zc, 1e-3) * 50.0);
    sum += SAMP(tAO, uv).r * wt; w += wt;
  }
  outColor = vec4(sum / max(w, 1e-4));
}
