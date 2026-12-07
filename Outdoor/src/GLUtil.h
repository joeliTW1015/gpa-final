// =====================================================================
// GLUtil：B、C 共用的 OpenGL 小工具
//   - 讀 shader 檔 → 編譯 → link（VS + FS、CS），失敗時印出檔名與錯誤訊息
//   - 讀圖檔成貼圖（stb_image；OBJ 的 v 軸向上，所以讀檔時上下翻轉）
// 框架的 Shader / ShaderProgram 每建一個 program 要寫十幾行，而且框架檔不能改
// （助教跑排名時會把框架檔換回原版），所以自己包一份放在學生檔案裡
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <string>
#include <vector>

namespace glutil {
    GLuint program(const char* vsPath, const char* fsPath);
    GLuint compute(const char* csPath);

    // 讀圖檔成 RGBA8（上下翻轉，配合 OpenGL 的 uv 原點在左下）
    bool loadImageRGBA(const std::string& path, std::vector<unsigned char>& pixels, int& w, int& h);
    // 讀圖檔成 2D 貼圖（RGBA8 + mipmap + 各向異性過濾）；失敗回傳 0
    GLuint loadTexture2D(const std::string& path);

    // 完整 mipmap 的層數：floor(log2(max(w, h))) + 1
    int mipLevels(int w, int h);

    inline GLint loc(GLuint prog, const char* name) { return glGetUniformLocation(prog, name); }
}
