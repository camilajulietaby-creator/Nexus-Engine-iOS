#version 450
// vs_tri: CCW triangle (y-up clip space), depth z from vertex bytes slot 1 (binding 1) .x
layout(std430,set=0,binding=1) readonly buffer P { vec4 p; };
void main(){ vec2 v[3]=vec2[](vec2(-0.5,-0.5),vec2(0.5,-0.5),vec2(0.0,0.5)); gl_Position=vec4(v[gl_VertexIndex],p.x,1.0); }
