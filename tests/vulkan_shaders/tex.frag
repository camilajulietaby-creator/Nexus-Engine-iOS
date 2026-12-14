#version 450
// fs_tex: texture slot 0 (binding 32) + sampler slot 0 (binding 48); fragment bytes slot 0 (binding 16): x = lod.
layout(set=0,binding=32) uniform texture2D uTex; layout(set=0,binding=48) uniform sampler uSamp;
layout(std430,set=0,binding=16) readonly buffer C { vec4 params; };
layout(location=0) in vec2 vUV; layout(location=0) out vec4 o;
void main(){ o=textureLod(sampler2D(uTex,uSamp),vUV,params.x); }
