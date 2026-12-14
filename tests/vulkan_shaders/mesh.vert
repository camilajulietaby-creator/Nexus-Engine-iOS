#version 450
// vs_mesh: VertexLayout::Mesh stream (locations 0..4), passes uv.
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm; layout(location=2) in vec2 aUV; layout(location=3) in vec4 aTan; layout(location=4) in vec2 aUV1;
layout(location=0) out vec2 vUV;
void main(){ gl_Position=vec4(aPos,1.0); vUV=aUV; }
