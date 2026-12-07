// =====================================================================
// 開發用：把畫面存成 PNG（只有設定環境變數 GPA_CAPTURE 時才會用到，平常完全不執行）
// 自己寫最簡單的 PNG 編碼（不壓縮的 deflate block），不需要額外的函式庫
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <string>

namespace debugcap {
    // rgb：由上到下的列，每個 pixel 3 byte
    bool writePNG(const std::string& path, int w, int h, const unsigned char* rgb);
    // 讀 RGBA16F 貼圖（框架的 HDR 輸出），套上和 Framework::end() 相同的 Reinhard + gamma
    // （raw = true 時不套，對應框架的 rawDebug），存成 PNG
    bool saveHDRTexture(GLuint tex, const std::string& path, bool raw);
}
