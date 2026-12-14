#version 450
#extension GL_GOOGLE_include_directive : require
// fs_motion_blur: camera motion blur by depth reprojection. Params = MotionBlurParams, frame, textures 0 = colour, 1 = depth.
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxMotionBlurParams { float strength; uint samples; vec2 pad; vec4 texel; } p;
layout(set = 2, binding = 0) uniform texture2D tColor;
layout(set = 2, binding = 1) uniform texture2D tDepth;
void main() {
  vec4 w = f.invViewProj * vec4(vUV.x * 2.0 - 1.0, 1.0 - vUV.y * 2.0, SAMP(tDepth, vUV).r, 1.0); w /= w.w;
  vec4 prev = f.prevViewProj * w; vec2 puv = vec2(prev.x / prev.w * 0.5 + 0.5, 0.5 - prev.y / prev.w * 0.5);
  vec2 vel = (vUV - puv) * p.strength; float len = length(vel);
  if (len < 0.5 * p.texel.x) { outColor = SAMP(tColor, vUV); return; }
  vel *= min(1.0, 0.05 / len);
  vec3 sum = vec3(0.0);
  for (uint i = 0u; i < p.samples; i++) { float t = (float(i) + ign(FRAMEPX)) / float(p.samples) - 0.5; sum += SAMP(tColor, vUV + vel * t).rgb; }
  outColor = vec4(sum / float(p.samples), 1.0);
}
