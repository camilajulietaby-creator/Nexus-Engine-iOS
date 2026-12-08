// NEXUS ENGINE - scene shaders (Stage 3.1 PBR, extended in Stage 4 and Stage 3.2: multiple lights, shadows, IBL probes,
// SSAO, fog, HDR output, instancing). UNVERIFIED until compiled by `xcrun metal` (no Metal toolchain on Linux).
// Layouts: engine/render/GpuTypes.h, Material.h, Lighting.h. Math mirrored and unit-tested in BRDF.h / Lighting.h.
#include "ShaderCommon.h"

struct VIn  { float3 pos [[attribute(0)]]; float3 normal [[attribute(1)]]; float2 uv [[attribute(2)]]; float4 tangent [[attribute(3)]]; float2 uv1 [[attribute(4)]]; };
struct VOut { float4 position [[position]]; float3 worldPos; float3 normal; float4 tangent; float2 uv; float2 uv1; float viewDepth; uint instance [[flat]]; };
struct DepthOut { float4 position [[position]]; float2 uv; uint instance [[flat]]; };

// [[instance_id]] already includes the draw's base instance (instanced batches index the per-frame instance buffer).
vertex VOut vs_main(VIn in [[stage_in]], uint iid [[instance_id]], constant FrameUniforms& f [[buffer(1)]], const device InstanceGPU* inst [[buffer(2)]]) {
  const device InstanceGPU& I = inst[iid];
  VOut o; float4 wp = I.model * float4(in.pos, 1.0); wp.xyz += nxWindOffset(in.pos, I.model, I.meta.w, f);
  o.position = f.viewProj * wp; o.worldPos = wp.xyz;
  o.normal = (I.normalMat * float4(in.normal, 0.0)).xyz;
  o.tangent = float4((I.model * float4(in.tangent.xyz, 0.0)).xyz, in.tangent.w * as_type<float>(I.meta.y));
  o.uv = in.uv; o.uv1 = in.uv1; o.viewDepth = -(f.view * wp).z; o.instance = iid;
  return o;
}
vertex DepthOut vs_depth(VIn in [[stage_in]], uint iid [[instance_id]], constant FrameUniforms& f [[buffer(1)]], const device InstanceGPU* inst [[buffer(2)]]) {
  DepthOut o; float4 wp = inst[iid].model * float4(in.pos, 1.0); wp.xyz += nxWindOffset(in.pos, inst[iid].model, inst[iid].meta.w, f); o.position = f.viewProj * wp; o.uv = in.uv; o.instance = iid; return o;
}
vertex DepthOut vs_shadow(VIn in [[stage_in]], uint iid [[instance_id]], constant float4x4& lightViewProj [[buffer(7)]], const device InstanceGPU* inst [[buffer(2)]]) {
  DepthOut o; o.position = lightViewProj * (inst[iid].model * float4(in.pos, 1.0)); o.uv = in.uv; o.instance = iid; return o;
}
// ---------------------------------------------------------------- GPU skinning (Stage 7, UNVERIFIED: not compiled without Xcode / xcrun metal)
// Second vertex stream (buffer 8, 24 bytes/vertex: ushort4 joints + float4 weights; engine/render/GpuTypes.h SkinGPU). The bone palette (buffer 9) holds
// one float4x4 per joint = global * inverseBind in the entity's space; InstanceGPU.meta.w = flags | (first palette matrix << 8), bit 0 = skinned.
// Linear blend skinning with 4 influences; weights are normalised on the CPU (animation/Skinning.cpp). The instance model matrix is applied afterwards.
struct VInSkin { float3 pos [[attribute(0)]]; float3 normal [[attribute(1)]]; float2 uv [[attribute(2)]]; float4 tangent [[attribute(3)]]; float2 uv1 [[attribute(4)]];
                 ushort4 joints [[attribute(5)]]; float4 weights [[attribute(6)]]; };
static inline float4x4 skinMatrix(ushort4 j, float4 w, const device float4x4* bones, uint base) {
  return bones[base + j.x] * w.x + bones[base + j.y] * w.y + bones[base + j.z] * w.z + bones[base + j.w] * w.w;
}
vertex VOut vs_main_skinned(VInSkin in [[stage_in]], uint iid [[instance_id]], constant FrameUniforms& f [[buffer(1)]], const device InstanceGPU* inst [[buffer(2)]],
                            const device float4x4* bones [[buffer(9)]]) {
  const device InstanceGPU& I = inst[iid];
  float4x4 S = skinMatrix(in.joints, in.weights, bones, I.meta.w >> 8);
  float4 sp = S * float4(in.pos, 1.0); float3 sn = (S * float4(in.normal, 0.0)).xyz; float3 st = (S * float4(in.tangent.xyz, 0.0)).xyz;
  VOut o; float4 wp = I.model * sp;
  o.position = f.viewProj * wp; o.worldPos = wp.xyz;
  o.normal = (I.normalMat * float4(sn, 0.0)).xyz;
  o.tangent = float4((I.model * float4(st, 0.0)).xyz, in.tangent.w * as_type<float>(I.meta.y));
  o.uv = in.uv; o.uv1 = in.uv1; o.viewDepth = -(f.view * wp).z; o.instance = iid;
  return o;
}
vertex DepthOut vs_depth_skinned(VInSkin in [[stage_in]], uint iid [[instance_id]], constant FrameUniforms& f [[buffer(1)]], const device InstanceGPU* inst [[buffer(2)]],
                                 const device float4x4* bones [[buffer(9)]]) {
  float4x4 S = skinMatrix(in.joints, in.weights, bones, inst[iid].meta.w >> 8);
  DepthOut o; o.position = f.viewProj * (inst[iid].model * (S * float4(in.pos, 1.0))); o.uv = in.uv; o.instance = iid; return o;
}
vertex DepthOut vs_shadow_skinned(VInSkin in [[stage_in]], uint iid [[instance_id]], constant float4x4& lightViewProj [[buffer(7)]], const device InstanceGPU* inst [[buffer(2)]],
                                  const device float4x4* bones [[buffer(9)]]) {
  float4x4 S = skinMatrix(in.joints, in.weights, bones, inst[iid].meta.w >> 8);
  DepthOut o; o.position = lightViewProj * (inst[iid].model * (S * float4(in.pos, 1.0))); o.uv = in.uv; o.instance = iid; return o;
}
// Alpha-tested depth (prepass + shadow casters of Masked materials).
static void maskedDepth(DepthOut in, const device InstanceGPU* inst, constant MaterialParams* materials, texture2d<float> tBase, sampler smp) {
  constant MaterialParams& m = materials[inst[in.instance].meta.x];
  float a = tBase.sample(smp, in.uv * m.uvTransform.xy + m.uvTransform.zw).a * m.baseColor.a;
  if (a < m.aoClip.y) discard_fragment();
}
fragment void fs_depth_masked(DepthOut in [[stage_in]], const device InstanceGPU* inst [[buffer(2)]], constant MaterialParams* materials [[buffer(3)]],
                              texture2d<float> tBase [[texture(0)]], sampler smp [[sampler(0)]]) { maskedDepth(in, inst, materials, tBase, smp); }
fragment void fs_shadow_masked(DepthOut in [[stage_in]], const device InstanceGPU* inst [[buffer(2)]], constant MaterialParams* materials [[buffer(3)]],
                               texture2d<float> tBase [[texture(0)]], sampler smp [[sampler(0)]]) { maskedDepth(in, inst, materials, tBase, smp); }

// ---------------------------------------------------------------- shadows
constant float2 kPoisson[16] = { float2(-0.94201624,-0.39906216), float2(0.94558609,-0.76890725), float2(-0.09418410,-0.92938870), float2(0.34495938,0.29387760),
  float2(-0.91588581,0.45771432), float2(-0.81544232,-0.87912464), float2(-0.38277543,0.27676845), float2(0.97484398,0.75648379),
  float2(0.44323325,-0.97511554), float2(0.53742981,-0.47373420), float2(-0.26496911,-0.41893023), float2(0.79197514,0.19090188),
  float2(-0.24188840,0.99706507), float2(-0.81409955,0.91437590), float2(0.19984126,0.78641367), float2(0.14383161,-0.14100790) };
static float pcf(depth2d<float> atlas, sampler cmp, float2 uv, float ref, float2 tileMin, float2 tileMax, uint mode, float radius, float texel, float2 pixel) {
  if (mode == 1) return atlas.sample_compare(cmp, clamp(uv, tileMin, tileMax), ref);
  if (mode == 2) {                                       // 3x3 taps on top of hardware 2x2 bilinear compare
    float s = 0.0;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++)
      s += atlas.sample_compare(cmp, clamp(uv + float2(x, y) * texel * radius * 0.6667, tileMin, tileMax), ref);
    return s / 9.0;
  }
  float ang = ign(pixel) * 2.0 * kPI; float2x2 rot = float2x2(float2(cos(ang), sin(ang)), float2(-sin(ang), cos(ang)));
  float s = 0.0;
  for (int i = 0; i < 16; i++) s += atlas.sample_compare(cmp, clamp(uv + rot * kPoisson[i] * texel * radius, tileMin, tileMax), ref);
  return s / 16.0;
}
static float viewShadow(constant FrameUniforms& f, ShadowViewGPU v, float3 P, float3 N, float normalBias, depth2d<float> atlas, sampler cmp, float2 pixel) {
  float3 Pn = P + N * (normalBias * v.params.x);         // normal offset in world units of one shadow texel
  float4 c = v.viewProj * float4(Pn, 1.0); c.xyz /= c.w;
  float2 uv = c.xy * float2(0.5, -0.5) + 0.5;
  if (any(uv < 0.0) || any(uv > 1.0) || c.z > 1.0 || c.z < 0.0) return 1.0;
  float texel = f.shadowParams.x;
  float2 auv = v.atlasRect.xy + uv * v.atlasRect.zw;
  float2 tileMin = v.atlasRect.xy + texel, tileMax = v.atlasRect.xy + v.atlasRect.zw - texel;   // keep taps inside the tile
  return pcf(atlas, cmp, auv, c.z, tileMin, tileMax, f.counts.z, f.shadowParams.y, texel, pixel);
}
static float lightShadow(constant FrameUniforms& f, LightGPU L, const device ShadowViewGPU* views, float3 P, float3 N, float viewDepth,
                         depth2d<float> atlas, sampler cmp, float2 pixel) {
  int first = int(L.color.w); uint count = uint(L.shadow.z);
  if (first < 0 || count == 0 || f.counts.z == 0) return 1.0;
  uint type = uint(L.directionType.w); float s;
  if (type == 0) {                                        // cascades selected by view depth, cross-faded nearF each split
    if (viewDepth > f.shadowParams.w) return 1.0;
    uint ci = count - 1; for (uint i = 0; i < count; i++) if (viewDepth < f.cascadeSplits[i]) { ci = i; break; }
    s = viewShadow(f, views[first + ci], P, N, L.shadow.x, atlas, cmp, pixel);
    float end = f.cascadeSplits[ci], start = ci > 0 ? f.cascadeSplits[ci - 1] : 0.0, band = (end - start) * f.shadowParams.z;
    float t = saturate((viewDepth - (end - band)) / max(band, 1e-3));
    if (t > 0.0) s = mix(s, ci + 1 < count ? viewShadow(f, views[first + ci + 1], P, N, L.shadow.x, atlas, cmp, pixel) : 1.0, t);
  } else if (type == 2) s = viewShadow(f, views[first], P, N, L.shadow.x, atlas, cmp, pixel);
  else s = viewShadow(f, views[first + cubeFace(P - L.positionRange.xyz)], P, N, L.shadow.x, atlas, cmp, pixel);
  return mix(1.0, s, L.spot.w);
}

// ---------------------------------------------------------------- image-based ambient (reflection probes)
inline float2 nxWaterRipple(float2 wp, float tm, float nearF) {   // three scrolling ripple layers (Water phase 2); fine layers fade with distance
  const float2 w1 = wp * 0.9 + tm * float2(0.7, 0.4), w2 = wp * 2.1 - tm * float2(0.5, -0.8), w3 = wp * 4.7 + tm * float2(-1.1, 0.6);
  return float2(cos(w1.x + w1.y * 0.6) * 0.6 + cos(w2.x * 1.3 - w2.y) * 0.35 + cos(w3.x + w3.y * 0.4) * 0.2 * nearF,
                cos(w1.y - w1.x * 0.5) * 0.6 + cos(w2.y * 1.1 + w2.x * 0.7) * 0.35 + cos(w3.y - w3.x * 0.3) * 0.2 * nearF);
}
static float3 boxProject(float3 P, float3 R, ProbeGPU p) {
  if (p.boxMax.w < 0.5) return R;
  float3 inv = 1.0 / R; float3 a = (p.boxMax.xyz - P) * inv, b = (p.boxMin.xyz - P) * inv;
  float t = min(min(max(a.x, b.x), max(a.y, b.y)), max(a.z, b.z));
  return (P + R * max(t, 0.0)) - p.position.xyz;          // parallax-corrected lookup direction
}

static inline void addLight(float3 L, float3 radiance, float3 N, float3 V, float NoV, float a, float3 f0, float3 diffuseColor,
                            thread float3& dif, thread float3& spe) {
  float NoL = saturate(dot(N, L)); if (NoL <= 0.0) return;
  float3 H = normalize(V + L); float NoH = saturate(dot(N, H)), VoH = saturate(dot(V, H));
  dif += diffuseColor * (radiance * NoL / kPI);
  spe += F_Schlick(f0, VoH) * (D_GGX(NoH, a) * V_SmithGGXCorrelated(NoV, NoL, a)) * radiance * NoL;
}
struct Shaded { float3 diffuse; float3 specular; float alpha; float3 N; float roughness; float reflectivity; };

static Shaded shadeSurface(VOut in, bool frontFacing, constant FrameUniforms& f, constant MaterialParams& m, const device InstanceGPU& I,
                           const device LightGPU* lights, const device ShadowViewGPU* views, constant ProbeGPU* probes,
                           texture2d<float> tBase, texture2d<float> tNormal, texture2d<float> tMetal, texture2d<float> tRough,
                           texture2d<float> tAO, texture2d<float> tEmissive, texture2d<float> tDFG, depth2d<float> atlas,
                           texturecube<float> localProbe, texturecube<float> skyProbe, texture2d<float> tSSAO,
                           texture2d<float> tPlanar, texture2d<float> tRefract,
                           sampler smp, sampler clampSmp, sampler cmp) {
  Shaded s;
  const uint flags = m.flags.x, uvSets = m.flags.y;
  const float2 uvT[2] = { in.uv * m.uvTransform.xy + m.uvTransform.zw, in.uv1 * m.uvTransform.xy + m.uvTransform.zw };
  #define NX_UV(slot) uvT[(uvSets >> (slot)) & 1u]
  float4 base;
  if (flags & kSplat) {   // Stage 9.5 (UNVERIFIED on device): Base = RGBA weights of 4 layers, Normal / Metal / Rough / AO slots = their albedo, tiled by world XZ
    float4 wgt = tBase.sample(clampSmp, in.uv); wgt /= max(wgt.x + wgt.y + wgt.z + wgt.w, 1e-4); const float2 tuv = in.worldPos.xz * m.uvTransform.xy;
    base = float4(tNormal.sample(smp, tuv).rgb * wgt.x + tMetal.sample(smp, tuv).rgb * wgt.y + tRough.sample(smp, tuv).rgb * wgt.z + tAO.sample(smp, tuv).rgb * wgt.w, 1.0) * m.baseColor;
  } else base = tBase.sample(smp, NX_UV(kSlotBase)) * m.baseColor;
  const float3 emissive = tEmissive.sample(smp, NX_UV(kSlotEmissive)).rgb * m.emissive.rgb * m.emissive.w;
  s.alpha = base.a; s.roughness = 1.0; s.reflectivity = 0.0;
  float3 N = normalize(in.normal); if (!frontFacing) N = -N;
  s.N = N;
  if (flags & kUnlit) { s.diffuse = base.rgb; s.specular = emissive; return s; }

  float metallic, roughness, ao;
  if (flags & kSplat) { metallic = 1.0; roughness = 1.0; ao = 1.0; }              // scalar material values: the maps hold albedo
  else if (flags & kPackedORM) { float3 orm = tMetal.sample(smp, NX_UV(kSlotMetal)).rgb; ao = orm.r; roughness = orm.g; metallic = orm.b; }
  else if (flags & kMetalRoughGB) { float2 mr = tMetal.sample(smp, NX_UV(kSlotMetal)).gb; roughness = mr.x; metallic = mr.y; ao = tAO.sample(smp, NX_UV(kSlotAO)).r; }
  else { metallic = tMetal.sample(smp, NX_UV(kSlotMetal)).r; roughness = tRough.sample(smp, NX_UV(kSlotRough)).r; ao = tAO.sample(smp, NX_UV(kSlotAO)).r; }
  metallic = saturate(metallic * m.mrsn.x); roughness = clamp(roughness * m.mrsn.y, kMinRoughness, 1.0);
  ao = mix(1.0, ao, m.aoClip.x);
  if (f.aoParams.x > 0.5) ao *= tSSAO.sample(clampSmp, in.position.xy * f.renderParams.xy).r;   // screen-space AO
  if (flags & kWater) {   // Water phase 2 (UNVERIFIED on device): three scrolling ripple layers on top of the CPU wave normal; fine layers fade with distance (no shimmer), slightly rougher nearF the camera so the sun breaks into glints
    const float tm = f.cameraParams.y; const float2 wp = in.worldPos.xz;
    const float camDist = length(in.worldPos - f.cameraPos.xyz); const float nearF = 1.0 - saturate((camDist - 8.0) / 80.0);
    float2 rip;
    const float2 flow = in.tangent.xz;   // Water phase 5 (UNVERIFIED): river flow in m/s encoded in the vertex tangent (zero for standing water)
    if (dot(flow, flow) > 1e-4) {        // two-phase flow map: each phase drifts with the flow and fades out before its offset grows too large (no stretching over time)
      const float p0 = fract(tm * 0.25), p1 = fract(tm * 0.25 + 0.5); const float k = abs(2.0 * p0 - 1.0);
      rip = mix(nxWaterRipple(wp - flow * (p0 * 4.0), tm, nearF), nxWaterRipple(wp - flow * (p1 * 4.0), tm, nearF), k);
    } else rip = nxWaterRipple(wp, tm, nearF);
    float2 push = float2(0.0);   // Water phase 3 (UNVERIFIED on device): expanding rings where something entered / moved in the water
    for (uint ri = 0; ri < 8; ri++) {
      const float4 rp = f.waterRipples[ri]; if (rp.w <= 0.001) continue;
      const float2 dv = in.worldPos.xz - rp.xy; const float r = length(dv); const float d = r - rp.z * 2.4;
      if (fabs(d) > 3.0) continue;
      const float env = exp(-d * d * 1.3); const float amp = rp.w * exp(-rp.z * 0.8) / (1.0 + r * 0.5);
      push += (dv / (r + 1e-3)) * (env * (7.0 * cos(d * 7.0) - 2.6 * d * sin(d * 7.0)) * amp);
    }
    N = normalize(N + float3(rip.x, 0.0, rip.y) * (0.025 + 0.055 * nearF) + float3(push.x, 0.0, push.y) * 0.05); roughness = clamp(roughness, mix(0.04, 0.10, nearF), 0.5);
  }
  if (flags & kHasNormalMap) {
    float3 nt = tNormal.sample(smp, NX_UV(kSlotNormal)).xyz * 2.0 - 1.0;
    if (!(flags & kNormalGreenDown)) nt.y = -nt.y;
    nt.xy *= m.mrsn.w;
    float3 T = normalize(in.tangent.xyz - N * dot(N, in.tangent.xyz)); float3 B = cross(N, T) * in.tangent.w;
    N = normalize(T * nt.x + B * nt.y + N * nt.z);
  }
  #undef NX_UV
  s.N = N; s.roughness = roughness;
  const float3 P = in.worldPos, V = normalize(f.cameraPos.xyz - P);
  const float NoV = max(dot(N, V), 1e-4), a = roughness * roughness;
  const float3 f0 = mix(float3(0.08 * m.mrsn.z), base.rgb, metallic), diffuseColor = base.rgb * (1.0 - metallic);
  const float2 dfg = tDFG.sample(clampSmp, float2(NoV, roughness), level(0)).rg;
  const float3 energyComp = 1.0 + f0 * (1.0 / max(dfg.x + dfg.y, 1e-3) - 1.0);
  s.reflectivity = saturate(luminance(f0 * dfg.x + dfg.y) * (1.0 - roughness));
  if (flags & kWater) { const float fr = pow(1.0 - NoV, 4.0); s.alpha = saturate(mix(s.alpha, 1.0, fr)); s.reflectivity = max(s.reflectivity, mix(0.25, 0.9, fr)); }   // Fresnel: grazing angles more opaque + mirror-like (capped so the water colour never vanishes)

  float3 dif = 0.0, spe = 0.0;
  const float2 pixel = in.position.xy;
  for (uint i = 0; i < f.counts.x; i++) {                 // directional lights (sun first)
    LightGPU L = lights[i];
    float sh = lightShadow(f, L, views, P, N, in.viewDepth, atlas, cmp, pixel);
    if (sh > 0.0) {
      const float3 Ls = -L.directionType.xyz;
      if (f.sunDir.w > 0.0 && dot(Ls, f.sunDir.xyz) > 0.9999) {   // the sun: its disc is an area light, so smooth surfaces mirror a real bright disc instead of an infinitely small point
        const float sr = 0.0047 * max(f.sunDir.w, 0.1);           // angular radius
        const float3 Rr = reflect(-V, N);
        const float3 cr = dot(Ls, Rr) * Rr - Ls;                  // representative point: closest point of the disc to the mirror direction (Karis)
        const float3 Lc = normalize(Ls + cr * saturate(sr / max(length(cr), 1e-5)));
        const float ap = saturate(a + sr), norm = (a / ap) * (a / ap);   // Karis: the lobe keeps its roughness but is evaluated at the representative point and renormalised, so a mirror shows the disc at its true radiance E / (pi sr^2)
        float3 sp = 0.0, d0 = 0.0, s1 = 0.0;
        addLight(Ls, L.color.rgb * sh, N, V, NoV, a, f0, diffuseColor, dif, sp);            // diffuse from the disc centre (its specular is replaced below)
        addLight(Lc, L.color.rgb * sh, N, V, NoV, a, f0, diffuseColor, d0, s1);             // specular lobe of the whole disc
        spe += s1 * norm;
      } else addLight(Ls, L.color.rgb * sh, N, V, NoV, a, f0, diffuseColor, dif, spe);
    }
  }
  const uint localCount = I.meta.z & 255u;
  for (uint k = 0; k < localCount; k++) {                 // per-object local light list (CPU culled)
    uint idx = (I.lights[k >> 2] >> ((k & 3u) * 8u)) & 255u;
    LightGPU L = lights[idx];
    float3 toL = L.positionRange.xyz - P; float d = length(toL); float3 Ld = toL / max(d, 1e-4);
    float att = distanceAttenuation(d, L.positionRange.w);
    if (uint(L.directionType.w) == 2) att *= spotAttenuation(dot(-Ld, L.directionType.xyz), L.spot.x, L.spot.y);
    if (att <= 0.0) continue;
    float sh = lightShadow(f, L, views, P, N, in.viewDepth, atlas, cmp, pixel);
    addLight(Ld, L.color.rgb * att * sh, N, V, NoV, a, f0, diffuseColor, dif, spe);
  }
  spe *= energyComp;

  // ambient / image-based lighting
  float3 R = reflect(-V, N), irradiance, prefiltered;
  const float probeMips = f.groundColor.w;
  if (probeMips > 0.0) {
    const uint probe = (I.meta.z >> 8) & 255u;
    float intensity = f.aoParams.z;
    if (probe != 255u) {
      ProbeGPU p = probes[probe]; float mips = p.boxMin.w;
      prefiltered = localProbe.sample(clampSmp, boxProject(P, R, p), level(roughness * (mips - 1.0))).rgb * p.position.w;
      irradiance = localProbe.sample(clampSmp, boxProject(P, N, p), level(mips - 1.0)).rgb * p.position.w;
    } else {
      prefiltered = skyProbe.sample(clampSmp, R, level(roughness * (probeMips - 1.0))).rgb;
      irradiance = skyProbe.sample(clampSmp, N, level(probeMips - 1.0)).rgb;
    }
    prefiltered *= intensity * f.skyZenith.w; irradiance *= intensity * f.skyZenith.w;
  } else {                                                // analytic fallback until the sky probe is captured
    irradiance = mix(f.groundColor.rgb, f.skyHorizon.rgb, 0.5 + 0.5 * N.y) * f.skyZenith.w;
    prefiltered = mix(f.groundColor.rgb, mix(f.skyHorizon.rgb, f.skyZenith.rgb, saturate(R.y)), saturate(0.5 + R.y * 2.0)) * f.skyZenith.w;
  }
  float specAO = mix(1.0, saturate(pow(NoV + ao, exp2(-16.0 * a - 1.0)) - 1.0 + ao), f.aoParams.y);   // Lagarde specular occlusion
  s.diffuse = dif + diffuseColor * irradiance * ao;
  s.specular = spe + prefiltered * (f0 * dfg.x + dfg.y) * energyComp * specAO + emissive;
  if (!(flags & kWater) && f.waterCaustics.x > 0.5 && P.y < f.waterCaustics.y) {   // Water phase 4 (UNVERIFIED on device): sun light patterns on surfaces under the water, fading with depth
    const float wd = f.waterCaustics.y - P.y; const float tc = f.cameraParams.y * 0.6; const float2 cp = P.xz * 0.7;
    const float c1 = 0.5 + 0.5 * sin(cp.x * 3.0 + sin(cp.y * 2.3 + tc) * 1.5 + tc), c2 = 0.5 + 0.5 * sin(cp.y * 3.4 + sin(cp.x * 2.1 - tc) * 1.7 - tc * 1.2);
    const float caus = pow(c1 * c2, 3.0) * 6.0 * exp(-wd * 0.3) * smoothstep(0.0, 0.25, wd) * saturate(N.y) * saturate(f.sunDir.y * 2.0);
    s.diffuse += diffuseColor * f.sunColor.rgb * caus * f.waterCaustics.z * ao;
  }
  if (flags & kWater) {   // Stage 9.5 (UNVERIFIED on device): planar reflection replaces the probe reflection, refraction replaces the alpha blend with the distorted opaque scene
    const float2 suv = in.position.xy * f.renderParams.xy; const float2 dN = (N.xz - normalize(in.normal).xz);       // ripple-induced normal offset
    const float fr = pow(1.0 - NoV, 4.0); const float F = mix(0.02, 0.85, fr);
    float3 refl = prefiltered;
    if (f.waterParams.x > 0.5) refl = mix(refl, tPlanar.sample(clampSmp, saturate(suv + dN * 0.5)).rgb, saturate(f.waterParams.z));
    s.specular = spe + refl * F * energyComp * specAO + emissive;
    if (f.waterParams.y > 0.5) {
      const float3 seen = tRefract.sample(clampSmp, saturate(suv + dN * f.waterParams.w * 10.0)).rgb;     // opaque scene behind the surface
      s.diffuse = mix(seen, s.diffuse, saturate(s.alpha)) * (1.0 - F);                                      // alpha = depth fade: shallow shows the bed, deep shows the water colour
      s.alpha = 1.0;                                                                                        // the refracted colour already contains what is behind
    }
    {   // wave-crest foam: steep CPU-wave faces turn white, broken up by a moving pattern; lit by the sun + sky so it is dark at night
      const float steep = 1.0 - normalize(in.normal).y; const float2 fp = in.worldPos.xz * 3.1 + f.cameraParams.y * float2(0.4, 0.3);
      const float breakup = 0.55 + 0.45 * sin(fp.x) * sin(fp.y * 1.3 + fp.x * 0.5);
      const float foam = smoothstep(0.22, 0.45, steep) * breakup * (1.0 - saturate((length(in.worldPos - f.cameraPos.xyz) - 40.0) / 120.0));
      s.diffuse = mix(s.diffuse, float3(0.92, 0.96, 1.0) * (luminance(dif) + luminance(irradiance)) * 0.9, saturate(foam) * 0.8);
    }
  }
  return s;
}

#define NX_FRAGMENT_ARGS VOut in [[stage_in]], bool frontFacing [[front_facing]],                                                    \
  constant FrameUniforms& f [[buffer(1)]], const device InstanceGPU* inst [[buffer(2)]], constant MaterialParams* materials [[buffer(3)]], \
  constant ProbeGPU* probes [[buffer(4)]], const device LightGPU* lights [[buffer(5)]], const device ShadowViewGPU* views [[buffer(6)]],  \
  texture2d<float> tBase [[texture(0)]], texture2d<float> tNormal [[texture(1)]], texture2d<float> tMetal [[texture(2)]],                 \
  texture2d<float> tRough [[texture(3)]], texture2d<float> tAO [[texture(4)]], texture2d<float> tEmissive [[texture(5)]],                 \
  texture2d<float> tDFG [[texture(6)]], depth2d<float> atlas [[texture(7)]], texturecube<float> localProbe [[texture(8)]],                 \
  texturecube<float> skyProbe [[texture(9)]], texture2d<float> tSSAO [[texture(10)]],                                                    \
  texture2d<float> tPlanar [[texture(12)]], texture2d<float> tRefract [[texture(13)]],                                                    \
  sampler smp [[sampler(0)]], sampler clampSmp [[sampler(1)]], sampler cmp [[sampler(2)]]
#define NX_SHADE() shadeSurface(in, frontFacing, f, materials[inst[in.instance].meta.x], inst[in.instance], lights, views, probes, \
  tBase, tNormal, tMetal, tRough, tAO, tEmissive, tDFG, atlas, localProbe, skyProbe, tSSAO, tPlanar, tRefract, smp, clampSmp, cmp)

struct GBOut { float4 color [[color(0)]]; float4 gbuffer [[color(1)]]; };
// Stage 10.2 LOD cross-fade (UNVERIFIED, no Metal toolchain here): InstanceGPU.meta.w bit 2 = dithered fade, bit 3 = outgoing level, bits 24..31 = progress*255.
// Interleaved gradient noise; the incoming level keeps pixels with noise < t, the outgoing level the complement, so the two draws never overlap.
#define NX_FADE_DISCARD() do { const uint fw = inst[in.instance].meta.w; if ((fw & 4u) != 0u) { const float t = float(fw >> 24) * (1.0 / 255.0); \
  const float n = fract(52.9829189 * fract(dot(in.position.xy, float2(0.06711056, 0.00583715)))); \
  if (((fw & 8u) != 0u) ? (n < t) : (n >= t)) discard_fragment(); } } while (0)
// Output: linear HDR radiance (RGBA16F). Exposure + tone mapping happen in PostFX.metal.
fragment float4 fs_opaque(NX_FRAGMENT_ARGS) {
  NX_FADE_DISCARD();
  Shaded s = NX_SHADE(); return float4(applyFog(s.diffuse + s.specular, in.worldPos, f, 1.0), 1.0);
}
fragment float4 fs_masked(NX_FRAGMENT_ARGS) {
  NX_FADE_DISCARD();
  Shaded s = NX_SHADE(); if (s.alpha < materials[inst[in.instance].meta.x].aoClip.y) discard_fragment();
  return float4(applyFog(s.diffuse + s.specular, in.worldPos, f, 1.0), 1.0);
}
fragment GBOut fs_opaque_gb(NX_FRAGMENT_ARGS) {
  NX_FADE_DISCARD();
  Shaded s = NX_SHADE(); GBOut o; o.color = float4(applyFog(s.diffuse + s.specular, in.worldPos, f, 1.0), 1.0);
  o.gbuffer = float4(octEncode(s.N), s.roughness, s.reflectivity); return o;
}
fragment GBOut fs_masked_gb(NX_FRAGMENT_ARGS) {
  NX_FADE_DISCARD();
  Shaded s = NX_SHADE(); if (s.alpha < materials[inst[in.instance].meta.x].aoClip.y) discard_fragment();
  GBOut o; o.color = float4(applyFog(s.diffuse + s.specular, in.worldPos, f, 1.0), 1.0);
  o.gbuffer = float4(octEncode(s.N), s.roughness, s.reflectivity); return o;
}
// Premultiplied alpha (One, OneMinusSourceAlpha) in HDR: opacity fades the diffuse body, reflections stay.
fragment float4 fs_translucent(NX_FRAGMENT_ARGS) {
  NX_FADE_DISCARD();
  Shaded s = NX_SHADE(); return float4(applyFog(s.diffuse * s.alpha + s.specular, in.worldPos, f, s.alpha), s.alpha);
}
