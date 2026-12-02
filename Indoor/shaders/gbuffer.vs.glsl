#version 460 core
// Geometry pass VS：把頂點轉到 world space（G-buffer 存 world 位置與法線）與 clip space
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec3 aTangent;

uniform mat4 uM, uV, uP;

out vec3 vWorldPos;
out vec3 vNormal;
out vec3 vTangent;
out vec2 vUV;

void main()
{
	vec4 wp = uM * vec4(aPos, 1.0);
	vWorldPos = wp.xyz;
	vNormal = transpose(inverse(mat3(uM))) * aNormal;   // 法線要用 model matrix 的反轉置（有縮放時才正確）
	vTangent = mat3(uM) * aTangent;                     // tangent 在表面上，跟著 model matrix 轉
	vUV = aUV;
	gl_Position = uP * uV * wp;
}
