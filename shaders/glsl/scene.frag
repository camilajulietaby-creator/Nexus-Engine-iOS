#version 450
#extension GL_GOOGLE_include_directive : require
// Scene fragment stage (PBR, same BRDF as BRDF.h / Shaders.metal). Variants (glslang -D): one of NX_OPAQUE | NX_MASKED | NX_TRANSLUCENT, optional NX_GB (second colour output).
//   fs_opaque, fs_masked, fs_opaque_gb, fs_masked_gb, fs_translucent
#include "nx_types.glsl"
#include "nx_fog.glsl"

layout(location = 0) in vec3 vWorldPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vTangent;
layout(location = 3) in vec2 vUV;
layout(location = 4) in vec2 vUV1;
layout(location = 5) in float vViewDepth;
layout(location = 6) flat in uint vInstance;

layout(location = 0) out vec4 outColor;
#ifdef NX_GB
layout(location = 1) out vec4 outGBuffer;
#endif

layout(std430, set = 1, binding = 2) readonly buffer NxInstances { InstanceGPU inst[]; };
layout(std430, set = 1, binding = 3) readonly buffer NxMaterials { MaterialParams materials[]; };
layout(std430, set = 1, binding = 4) readonly buffer NxProbes { ProbeGPU probes[]; };
layout(std430, set = 1, binding = 5) readonly buffer NxLights { LightGPU lights[]; };
layout(std430, set = 1, binding = 6) readonly buffer NxShadowViews { ShadowViewGPU views[]; };
layout(set = 2, binding = 0) uniform texture2D tBase;
layout(set = 2, binding = 1) uniform texture2D tNormal;
layout(set = 2, binding = 2) uniform texture2D tMetal;
layout(set = 2, binding = 3) uniform texture2D tRough;
layout(set = 2, binding = 4) uniform texture2D tAO;
layout(set = 2, binding = 5) uniform texture2D tEmissive;
layout(set = 2, binding = 6) uniform texture2D tDFG;
layout(set = 2, binding = 7) uniform texture2D tAtlas;        // Depth32Float shadow atlas, sampled with the comparison sampler
layout(set = 2, binding = 8) uniform textureCube tLocalProbe;
layout(set = 2, binding = 9) uniform textureCube tSkyProbe;
layout(set = 2, binding = 10) uniform texture2D tSSAO;
layout(set = 2, binding = 12) uniform texture2D tPlanar;
layout(set = 2, binding = 13) uniform texture2D tRefract;
layout(set = 3, binding = 0) uniform sampler smp;
layout(set = 3, binding = 1) uniform sampler clampSmp;
layout(set = 3, binding = 2) uniform samplerShadow cmp;

#define SAMP2D(t, s, uv) texture(sampler2D(t, s), uv)

// ---------------------------------------------------------------- shadows
const vec2 kPoisson[16] = vec2[16](vec2(-0.94201624,-0.39906216), vec2(0.94558609,-0.76890725), vec2(-0.09418410,-0.92938870), vec2(0.34495938,0.29387760),
  vec2(-0.91588581,0.45771432), vec2(-0.81544232,-0.87912464), vec2(-0.38277543,0.27676845), vec2(0.97484398,0.75648379),
  vec2(0.44323325,-0.97511554), vec2(0.53742981,-0.47373420), vec2(-0.26496911,-0.41893023), vec2(0.79197514,0.19090188),
  vec2(-0.24188840,0.99706507), vec2(-0.81409955,0.91437590), vec2(0.19984126,0.78641367), vec2(0.14383161,-0.14100790));
float shadowTap(vec2 uv, float ref) { return texture(sampler2DShadow(tAtlas, cmp), vec3(uv, ref)); }
float pcf(vec2 uv, float ref, vec2 tileMin, vec2 tileMax, uint mode, float radius, float texel, vec2 pixel) {
  if (mode == 1u) return shadowTap(clamp(uv, tileMin, tileMax), ref);
  if (mode == 2u) {
    float s = 0.0;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++)
      s += shadowTap(clamp(uv + vec2(x, y) * texel * radius * 0.6667, tileMin, tileMax), ref);
    return s / 9.0;
  }
  float ang = ign(pixel) * 2.0 * kPI; mat2 rot = mat2(vec2(cos(ang), sin(ang)), vec2(-sin(ang), cos(ang)));
  float s = 0.0;
  for (int i = 0; i < 16; i++) s += shadowTap(clamp(uv + rot * kPoisson[i] * texel * radius, tileMin, tileMax), ref);
  return s / 16.0;
}
float viewShadow(ShadowViewGPU v, vec3 P, vec3 N, float normalBias, vec2 pixel) {
  vec3 Pn = P + N * (normalBias * v.params.x);
  vec4 c = v.viewProj * vec4(Pn, 1.0); c.xyz /= c.w;
  vec2 uv = c.xy * vec2(0.5, -0.5) + 0.5;
  if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || c.z > 1.0 || c.z < 0.0) return 1.0;
  float texel = f.shadowParams.x;
  vec2 auv = v.atlasRect.xy + uv * v.atlasRect.zw;
  vec2 tileMin = v.atlasRect.xy + texel, tileMax = v.atlasRect.xy + v.atlasRect.zw - texel;
  return pcf(auv, c.z, tileMin, tileMax, f.counts.z, f.shadowParams.y, texel, pixel);
}
float lightShadow(LightGPU L, vec3 P, vec3 N, float viewDepth, vec2 pixel) {
  int first = int(L.color.w); uint count = uint(L.shadow.z);
  if (first < 0 || count == 0u || f.counts.z == 0u) return 1.0;
  uint type = uint(L.directionType.w); float s;
  if (type == 0u) {
    if (viewDepth > f.shadowParams.w) return 1.0;
    uint ci = count - 1u; for (uint i = 0u; i < count; i++) if (viewDepth < f.cascadeSplits[i]) { ci = i; break; }
    s = viewShadow(views[uint(first) + ci], P, N, L.shadow.x, pixel);
    float end = f.cascadeSplits[ci], start = ci > 0u ? f.cascadeSplits[ci - 1u] : 0.0, band = (end - start) * f.shadowParams.z;
    float t = saturate((viewDepth - (end - band)) / max(band, 1e-3));
    if (t > 0.0) s = mix(s, ci + 1u < count ? viewShadow(views[uint(first) + ci + 1u], P, N, L.shadow.x, pixel) : 1.0, t);
  } else if (type == 2u) s = viewShadow(views[first], P, N, L.shadow.x, pixel);
  else s = viewShadow(views[uint(first) + cubeFace(P - L.positionRange.xyz)], P, N, L.shadow.x, pixel);
  return mix(1.0, s, L.spot.w);
}

// ---------------------------------------------------------------- image-based ambient
vec2 nxWaterRipple(vec2 wp, float tm, float nearF) {
  vec2 w1 = wp * 0.9 + tm * vec2(0.7, 0.4), w2 = wp * 2.1 - tm * vec2(0.5, -0.8), w3 = wp * 4.7 + tm * vec2(-1.1, 0.6);
  return vec2(cos(w1.x + w1.y * 0.6) * 0.6 + cos(w2.x * 1.3 - w2.y) * 0.35 + cos(w3.x + w3.y * 0.4) * 0.2 * nearF,
              cos(w1.y - w1.x * 0.5) * 0.6 + cos(w2.y * 1.1 + w2.x * 0.7) * 0.35 + cos(w3.y - w3.x * 0.3) * 0.2 * nearF);
}
vec3 boxProject(vec3 P, vec3 R, ProbeGPU p) {
  if (p.boxMax.w < 0.5) return R;
  vec3 inv = 1.0 / R; vec3 a = (p.boxMax.xyz - P) * inv, b = (p.boxMin.xyz - P) * inv;
  float t = min(min(max(a.x, b.x), max(a.y, b.y)), max(a.z, b.z));
  return (P + R * max(t, 0.0)) - p.position.xyz;
}
void addLight(vec3 L, vec3 radiance, vec3 N, vec3 V, float NoV, float a, vec3 f0, vec3 diffuseColor, inout vec3 dif, inout vec3 spe) {
  float NoL = saturate(dot(N, L)); if (NoL <= 0.0) return;
  vec3 H = normalize(V + L); float NoH = saturate(dot(N, H)), VoH = saturate(dot(V, H));
  dif += diffuseColor * (radiance * NoL / kPI);
  spe += F_Schlick(f0, VoH) * (D_GGX(NoH, a) * V_SmithGGXCorrelated(NoV, NoL, a)) * radiance * NoL;
}
struct Shaded { vec3 diffuse; vec3 specular; float alpha; vec3 N; float roughness; float reflectivity; };

Shaded shadeSurface(bool frontFacing) {
  Shaded s;
  const InstanceGPU I = inst[vInstance];
  const MaterialParams m = materials[I.meta.x];
  const uint flags = m.flags.x, uvSets = m.flags.y;
  const vec2 uvT[2] = vec2[2](vUV * m.uvTransform.xy + m.uvTransform.zw, vUV1 * m.uvTransform.xy + m.uvTransform.zw);
  #define NX_UV(slot) uvT[(uvSets >> (slot)) & 1u]
  vec4 base;
  if ((flags & kSplat) != 0u) {
    vec4 wgt = SAMP2D(tBase, clampSmp, vUV); wgt /= max(wgt.x + wgt.y + wgt.z + wgt.w, 1e-4); vec2 tuv = vWorldPos.xz * m.uvTransform.xy;
    base = vec4(SAMP2D(tNormal, smp, tuv).rgb * wgt.x + SAMP2D(tMetal, smp, tuv).rgb * wgt.y + SAMP2D(tRough, smp, tuv).rgb * wgt.z + SAMP2D(tAO, smp, tuv).rgb * wgt.w, 1.0) * m.baseColor;
  } else base = SAMP2D(tBase, smp, NX_UV(kSlotBase)) * m.baseColor;
  vec3 emissive = SAMP2D(tEmissive, smp, NX_UV(kSlotEmissive)).rgb * m.emissive.rgb * m.emissive.w;
  s.alpha = base.a; s.roughness = 1.0; s.reflectivity = 0.0;
  vec3 N = normalize(vNormal); if (!frontFacing) N = -N;
  s.N = N;
  if ((flags & kUnlit) != 0u) { s.diffuse = base.rgb; s.specular = emissive; return s; }

  float metallic, roughness, ao;
  if ((flags & kSplat) != 0u) { metallic = 1.0; roughness = 1.0; ao = 1.0; }
  else if ((flags & kPackedORM) != 0u) { vec3 orm = SAMP2D(tMetal, smp, NX_UV(kSlotMetal)).rgb; ao = orm.r; roughness = orm.g; metallic = orm.b; }
  else if ((flags & kMetalRoughGB) != 0u) { vec2 mr = SAMP2D(tMetal, smp, NX_UV(kSlotMetal)).gb; roughness = mr.x; metallic = mr.y; ao = SAMP2D(tAO, smp, NX_UV(kSlotAO)).r; }
  else { metallic = SAMP2D(tMetal, smp, NX_UV(kSlotMetal)).r; roughness = SAMP2D(tRough, smp, NX_UV(kSlotRough)).r; ao = SAMP2D(tAO, smp, NX_UV(kSlotAO)).r; }
  metallic = saturate(metallic * m.mrsn.x); roughness = clamp(roughness * m.mrsn.y, kMinRoughness, 1.0);
  ao = mix(1.0, ao, m.aoClip.x);
  if (f.aoParams.x > 0.5) ao *= SAMP2D(tSSAO, clampSmp, gl_FragCoord.xy * f.renderParams.xy).r;
  if ((flags & kWater) != 0u) {
    float tm = f.cameraParams.y; vec2 wp = vWorldPos.xz;
    float camDist = length(vWorldPos - f.cameraPos.xyz); float nearF = 1.0 - saturate((camDist - 8.0) / 80.0);
    vec2 rip;
    vec2 flow = vTangent.xz;
    if (dot(flow, flow) > 1e-4) {
      float p0 = fract(tm * 0.25), p1 = fract(tm * 0.25 + 0.5); float k = abs(2.0 * p0 - 1.0);
      rip = mix(nxWaterRipple(wp - flow * (p0 * 4.0), tm, nearF), nxWaterRipple(wp - flow * (p1 * 4.0), tm, nearF), k);
    } else rip = nxWaterRipple(wp, tm, nearF);
    vec2 push = vec2(0.0);
    for (uint ri = 0u; ri < 8u; ri++) {
      vec4 rp = f.waterRipples[ri]; if (rp.w <= 0.001) continue;
      vec2 dv = vWorldPos.xz - rp.xy; float r = length(dv); float d = r - rp.z * 2.4;
      if (abs(d) > 3.0) continue;
      float env = exp(-d * d * 1.3); float amp = rp.w * exp(-rp.z * 0.8) / (1.0 + r * 0.5);
      push += (dv / (r + 1e-3)) * (env * (7.0 * cos(d * 7.0) - 2.6 * d * sin(d * 7.0)) * amp);
    }
    N = normalize(N + vec3(rip.x, 0.0, rip.y) * (0.025 + 0.055 * nearF) + vec3(push.x, 0.0, push.y) * 0.05); roughness = clamp(roughness, mix(0.04, 0.10, nearF), 0.5);
  }
  if ((flags & kHasNormalMap) != 0u) {
    vec3 nt = SAMP2D(tNormal, smp, NX_UV(kSlotNormal)).xyz * 2.0 - 1.0;
    if ((flags & kNormalGreenDown) == 0u) nt.y = -nt.y;
    nt.xy *= m.mrsn.w;
    vec3 T = normalize(vTangent.xyz - N * dot(N, vTangent.xyz)); vec3 B = cross(N, T) * vTangent.w;
    N = normalize(T * nt.x + B * nt.y + N * nt.z);
  }
  #undef NX_UV
  s.N = N; s.roughness = roughness;
  vec3 P = vWorldPos, V = normalize(f.cameraPos.xyz - P);
  float NoV = max(dot(N, V), 1e-4), a = roughness * roughness;
  vec3 f0 = mix(vec3(0.08 * m.mrsn.z), base.rgb, metallic), diffuseColor = base.rgb * (1.0 - metallic);
  vec2 dfg = textureLod(sampler2D(tDFG, clampSmp), vec2(NoV, roughness), 0.0).rg;
  vec3 energyComp = 1.0 + f0 * (1.0 / max(dfg.x + dfg.y, 1e-3) - 1.0);
  s.reflectivity = saturate(luminance(f0 * dfg.x + dfg.y) * (1.0 - roughness));
  if ((flags & kWater) != 0u) { float fr = pow(1.0 - NoV, 4.0); s.alpha = saturate(mix(s.alpha, 1.0, fr)); s.reflectivity = max(s.reflectivity, mix(0.25, 0.9, fr)); }

  vec3 dif = vec3(0.0), spe = vec3(0.0);
  vec2 pixel = gl_FragCoord.xy;
  for (uint i = 0u; i < f.counts.x; i++) {
    LightGPU L = lights[i];
    float sh = lightShadow(L, P, N, vViewDepth, pixel);
    if (sh > 0.0) {
      vec3 Ls = -L.directionType.xyz;
      if (f.sunDir.w > 0.0 && dot(Ls, f.sunDir.xyz) > 0.9999) {
        float sr = 0.0047 * max(f.sunDir.w, 0.1);
        vec3 Rr = reflect(-V, N);
        vec3 cr = dot(Ls, Rr) * Rr - Ls;
        vec3 Lc = normalize(Ls + cr * saturate(sr / max(length(cr), 1e-5)));
        float ap = saturate(a + sr), norm = (a / ap) * (a / ap);
        vec3 sp = vec3(0.0), d0 = vec3(0.0), s1 = vec3(0.0);
        addLight(Ls, L.color.rgb * sh, N, V, NoV, a, f0, diffuseColor, dif, sp);
        addLight(Lc, L.color.rgb * sh, N, V, NoV, a, f0, diffuseColor, d0, s1);
        spe += s1 * norm;
      } else addLight(Ls, L.color.rgb * sh, N, V, NoV, a, f0, diffuseColor, dif, spe);
    }
  }
  uint localCount = I.meta.z & 255u;
  for (uint k = 0u; k < localCount; k++) {
    uint idx = (I.lights[k >> 2] >> ((k & 3u) * 8u)) & 255u;
    LightGPU L = lights[idx];
    vec3 toL = L.positionRange.xyz - P; float d = length(toL); vec3 Ld = toL / max(d, 1e-4);
    float att = distanceAttenuation(d, L.positionRange.w);
    if (uint(L.directionType.w) == 2u) att *= spotAttenuation(dot(-Ld, L.directionType.xyz), L.spot.x, L.spot.y);
    if (att <= 0.0) continue;
    float sh = lightShadow(L, P, N, vViewDepth, pixel);
    addLight(Ld, L.color.rgb * att * sh, N, V, NoV, a, f0, diffuseColor, dif, spe);
  }
  spe *= energyComp;

  vec3 R = reflect(-V, N), irradiance, prefiltered;
  float probeMips = f.groundColor.w;
  if (probeMips > 0.0) {
    uint probe = (I.meta.z >> 8) & 255u;
    float intensity = f.aoParams.z;
    if (probe != 255u) {
      ProbeGPU p = probes[probe]; float mips = p.boxMin.w;
      prefiltered = textureLod(samplerCube(tLocalProbe, clampSmp), boxProject(P, R, p), roughness * (mips - 1.0)).rgb * p.position.w;
      irradiance = textureLod(samplerCube(tLocalProbe, clampSmp), boxProject(P, N, p), mips - 1.0).rgb * p.position.w;
    } else {
      prefiltered = textureLod(samplerCube(tSkyProbe, clampSmp), R, roughness * (probeMips - 1.0)).rgb;
      irradiance = textureLod(samplerCube(tSkyProbe, clampSmp), N, probeMips - 1.0).rgb;
    }
    prefiltered *= intensity * f.skyZenith.w; irradiance *= intensity * f.skyZenith.w;
  } else {
    irradiance = mix(f.groundColor.rgb, f.skyHorizon.rgb, 0.5 + 0.5 * N.y) * f.skyZenith.w;
    prefiltered = mix(f.groundColor.rgb, mix(f.skyHorizon.rgb, f.skyZenith.rgb, saturate(R.y)), saturate(0.5 + R.y * 2.0)) * f.skyZenith.w;
  }
  float specAO = mix(1.0, saturate(pow(NoV + ao, exp2(-16.0 * a - 1.0)) - 1.0 + ao), f.aoParams.y);
  s.diffuse = dif + diffuseColor * irradiance * ao;
  s.specular = spe + prefiltered * (f0 * dfg.x + dfg.y) * energyComp * specAO + emissive;
  if ((flags & kWater) == 0u && f.waterCaustics.x > 0.5 && P.y < f.waterCaustics.y) {
    float wd = f.waterCaustics.y - P.y; float tc = f.cameraParams.y * 0.6; vec2 cp = P.xz * 0.7;
    float c1 = 0.5 + 0.5 * sin(cp.x * 3.0 + sin(cp.y * 2.3 + tc) * 1.5 + tc), c2 = 0.5 + 0.5 * sin(cp.y * 3.4 + sin(cp.x * 2.1 - tc) * 1.7 - tc * 1.2);
    float caus = pow(c1 * c2, 3.0) * 6.0 * exp(-wd * 0.3) * smoothstep(0.0, 0.25, wd) * saturate(N.y) * saturate(f.sunDir.y * 2.0);
    s.diffuse += diffuseColor * f.sunColor.rgb * caus * f.waterCaustics.z * ao;
  }
  if ((flags & kWater) != 0u) {
    vec2 suv = gl_FragCoord.xy * f.renderParams.xy; vec2 dN = (N.xz - normalize(vNormal).xz);
    float fr = pow(1.0 - NoV, 4.0); float F = mix(0.02, 0.85, fr);
    vec3 refl = prefiltered;
    if (f.waterParams.x > 0.5) refl = mix(refl, SAMP2D(tPlanar, clampSmp, saturate(suv + dN * 0.5)).rgb, saturate(f.waterParams.z));
    s.specular = spe + refl * F * energyComp * specAO + emissive;
    if (f.waterParams.y > 0.5) {
      vec3 seen = SAMP2D(tRefract, clampSmp, saturate(suv + dN * f.waterParams.w * 10.0)).rgb;
      s.diffuse = mix(seen, s.diffuse, saturate(s.alpha)) * (1.0 - F);
      s.alpha = 1.0;
    }
    {
      float steep = 1.0 - normalize(vNormal).y; vec2 fp = vWorldPos.xz * 3.1 + f.cameraParams.y * vec2(0.4, 0.3);
      float breakup = 0.55 + 0.45 * sin(fp.x) * sin(fp.y * 1.3 + fp.x * 0.5);
      float foam = smoothstep(0.22, 0.45, steep) * breakup * (1.0 - saturate((length(vWorldPos - f.cameraPos.xyz) - 40.0) / 120.0));
      s.diffuse = mix(s.diffuse, vec3(0.92, 0.96, 1.0) * (luminance(dif) + luminance(irradiance)) * 0.9, saturate(foam) * 0.8);
    }
  }
  return s;
}

// LOD cross-fade: InstanceGPU.meta.w bit 2 = dithered fade, bit 3 = outgoing level, bits 24..31 = progress*255.
void nxFadeDiscard() {
  uint fw = inst[vInstance].meta.w;
  if ((fw & 4u) != 0u) {
    float t = float(fw >> 24) * (1.0 / 255.0);
    float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    if (((fw & 8u) != 0u) ? (n < t) : (n >= t)) discard;
  }
}

void main() {
  nxFadeDiscard();
  Shaded s = shadeSurface(gl_FrontFacing);
#ifdef NX_MASKED
  if (s.alpha < materials[inst[vInstance].meta.x].aoClip.y) discard;
#endif
#ifdef NX_TRANSLUCENT
  outColor = vec4(applyFog(s.diffuse * s.alpha + s.specular, vWorldPos, s.alpha), s.alpha);
#else
  outColor = vec4(applyFog(s.diffuse + s.specular, vWorldPos, 1.0), 1.0);
#endif
#ifdef NX_GB
  outGBuffer = vec4(octEncode(s.N), s.roughness, s.reflectivity);
#endif
}
