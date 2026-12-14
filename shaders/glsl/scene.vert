#version 450
#extension GL_GOOGLE_include_directive : require
// Scene vertex stage. Variants (glslang -D): NX_MAIN | NX_DEPTH | NX_SHADOW, optional NX_SKINNED.
//   vs_main / vs_main_skinned / vs_depth / vs_depth_skinned / vs_shadow / vs_shadow_skinned   (Shaders.metal)
// Vertex stream 0 (56 bytes): pos float3 @0, normal float3 @12, uv float2 @24, tangent float4 @32, uv1 float2 @48. Skin stream 8 (24 bytes): joints uint16x4 @0, weights float4 @8.
#ifdef NX_SHADOW
#define NX_NO_FRAME   // the shadow pass does not get frame uniforms (and keeps the rest pose: no wind)
#endif
#include "nx_types.glsl"

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inTangent;
layout(location = 4) in vec2 inUV1;
#ifdef NX_SKINNED
layout(location = 5) in uvec4 inJoints;
layout(location = 6) in vec4 inWeights;
layout(std430, set = 0, binding = 9) readonly buffer NxBones { mat4 bones[]; };
#endif
layout(std430, set = 0, binding = 2) readonly buffer NxInstances { InstanceGPU inst[]; };
#ifdef NX_SHADOW
layout(std140, set = 0, binding = 7) uniform NxShadowView { mat4 lightViewProj; };
#endif

#ifdef NX_MAIN
layout(location = 0) out vec3 vWorldPos;
layout(location = 1) out vec3 vNormal;
layout(location = 2) out vec4 vTangent;
layout(location = 3) out vec2 vUV;
layout(location = 4) out vec2 vUV1;
layout(location = 5) out float vViewDepth;
layout(location = 6) flat out uint vInstance;
#else
layout(location = 0) out vec2 vUV;
layout(location = 1) flat out uint vInstance;
#endif

void main() {
  uint iid = uint(gl_InstanceIndex);   // includes the draw's base instance (firstInstance), like Metal [[instance_id]]
  InstanceGPU I = inst[iid];
#ifdef NX_SKINNED
  uint base = I.meta.w >> 8;
  mat4 S = bones[base + inJoints.x] * inWeights.x + bones[base + inJoints.y] * inWeights.y + bones[base + inJoints.z] * inWeights.z + bones[base + inJoints.w] * inWeights.w;
  vec4 lp = S * vec4(inPos, 1.0);
#else
  vec4 lp = vec4(inPos, 1.0);
#endif
  vec4 wp = I.model * lp;
#if defined(NX_MAIN) || defined(NX_DEPTH)
#ifndef NX_SKINNED
  wp.xyz += nxWindOffset(inPos, I.model, I.meta.w);   // the skinned variants have no wind in Shaders.metal either
#endif
#endif
#ifdef NX_SHADOW
  gl_Position = lightViewProj * wp;
#else
  gl_Position = f.viewProj * wp;
#endif
  vUV = inUV; vInstance = iid;
#ifdef NX_MAIN
#ifdef NX_SKINNED
  vec3 sn = (S * vec4(inNormal, 0.0)).xyz; vec3 st = (S * vec4(inTangent.xyz, 0.0)).xyz;
#else
  vec3 sn = inNormal; vec3 st = inTangent.xyz;
#endif
  vWorldPos = wp.xyz;
  vNormal = (I.normalMat * vec4(sn, 0.0)).xyz;
  vTangent = vec4((I.model * vec4(st, 0.0)).xyz, inTangent.w * uintBitsToFloat(I.meta.y));
  vUV1 = inUV1; vViewDepth = -(f.view * wp).z;
#endif
}
