#version 450
// fs_solid: colour from fragment buffer/bytes slot 0 (binding 16).
layout(std430,set=0,binding=16) readonly buffer C { vec4 color; };
layout(location=0) out vec4 o;
void main(){ o=color; }
