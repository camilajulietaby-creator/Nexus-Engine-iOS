// Sky / fog / atmosphere (platform/ios/App/ShaderCommon.h skyRadiance etc.). Fragment stage only; needs nx_types.glsl and the sky map at (set 2, binding 11) + sampler 0.
#ifndef NX_SKY_GLSL
#define NX_SKY_GLSL
layout(set = NX_SET_TEX, binding = 11) uniform texture2D tSkyMap;
layout(set = NX_SET_SMP, binding = 0) uniform sampler sSky;

vec3 equirect(vec3 d) {
  float u = atan(d.x, -d.z) / (2.0 * kPI) + 0.5, v = acos(clamp(d.y, -1.0, 1.0)) / kPI;
  return textureLod(sampler2D(tSkyMap, sSky), vec2(u, v), 0.0).rgb;
}
float hash21(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise2(vec2 p) { vec2 i = floor(p), fr = fract(p); fr = fr * fr * (3.0 - 2.0 * fr);
  return mix(mix(hash21(i), hash21(i + vec2(1, 0)), fr.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), fr.x), fr.y); }
float cloudDensity(vec2 p, float coverage) {
  float n = 0.0, a = 0.5; for (int i = 0; i < 4; i++) { n += a * vnoise2(p); p = p * 2.03 + 17.0; a *= 0.5; }
  float thr = 1.0 - coverage; return smoothstep(thr - 0.08, thr + 0.22, n);
}
vec3 skyLayers(vec3 d, vec3 col, bool withSun) {
  float day = saturate(f.sunDir.y * 4.0 + 0.3);
  if (withSun && d.y > 0.0) {
    float night = (1.0 - day) * f.cloudParams.w;
    if (night > 0.0) {
      vec3 q = d * 260.0, cell = floor(q); float h = hash21(cell.xy + cell.z * 7.0);
      if (h > 0.9955) { vec3 jit = vec3(hash21(cell.yz + 3.1), hash21(cell.zx + 5.7), hash21(cell.xy + 9.3)) * 0.5 + 0.25;
        float r = length(q - (cell + jit)); float rad = 0.10 + 0.16 * hash21(cell.xz + 1.7);
        float tw = 0.75 + 0.25 * sin(f.cloudParams.z * (1.5 + 3.0 * h) + h * 200.0);
        col += smoothstep(rad, 0.0, r) * night * tw * (0.5 + 0.5 * hash21(cell.yz)) * saturate(d.y * 4.0); } }
    if (f.moonDir.w > 0.0) { float cm = dot(d, normalize(f.moonDir.xyz)); float disk = smoothstep(0.99985, 0.99992, cm); col += vec3(0.85, 0.9, 1.0) * disk * f.moonDir.w * 6.0 * (1.0 - 0.9 * f.cloudParams.x); }
  }
  float cov = f.cloudParams.x;
  if (cov > 0.01 && d.y > 0.02) {
    vec2 uv = d.xz / (d.y + 0.2) * 1.6 + vec2(f.cloudParams.z * 0.02, f.cloudParams.z * 0.008);
    float c = cloudDensity(uv, cov) * saturate(d.y * 5.0);
    float lit = saturate(0.35 + 0.65 * saturate(f.sunDir.y + 0.2)) * (1.0 - 0.7 * f.cloudParams.y);
    vec3 cc = (f.skyZenith.rgb * 0.8 + f.sunColor.rgb * 0.15) * lit + f.skyHorizon.rgb * 0.2;
    col = mix(col, cc, c * (0.55 + 0.4 * cov));
  }
  return col;
}
vec3 sunLayer(vec3 d, float t, bool withDisc) {
  float cosT = dot(d, f.sunDir.xyz); if (cosT <= 0.0) return vec3(0.0);
  float R = 0.0047 * max(f.sunDir.w, 0.1);
  float x = length(cross(d, f.sunDir.xyz)) / R;
  float cloud = f.cloudParams.x;
  vec3 warm = vec3(1.0, 0.80, 0.58);
  vec3 sun = vec3(0.0);
  float glow = exp(-x * 0.9) * 0.55 + exp(-x * 0.18) * 0.16;
  float halo = 0.30 / (1.0 + (x * x) * 0.035);
  sun += mix(vec3(1.0), warm, saturate(x * 0.15)) * (glow + halo) * (1.0 - 0.6 * cloud);
  if (withDisc) {
    float aa = max(fwidth(x), 1e-3);
    float edge = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, x);
    float mu = sqrt(saturate(1.0 - x * x));
    vec3 limb = saturate(1.0 - vec3(0.42, 0.68, 0.90) * (1.0 - mu));
    sun += limb * edge * 60.0 * (1.0 - 0.95 * cloud);
  }
  float horizon = withDisc ? smoothstep(-0.0015, 0.0015, t) : saturate(t * 8.0 + 1.0);
  return f.sunColor.rgb * sun * horizon;
}
vec3 skyRadiance(vec3 d, bool withSun) {
  vec3 col;
  if (f.skyHorizon.w > 0.5) col = equirect(d) * f.sunColor.w;
  else {
    float t = d.y;
    col = t >= 0.0 ? mix(f.skyHorizon.rgb, f.skyZenith.rgb, pow(saturate(t), 0.45))
                   : mix(f.skyHorizon.rgb, f.groundColor.rgb, saturate(-t * 4.0));
    float cosT = dot(d, f.sunDir.xyz);
    const float g = 0.76;
    float mie = (1.0 - g * g) / (4.0 * kPI * pow(max(1e-4, 1.0 + g * g - 2.0 * g * cosT), 1.5));
    col += f.sunColor.rgb * mie * 0.025 * saturate(t * 8.0 + 1.0);
    col += sunLayer(d, t, withSun);
    col = skyLayers(d, col, withSun);
  }
  return col;
}
#endif
