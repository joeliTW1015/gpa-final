// =====================================================================
// Outdoor Bloom（成員 A）：讓螢火蟲（HDR 亮度 25）發出光暈
// 做法和 Indoor 的 bloom 相同，但不改框架檔：
//   1. 從框架的 Framework::outputFbo 查出它的 HDR 貼圖（RGBA16F）
//   2. 亮部擷取：亮度 > 1 的部分寫到半解析度貼圖（2x2 平均縮小）
//   3. 水平、垂直輪流 Gaussian blur 多次（規格提示：多做幾次光暈才明顯）
//   4. 用加法混合畫回 outputFbo；之後框架的 Framework::end() 才做 Reinhard 與 gamma，
//      所以 gamma 仍然只作用在最終顏色
// 使用的 texture unit：4（地形占用 0、2、3）
// =====================================================================
#pragma once
#include <glad/glad.h>

class Bloom
{
public:
	bool enabled = true;   // ImGui checkbox
	void init();
	// 在 outdoorRender 的所有場景都畫進 outputFbo 之後呼叫
	void apply();

private:
	void resize(int w, int h);
	GLuint brightProg = 0, blurProg = 0, addProg = 0;
	GLuint vao = 0;                  // 全螢幕三角形用的空 VAO
	GLuint fbo[2] = { 0, 0 };        // ping-pong
	GLuint tex[2] = { 0, 0 };
	int width = 0, height = 0;       // outputFbo 的大小（bloom 貼圖是它的一半）
};
