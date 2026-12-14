#version 450
// vs_fullscreen: 3 vertices cover the screen, uv (0,0) top-left.
layout(location=0) out vec2 vUV;
void main(){ vec2 p=vec2((gl_VertexIndex<<1)&2, gl_VertexIndex&2); vUV=p; gl_Position=vec4(p*2.0-1.0,0.0,1.0); vUV=vec2(p.x,1.0-p.y); }
