#version 450
#extension GL_GOOGLE_include_directive : require
// fs_fxaa: FXAA 3.11 quality + upscale. Params = FXAAParams (buffer 0), texture 0 = LDR (rgb encoded, a = luma).
#define NX_NO_FRAME
#include "nx_types.glsl"
#include "nx_post.glsl"
layout(std140, set = 1, binding = 0) uniform NxFXAAParams { vec4 texel; float subpix, edgeThreshold, edgeThresholdMin, pad; } p;
layout(set = 2, binding = 0) uniform texture2D tTex;
void main() {
  vec2 uv = vUV, t = p.texel.xy;
  float lM = SAMP(tTex, uv).a, lN = SAMP(tTex, uv + vec2(0, -t.y)).a, lS = SAMP(tTex, uv + vec2(0, t.y)).a;
  float lE = SAMP(tTex, uv + vec2(t.x, 0)).a, lW = SAMP(tTex, uv + vec2(-t.x, 0)).a;
  float lMax = max(lM, max(max(lN, lS), max(lE, lW))), lMin = min(lM, min(min(lN, lS), min(lE, lW))), range = lMax - lMin;
  vec3 rgbM = SAMP(tTex, uv).rgb;
  if (range < max(p.edgeThresholdMin, lMax * p.edgeThreshold)) { outColor = vec4(srgbToLinear(rgbM), 1.0); return; }
  float lNW = SAMP(tTex, uv + vec2(-t.x, -t.y)).a, lNE = SAMP(tTex, uv + vec2(t.x, -t.y)).a;
  float lSW = SAMP(tTex, uv + vec2(-t.x, t.y)).a, lSE = SAMP(tTex, uv + vec2(t.x, t.y)).a;
  float edgeH = abs(lNW + lNE - 2.0 * lN) + 2.0 * abs(lW + lE - 2.0 * lM) + abs(lSW + lSE - 2.0 * lS);
  float edgeV = abs(lNW + lSW - 2.0 * lW) + 2.0 * abs(lN + lS - 2.0 * lM) + abs(lNE + lSE - 2.0 * lE);
  bool horizontal = edgeH >= edgeV;
  float l1 = horizontal ? lN : lW, l2 = horizontal ? lS : lE, g1 = abs(l1 - lM), g2 = abs(l2 - lM);
  float stepLen = horizontal ? t.y : t.x; float lLocal;
  if (g1 >= g2) { stepLen = -stepLen; lLocal = 0.5 * (l1 + lM); } else lLocal = 0.5 * (l2 + lM);
  float gScaled = 0.25 * max(g1, g2);
  vec2 cuv = uv; if (horizontal) cuv.y += stepLen * 0.5; else cuv.x += stepLen * 0.5;
  vec2 off = horizontal ? vec2(t.x, 0) : vec2(0, t.y);
  vec2 uv1 = cuv - off, uv2 = cuv + off; float e1 = SAMP(tTex, uv1).a - lLocal, e2 = SAMP(tTex, uv2).a - lLocal;
  bool d1 = abs(e1) >= gScaled, d2 = abs(e2) >= gScaled;
  const float quality[12] = float[12](1.0, 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0);
  for (int i = 0; i < 12 && !(d1 && d2); i++) {
    if (!d1) { uv1 -= off * quality[i]; e1 = SAMP(tTex, uv1).a - lLocal; d1 = abs(e1) >= gScaled; }
    if (!d2) { uv2 += off * quality[i]; e2 = SAMP(tTex, uv2).a - lLocal; d2 = abs(e2) >= gScaled; }
  }
  float dist1 = horizontal ? uv.x - uv1.x : uv.y - uv1.y, dist2 = horizontal ? uv2.x - uv.x : uv2.y - uv.y;
  bool closer1 = dist1 < dist2; float dist = min(dist1, dist2), span = dist1 + dist2;
  bool correct = ((closer1 ? e1 : e2) < 0.0) != (lM < lLocal);
  float pixelOffset = correct ? -dist / span + 0.5 : 0.0;
  float avg = (2.0 * (lN + lS + lE + lW) + lNW + lNE + lSW + lSE) / 12.0;
  float sub = saturate(abs(avg - lM) / range); sub = (-2.0 * sub + 3.0) * sub * sub; float subOffset = sub * sub * p.subpix;
  float o = max(pixelOffset, subOffset);
  vec2 fuv = uv; if (horizontal) fuv.y += o * stepLen; else fuv.x += o * stepLen;
  outColor = vec4(srgbToLinear(SAMP(tTex, fuv).rgb), 1.0);
}
