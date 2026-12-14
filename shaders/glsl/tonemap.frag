#version 450
#extension GL_GOOGLE_include_directive : require
// fs_tonemap: exposure, tone mapping, grading, vignette. Params = ToneMapParams (buffer 0). Textures 0 = HDR, 1 = bloom.
#define NX_NO_FRAME
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxToneMapParams {
  float exposure, brightness, contrast, saturation; float gamma, vignette, bloomIntensity; uint toneMapper;
  vec4 whiteBalance; vec4 colorFilter; vec4 texel; uint outputLinear, writeLuma; uvec2 pad; } p;
layout(set = 2, binding = 0) uniform texture2D tHdr;
layout(set = 2, binding = 1) uniform texture2D tBloom;
vec3 aces(vec3 x) { return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14)); }
void main() {
  vec3 c = SAMP(tHdr, vUV).rgb + SAMP(tBloom, vUV).rgb * p.bloomIntensity;
  c = max(c * p.exposure, vec3(0.0)) * p.whiteBalance.rgb * p.colorFilter.rgb;
  if (p.toneMapper == 0u) c = aces(c); else if (p.toneMapper == 1u) c = c / (1.0 + luminance(c)); else c = saturate(c);
  c *= p.brightness;
  vec3 e = linearToSRGB(saturate(c));
  e = saturate((e - 0.5) * p.contrast + 0.5);
  e = saturate(mix(vec3(luminance(e)), e, p.saturation));
  vec2 v = vUV - 0.5; e *= 1.0 - p.vignette * dot(v, v) * 1.6;
  e = pow(e, vec3(1.0 / p.gamma));
  float luma = p.writeLuma != 0u ? dot(e, vec3(0.299, 0.587, 0.114)) : 1.0;
  outColor = vec4(p.outputLinear != 0u ? srgbToLinear(e) : e, luma);
}
