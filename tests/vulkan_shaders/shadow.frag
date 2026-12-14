#version 450
// fs_shadow: depth comparison sample (PCF sampler) of the depth texture in slot 0; reference depth = params.y.
layout(set=0,binding=32) uniform texture2D uTex; layout(set=0,binding=48) uniform samplerShadow uSamp;
layout(std430,set=0,binding=16) readonly buffer C { vec4 params; };
layout(location=0) in vec2 vUV; layout(location=0) out vec4 o;
void main(){ float s=texture(sampler2DShadow(uTex,uSamp),vec3(vUV,params.y)); o=vec4(s,s,s,1.0); }
