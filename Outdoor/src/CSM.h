// =====================================================================
// B：Cascade shadow mapping（3 層）
//   規格：[1, 50]、[50, 200]、[200, 500]（player 的 view 深度），光的方向 L = (0.4, 0.5, 0.8)
//   每一層：把 player 視錐的那一段切出來（8 個角），用包住它的球決定正交投影的範圍，
//   光源放在球心往 L 方向退後的地方；每幀依 player 視錐重算（規格：shadow matrix 每幀更新）
//   - 半徑只和視錐形狀有關（轉頭不會變），再把投影對齊到 texel 格線 → 移動時影子邊緣不會閃爍
//   - shadow map 是 3 層的 GL_TEXTURE_2D_ARRAY，lighting 用 sampler2DArrayShadow（硬體 PCF）讀
// 投影物（規格）：飛機、bush01、bush05、兩種建築、魔法石；草和地形不投影，灌木在 shadow pass 不做 alpha discard
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>

namespace csm {
    constexpr int NUM_CASCADES = 3;
    constexpr int SIZE = 2048;

    glm::vec3 lightDir();   // 正規化後的 L（從表面指向光源）
    void init();
    void update(const glm::mat4& playerView, const glm::mat4& playerProj);

    const glm::mat4& lightViewProj(int i);
    float cascadeFar(int i);    // 50、200、500
    float texelWorld(int i);    // 一個 shadow texel 在 world 的寬度（normal offset 用）
    float depthRange(int i);    // 正交投影的深度範圍（把 bias 從公尺換成 [0, 1] 用）

    void beginCascade(int i);   // 綁 FBO 的第 i 層、清 depth、開 polygon offset
    void end();
    GLuint texture();
}
