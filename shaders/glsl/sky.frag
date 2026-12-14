#version 450
#extension GL_GOOGLE_include_directive : require
// fs_sky (sun disc) and fs_sky_capture (-DNX_CAPTURE: no sun disc, used for reflection-probe capture).
#include "nx_types.glsl"
#include "nx_sky.glsl"
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
vec3 viewRay(vec2 uv) {
  vec4 w = f.invViewProj * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 1.0, 1.0);
  return normalize(w.xyz / w.w - f.cameraPos.xyz);
}
void main() {
  vec3 d = viewRay(vUV);
#ifdef NX_CAPTURE
  outColor = vec4(skyRadiance(d, false), 1.0);
#else
  vec3 col = skyRadiance(d, true);
  if (f.fogColor.w > 0.0) col = mix(col, f.fogColor.rgb, f.fogParams.w * pow(1.0 - saturate(abs(d.y) * 4.0), 4.0));
  outColor = vec4(col, 1.0);
#endif
}
