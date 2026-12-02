#version 460 core
// 亮部擷取 + 縮小一半：每個輸出 pixel 對應 HDR 的 2x2 pixel，
// 每個只留下亮度 > 1 的部分再平均（框架的 HDR 貼圖是 GL_NEAREST，直接取樣會漏掉很小的螢火蟲）
out vec4 fragColor;
layout(binding = 4) uniform sampler2D uScene;

vec3 bright(ivec2 p)
{
	vec3 c = max(texelFetch(uScene, p, 0).rgb, vec3(0.0));
	float brightness = dot(c, vec3(0.2126, 0.7152, 0.0722));
	return brightness > 1.0 ? c : vec3(0.0);
}

void main()
{
	ivec2 size = textureSize(uScene, 0) - 1;
	ivec2 p = ivec2(gl_FragCoord.xy) * 2;
	vec3 sum = bright(min(p, size)) + bright(min(p + ivec2(1, 0), size))
	         + bright(min(p + ivec2(0, 1), size)) + bright(min(p + ivec2(1, 1), size));
	fragColor = vec4(sum * 0.25, 1.0);
}
