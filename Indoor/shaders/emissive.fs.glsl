#version 460 core
// 直接輸出 HDR 顏色（> 1），bloom 的亮部擷取會抓到它
// 面光源只有正面發光：gl_FrontFacing 為 false（看到背面）時改用背面顏色
out vec4 fragColor;
uniform vec3 uFrontColor;
uniform vec3 uBackColor;
void main()
{
	fragColor = vec4(gl_FrontFacing ? uFrontColor : uBackColor, 1.0);
}
