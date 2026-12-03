// NEXUS ENGINE - editor overlay (Stage 5): anti-aliased-ish screen-space lines for grid, axes, bounds and gizmos.
// UNVERIFIED: written without a Metal toolchain; compiled by the macOS CI job (see CMakeLists NX_METAL_SOURCES).
#include <metal_stdlib>
using namespace metal;

struct DebugLineGPU { float4 p0; float4 p1; float4 color; };     // p0.w = width in pixels
struct DebugParams { float4x4 viewProj; float4 viewport; };      // viewport.xy = size in pixels
struct OverlayOut { float4 position [[position]]; float4 color; };

// One instance per line, 6 vertices = 2 triangles forming a camera-facing quad.
vertex OverlayOut vs_debug_line(uint vid [[vertex_id]], uint iid [[instance_id]],
                                const device DebugLineGPU* lines [[buffer(0)]], constant DebugParams& P [[buffer(1)]]) {
  DebugLineGPU L = lines[iid];
  float4 c0 = P.viewProj * float4(L.p0.xyz, 1.0), c1 = P.viewProj * float4(L.p1.xyz, 1.0);
  // Clip the segment against the near plane (w > epsilon) so lines crossing behind the camera stay stable.
  const float eps = 1e-4;
  if (c0.w < eps && c1.w < eps) { OverlayOut o; o.position = float4(2, 2, 2, 1); o.color = float4(0); return o; }
  if (c0.w < eps) { float t = (eps - c0.w) / (c1.w - c0.w); c0 = mix(c0, c1, t); }
  else if (c1.w < eps) { float t = (eps - c1.w) / (c0.w - c1.w); c1 = mix(c1, c0, t); }
  float2 s0 = c0.xy / c0.w * P.viewport.xy * 0.5, s1 = c1.xy / c1.w * P.viewport.xy * 0.5;
  float2 d = s1 - s0; float len = length(d);
  float2 dir = len > 1e-5 ? d / len : float2(1, 0);
  float2 nrm = float2(-dir.y, dir.x) * max(L.p0.w, 1.0) * 0.5;
  // corners: 0:(a,-n) 1:(a,+n) 2:(b,-n) 3:(b,+n); triangles (0,1,2) (2,1,3)
  const uint idx[6] = {0, 1, 2, 2, 1, 3};
  uint k = idx[vid];
  bool isB = (k & 2) != 0; float side = (k & 1) ? 1.0 : -1.0;
  float4 c = isB ? c1 : c0;
  float2 s = (isB ? s1 : s0) + nrm * side;
  OverlayOut o; o.position = float4(s / (P.viewport.xy * 0.5) * c.w, c.z, c.w);
  o.color = float4(L.color.rgb * L.color.a, L.color.a);        // premultiplied alpha blend
  return o;
}
fragment float4 fs_debug_line(OverlayOut in [[stage_in]]) { return in.color; }
