#version 450
// vs_debug_line (Overlay.metal): one instance per line, 6 vertices = camera-facing quad. Buffers (vertex stage, set 0): 0 = DebugLineGPU[] , 1 = DebugParams.
struct DebugLineGPU { vec4 p0; vec4 p1; vec4 color; };   // p0.w = width in pixels
layout(std430, set = 0, binding = 0) readonly buffer NxLines { DebugLineGPU lines[]; };
layout(std140, set = 0, binding = 1) uniform NxDebugParams { mat4 viewProj; vec4 viewport; } P;   // viewport.xy = size in pixels
layout(location = 0) out vec4 vColor;
void main() {
  uint vid = uint(gl_VertexIndex), iid = uint(gl_InstanceIndex);
  DebugLineGPU L = lines[iid];
  vec4 c0 = P.viewProj * vec4(L.p0.xyz, 1.0), c1 = P.viewProj * vec4(L.p1.xyz, 1.0);
  const float eps = 1e-4;
  if (c0.w < eps && c1.w < eps) { gl_Position = vec4(2, 2, 2, 1); vColor = vec4(0.0); return; }
  if (c0.w < eps) { float t = (eps - c0.w) / (c1.w - c0.w); c0 = mix(c0, c1, t); }
  else if (c1.w < eps) { float t = (eps - c1.w) / (c0.w - c1.w); c1 = mix(c1, c0, t); }
  vec2 s0 = c0.xy / c0.w * P.viewport.xy * 0.5, s1 = c1.xy / c1.w * P.viewport.xy * 0.5;
  vec2 d = s1 - s0; float len = length(d);
  vec2 dir = len > 1e-5 ? d / len : vec2(1, 0);
  vec2 nrm = vec2(-dir.y, dir.x) * max(L.p0.w, 1.0) * 0.5;
  const uint idx[6] = uint[6](0u, 1u, 2u, 2u, 1u, 3u);
  uint k = idx[vid];
  bool isB = (k & 2u) != 0u; float side = ((k & 1u) != 0u) ? 1.0 : -1.0;
  vec4 c = isB ? c1 : c0;
  vec2 s = (isB ? s1 : s0) + nrm * side;
  gl_Position = vec4(s / (P.viewport.xy * 0.5) * c.w, c.z, c.w);
  vColor = vec4(L.color.rgb * L.color.a, L.color.a);
}
