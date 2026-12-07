// =====================================================================
// B：Indoor 的陰影（獨立模組；A 的 lighting.fs.glsl 讀這裡產生的貼圖與矩陣）
//   - 方向光：1024² shadow map。規格：eye = 主光源 (-2.845, 2.028, -1.293)（ImGui 可拖動）、
//             look-at (0.542, -0.141, -0.422)、正交投影 range 5（[-5, 5]²）、near 0.1、far 10
//   - 點光源：1024² 的 depth cubemap（6 個面各畫一次，90° 透視）。規格：near 0.22、far 10.0，
//             位置和 bloom 的點光源一樣。每個 pixel 存「到光源的距離 / far」，lighting 用方向查回來比較
// 光源每幀都可能被拖動，所以兩張都每幀重畫（房間只有幾萬個三角形，很便宜）
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>

namespace shadow {
    constexpr int SIZE = 1024;           // 規格：兩種都是 1024
    constexpr float DIR_RANGE = 5.0f;    // 規格：正交投影 range 5
    constexpr float DIR_NEAR = 0.1f, DIR_FAR = 10.0f;
    constexpr float POINT_NEAR = 0.22f, POINT_FAR = 10.0f;

    void init();
    void renderDirectional(const glm::vec3& eye, const glm::vec3& target);
    void renderPoint(const glm::vec3& lightPos);

    glm::mat4 lightSpaceMatrix();   // 方向光的 projection * view
    GLuint directionalMap();        // GL_TEXTURE_2D，compare mode（sampler2DShadow）
    GLuint pointCubemap();          // GL_TEXTURE_CUBE_MAP，存 距離 / POINT_FAR
}
