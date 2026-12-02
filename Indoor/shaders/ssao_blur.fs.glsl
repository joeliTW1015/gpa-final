#version 460 core
// 4x4 平均：消掉 4x4 noise 旋轉造成的格狀雜訊
in vec2 vUV;
out float fragAO;
layout(binding = 0) uniform sampler2D uSSAO;

void main()
{
	vec2 texel = 1.0 / vec2(textureSize(uSSAO, 0));
	float sum = 0.0;
	for (int x = -2; x < 2; x++)
		for (int y = -2; y < 2; y++)
			sum += texture(uSSAO, vUV + vec2(x, y) * texel).r;
	fragAO = sum / 16.0;
}
