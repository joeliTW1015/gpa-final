// =====================================================================
// C：Hierarchical-Z 遮擋剔除用的 depth mipmap
//   1. beginOccluders()：綁一個只有 depth 的 FBO（大小 = player viewport，規格），
//      從 player 視角畫 occluder：地形、飛機、魔法石、兩種建築
//   2. build()：compute shader 把 depth 複製到 R32F 的第 0 層，再一層一層 2x2 取最大值（最遠）往上縮
//      → 每個 texel 存「這塊螢幕範圍內最遠的 occluder 深度」
//   3. Culling 的 compute shader：球投影成螢幕矩形，挑一層讓矩形只蓋 2x2 個 texel，
//      球最近的深度還比這 4 個最遠深度更遠 → 一定被擋住
// show()：顯示指定層（規格：用反投影矩陣還原 view z，-z / 512 當灰階）
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>

namespace hiz {
    void init();
    void resize(int w, int h);
    void beginOccluders();
    void build();
    void show(int level, const glm::ivec4& viewport, const glm::mat4& proj);

    GLuint pyramid();
    GLuint occluderDepth();   // 除錯用：occluder pass 的 depth texture
    int levels();
    glm::ivec2 size();
    glm::ivec2 levelSize(int level);
}
