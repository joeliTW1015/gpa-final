#version 460 core
// SSAO（講義 10 半球取樣法）：在 view space 的法向半球內取 64 個點，
// 點落在「已經畫出的表面」後面就算被擋；輸出 A = 沒被擋的比例，之後乘在 ambient 上
in vec2 vUV;
out float fragAO;

layout(binding = 0) uniform sampler2D gPosition;
layout(binding = 1) uniform sampler2D gNormal;
layout(binding = 2) uniform sampler2D uNoise;
uniform vec3 uSamples[64];
uniform mat4 uV, uP;
uniform vec2 uNoiseScale;

const int KERNEL_SIZE = 64;    // 規格
const float RADIUS = 0.5;      // 規格
const float BIAS = 0.025;      // 規格

void main()
{
	vec4 wp = texture(gPosition, vUV);
	if (wp.a == 0.0) { fragAO = 1.0; return; }   // 背景沒有遮蔽

	// G-buffer 存的是 world space，SSAO 要在 view space 做（深度比較用 view z）
	vec3 fragPos = (uV * vec4(wp.xyz, 1.0)).xyz;
	vec3 normal = normalize(mat3(uV) * texture(gNormal, vUV).xyz);

	// 用 noise 向量建一個隨機旋轉的 TBN，把 tangent space 的 kernel 轉到 view space
	vec3 randomVec = normalize(texture(uNoise, vUV * uNoiseScale).xyz);
	vec3 T = normalize(randomVec - normal * dot(randomVec, normal));
	vec3 B = cross(normal, T);
	mat3 TBN = mat3(T, B, normal);

	float occlusion = 0.0;
	for (int i = 0; i < KERNEL_SIZE; i++)
	{
		vec3 samplePos = fragPos + TBN * uSamples[i] * RADIUS;
		// 樣本投影到螢幕，讀那個位置上已存表面的 view z
		vec4 offset = uP * vec4(samplePos, 1.0);
		offset.xy = offset.xy / offset.w * 0.5 + 0.5;
		vec4 sp = texture(gPosition, offset.xy);
		if (sp.a == 0.0) continue;
		float sceneDepth = (uV * vec4(sp.xyz, 1.0)).z;
		// range check：表面離這個 pixel 太遠（例如遠處前景）就不算，避免物體邊緣出現黑邊
		float rangeCheck = smoothstep(0.0, 1.0, RADIUS / abs(fragPos.z - sceneDepth));
		// view space 看向 -z，sceneDepth 比樣本大（更靠近相機）→ 樣本在表面後面 → 被擋
		occlusion += (sceneDepth >= samplePos.z + BIAS ? 1.0 : 0.0) * rangeCheck;
	}
	fragAO = 1.0 - occlusion / float(KERNEL_SIZE);
}
