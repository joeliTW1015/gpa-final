#version 460 core
// B：點光源 cubemap 的 FS：深度改存「到光源的直線距離 / far」（0~1，線性）
// lighting 用「光源 → pixel」的方向查 cubemap，乘回 far 就能直接和 pixel 的距離比較，不用管是哪個面
in vec3 vWorldPos;
in vec2 vUV;
layout(binding = 0) uniform sampler2D uDiffuseTex;
uniform bool uHasDiffuseTex;
uniform vec3 uLightPos;
uniform float uFar;
void main() {
    if (uHasDiffuseTex && texture(uDiffuseTex, vUV).a < 0.5)
        discard;   // 葉子的鏤空
    gl_FragDepth = length(vWorldPos - uLightPos) / uFar;
}
