#version 460 core
// 全螢幕三角形：依 gl_VertexID 算位置，不需要 VBO
out vec2 vUV;
void main()
{
	vUV = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(vUV * 2.0 - 1.0, 0.0, 1.0);
}
