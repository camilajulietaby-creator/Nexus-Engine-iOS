// Particle layouts (engine/render/GpuTypes.h ParticleInstanceGPU = 48 bytes; engine/particles/GpuParticleKernel.h GpuParticleState = 48 bytes).
// std430: a vec3 followed by a float packs into 16 bytes, matching Metal's packed_float3 + float.
#ifndef NX_PARTICLE_GLSL
#define NX_PARTICLE_GLSL
struct ParticleInstance { vec3 pos; float size; vec4 color; float rotation; float frame; float pad0; float pad1; };
#endif
