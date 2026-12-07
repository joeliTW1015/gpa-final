// =====================================================================
// 開發用（只有設定環境變數時才會動作，平常完全不執行）
//   GPA_CAPTURE=路徑（不含副檔名）：第 30 幀把畫面（不含 ImGui）存成 <路徑>.png，然後關閉視窗
//   GPA_OPTS=逗號分隔的設定：view=N（顯示第 N 張 G-buffer）、npr、nossao、nobloom、nossr、nofxaa、
//            noarea、nodir、nopoint、novol、eye=x:y:z、center=x:y:z、light=x:y:z、point=x:y:z
// 自己寫最簡單的 PNG 編碼（不壓縮的 deflate block），不需要額外的函式庫
// =====================================================================
#pragma once
#include <glm/glm.hpp>

struct GLFWwindow;

namespace debugcap {
    void applyOptions(glm::vec3& eye, glm::vec3& center);
    // 在 renderFrame() 之後、畫 ImGui 之前呼叫（截圖不含 ImGui）
    void afterRender(GLFWwindow* window, int w, int h);
}
