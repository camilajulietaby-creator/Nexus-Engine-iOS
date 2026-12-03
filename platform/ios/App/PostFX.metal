// NEXUS ENGINE - post-processing (Stage 3.2): SSAO, bloom, depth of field, motion blur, SSR, tone mapping + colour
// grading, FXAA, present, and an example custom LDR effect. Parameter blocks mirror engine/render/PostProcess.h.
// UNVERIFIED until compiled by `xcrun metal` (no Metal toolchain on Linux).
#include "ShaderCommon.h"

struct BloomParams { float threshold, knee, scatter, intensity; float4 texel; };
struct DofParams { float focusDistance, focusRange, maxBlurPixels, pad; float4 texel; };
struct MotionBlurParams { float strength; uint samples; float2 pad; float4 texel; };
struct SSRParams { float maxDistance, thickness, maxRoughness, intensity; uint steps, pad0, pad1, pad2; float4 texel; };   // no uint3: MSL aligns it to 16
struct SSAOParams { float radius, intensity, power, bias; uint samples, pad0, pad1, pad2; float4 texel; float4 kern[16]; };   // `kernel` is a reserved MSL keyword
struct ToneMapParams { float exposure, brightness, contrast, saturation; float gamma, vignette, bloomIntensity; uint toneMapper;
                       float4 whiteBalance; float4 colorFilter; float4 texel; uint outputLinear, writeLuma; uint2 pad; };
struct VolFogParams { float density, anisotropy, maxDistance, heightFalloff; float heightOffset, intensity, noise, noiseScale; float4 tint; uint steps, pad0, pad1, pad2; float4 texel; };
struct FXAAParams { float4 texel; float subpix, edgeThreshold, edgeThresholdMin, pad; };

static float3 viewPosFromDepth(float2 uv, float depth, constant FrameUniforms& f) {
  float4 v = f.invProj * float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0); return v.xyz / v.w;
}
static float linearDepth(float depth, constant FrameUniforms& f) { float4 v = f.invProj * float4(0, 0, depth, 1.0); return -v.z / v.w; }

// ---------------------------------------------------------------- SSAO (hemisphere, normal from depth, random rotation)
fragment float4 fs_ssao(FSOut in [[stage_in]], constant SSAOParams& p [[buffer(0)]], constant FrameUniforms& f [[buffer(1)]],
                        depth2d<float> depth [[texture(0)]], sampler smp [[sampler(0)]]) {
  float d = depth.sample(smp, in.uv); if (d >= 1.0) return float4(1.0);
  float3 P = viewPosFromDepth(in.uv, d, f);
  // normal: smallest-difference neighbours avoid smearing across depth edges
  float2 t = p.texel.xy;
  float3 Pr = viewPosFromDepth(in.uv + float2(t.x, 0), depth.sample(smp, in.uv + float2(t.x, 0)), f) - P;
  float3 Pl = P - viewPosFromDepth(in.uv - float2(t.x, 0), depth.sample(smp, in.uv - float2(t.x, 0)), f);
  float3 Pd = viewPosFromDepth(in.uv + float2(0, t.y), depth.sample(smp, in.uv + float2(0, t.y)), f) - P;
  float3 Pu = P - viewPosFromDepth(in.uv - float2(0, t.y), depth.sample(smp, in.uv - float2(0, t.y)), f);
  float3 dx = abs(Pr.z) < abs(Pl.z) ? Pr : Pl, dy = abs(Pd.z) < abs(Pu.z) ? Pd : Pu;
  float3 N = normalize(cross(dy, dx));
  float ang = ign(in.position.xy) * 2.0 * kPI; float3 rnd = float3(cos(ang), sin(ang), 0.0);
  float3 T = normalize(rnd - N * dot(rnd, N)), B = cross(N, T);
  float occ = 0.0;
  for (uint i = 0; i < p.samples; i++) {
    float3 S = P + (T * p.kern[i].x + B * p.kern[i].y + N * p.kern[i].z) * p.radius;
    float4 c = f.proj * float4(S, 1.0); float2 suv = float2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5);
    if (any(suv < 0.0) || any(suv > 1.0)) continue;
    float sceneZ = viewPosFromDepth(suv, depth.sample(smp, suv), f).z;
    float range = smoothstep(0.0, 1.0, p.radius / max(abs(P.z - sceneZ), 1e-4));
    occ += (sceneZ >= S.z + p.bias ? 1.0 : 0.0) * range;
  }
  float ao = 1.0 - occ / float(max(p.samples, 1u)) * p.intensity;
  return float4(pow(saturate(ao), p.power));
}
// Depth-aware 4x4 blur (matches the 4x4 rotation pattern of interleaved gradient noise).
fragment float4 fs_ssao_blur(FSOut in [[stage_in]], constant SSAOParams& p [[buffer(0)]], constant FrameUniforms& f [[buffer(1)]],
                             texture2d<float> ao [[texture(0)]], depth2d<float> depth [[texture(1)]], sampler smp [[sampler(0)]]) {
  float zc = linearDepth(depth.sample(smp, in.uv), f); float sum = 0.0, w = 0.0;
  for (int y = -2; y < 2; y++) for (int x = -2; x < 2; x++) {
    float2 uv = in.uv + (float2(x, y) + 0.5) * p.texel.zw;
    float z = linearDepth(depth.sample(smp, uv), f); float wt = 1.0 / (1e-3 + abs(z - zc) / max(zc, 1e-3) * 50.0);
    sum += ao.sample(smp, uv).r * wt; w += wt;
  }
  return float4(sum / max(w, 1e-4));
}

// ---------------------------------------------------------------- bloom (13-tap down, tent up)
static float3 down13(texture2d<float> t, sampler s, float2 uv, float2 tx, bool karis) {
  float3 a = t.sample(s, uv + tx * float2(-2, -2)).rgb, b = t.sample(s, uv + tx * float2(0, -2)).rgb, c = t.sample(s, uv + tx * float2(2, -2)).rgb;
  float3 d = t.sample(s, uv + tx * float2(-1, -1)).rgb, e = t.sample(s, uv + tx * float2(1, -1)).rgb;
  float3 g = t.sample(s, uv + tx * float2(-2, 0)).rgb, h = t.sample(s, uv).rgb, i = t.sample(s, uv + tx * float2(2, 0)).rgb;
  float3 j = t.sample(s, uv + tx * float2(-1, 1)).rgb, k = t.sample(s, uv + tx * float2(1, 1)).rgb;
  float3 l = t.sample(s, uv + tx * float2(-2, 2)).rgb, m = t.sample(s, uv + tx * float2(0, 2)).rgb, n = t.sample(s, uv + tx * float2(2, 2)).rgb;
  if (!karis) return (d + e + j + k) * 0.125 + (a + b + g + h) * 0.03125 + (b + c + h + i) * 0.03125 + (g + h + l + m) * 0.03125 + (h + i + m + n) * 0.03125;
  // Karis average on the first downsample: weights 1/(1+luma) per group suppress single-pixel fireflies
  float3 g0 = (d + e + j + k) * 0.25, g1 = (a + b + g + h) * 0.25, g2 = (b + c + h + i) * 0.25, g3 = (g + h + l + m) * 0.25, g4 = (h + i + m + n) * 0.25;
  float w0 = 0.5 / (1.0 + luminance(g0)), w1 = 0.125 / (1.0 + luminance(g1)), w2 = 0.125 / (1.0 + luminance(g2)), w3 = 0.125 / (1.0 + luminance(g3)), w4 = 0.125 / (1.0 + luminance(g4));
  return (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
}
fragment float4 fs_bloom_prefilter(FSOut in [[stage_in]], constant BloomParams& p [[buffer(0)]], texture2d<float> src [[texture(0)]], sampler smp [[sampler(0)]]) {
  float3 c = min(down13(src, smp, in.uv, p.texel.xy, true), float3(6.0e4));
  float br = max(c.r, max(c.g, c.b));                      // soft-knee threshold
  float rq = clamp(br - p.threshold + p.knee, 0.0, 2.0 * p.knee); rq = rq * rq / (4.0 * p.knee + 1e-5);
  return float4(c * max(rq, br - p.threshold) / max(br, 1e-5), 1.0);
}
fragment float4 fs_bloom_down(FSOut in [[stage_in]], constant BloomParams& p [[buffer(0)]], texture2d<float> src [[texture(0)]], sampler smp [[sampler(0)]]) {
  return float4(down13(src, smp, in.uv, p.texel.xy, false), 1.0);
}
fragment float4 fs_bloom_up(FSOut in [[stage_in]], constant BloomParams& p [[buffer(0)]], texture2d<float> lower [[texture(0)]],
                            texture2d<float> current [[texture(1)]], sampler smp [[sampler(0)]]) {
  float2 t = p.texel.xy;                                   // 3x3 tent on the lower (smaller) level
  float3 u = lower.sample(smp, in.uv + float2(-t.x, -t.y)).rgb + lower.sample(smp, in.uv + float2(t.x, -t.y)).rgb
           + lower.sample(smp, in.uv + float2(-t.x, t.y)).rgb + lower.sample(smp, in.uv + float2(t.x, t.y)).rgb
           + 2.0 * (lower.sample(smp, in.uv + float2(0, -t.y)).rgb + lower.sample(smp, in.uv + float2(0, t.y)).rgb
                  + lower.sample(smp, in.uv + float2(-t.x, 0)).rgb + lower.sample(smp, in.uv + float2(t.x, 0)).rgb)
           + 4.0 * lower.sample(smp, in.uv).rgb;
  return float4(mix(current.sample(smp, in.uv).rgb, u / 16.0, p.scatter), 1.0);
}

// ---------------------------------------------------------------- depth of field (scatter-as-gather disc)
static float cocAt(float2 uv, constant DofParams& p, constant FrameUniforms& f, depth2d<float> depth, sampler smp) {   // signed circle of confusion (px)
  return clamp((linearDepth(depth.sample(smp, uv), f) - p.focusDistance) / p.focusRange, -1.0, 1.0) * p.maxBlurPixels;
}
fragment float4 fs_dof(FSOut in [[stage_in]], constant DofParams& p [[buffer(0)]], constant FrameUniforms& f [[buffer(1)]],
                       texture2d<float> color [[texture(0)]], depth2d<float> depth [[texture(1)]], sampler smp [[sampler(0)]]) {
  float c0 = abs(cocAt(in.uv, p, f, depth, smp)); float3 sum = color.sample(smp, in.uv).rgb; float w = 1.0;
  const uint N = 24; const float golden = 2.39996323;
  for (uint i = 0; i < N; i++) {
    float r = sqrt((float(i) + 0.5) / float(N)) * p.maxBlurPixels, a = float(i) * golden;
    float2 uv = in.uv + float2(cos(a), sin(a)) * r * p.texel.xy;
    float cs = abs(cocAt(uv, p, f, depth, smp));
    float wt = saturate(min(cs, max(c0, cs * 0.5)) - r + 1.0);   // samples blur over us only if their own CoC reaches this pixel
    sum += color.sample(smp, uv).rgb * wt; w += wt;
  }
  return float4(sum / w, 1.0);
}
// ---------------------------------------------------------------- camera motion blur (depth reprojection)
fragment float4 fs_motion_blur(FSOut in [[stage_in]], constant MotionBlurParams& p [[buffer(0)]], constant FrameUniforms& f [[buffer(1)]],
                               texture2d<float> color [[texture(0)]], depth2d<float> depth [[texture(1)]], sampler smp [[sampler(0)]]) {
  float4 w = f.invViewProj * float4(in.uv.x * 2.0 - 1.0, 1.0 - in.uv.y * 2.0, depth.sample(smp, in.uv), 1.0); w /= w.w;
  float4 prev = f.prevViewProj * w; float2 puv = float2(prev.x / prev.w * 0.5 + 0.5, 0.5 - prev.y / prev.w * 0.5);
  float2 vel = (in.uv - puv) * p.strength; float len = length(vel);
  if (len < 0.5 * p.texel.x) return color.sample(smp, in.uv);
  vel *= min(1.0, 0.05 / len);                             // cap at 5% of the screen
  float3 sum = 0.0;
  for (uint i = 0; i < p.samples; i++) { float t = (float(i) + ign(in.position.xy)) / float(p.samples) - 0.5; sum += color.sample(smp, in.uv + vel * t).rgb; }
  return float4(sum / float(p.samples), 1.0);
}
// ---------------------------------------------------------------- screen-space reflections (view-space march + refinement)
fragment float4 fs_ssr(FSOut in [[stage_in]], constant SSRParams& p [[buffer(0)]], constant FrameUniforms& f [[buffer(1)]],
                       texture2d<float> color [[texture(0)]], depth2d<float> depth [[texture(1)]], texture2d<float> gbuffer [[texture(2)]], sampler smp [[sampler(0)]]) {
  float4 base = color.sample(smp, in.uv); float4 gb = gbuffer.sample(smp, in.uv);
  float d = depth.sample(smp, in.uv);
  if (d >= 1.0 || gb.a <= 0.01 || gb.b > p.maxRoughness) return base;
  float3 P = viewPosFromDepth(in.uv, d, f), Nw = octDecode(gb.rg), N = normalize((f.view * float4(Nw, 0.0)).xyz);
  float3 R = reflect(normalize(P), N);
  if (R.z > 0.6) return base;                              // towards the camera: leaves the screen immediately
  float stepLen = p.maxDistance / float(p.steps); float3 pos = P; float2 hitUV = 0.0; bool hit = false; float tHit = 0.0;
  for (uint i = 1; i <= p.steps; i++) {
    pos = P + R * (stepLen * float(i) * (0.5 + 0.5 * ign(in.position.xy)));
    float4 c = f.proj * float4(pos, 1.0); float2 uv = float2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5);
    if (any(uv < 0.0) || any(uv > 1.0)) break;
    float sceneZ = viewPosFromDepth(uv, depth.sample(smp, uv), f).z, diff = sceneZ - pos.z;
    if (diff > 0.0 && diff < p.thickness) {                // ray went behind the depth surface: refine with bisection
      float3 lo = pos - R * stepLen, hi = pos;
      for (int k = 0; k < 4; k++) { float3 mid = (lo + hi) * 0.5; float4 mc = f.proj * float4(mid, 1.0);
        float2 muv = float2(mc.x / mc.w * 0.5 + 0.5, 0.5 - mc.y / mc.w * 0.5);
        if (viewPosFromDepth(muv, depth.sample(smp, muv), f).z > mid.z) hi = mid; else lo = mid; hitUV = muv; }
      hit = true; tHit = float(i) / float(p.steps); break;
    }
  }
  if (!hit) return base;
  float2 edge = smoothstep(0.0, 0.1, hitUV) * (1.0 - smoothstep(0.9, 1.0, hitUV));
  float fade = edge.x * edge.y * (1.0 - tHit) * (1.0 - gb.b / p.maxRoughness) * saturate(1.0 - R.z * 1.6);
  float3 refl = color.sample(smp, hitUV).rgb;
  return float4(mix(base.rgb, refl, saturate(gb.a * fade * p.intensity)), base.a);
}

// ---------------------------------------------------------------- tone mapping + colour grading
static float3 aces(float3 x) { return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14)); }
fragment float4 fs_tonemap(FSOut in [[stage_in]], constant ToneMapParams& p [[buffer(0)]], texture2d<float> hdr [[texture(0)]],
                           texture2d<float> bloom [[texture(1)]], sampler smp [[sampler(0)]]) {
  float3 c = hdr.sample(smp, in.uv).rgb + bloom.sample(smp, in.uv).rgb * p.bloomIntensity;
  c = max(c * p.exposure, 0.0) * p.whiteBalance.rgb * p.colorFilter.rgb;
  if (p.toneMapper == 0) c = aces(c); else if (p.toneMapper == 1) c = c / (1.0 + luminance(c)); else c = saturate(c);
  c *= p.brightness;
  float3 e = linearToSRGB(saturate(c));                    // grade in display (perceptual) space
  e = saturate((e - 0.5) * p.contrast + 0.5);
  e = saturate(mix(float3(luminance(e)), e, p.saturation));
  float2 v = in.uv - 0.5; e *= 1.0 - p.vignette * dot(v, v) * 1.6;
  e = pow(e, 1.0 / p.gamma);
  float luma = p.writeLuma ? dot(e, float3(0.299, 0.587, 0.114)) : 1.0;
  return float4(p.outputLinear ? srgbToLinear(e) : e, luma);   // sRGB drawable encodes in hardware; LDR target stores encoded
}

// ---------------------------------------------------------------- FXAA 3.11 (quality, 12-step edge search) + upscale
fragment float4 fs_fxaa(FSOut in [[stage_in]], constant FXAAParams& p [[buffer(0)]], texture2d<float> tex [[texture(0)]], sampler smp [[sampler(0)]]) {
  float2 uv = in.uv, t = p.texel.xy;
  float lM = tex.sample(smp, uv).a, lN = tex.sample(smp, uv + float2(0, -t.y)).a, lS = tex.sample(smp, uv + float2(0, t.y)).a;
  float lE = tex.sample(smp, uv + float2(t.x, 0)).a, lW = tex.sample(smp, uv + float2(-t.x, 0)).a;
  float lMax = max(lM, max(max(lN, lS), max(lE, lW))), lMin = min(lM, min(min(lN, lS), min(lE, lW))), range = lMax - lMin;
  float3 rgbM = tex.sample(smp, uv).rgb;
  if (range < max(p.edgeThresholdMin, lMax * p.edgeThreshold)) return float4(srgbToLinear(rgbM), 1.0);
  float lNW = tex.sample(smp, uv + float2(-t.x, -t.y)).a, lNE = tex.sample(smp, uv + float2(t.x, -t.y)).a;
  float lSW = tex.sample(smp, uv + float2(-t.x, t.y)).a, lSE = tex.sample(smp, uv + float2(t.x, t.y)).a;
  float edgeH = abs(lNW + lNE - 2.0 * lN) + 2.0 * abs(lW + lE - 2.0 * lM) + abs(lSW + lSE - 2.0 * lS);
  float edgeV = abs(lNW + lSW - 2.0 * lW) + 2.0 * abs(lN + lS - 2.0 * lM) + abs(lNE + lSE - 2.0 * lE);
  bool horizontal = edgeH >= edgeV;
  float l1 = horizontal ? lN : lW, l2 = horizontal ? lS : lE, g1 = abs(l1 - lM), g2 = abs(l2 - lM);
  float stepLen = horizontal ? t.y : t.x; float lLocal;
  if (g1 >= g2) { stepLen = -stepLen; lLocal = 0.5 * (l1 + lM); } else lLocal = 0.5 * (l2 + lM);
  float gScaled = 0.25 * max(g1, g2);
  float2 cuv = uv; if (horizontal) cuv.y += stepLen * 0.5; else cuv.x += stepLen * 0.5;
  float2 off = horizontal ? float2(t.x, 0) : float2(0, t.y);
  float2 uv1 = cuv - off, uv2 = cuv + off; float e1 = tex.sample(smp, uv1).a - lLocal, e2 = tex.sample(smp, uv2).a - lLocal;
  bool d1 = abs(e1) >= gScaled, d2 = abs(e2) >= gScaled;
  const float quality[12] = { 1.0, 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0 };
  for (int i = 0; i < 12 && !(d1 && d2); i++) {
    if (!d1) { uv1 -= off * quality[i]; e1 = tex.sample(smp, uv1).a - lLocal; d1 = abs(e1) >= gScaled; }
    if (!d2) { uv2 += off * quality[i]; e2 = tex.sample(smp, uv2).a - lLocal; d2 = abs(e2) >= gScaled; }
  }
  float dist1 = horizontal ? uv.x - uv1.x : uv.y - uv1.y, dist2 = horizontal ? uv2.x - uv.x : uv2.y - uv.y;
  bool closer1 = dist1 < dist2; float dist = min(dist1, dist2), span = dist1 + dist2;
  bool correct = ((closer1 ? e1 : e2) < 0.0) != (lM < lLocal);
  float pixelOffset = correct ? -dist / span + 0.5 : 0.0;
  float avg = (2.0 * (lN + lS + lE + lW) + lNW + lNE + lSW + lSE) / 12.0;
  float sub = saturate(abs(avg - lM) / range); sub = (-2.0 * sub + 3.0) * sub * sub; float subOffset = sub * sub * p.subpix;
  float o = max(pixelOffset, subOffset);
  float2 fuv = uv; if (horizontal) fuv.y += o * stepLen; else fuv.x += o * stepLen;
  return float4(srgbToLinear(tex.sample(smp, fuv).rgb), 1.0);
}
fragment float4 fs_present(FSOut in [[stage_in]], texture2d<float> tex [[texture(0)]], sampler smp [[sampler(0)]]) {
  return float4(srgbToLinear(tex.sample(smp, in.uv).rgb), 1.0);
}
// Example custom LDR effect for the modular stack: luma-adaptive sharpen (input colour in texture 0).
fragment float4 fs_sharpen(FSOut in [[stage_in]], constant FrameUniforms& f [[buffer(1)]], texture2d<float> tex [[texture(0)]], sampler smp [[sampler(0)]]) {
  float2 t = f.renderParams.xy; float4 c = tex.sample(smp, in.uv);
  float3 n = tex.sample(smp, in.uv + float2(0, -t.y)).rgb + tex.sample(smp, in.uv + float2(0, t.y)).rgb
           + tex.sample(smp, in.uv + float2(-t.x, 0)).rgb + tex.sample(smp, in.uv + float2(t.x, 0)).rgb;
  float3 s = saturate(c.rgb + (c.rgb * 4.0 - n) * 0.15);
  return float4(s, dot(s, float3(0.299, 0.587, 0.114)));
}

// ---------------------------------------------------------------- volumetric fog (Stage 9.5, UNVERIFIED: never compiled)
// Ray-march from the camera to the scene depth (clamped to maxDistance) through a height-exponential medium with value-noise breakup. Each step adds sun in-scatter
// (Henyey-Greenstein phase, NO shadowing) and extinguishes the scene colour with Beer-Lambert transmittance.
static float vfHash(float3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
static float vfNoise(float3 x) {
  float3 i = floor(x), fr = fract(x); fr = fr * fr * (3.0 - 2.0 * fr);
  return mix(mix(mix(vfHash(i), vfHash(i + float3(1, 0, 0)), fr.x), mix(vfHash(i + float3(0, 1, 0)), vfHash(i + float3(1, 1, 0)), fr.x), fr.y),
             mix(mix(vfHash(i + float3(0, 0, 1)), vfHash(i + float3(1, 0, 1)), fr.x), mix(vfHash(i + float3(0, 1, 1)), vfHash(i + float3(1, 1, 1)), fr.x), fr.y), fr.z);
}
fragment float4 fs_volfog(FSOut in [[stage_in]], constant VolFogParams& p [[buffer(0)]], constant FrameUniforms& f [[buffer(1)]],
                          texture2d<float> color [[texture(0)]], depth2d<float> depth [[texture(1)]], sampler smp [[sampler(0)]]) {
  float3 scene = color.sample(smp, in.uv).rgb; float d = depth.sample(smp, in.uv);
  float4 w = f.invViewProj * float4(in.uv.x * 2.0 - 1.0, 1.0 - in.uv.y * 2.0, d, 1.0); float3 P = w.xyz / w.w;
  float3 ro = f.cameraPos.xyz; float3 rd = P - ro; float len = length(rd); if (len < 1e-4) return float4(scene, 1.0); rd /= len;
  len = min(len, p.maxDistance); uint n = max(p.steps, 4u); float dt = len / float(n);
  float jitter = ign(in.position.xy + float(f.counts.w & 63u) * 5.588);           // per-pixel jitter hides the step banding
  const float cosT = dot(rd, f.sunDir.xyz); const float g = p.anisotropy;
  const float phase = (1.0 - g * g) / (4.0 * kPI * pow(max(1.0 + g * g - 2.0 * g * cosT, 1e-3), 1.5));
  float3 scatter = 0.0; float trans = 1.0; const float k = max(p.heightFalloff, 1e-4);
  for (uint i = 0; i < n; i++) {
    float t = (float(i) + jitter) * dt; float3 q = ro + rd * t;
    float dens = p.density * exp(-k * max(q.y - p.heightOffset, 0.0));
    if (p.noise > 0.0) dens *= mix(1.0, vfNoise(q * p.noiseScale + float3(f.cameraParams.y * 0.02, 0.0, 0.0)) * 2.0, p.noise);
    float ext = max(dens, 0.0) * dt; float stepT = exp(-ext);
    float3 inscatter = (f.sunColor.rgb * phase * 4.0 * kPI * 0.25 + f.skyZenith.rgb * f.skyZenith.w * 0.25) * p.tint.rgb * p.intensity;
    scatter += trans * (1.0 - stepT) * inscatter; trans *= stepT;
  }
  return float4(scene * trans + scatter, 1.0);
}
