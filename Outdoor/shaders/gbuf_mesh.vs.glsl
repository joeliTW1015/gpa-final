#version 460 core
// B：單一 mesh（魔法石、飛機）的 VS；G-buffer、shadow map、Hi-Z occluder 共用
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec4 aTangent;   // xyz + 手性（uv 鏡像時是 -1）

uniform mat4 uModel;
uniform mat4 uVP;

invariant gl_Position;   // G-buffer 與只寫深度的 program 算出相同深度（Hi-Z 的 occluder）

out vec3 vWorldPos;
out vec3 vNormal;
out vec4 vTangent;
out vec2 vUV;

void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    mat3 M = mat3(uModel);   // 只有旋轉 + 平移，法線可以直接乘
    vWorldPos = wp.xyz;
    vNormal = M * aNormal;
    vTangent = vec4(M * aTangent.xyz, aTangent.w);
    vUV = aUV;
    gl_Position = uVP * wp;
}
