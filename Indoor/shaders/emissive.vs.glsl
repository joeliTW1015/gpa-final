#version 460 core
// 發光物體（點光源的球、面光源的矩形）：只需要位置
layout(location = 0) in vec3 aPos;
uniform mat4 uMVP;
void main()
{
	gl_Position = uMVP * vec4(aPos, 1.0);
}
