// =====================================================================
// C：螢火蟲（fat firefly point light）
//   - 框架每幀算好每隻的位置、半徑 8、顏色、強度 25 與 model matrix（Framework::frame.lights）
//   - 只處理光源範圍和 player 視錐相交的螢火蟲（規格）：用框架的 Framework::visibleFireflies()
//   - 可見的螢火蟲：光源資料上傳給 lighting（tiled deferred 的點光源），方塊（cube.obj）用 instancing 畫，
//     顏色 = 顏色 × 強度（HDR 遠大於 1），A 的 bloom 會把它擷取出來做光暈
//   - ImGui 關掉時：方塊與照明都不畫（規格）
// 螢火蟲數量每幀讀 Framework::frame.lightCount，不寫死（排名時是 1000 隻）
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include "SceneAssets.h"

namespace fireflies {
    void init(const SimpleGpuMesh* cube);
    void update(const glm::mat4& playerViewProj, bool enabled);
    int count();             // 這一幀可見（有上傳）的數量
    GLuint lightBuffer();    // std430：{ vec4 positionRadius; vec4 colorIntensity; }
    // 畫方塊（先綁好輸出的 FBO 與 viewport，要開 depth test）
    void draw(const glm::mat4& viewProj, const glm::vec3& eye);
}
