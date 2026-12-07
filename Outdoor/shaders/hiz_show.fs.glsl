#version 460 core
// C：顯示 Hi-Z 的某一層（規格的顯示方式）：
// 深度 → 用反投影矩陣還原 view-space z → -z / 512 後 clamp 成灰階（越遠越白）
out vec4 fragColor;
layout(binding = 14) uniform sampler2D uHiZ;
uniform int uLevel;
uniform ivec4 uViewport;   // player viewport（x, y, w, h）
uniform mat4 uInvProj;

void main() {
    vec2 uv = (gl_FragCoord.xy - vec2(uViewport.xy)) / vec2(uViewport.zw);
    ivec2 size = textureSize(uHiZ, uLevel);
    float d = texelFetch(uHiZ, clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1), uLevel).r;
    vec4 v = uInvProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);
    float viewZ = v.z / v.w;
    fragColor = vec4(vec3(clamp(-viewZ / 512.0, 0.0, 1.0)), 1.0);
}
