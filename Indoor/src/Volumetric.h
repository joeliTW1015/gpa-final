// =====================================================================
// B：Volumetric light（GPU Gems 3 ch.13：螢幕空間的光散射後製，不是對 shadow map 做 ray march）
//   1. occlusion（半解析度）：窗外（G-buffer 沒有物件的 pixel）= 規格的背景色 0.19，
//      光源在螢幕上的位置畫一個發光的圓（只在窗外看得到），房間裡的物體 = 黑
//   2. scatter：從每個 pixel 往光源的螢幕位置走，取 100 個樣本，每步亮度乘 decay 衰減，
//      加總後 × exposure（規格參數）
//   3. 加到 A 的 HDR 上（× sample weight 0.4），位置在 emissive 之後、SSR 與 bloom 之前
// 光源位置（規格）：(-14.225, 5.07, -6.465) = 主光源的 x、z × 5，y × 2.5；ImGui 可即時移動
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>

namespace volumetric {
    void init();
    void resize(int w, int h);
    // gPosition：A 的 G-buffer 位置貼圖（a = 0 是背景）；hdrFbo：A 的 HDR FBO（結果用加法混合畫上去）
    void render(GLuint gPosition, GLuint hdrFbo, const glm::mat4& V, const glm::mat4& P,
                const glm::vec3& lightPos, int w, int h);
}
