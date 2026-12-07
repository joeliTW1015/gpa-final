#version 460 core
// B：方向光 shadow map 的 FS：只寫深度；葉子 alpha < 0.5 的地方丟掉（影子才有葉子的形狀）
in vec2 vUV;
layout(binding = 0) uniform sampler2D uDiffuseTex;
uniform bool uHasDiffuseTex;
void main() {
    if (uHasDiffuseTex && texture(uDiffuseTex, vUV).a < 0.5)
        discard;
}
