#version 460 core
// B：Volumetric light 第 1 步：occlusion buffer（半解析度）
// 窗外（G-buffer 沒有物件）= 背景色 0.19（規格：背景色是這個效果的關鍵），
// 光源 = 螢幕上的發光圓（也只有窗外看得到：被房間擋住的部分是黑的），房間裡的物體 = 黑
out vec4 fragColor;
layout(binding = 0) uniform sampler2D gPosition;   // A 的 G-buffer：a = 0 表示背景
uniform vec2 uLightPx;         // 光源在這張半解析度貼圖上的 pixel 位置
uniform float uLightRadiusPx;  // 光源球投影到螢幕的半徑（pixel）

const vec3 BACKGROUND = vec3(0.19);          // 規格的背景色
const vec3 LIGHT_COLOR = vec3(1.0, 0.95, 0.85);

void main() {
    // 一個半解析度 pixel = 全解析度的 2x2：4 個都看一下，窗框邊緣比較平滑
    ivec2 full = ivec2(gl_FragCoord.xy) * 2;
    ivec2 maxP = textureSize(gPosition, 0) - 1;
    float background = 0.0;
    for (int i = 0; i < 4; i++)
        background += texelFetch(gPosition, min(full + ivec2(i & 1, i >> 1), maxP), 0).a == 0.0 ? 0.25 : 0.0;
    float d = length(gl_FragCoord.xy - uLightPx);
    float disc = 1.0 - smoothstep(uLightRadiusPx * 0.8, uLightRadiusPx, d);
    fragColor = vec4(background * mix(BACKGROUND, LIGHT_COLOR, disc), 1.0);
}
