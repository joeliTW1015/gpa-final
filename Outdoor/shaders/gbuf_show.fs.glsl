#version 460 core
// B：顯示一張 G-buffer。規格：位置與法線要 normalize(v) * 0.5 + 0.5（不 normalize 位置會一片白）
in vec2 vUV;
out vec4 fragColor;
layout(binding = 8) uniform sampler2D uTex;
uniform int uMode;   // 1 位置、2 法線、3 ambient、4 diffuse、5 specular

void main() {
    vec4 v = texture(uTex, vUV);
    if (uMode <= 2)
        fragColor = vec4(length(v.xyz) > 0.0 ? normalize(v.xyz) * 0.5 + 0.5 : vec3(0.0), 1.0);
    else
        fragColor = vec4(v.rgb, 1.0);
}
