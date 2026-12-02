#version 460 core
// Geometry pass FS：不算光，只把光照需要的資料用 MRT 一次寫進 5 張 G-buffer
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vTangent;
in vec2 vUV;

layout(location = 0) out vec4 gPosition;   // world 位置；a = 1 表示這個 pixel 有物件
layout(location = 1) out vec4 gNormal;     // world 法線
layout(location = 2) out vec4 gAmbient;    // Ka x 漫反射色；a = 地板遮罩（SSR 用）
layout(location = 3) out vec4 gDiffuse;    // Kd 或 map_Kd 貼圖顏色
layout(location = 4) out vec4 gSpecular;   // rgb = Ks、a = Ns

layout(binding = 0) uniform sampler2D uDiffuseTex;   // map_Kd
layout(binding = 1) uniform sampler2D uNormalTex;    // trice 的 tricnorm.jpg
uniform bool uHasDiffuseTex;
uniform bool uUseNormalMap;
uniform vec3 uKa, uKd, uKs;
uniform float uNs;
uniform float uIsFloor;

void main()
{
	// 規格：有 map_Kd 就用貼圖，沒有就用 Kd；貼圖 alpha < 0.5 的地方丟掉（盆栽葉子的鏤空）
	vec3 kd = uKd;
	if (uHasDiffuseTex)
	{
		vec4 t = texture(uDiffuseTex, vUV);
		if (t.a < 0.5) discard;
		kd = t.rgb;
	}

	vec3 N = normalize(vNormal);
	if (uUseNormalMap)
	{
		// Normal mapping：貼圖存的是 tangent space 的法線（[0,1] 要轉回 [-1,1]）
		// TBN 把它轉到 world space：T = tangent（先對 N 做 Gram-Schmidt 讓它垂直）、B = N x T
		vec3 T = normalize(vTangent - dot(vTangent, N) * N);
		vec3 B = cross(N, T);
		vec3 n = texture(uNormalTex, vUV).rgb * 2.0 - 1.0;
		N = normalize(mat3(T, B, N) * n);
	}

	gPosition = vec4(vWorldPos, 1.0);
	gNormal = vec4(N, 1.0);
	gAmbient = vec4(uKa * kd, uIsFloor);
	gDiffuse = vec4(kd, 1.0);
	gSpecular = vec4(uKs, uNs);
}
