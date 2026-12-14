// Post-processing helpers (PostFX.metal). Fragment stage. Fullscreen interface: location 0 = uv (top-left origin). Params block = fragment buffer 0 (set 1, binding 0), frame uniforms = buffer 1.
// Textures: set 2, binding = Metal texture slot; sampler 0 = set 3, binding 0. Depth textures are sampled as plain textures (r = depth) with that sampler.
#ifndef NX_POST_GLSL
#define NX_POST_GLSL
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;
layout(set = 3, binding = 0) uniform sampler smp;
#define SAMP(t, uv) texture(sampler2D(t, smp), uv)
#define FRAMEPX gl_FragCoord.xy
#ifndef NX_NO_FRAME
vec3 viewPosFromDepth(vec2 uv, float depth) {
  vec4 v = f.invProj * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0); return v.xyz / v.w;
}
float linearDepth(float depth) { vec4 v = f.invProj * vec4(0, 0, depth, 1.0); return -v.z / v.w; }
#endif
#endif
