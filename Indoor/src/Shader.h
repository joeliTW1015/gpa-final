// =====================================================================
// Shader 工具：讀 GLSL 檔、編譯、link 成 program（沿用作業 2 的寫法）
// 所有 shader 路徑都相對於工作目錄 = 專案根目錄（Indoor/），例如 "shaders/gbuffer.vs.glsl"
// =====================================================================
#pragma once
#include <glad/glad.h>

// VS + FS → program；編譯或 link 失敗時把錯誤訊息印到 stderr
GLuint createProgram(const char* vsPath, const char* fsPath);
