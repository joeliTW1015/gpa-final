#version 460 core
// B：方向光 shadow map 的 VS：world → 光源的正交投影空間
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aUV;
uniform mat4 uM;
uniform mat4 uLightSpace;   // ortho * lookAt
out vec2 vUV;
void main() {
    vUV = aUV;
    gl_Position = uLightSpace * uM * vec4(aPos, 1.0);
}
