// =====================================================================
// B：deferred 的 lighting pass（compute shader 做 tiled deferred shading）
//   每個 16x16 的 tile 一個 workgroup：
//     1. 讀 G-buffer，求出這個 tile 的深度範圍
//     2. 用 tile 的小視錐篩出會照到這個 tile 的螢火蟲（C 提供可見清單）
//     3. 每個 pixel：方向光 Blinn-Phong × CSM 陰影 + tile 裡的點光源，最後加霧（template 的 withFog）
//   結果直接寫進框架的 HDR 貼圖（Framework::outputFbo 的 color），tone mapping 與 gamma 由 Framework::end() 做
// 規格：L = (0.4, 0.5, 0.8)、Ia 0.2、Id 0.64、Is 0.16；Ks / shininess 由 G-buffer 帶過來
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include "GBuffer.h"

namespace lighting {
    struct View {
        glm::ivec4 viewport;   // x, y, w, h
        glm::mat4 view;
        glm::mat4 proj;
        glm::vec3 eye;
    };
    struct Options {
        bool shadows = true;
        bool showCascades = false;
        GLuint lightBuffer = 0;
        int lightCount = 0;
        glm::mat4 playerView{1.0f};   // cascade 依 player 的 view 深度選（god view 也一樣）
        glm::mat4 playerViewProj{1.0f};
    };

    void init();
    void run(const GBuffer& g, GLuint outputTexture, const View& v, const Options& o);
}
