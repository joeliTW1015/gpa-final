#version 460 core
// FXAA（NVIDIA，Timothy Lottes）的簡化版：
// 1. 用周圍 4 個角的亮度找出「邊的方向」
// 2. 沿著邊的方向取樣平均，鋸齒就被抹平
// 3. 平均結果的亮度超出鄰近範圍時（取樣跨過了別的邊），改用較短距離的結果
in vec2 vUV;
out vec4 fragColor;
layout(binding = 0) uniform sampler2D uImage;
uniform bool uFxaaOn;
uniform vec2 uTexel;

const float FXAA_REDUCE_MIN = 1.0 / 128.0;
const float FXAA_REDUCE_MUL = 1.0 / 8.0;
const float FXAA_SPAN_MAX = 8.0;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main()
{
	vec3 rgbM = texture(uImage, vUV).rgb;
	if (!uFxaaOn) { fragColor = vec4(rgbM, 1.0); return; }

	float lumaNW = luma(texture(uImage, vUV + vec2(-1.0, -1.0) * uTexel).rgb);
	float lumaNE = luma(texture(uImage, vUV + vec2(1.0, -1.0) * uTexel).rgb);
	float lumaSW = luma(texture(uImage, vUV + vec2(-1.0, 1.0) * uTexel).rgb);
	float lumaSE = luma(texture(uImage, vUV + vec2(1.0, 1.0) * uTexel).rgb);
	float lumaM = luma(rgbM);
	float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
	float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));

	// 亮度梯度的垂直方向 = 邊的走向
	vec2 dir;
	dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
	dir.y = ((lumaNW + lumaSW) - (lumaNE + lumaSE));
	float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.25 * FXAA_REDUCE_MUL, FXAA_REDUCE_MIN);
	float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
	dir = clamp(dir * rcpDirMin, vec2(-FXAA_SPAN_MAX), vec2(FXAA_SPAN_MAX)) * uTexel;

	// 沿邊取樣：近的兩點（A）與遠的四點（B）
	vec3 rgbA = 0.5 * (texture(uImage, vUV + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uImage, vUV + dir * (2.0 / 3.0 - 0.5)).rgb);
	vec3 rgbB = rgbA * 0.5 + 0.25 * (texture(uImage, vUV + dir * -0.5).rgb + texture(uImage, vUV + dir * 0.5).rgb);
	float lumaB = luma(rgbB);
	fragColor = vec4((lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB, 1.0);
}
