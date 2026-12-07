// =====================================================================
// B：Outdoor 的 G-buffer（規格：5 張）
//   0 world 位置（RGBA32F，a = 1 表示這個 pixel 有物件）
//   1 world 法線（RGBA16F）
//   2 ambient（RGBA8；Outdoor 的 ambient = diffuse = 貼圖）
//   3 diffuse（RGBA8）
//   4 specular（RGBA16F：rgb = Ks、a = shininess）
//   depth：DEPTH_COMPONENT32F，和框架 outputFbo 的 depth 格式一樣，打光後可以直接 blit 過去
// 大小 = 整個視窗；god view、player view 各自畫在自己的 viewport 範圍
// =====================================================================
#pragma once
#include <glad/glad.h>

class GBuffer {
  public:
    void init();
    void resize(int w, int h);
    // 綁定並清除：顏色全部 0（位置的 a = 0 → 背景）、depth = 1
    void bindAndClear() const;
    // mode 1~5：把第 mode 張畫滿目前綁定的 FBO；位置與法線用 normalize(v) * 0.5 + 0.5（規格）
    void show(int mode) const;

    GLuint fbo = 0;
    GLuint tex[5] = {};
    GLuint depth = 0;
    int width = 0, height = 0;

  private:
    GLuint showProg = 0;
    GLuint emptyVao = 0;
};
