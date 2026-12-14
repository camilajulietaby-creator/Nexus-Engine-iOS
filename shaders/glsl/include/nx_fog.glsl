// Exponential height fog line integral (ShaderCommon.h applyFog). Fragment stage, needs nx_types.glsl.
#ifndef NX_FOG_GLSL
#define NX_FOG_GLSL
vec3 applyFog(vec3 color, vec3 P, float alpha) {
  float density = f.fogColor.w; if (density <= 0.0) return color;
  vec3 V = P - f.cameraPos.xyz; float dist = length(V); float d = max(0.0, dist - f.fogParams.z);
  if (d <= 0.0) return color;
  float k = max(f.fogParams.x, 1e-4), h0 = f.cameraPos.y - f.fogParams.y, h1 = P.y - f.fogParams.y;
  float dh = k * (h1 - h0);
  float fh = abs(dh) > 1e-4 ? (exp(-k * h0) - exp(-k * h1)) / dh : exp(-k * h0);
  float amount = min(1.0 - exp(-density * d * max(fh, 0.0)), f.fogParams.w);
  vec3 fogC = f.fogColor.rgb + f.sunColor.rgb * pow(saturate(dot(V / max(dist, 1e-4), f.sunDir.xyz)), 8.0) * 0.15;
  return mix(color, fogC * alpha, amount);
}
#endif
