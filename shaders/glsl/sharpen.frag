#version 450
#extension GL_GOOGLE_include_directive : require
// fs_sharpen: example custom LDR effect (luma-adaptive sharpen). Frame (buffer 1), texture 0.
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(set = 2, binding = 0) uniform texture2D tTex;
void main() {
  vec2 t = f.renderParams.xy; vec4 c = SAMP(tTex, vUV);
  vec3 n = SAMP(tTex, vUV + vec2(0, -t.y)).rgb + SAMP(tTex, vUV + vec2(0, t.y)).rgb + SAMP(tTex, vUV + vec2(-t.x, 0)).rgb + SAMP(tTex, vUV + vec2(t.x, 0)).rgb;
  vec3 s = saturate(c.rgb + (c.rgb * 4.0 - n) * 0.15);
  outColor = vec4(s, dot(s, vec3(0.299, 0.587, 0.114)));
}
