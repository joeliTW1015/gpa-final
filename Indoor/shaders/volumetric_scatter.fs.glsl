#version 460 core
// B：Volumetric light 第 2 步（GPU Gems 3 ch.13 的公式）
// 從這個 pixel 往光源的螢幕位置走 density 的距離，沿路取 NUM_SAMPLES 個樣本：
//   每個樣本 × weight × illuminationDecay，illuminationDecay 每步 × decay（離光源越遠的樣本越暗）
//   全部加起來 × exposure
in vec2 vUV;
out vec4 fragColor;
layout(binding = 0) uniform sampler2D uOcclusion;
uniform vec2 uLightUV;   // 光源的螢幕位置（0~1）

// 規格參數
const int NUM_SAMPLES = 100;
const float EXPOSURE = 0.2;
const float DECAY = 0.96815;
const float DENSITY = 0.926;
const float WEIGHT = 0.58767;

void main() {
    vec2 uv = vUV;
    vec2 delta = (uv - uLightUV) * (DENSITY / float(NUM_SAMPLES));
    vec3 color = texture(uOcclusion, uv).rgb;
    float illuminationDecay = 1.0;
    for (int i = 0; i < NUM_SAMPLES; i++) {
        uv -= delta;
        color += texture(uOcclusion, uv).rgb * illuminationDecay * WEIGHT;
        illuminationDecay *= DECAY;
    }
    fragColor = vec4(color * EXPOSURE, 1.0);
}
