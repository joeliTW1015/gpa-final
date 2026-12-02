#version 460 core
// Bloom 第一步：只留下亮度 > 1 的部分（HDR 才有超過 1 的值：發光球、面光源）
in vec2 vUV;
out vec4 fragColor;
layout(binding = 0) uniform sampler2D uScene;
void main()
{
	vec3 c = texture(uScene, vUV).rgb;
	float brightness = dot(c, vec3(0.2126, 0.7152, 0.0722));   // 人眼對綠色最敏感
	fragColor = vec4(brightness > 1.0 ? c : vec3(0.0), 1.0);
}
