#version 460 core
// 全螢幕三角形：不用 VBO，依 gl_VertexID（0、1、2）算出蓋住整個螢幕的大三角形
// uv = (0,0) (2,0) (0,2)，位置 = uv * 2 - 1；超出螢幕的部分會被裁掉
out vec2 vUV;
void main()
{
	vUV = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
	gl_Position = vec4(vUV * 2.0 - 1.0, 0.0, 1.0);
}
