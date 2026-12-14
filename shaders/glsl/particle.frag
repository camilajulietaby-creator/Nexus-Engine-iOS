#version 450
// fs_particle: premultiplied output; the blend state decides alpha or additive. Fragment buffer 0 = ParticleFragParams, texture 0, sampler 0.
layout(location = 0) in vec2 vUV;
layout(location = 1) in vec4 vColor;
layout(location = 0) out vec4 outColor;
layout(std140, set = 1, binding = 0) uniform NxParticleFragParams { float hasTexture; float pad0; float pad1; float pad2; } F;
layout(set = 2, binding = 0) uniform texture2D tex;
layout(set = 3, binding = 0) uniform sampler smp;
void main() {
  vec4 t;
  if (F.hasTexture > 0.5) { t = texture(sampler2D(tex, smp), vUV); }
  else { vec2 p = (vUV - 0.5) * 2.0; float d = clamp(1.0 - dot(p, p), 0.0, 1.0); t = vec4(1, 1, 1, d * d); }
  float a = t.a * vColor.a;
  outColor = vec4(t.rgb * vColor.rgb * a, a);
}
