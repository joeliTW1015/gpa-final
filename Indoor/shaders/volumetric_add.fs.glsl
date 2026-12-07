#version 460 core
// B：Volumetric light 第 3 步：光束加回 HDR 場景（glBlendFunc(GL_ONE, GL_ONE)）
// 規格的 sample weight 0.4：散射結果加回場景時的比例
in vec2 vUV;
out vec4 fragColor;
layout(binding = 0) uniform sampler2D uScatter;
const float SAMPLE_WEIGHT = 0.4;
void main() {
    fragColor = vec4(texture(uScatter, vUV).rgb * SAMPLE_WEIGHT, 0.0);
}
