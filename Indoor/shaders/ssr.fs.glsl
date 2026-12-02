#version 460 core
// Screen space reflection：只處理地板的 pixel
// 在 view space 從地板點沿「反射方向」一步一步走，每一步投影回螢幕，
// 和 G-buffer 存的表面深度比較；射線跑到表面後面（且沒有太遠）就是打到了，取那個 pixel 的顏色當反射
in vec2 vUV;
out vec4 fragColor;

layout(binding = 0) uniform sampler2D uScene;      // 目前的 HDR 光照結果
layout(binding = 1) uniform sampler2D gPosition;
layout(binding = 2) uniform sampler2D gNormal;
layout(binding = 3) uniform sampler2D gAmbient;    // a = 地板遮罩
uniform mat4 uV, uP;

const int MAX_STEPS = 200;
const float STEP = 0.03;          // 每步走多遠（view space，公尺）
const float THICKNESS = 0.15;     // 射線在表面後面多深以內才算打到（太深表示從物體後面穿過）
const float REFLECTIVITY = 0.4;   // 反射顏色加回去的比例

// world 位置 → view space z（看向 -z，越遠越負）
float viewZ(vec2 uv) { return (uV * vec4(texture(gPosition, uv).xyz, 1.0)).z; }

// view space 的點 → 螢幕 uv
vec2 project(vec3 p)
{
	vec4 c = uP * vec4(p, 1.0);
	return c.xy / c.w * 0.5 + 0.5;
}

void main()
{
	vec3 base = texture(uScene, vUV).rgb;
	vec4 wp = texture(gPosition, vUV);
	if (wp.a == 0.0 || texture(gAmbient, vUV).a < 0.5) { fragColor = vec4(base, 1.0); return; }   // 不是地板

	vec3 P = (uV * vec4(wp.xyz, 1.0)).xyz;
	vec3 N = normalize(mat3(uV) * texture(gNormal, vUV).xyz);
	vec3 R = normalize(reflect(normalize(P), N));   // view space 中相機在原點，視線 = normalize(P)

	vec3 ray = P + N * 0.01;   // 先離開地板一點點，避免第一步就打到自己
	vec2 hitUV = vec2(-1.0);
	int i;
	for (i = 0; i < MAX_STEPS; i++)
	{
		ray += R * STEP;
		vec2 uv = project(ray);
		if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || ray.z > -0.01) break;   // 出了螢幕或跑到相機後面
		if (texture(gPosition, uv).a == 0.0) continue;
		float dz = viewZ(uv) - ray.z;   // > 0：射線在表面後面
		if (dz > 0.0 && dz < THICKNESS)
		{
			// 二分搜尋：在上一步與這一步之間找更精確的交點
			vec3 a = ray - R * STEP, b = ray;
			for (int k = 0; k < 8; k++)
			{
				vec3 m = (a + b) * 0.5;
				if (viewZ(project(m)) - m.z > 0.0) b = m; else a = m;
			}
			hitUV = project(b);
			break;
		}
	}

	vec3 color = base;
	if (hitUV.x >= 0.0)
	{
		// 反射點靠近螢幕邊緣、或走了很多步才打到時漸漸淡出，避免反射突然被切掉
		vec2 edge = smoothstep(vec2(0.0), vec2(0.1), hitUV) * (1.0 - smoothstep(vec2(0.9), vec2(1.0), hitUV));
		float fade = edge.x * edge.y * (1.0 - float(i) / float(MAX_STEPS));
		color += texture(uScene, hitUV).rgb * REFLECTIVITY * fade;
	}
	fragColor = vec4(color, 1.0);
}
