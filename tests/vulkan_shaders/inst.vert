#version 450
// vs_inst: small triangle moved by per-instance offsets read from vertex storage slot 2 (binding 2) at gl_InstanceIndex (includes baseInstance).
layout(std430,set=0,binding=2) readonly buffer I { vec4 offs[]; };
void main(){ vec2 v[3]=vec2[](vec2(-0.1,-0.1),vec2(0.1,-0.1),vec2(0.0,0.1)); gl_Position=vec4(v[gl_VertexIndex]+offs[gl_InstanceIndex].xy,0.0,1.0); }
