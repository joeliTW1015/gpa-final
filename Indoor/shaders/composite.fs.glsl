#version 460 core
// 合成：HDR 場景 + bloom，NPR 開啟時再用 Sobel 找輪廓畫黑線，輸出 LDR（0~1）
in vec2 vUV;
out vec4 fragColor;
layout(binding = 0) uniform sampler2D uScene;
layout(binding = 1) uniform sampler2D uBloom;
layout(binding = 2) uniform sampler2D gPosition;
layout(binding = 3) uniform sampler2D gNormal;
uniform bool uBloomOn;
uniform bool uEdgeOn;
uniform mat4 uV;

// Sobel 對「物體本身」做邊緣偵測：比較周圍 3x3 的深度與法線，變化大的地方就是輪廓
// 深度 = view space 的距離；法線的三個分量各做一次，取最大的梯度
vec4 geom(vec2 uv)
{
	vec4 p = texture(gPosition, uv);
	float depth = p.a == 0.0 ? 100.0 : -(uV * vec4(p.xyz, 1.0)).z;
	return vec4(texture(gNormal, uv).xyz, depth);
}

float sobelEdge()
{
	vec2 t = 1.0 / vec2(textureSize(gPosition, 0));
	vec4 s[9];
	for (int y = -1; y <= 1; y++)
		for (int x = -1; x <= 1; x++)
			s[(y + 1) * 3 + (x + 1)] = geom(vUV + vec2(x, y) * t);
	// Gx = [-1 0 1; -2 0 2; -1 0 1]，Gy = 轉置
	vec4 gx = -s[0] - 2.0 * s[3] - s[6] + s[2] + 2.0 * s[5] + s[8];
	vec4 gy = -s[0] - 2.0 * s[1] - s[2] + s[6] + 2.0 * s[7] + s[8];
	float normalEdge = length(vec3(length(vec2(gx.x, gy.x)), length(vec2(gx.y, gy.y)), length(vec2(gx.z, gy.z))));
	float depthEdge = length(vec2(gx.w, gy.w)) / max(s[4].w, 0.1);   // 遠處深度差本來就大，除以深度做正規化
	return (normalEdge > 1.0 || depthEdge > 0.5) ? 1.0 : 0.0;
}

void main()
{
	vec3 c = texture(uScene, vUV).rgb;
	if (uBloomOn) c += texture(uBloom, vUV).rgb;
	if (uEdgeOn) c *= 1.0 - sobelEdge();
	fragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
