// NEXUS ENGINE - Stage 9.2 particles: instanced camera-facing sprites (6 vertices per instance), drawn in the HDR lighting pass after translucent meshes.
// UNVERIFIED: written without a Metal toolchain; compiled by the macOS CI job (see CMakeLists NX_METAL_SOURCES).
#include <metal_stdlib>
using namespace metal;

// MSL float3 is 16 bytes with 16-byte alignment: a float3 followed by a float would put `size` at offset 16 and make the struct 64 bytes, while the C++ side packs
// 3 floats + size into 16 bytes (48-byte struct). packed_float3 (12 bytes, 4-byte alignment) matches the C++ layout; convert with float3(...) before doing maths.
struct ParticleInstance { packed_float3 pos; float size; float4 color; float rotation; float frame; float pad0; float pad1; };   // 48 bytes, == ParticleInstanceGPU
struct ParticleParams { float4x4 viewProj; float4 right; float4 up; float4 sheet; };                                      // sheet: cols, rows, 1/cols, 1/rows
struct ParticleFragParams { float hasTexture; float pad0; float pad1; float pad2; };                                         // 16 bytes (a float3 here would make it 32)
struct ParticleOut { float4 position [[position]]; float2 uv; float4 color; };

vertex ParticleOut vs_particle(uint vid [[vertex_id]], uint iid [[instance_id]],
                               const device ParticleInstance* inst [[buffer(0)]], constant ParticleParams& P [[buffer(1)]]) {
  ParticleInstance I = inst[iid];
  const float2 corner[6] = { float2(-1,-1), float2(1,-1), float2(-1,1), float2(-1,1), float2(1,-1), float2(1,1) };
  float2 c = corner[vid];
  float s = sin(I.rotation), co = cos(I.rotation);
  float2 r = float2(c.x * co - c.y * s, c.x * s + c.y * co) * (0.5 * I.size);
  float3 world = float3(I.pos) + P.right.xyz * r.x + P.up.xyz * r.y;
  ParticleOut o; o.position = P.viewProj * float4(world, 1.0);
  float2 uv = c * 0.5 + 0.5; uv.y = 1.0 - uv.y;
  float cols = P.sheet.x; float f = floor(I.frame);
  float cx = fmod(f, cols), cy = floor(f / cols);
  o.uv = (float2(cx, cy) + uv) * float2(P.sheet.z, P.sheet.w);
  o.color = I.color; return o;
}

// Premultiplied output: blend state decides alpha (src + dst * (1 - a)) or additive (dst += src).
fragment float4 fs_particle(ParticleOut in [[stage_in]], constant ParticleFragParams& F [[buffer(0)]],
                            texture2d<float> tex [[texture(0)]], sampler smp [[sampler(0)]]) {
  float4 t;
  if (F.hasTexture > 0.5) { t = tex.sample(smp, in.uv); }
  else { float2 p = (in.uv - 0.5) * 2.0; float d = saturate(1.0 - dot(p, p)); t = float4(1, 1, 1, d * d); }   // soft round sprite
  float a = t.a * in.color.a;
  return float4(t.rgb * in.color.rgb * a, a);
}

// ===================================================================================================================================================================================
// Stage 9.4 GPU particles. UNVERIFIED (no Metal toolchain in the sandbox). The C++ REFERENCE is engine/particles/GpuParticleKernel.h (gpuParticleStep): keep both in sync;
// the unit tests execute the reference through the mock device. Layout: GpuParticleState / GpuParticleParams there (static_asserts guard the sizes).
struct GpuParticle { packed_float3 pos; float age; packed_float3 vel; float life; float size; float rot; float rotv; float seed; };       // 48 bytes (packed_float3: see ParticleInstance)
struct GpuParams {
  float4x4 world; float4 gravity; float4 force; float4 shape; float4 speedLife; float4 sizeCurve; float4 colorStart; float4 colorEnd; float4 misc; float4 sheet; uint4 u; uint4 flags; };

inline uint pcg(uint v) { uint s = v * 747796405u + 2891336453u; uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u; return (w >> 22u) ^ w; }
inline float u01(uint h) { return float(h >> 8) * (1.0 / 16777216.0); }
inline float lat(int x, int y, int z) { return u01(pcg(uint(x) * 73856093u ^ uint(y) * 19349663u ^ uint(z) * 83492791u)); }
inline float vnoise3(float3 p) {
  float3 f = floor(p); float3 t = p - f; t = t * t * (3.0 - 2.0 * t); int3 i = int3(f);
  float a = mix(lat(i.x, i.y, i.z), lat(i.x + 1, i.y, i.z), t.x), b = mix(lat(i.x, i.y + 1, i.z), lat(i.x + 1, i.y + 1, i.z), t.x);
  float c = mix(lat(i.x, i.y, i.z + 1), lat(i.x + 1, i.y, i.z + 1), t.x), d = mix(lat(i.x, i.y + 1, i.z + 1), lat(i.x + 1, i.y + 1, i.z + 1), t.x);
  return mix(mix(a, b, t.y), mix(c, d, t.y), t.z);
}

kernel void cs_particles(device GpuParticle* st [[buffer(0)]], device ParticleInstance* out [[buffer(1)]], constant GpuParams& P [[buffer(2)]], uint gid [[thread_position_in_grid]]) {
  const uint cap = P.u.x;
  if (gid >= cap) return;
  GpuParticle s = st[gid];
  if (P.flags.x & 1u) { s.pos = packed_float3(float3(0)); s.age = 0; s.vel = packed_float3(float3(0)); s.life = 0; s.size = 0; s.rot = 0; s.rotv = 0; s.seed = 0; st[gid] = s; out[gid] = ParticleInstance{ packed_float3(float3(0)), 0, float4(0), 0, 0, 0, 0 }; return; }
  const float dt = P.gravity.w; const uint start = P.u.y % cap, count = P.u.z; const uint rel = (gid + cap - start) % cap;
  if (rel < count) {
    uint h = pcg(gid * 2654435761u ^ pcg(P.u.w)); int k = 0;
    #define RND() (h = pcg(h + uint(++k) * 0x9E3779B9u), u01(h))
    const int shape = int(P.shape.x); const float sz = P.shape.y; float3 p = float3(0);
    if (shape == 1) { float z = RND() * 2.0 - 1.0, a = RND() * 6.28318530718, r = sqrt(max(0.0, 1.0 - z * z)); float rr = pow(RND(), 1.0 / 3.0); p = float3(r * cos(a) * sz * rr, z * sz * rr, r * sin(a) * sz * rr); }
    else if (shape == 2) { float x = (RND() * 2.0 - 1.0) * sz; float y = (RND() * 2.0 - 1.0) * sz * 0.1; float z = (RND() * 2.0 - 1.0) * sz; p = float3(x, y, z); }
    else if (shape == 3 || shape == 4) { float a = RND() * 6.28318530718, rr = sqrt(RND()) * sz; p = float3(cos(a) * rr, 0, sin(a) * rr); }
    float3 d = float3(0, 1, 0); const float cone = P.shape.z;
    if (shape == 1) { float l = length(p); d = l > 1e-5 ? p / l : float3(0, 1, 0); }
    else if (cone > 0.0) { float ang = cone * sqrt(RND()), az = RND() * 6.28318530718; d = float3(sin(ang) * cos(az), cos(ang), sin(ang) * sin(az)); }
    const float speed = P.speedLife.x + (P.speedLife.y - P.speedLife.x) * RND(); const float life = max(1e-3, P.speedLife.z + (P.speedLife.w - P.speedLife.z) * RND());
    const float3 W = (P.world * float4(p, 1.0)).xyz, V = (P.world * float4(d * speed, 0.0)).xyz; const float adv = min(dt * RND(), life * 0.99);
    s.pos = packed_float3(W + V * adv); s.vel = packed_float3(V); s.age = adv; s.life = life;
    s.size = 1.0 + (RND() * 2.0 - 1.0) * P.sizeCurve.z; s.rot = P.misc.y + (P.misc.z - P.misc.y) * RND(); s.rotv = P.misc.w * (RND() > 0.5 ? 1.0 : -1.0); s.seed = RND();
    #undef RND
  } else if (s.life > 0.0 && s.age < s.life) {
    s.age += dt;
    if (s.age >= s.life) { s.life = 0.0; }
    else {
      const float drag = exp(-P.force.w * dt); float3 a = P.gravity.xyz + P.force.xyz; const float turb = P.shape.w;
      if (turb > 0.0) { float t = P.sheet.w * 0.7 + s.seed * 10.0; const float kk = 0.6; float3 q = float3(s.pos) * kk;
        a.x += (vnoise3(float3(q.x + t, q.y, q.z)) - 0.5) * 2.0 * turb; a.y += (vnoise3(float3(q.x, q.y + t + 17.0, q.z)) - 0.5) * 2.0 * turb; a.z += (vnoise3(float3(q.x, q.y, q.z + t + 41.0)) - 0.5) * 2.0 * turb; }
      s.vel = packed_float3((float3(s.vel) + a * dt) * drag); s.pos = packed_float3(float3(s.pos) + float3(s.vel) * dt); s.rot += s.rotv * dt;
    }
  }
  st[gid] = s;
  ParticleInstance o; const bool alive = s.life > 0.0 && s.age < s.life;
  if (!alive) { o.pos = packed_float3(float3(0)); o.size = 0; o.color = float4(0); o.rotation = 0; o.frame = 0; o.pad0 = 0; o.pad1 = 0; out[gid] = o; return; }
  const float t = s.age / s.life; o.pos = s.pos; o.size = (P.sizeCurve.x + (P.sizeCurve.y - P.sizeCurve.x) * t) * s.size;
  float al = P.colorStart.w + (P.colorEnd.w - P.colorStart.w) * t; if (P.sizeCurve.w > 0.0 && t < P.sizeCurve.w) al *= t / P.sizeCurve.w;
  o.color = float4((P.colorStart.xyz + (P.colorEnd.xyz - P.colorStart.xyz) * t) * P.misc.x, clamp(al, 0.0, 1.0)); o.rotation = s.rot;
  const float cols = P.sheet.x, rows = P.sheet.y, frames = cols * rows;
  o.frame = frames > 1.0 ? (P.sheet.z > 0.0 ? floor(fmod(s.age * P.sheet.z, frames)) : min(frames - 1.0, floor(t * frames))) : 0.0; o.pad0 = 0; o.pad1 = 0; out[gid] = o;
}
