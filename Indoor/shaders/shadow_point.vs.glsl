#version 460 core
// B：點光源 cubemap 的 VS（一次畫一個面：uVP = 90° 透視 * 看向那個面的 lookAt）
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aUV;
uniform mat4 uM;
uniform mat4 uVP;
out vec3 vWorldPos;
out vec2 vUV;
void main() {
    vec4 wp = uM * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vUV = aUV;
    gl_Position = uVP * wp;
}
