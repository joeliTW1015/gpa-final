#define GLM_ENABLE_EXPERIMENTAL
#include "SceneAssets.h"
#include "GLUtil.h"

#include <string>
#include <vector>
#include "MyPoissonSample.h"

#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <glm/gtc/quaternion.hpp>

#include <cstdio>

namespace {
    // 頂點：位置 3 + 法線 3 + uv 2（stride 8）；withTangent 時再加 tangent 4（stride 12）
    struct CpuMesh {
        std::vector<float> v;
        std::vector<GLuint> idx;
        int stride = 8;
    };

    // 用 Assimp 讀 OBJ。一個檔案裡的 sub-mesh 全部合成一個（每個 OBJ 只用一張貼圖）
    // 這些 OBJ 的 .mtl 沒有附上，貼圖由程式指定
    bool loadObj(const std::string& path, bool withTangent, CpuMesh& out) {
        Assimp::Importer importer;
        unsigned flags = aiProcess_Triangulate | aiProcess_JoinIdenticalVertices | aiProcess_GenSmoothNormals;
        if (withTangent)
            flags |= aiProcess_CalcTangentSpace;
        const aiScene* scene = importer.ReadFile(path, flags);
        if (!scene || !scene->mRootNode) {
            fprintf(stderr, "[SceneAssets] Assimp %s: %s\n", path.c_str(), importer.GetErrorString());
            return false;
        }
        out.stride = withTangent ? 12 : 8;
        for (unsigned m = 0; m < scene->mNumMeshes; m++) {
            const aiMesh* am = scene->mMeshes[m];
            const GLuint base = (GLuint)(out.v.size() / out.stride);
            for (unsigned i = 0; i < am->mNumVertices; i++) {
                const aiVector3D p = am->mVertices[i];
                const aiVector3D n = am->HasNormals() ? am->mNormals[i] : aiVector3D(0, 1, 0);
                const aiVector3D t = am->HasTextureCoords(0) ? am->mTextureCoords[0][i] : aiVector3D(0, 0, 0);
                out.v.insert(out.v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, t.x, t.y});
                if (withTangent) {
                    aiVector3D tg(1, 0, 0);
                    float handedness = 1.0f;
                    if (am->HasTangentsAndBitangents()) {
                        tg = am->mTangents[i];
                        // uv 鏡像的地方 bitangent 會和 N x T 反向，存成 -1，shader 裡 B = cross(N, T) * w
                        handedness = ((n ^ tg) * am->mBitangents[i]) < 0.0f ? -1.0f : 1.0f;
                    }
                    out.v.insert(out.v.end(), {tg.x, tg.y, tg.z, handedness});
                }
            }
            for (unsigned f = 0; f < am->mNumFaces; f++)
                for (unsigned j = 0; j < am->mFaces[f].mNumIndices; j++)
                    out.idx.push_back(base + am->mFaces[f].mIndices[j]);
        }
        return true;
    }

    GLuint makeBuffer(GLsizeiptr bytes, const void* data) {
        GLuint b = 0;
        glCreateBuffers(1, &b);
        glNamedBufferStorage(b, bytes, data, 0);
        return b;
    }

    // location 0 位置、1 法線、2 uv、3 tangent（stride 12 才有）
    GLuint makeVao(GLuint vbo, GLuint ebo, int stride) {
        GLuint vao = 0;
        glCreateVertexArrays(1, &vao);
        glVertexArrayVertexBuffer(vao, 0, vbo, 0, stride * (GLsizei)sizeof(float));
        glVertexArrayElementBuffer(vao, ebo);
        const int sizes[4] = {3, 3, 2, 4};
        const int offsets[4] = {0, 3, 6, 8};
        const int numAttribs = stride == 12 ? 4 : 3;
        for (int a = 0; a < numAttribs; a++) {
            glEnableVertexArrayAttrib(vao, a);
            glVertexArrayAttribFormat(vao, a, sizes[a], GL_FLOAT, GL_FALSE, offsets[a] * sizeof(float));
            glVertexArrayAttribBinding(vao, a, 0);
        }
        return vao;
    }

    bool uploadSimple(const std::string& path, SimpleGpuMesh& out) {
        CpuMesh m;
        if (!loadObj(path, true, m))
            return false;
        GLuint vbo = makeBuffer(m.v.size() * sizeof(float), m.v.data());
        GLuint ebo = makeBuffer(m.idx.size() * sizeof(GLuint), m.idx.data());
        out.vao = makeVao(vbo, ebo, 12);
        out.indexCount = (GLsizei)m.idx.size();
        return true;
    }
}

bool SceneAssets::load() {
    const char* meshFiles[NUM_TYPES] = {
        "assets/outdoor/grassB.obj",
        "assets/outdoor/bush01_lod2.obj",
        "assets/outdoor/bush05_lod2.obj",
        "assets/outdoor/Medieval_Building_LowPoly/medieval_building_lowpoly_2.obj",
        "assets/outdoor/Medieval_Building_LowPoly/medieval_building_lowpoly_1.obj",
    };
    const char* textureFiles[NUM_TYPES] = {
        "assets/outdoor/grassB_albedo.png",
        "assets/outdoor/bush01.png",
        "assets/outdoor/bush05.png",
        "assets/outdoor/Medieval_Building_LowPoly/Medieval_Building_LowPoly_V2_Albedo_small.png",
        "assets/outdoor/Medieval_Building_LowPoly/Medieval_Building_LowPoly_V1_Albedo_small.png",
    };
    const char* sampleFiles[NUM_TYPES] = {
        "assets/outdoor/poissonPoints_621043_after.ppd2",
        "assets/outdoor/poissonPoints_1010.ppd2",
        "assets/outdoor/poissonPoints_2797.ppd2",
        "assets/outdoor/cityLots_sub_0.ppd2",
        "assets/outdoor/cityLots_sub_1.ppd2",
    };
    // 規格表的 bounding sphere（local 中心、半徑）
    typeSphere[GRASS] = glm::vec4(0.0f, 0.66f, 0.0f, 1.4f);
    typeSphere[BUSH01] = glm::vec4(0.0f, 2.55f, 0.0f, 3.4f);
    typeSphere[BUSH05] = glm::vec4(0.0f, 1.76f, 0.0f, 2.6f);
    typeSphere[BUILDING_V2] = glm::vec4(0.0f, 4.57f, 0.0f, 8.5f);
    typeSphere[BUILDING_V1] = glm::vec4(0.0f, 4.57f, 0.0f, 10.2f);

    // ---- 1. 5 種 mesh 接在同一組 VBO / EBO 後面，記下每種的位置 ----
    std::vector<float> vertices;
    std::vector<GLuint> indices;
    for (int t = 0; t < NUM_TYPES; t++) {
        CpuMesh m;
        if (!loadObj(meshFiles[t], false, m))
            return false;
        typeCmd[t].count = (GLuint)m.idx.size();
        typeCmd[t].instanceCount = 0;
        typeCmd[t].firstIndex = (GLuint)indices.size();
        typeCmd[t].baseVertex = (GLint)(vertices.size() / 8);   // index 不用加偏移，由 baseVertex 處理
        vertices.insert(vertices.end(), m.v.begin(), m.v.end());
        indices.insert(indices.end(), m.idx.begin(), m.idx.end());
    }
    GLuint vbo = makeBuffer(vertices.size() * sizeof(float), vertices.data());
    GLuint ebo = makeBuffer(indices.size() * sizeof(GLuint), indices.data());
    instVao = makeVao(vbo, ebo, 8);

    // ---- 2. instance：依種類排在同一個陣列，每個 32 bytes ----
    std::vector<glm::vec4> data;
    for (int t = 0; t < NUM_TYPES; t++) {
        MyPoissonSample* s = MyPoissonSample::fromFile(sampleFiles[t]);
        if (s->m_numSample <= 0) {
            fprintf(stderr, "[SceneAssets] cannot read %s\n", sampleFiles[t]);
            return false;
        }
        typeStart[t] = (GLuint)(data.size() / 2);
        typeCount[t] = (GLuint)s->m_numSample;
        typeCmd[t].baseInstance = typeStart[t];
        for (int i = 0; i < s->m_numSample; i++) {
            const float* p = s->m_positions + i * 3;
            const float* r = s->m_radians + i * 3;
            const glm::quat q = glm::quat(glm::vec3(r[0], r[1], r[2]));   // 規格：弧度 → glm::quat
            data.push_back(glm::vec4(p[0], p[1], p[2], (float)t));
            data.push_back(glm::vec4(q.x, q.y, q.z, q.w));
        }
        delete[] s->m_radians;   // MyPoissonSample 的解構只刪 m_positions
        delete s;
    }
    totalInstances = (GLuint)(data.size() / 2);
    instanceSSBO = makeBuffer(data.size() * sizeof(glm::vec4), data.data());

    // ---- 3. Texture2DArray：5 張 1024² albedo ----
    const int TEX = 1024;
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &albedoArray);
    glTextureStorage3D(albedoArray, glutil::mipLevels(TEX, TEX), GL_RGBA8, TEX, TEX, NUM_TYPES);
    for (int t = 0; t < NUM_TYPES; t++) {
        std::vector<unsigned char> px;
        int w = 0, h = 0;
        if (!glutil::loadImageRGBA(textureFiles[t], px, w, h))
            return false;
        if (w != TEX || h != TEX) {
            fprintf(stderr, "[SceneAssets] %s is %dx%d, expected %dx%d\n", textureFiles[t], w, h, TEX, TEX);
            return false;
        }
        glTextureSubImage3D(albedoArray, 0, 0, 0, t, TEX, TEX, 1, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    }
    glGenerateTextureMipmap(albedoArray);
    glTextureParameteri(albedoArray, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTextureParameteri(albedoArray, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTextureParameteri(albedoArray, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(albedoArray, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameterf(albedoArray, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, 8.0f);

    // ---- 4. 單一 mesh 與貼圖 ----
    if (!uploadSimple("assets/outdoor/MagicRock/magicRock.obj", rock) ||
        !uploadSimple("assets/outdoor/airplane.obj", airplane) ||
        !uploadSimple("assets/outdoor/cube.obj", cube))
        return false;
    rockAlbedo = glutil::loadTexture2D("assets/outdoor/MagicRock/StylMagicRocks_AlbedoTransparency.png");
    rockNormal = glutil::loadTexture2D("assets/outdoor/MagicRock/StylMagicRocks_NormalOpenGL.png");
    airplaneAlbedo = glutil::loadTexture2D("assets/outdoor/Airplane_smooth_DefaultMaterial_BaseMap.jpg");

    printf("[SceneAssets] %u instances (grass %u, bush01 %u, bush05 %u, buildingV2 %u, buildingV1 %u)\n",
           totalInstances, typeCount[0], typeCount[1], typeCount[2], typeCount[3], typeCount[4]);
    return rockAlbedo && rockNormal && airplaneAlbedo;
}
