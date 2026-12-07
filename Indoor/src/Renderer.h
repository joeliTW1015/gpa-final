// =====================================================================
// Indoor 的繪製流程（deferred shading + 後處理）
//
// 每幀依序執行（括號內是輸出的貼圖）：
//   0. Shadow pass（B）：方向光 shadow map、點光源 depth cubemap（Shadow.*）
//   1. Geometry pass   ：場景 → 5 張 G-buffer（位置、法線、ambient、diffuse、specular）+ depth
//   2. SSAO pass       ：G-buffer → 遮蔽量 A（再 4x4 blur）
//   3. Lighting pass   ：G-buffer + A → HDR 顏色（Blinn-Phong 主光源、點光源、LTC 面光源、cel shading）
//   4. Emissive pass   ：發光球與面光源矩形直接畫進 HDR（和 G-buffer 共用 depth）
//      Volumetric（B）：光散射後製加到 HDR 上（Volumetric.*）
//   5. SSR pass        ：地板 pixel 在螢幕空間找反射 → HDR
//   6. Bloom           ：HDR 亮部擷取 + 多次 Gaussian blur
//   7. Composite pass  ：HDR + bloom + Sobel 描邊（NPR）→ LDR
//   8. FXAA pass       ：LDR → 螢幕
// B 的陰影：lighting.fs.glsl 的 shadowFactor() / pointShadowFactor() 讀 Shadow.* 的貼圖（unit 8、9）
// =====================================================================
#pragma once
#include <glm/glm.hpp>

// ImGui 面板改的參數，每幀由 renderFrame() 讀取
struct Settings
{
	int gbufferView = 0;          // 0 = 最終畫面；1~5 = 顯示第幾張 G-buffer
	bool normalMap = true;        // trice 的 normal mapping
	bool ssao = true;
	bool bloom = true;
	bool ssr = true;
	bool npr = false;             // cel shading + Sobel 描邊
	bool fxaa = true;
	bool areaLight = true;

	// 規格指定的光源位置（world space），ImGui 可即時拖動
	glm::vec3 lightPos{ -2.845f, 2.028f, -1.293f };            // Blinn-Phong 主光源（也是 B 方向光陰影的 eye）
	glm::vec3 pointLightPos{ 1.87659f, 0.4625f, 0.103928f };   // Bloom 點光源（也是 B 點光源陰影的位置）

	// 面光源：規格只給位置與顏色；尺寸、朝向、強度規格沒寫，由我們自訂
	glm::vec3 areaPos{ 1.0f, 0.5f, -0.5f };
	glm::vec3 areaRotDeg{ 0.0f, 90.0f, 0.0f };   // 依 x、y、z 軸旋轉的角度（度）
	glm::vec2 areaSize{ 1.0f, 0.6f };            // 寬、高（公尺）
	glm::vec3 areaColor{ 0.8f, 0.6f, 0.0f };
	float areaIntensity = 1.5f;

	// ---- B：陰影與體積光 ----
	bool dirShadow = true;                                     // 方向光 shadow map（eye = lightPos）
	bool pointShadow = true;                                   // 點光源 cubemap shadow（位置 = pointLightPos）
	bool volumetric = true;
	glm::vec3 lightTarget{ 0.542f, -0.141f, -0.422f };         // 規格：方向光陰影的 look-at
	bool volumetricFollowLight = true;                         // 規格：體積光光源 = 主光源的 x、z × 5，y × 2.5
	glm::vec3 volumetricLightPos{ -14.225f, 5.07f, -6.465f };  // 規格（跟隨主光源時每幀重算）
};

extern Settings settings;

void rendererInit();
// 視窗（framebuffer）大小改變時重建所有螢幕大小的 FBO
void rendererResize(int w, int h);
// V、P：相機的 view / projection matrix；eye：相機位置（specular 要用）
void renderFrame(const glm::mat4& V, const glm::mat4& P, const glm::vec3& eye);
