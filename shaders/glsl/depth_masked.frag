#version 450
#extension GL_GOOGLE_include_directive : require
// fs_depth_masked / fs_shadow_masked: alpha-tested depth for Masked materials (identical bodies in Shaders.metal).
#define NX_NO_FRAME
#include "nx_types.glsl"
layout(location = 0) in vec2 vUV;
layout(location = 1) flat in uint vInstance;
layout(std430, set = 1, binding = 2) readonly buffer NxInstances { InstanceGPU inst[]; };
layout(std430, set = 1, binding = 3) readonly buffer NxMaterials { MaterialParams materials[]; };
layout(set = 2, binding = 0) uniform texture2D tBase;
layout(set = 3, binding = 0) uniform sampler smp;
void main() {
  MaterialParams m = materials[inst[vInstance].meta.x];
  float a = texture(sampler2D(tBase, smp), vUV * m.uvTransform.xy + m.uvTransform.zw).a * m.baseColor.a;
  if (a < m.aoClip.y) discard;
}
