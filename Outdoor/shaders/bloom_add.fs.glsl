#version 460 core
// 把模糊後的光暈輸出，由 glBlendFunc(GL_ONE, GL_ONE) 加到 outputFbo 原本的 HDR 顏色上
in vec2 vUV;
out vec4 fragColor;
layout(binding = 4) uniform sampler2D uBloom;
void main()
{
	fragColor = vec4(texture(uBloom, vUV).rgb, 0.0);
}
