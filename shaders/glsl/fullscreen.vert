#version 450
// vs_fullscreen (and vs_sky with -DNX_SKY: same triangle on the far plane, drawn with depth test LessEqual). uv (0,0) = top-left texel (Metal convention).
// Requires a negative-height viewport (VK_KHR_maintenance1 / Vulkan 1.1 core) so clip y = +1 is the top row, exactly as in Metal; see README.md.
layout(location = 0) out vec2 vUV;
void main() {
  uint vid = uint(gl_VertexIndex);
  vec2 p = vec2(float((vid << 1) & 2u), float(vid & 2u)) * 2.0 - 1.0;
#ifdef NX_SKY
  gl_Position = vec4(p, 1.0, 1.0);
#else
  gl_Position = vec4(p, 0.0, 1.0);
#endif
  vUV = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);
}
