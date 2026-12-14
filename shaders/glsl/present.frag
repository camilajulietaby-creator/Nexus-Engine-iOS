#version 450
#extension GL_GOOGLE_include_directive : require
// fs_present: LDR (sRGB-encoded) -> linear for the sRGB drawable. Texture 0, sampler 0.
#define NX_NO_FRAME
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(set = 2, binding = 0) uniform texture2D tTex;
void main() { outColor = vec4(srgbToLinear(SAMP(tTex, vUV).rgb), 1.0); }
