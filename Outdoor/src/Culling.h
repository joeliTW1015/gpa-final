// =====================================================================
// C：GPU-driven culling + indirect draw
// 一個 Job = 一組輸出：5 個 draw command（每種 mesh 一個）+ 可見 instance 的編號清單
//   - 主畫面（player 視錐）：距離 > 400 剔除 → bounding sphere 視錐剔除 → Hi-Z 遮擋剔除（只對植物）
//   - CSM 每一層（光源的正交視錐）：只留灌木與建築（草不投影）
// 每幀：instanceCount 歸零 → compute shader（一個 thread 一個 instance）→
//       glMultiDrawElementsIndirect 一次畫完 5 種（規格：植物與建築用一次 indirect draw call）
// 可見清單只存 instance 的整數編號（規格提示），vertex shader 再用編號去讀位置與旋轉
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include "SceneAssets.h"

struct CullParams {
    glm::mat4 viewProj{1.0f};       // 抽出 6 個視錐平面
    unsigned typeMask = 0x1F;       // bit t = 種類 t 要不要參與

    bool distanceCull = false;      // view 深度 - 半徑 > maxDepth 就不畫
    glm::vec3 eye{0.0f};
    glm::vec3 viewDir{0.0f, 0.0f, -1.0f};
    float maxDepth = 400.0f;

    bool hiz = false;               // Hi-Z 遮擋剔除
    bool markOccluded = false;      // 除錯：被擋住的不剔除，改成畫紅色（看得到紅色 = 剔錯）
    unsigned hizTypeMask = 0x7;     // 規格：只剔草、bush01、bush05
    GLuint hizTexture = 0;
    int hizLevels = 0;
    glm::ivec2 hizSize{0};
    glm::mat4 view{1.0f}, proj{1.0f};
    float zNear = 0.1f;
};

namespace culling {
    struct Job {
        GLuint commands = 0;   // 5 個 DrawElementsIndirectCommand
        GLuint visible = 0;    // 可見 instance 編號，依種類分段（起點 = typeStart）
    };

    void init(const SceneAssets* assets);
    Job createJob();
    void run(const Job& job, const CullParams& p);
    // 用目前綁定的 program 畫（vertex shader 要讀 SSBO binding 0、2）
    void draw(const Job& job);
    // 不剔除，畫出 typeMask 裡的全部 instance（Hi-Z 的 occluder 用：建築全部畫）
    void drawAll(unsigned typeMask);

    // 每種的可見數（非同步讀回：GPU 做完才讀，不會讓 CPU 停下來等）
    void requestStats(const Job& job);
    const GLuint* stats();
}
