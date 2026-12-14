#version 450
// vs_quad_z: axis aligned quad; vertex slot 1 (binding 1): rect (x0,y0,x1,y1) in clip space, z.
layout(std430,set=0,binding=1) readonly buffer P { vec4 rect; vec4 zw; };
layout(location=0) out vec2 vUV;
void main(){ vec2 c[6]=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1)); vec2 q=c[gl_VertexIndex];
  gl_Position=vec4(mix(rect.xy,rect.zw,q),zw.x,1.0); vUV=vec2(q.x,1.0-q.y); }
