// =====================================================================
// C：Outdoor 的場景資料（模型、貼圖、57 萬個 instance）
//   - 要做 GPU culling 的 5 種 mesh（草、兩種灌木、兩種建築）合併在同一組 VBO / EBO，
//     每種對應一個 draw command（firstIndex、baseVertex），glMultiDrawElementsIndirect 一次畫完
//   - 5 張 albedo 都是 1024²，放進同一張 Texture2DArray（layer = 種類編號）
//   - 每個 instance 只存「位置 + 種類」與「旋轉四元數」（32 bytes），model matrix 在 shader 裡組
//     （規格：旋轉從 MyPoissonSample 讀，弧度 → glm::quat）
//   - 魔法石、飛機、螢火蟲方塊是一般的單一 mesh
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>

enum InstanceType {
    GRASS = 0,        // grassB.obj                    + poissonPoints_621043_after.ppd2
    BUSH01 = 1,       // bush01_lod2.obj               + poissonPoints_1010.ppd2
    BUSH05 = 2,       // bush05_lod2.obj               + poissonPoints_2797.ppd2
    BUILDING_V2 = 3,  // medieval_building_lowpoly_2   + cityLots_sub_0.ppd2
    BUILDING_V1 = 4,  // medieval_building_lowpoly_1   + cityLots_sub_1.ppd2
    NUM_TYPES = 5
};

inline unsigned typeBit(InstanceType t) { return 1u << t; }

// 和 OpenGL 規定的 indirect 指令格式一樣（20 bytes）
struct DrawElementsIndirectCommand {
    GLuint count;
    GLuint instanceCount;
    GLuint firstIndex;
    GLint baseVertex;
    GLuint baseInstance;
};

// 單一 mesh：位置 3 + 法線 3 + uv 2 + tangent 4（xyz + 手性 ±1）
struct SimpleGpuMesh {
    GLuint vao = 0;
    GLsizei indexCount = 0;
};

struct SceneAssets {
    // ---- 5 種 instanced mesh（位置 3 + 法線 3 + uv 2）----
    GLuint instVao = 0;
    // 每種的 draw command 樣板：count / firstIndex / baseVertex / baseInstance，instanceCount = 0
    // baseInstance = 這一種在「可見清單」裡的起始位置（= 這一種在全部 instance 裡的起始編號）
    DrawElementsIndirectCommand typeCmd[NUM_TYPES] = {};
    GLuint typeStart[NUM_TYPES] = {};
    GLuint typeCount[NUM_TYPES] = {};
    GLuint totalInstances = 0;
    glm::vec4 typeSphere[NUM_TYPES];   // 規格表的 bounding sphere：local 中心 xyz + 半徑
    GLuint instanceSSBO = 0;           // std430：struct { vec4 posType; vec4 quat; }
    GLuint albedoArray = 0;            // Texture2DArray，5 層

    // ---- 單一 mesh ----
    SimpleGpuMesh rock, airplane, cube;
    GLuint rockAlbedo = 0, rockNormal = 0, airplaneAlbedo = 0;

    bool load();
};
