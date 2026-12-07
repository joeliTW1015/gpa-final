#define GLM_ENABLE_EXPERIMENTAL
#include "CSM.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace csm {
    static const float SPLITS[NUM_CASCADES + 1] = {1.0f, 50.0f, 200.0f, 500.0f};   // 規格
    // 光源往後多退的距離：球外面、但影子會落進球裡的投影物（山坡上的建築、飛機）也要畫進 shadow map
    static const float BACK_EXTENT = 150.0f;

    static GLuint fbo = 0, tex = 0;
    static glm::mat4 viewProj[NUM_CASCADES];
    static float texel[NUM_CASCADES], range[NUM_CASCADES];

    glm::vec3 lightDir() {
        return glm::normalize(glm::vec3(0.4f, 0.5f, 0.8f));
    }

    void init() {
        glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &tex);
        glTextureStorage3D(tex, 1, GL_DEPTH_COMPONENT32F, SIZE, SIZE, NUM_CASCADES);
        glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR);   // 搭配 compare mode = 硬體 2x2 PCF
        glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(tex, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTextureParameteri(tex, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glCreateFramebuffers(1, &fbo);
        glNamedFramebufferTextureLayer(fbo, GL_DEPTH_ATTACHMENT, tex, 0, 0);
        glNamedFramebufferDrawBuffer(fbo, GL_NONE);
        glNamedFramebufferReadBuffer(fbo, GL_NONE);
    }

    void update(const glm::mat4& V, const glm::mat4& P) {
        const glm::mat4 invV = glm::inverse(V);
        const float tanX = 1.0f / P[0][0], tanY = 1.0f / P[1][1];   // 對稱透視投影：tan(半視角)
        const glm::vec3 L = lightDir();
        for (int c = 0; c < NUM_CASCADES; c++) {
            // 1. 這一段視錐的 8 個角（view space → world）
            glm::vec3 corners[8];
            int k = 0;
            for (float d : {SPLITS[c], SPLITS[c + 1]})
                for (int sy = -1; sy <= 1; sy += 2)
                    for (int sx = -1; sx <= 1; sx += 2)
                        corners[k++] = glm::vec3(invV * glm::vec4(sx * d * tanX, sy * d * tanY, -d, 1.0f));
            // 2. 包住 8 個角的球（半徑只和視錐形狀有關，轉頭時不變）
            glm::vec3 center(0.0f);
            for (const glm::vec3& p : corners)
                center += p;
            center /= 8.0f;
            float radius = 0.0f;
            for (const glm::vec3& p : corners)
                radius = std::max(radius, glm::length(p - center));
            radius = std::ceil(radius * 16.0f) / 16.0f;

            // 3. 光源從球心往 L 方向退到球外，正交投影包住整顆球（深度方向再多包 BACK_EXTENT）
            const glm::vec3 eye = center + L * (radius + BACK_EXTENT);
            const glm::mat4 lightView = glm::lookAt(eye, center, glm::vec3(0.0f, 1.0f, 0.0f));
            glm::mat4 lightProj = glm::ortho(-radius, radius, -radius, radius, 0.0f, 2.0f * radius + BACK_EXTENT);

            // 4. 對齊 texel 格線：把 world 原點投影到 shadow map 的 texel 座標，差多少就把整個投影平移多少
            const glm::vec4 origin = lightProj * lightView * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f) * (SIZE * 0.5f);
            const glm::vec4 offset = (glm::round(origin) - origin) * (2.0f / SIZE);
            lightProj[3][0] += offset.x;
            lightProj[3][1] += offset.y;

            viewProj[c] = lightProj * lightView;
            texel[c] = 2.0f * radius / SIZE;
            range[c] = 2.0f * radius + BACK_EXTENT;
        }
    }

    const glm::mat4& lightViewProj(int i) { return viewProj[i]; }
    float cascadeFar(int i) { return SPLITS[i + 1]; }
    float texelWorld(int i) { return texel[i]; }
    float depthRange(int i) { return range[i]; }
    GLuint texture() { return tex; }

    void beginCascade(int i) {
        glNamedFramebufferTextureLayer(fbo, GL_DEPTH_ATTACHMENT, tex, 0, i);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, SIZE, SIZE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        const float one = 1.0f;
        glClearNamedFramebufferfv(fbo, GL_DEPTH, 0, &one);
        // 斜面的深度多推一點（slope-scaled bias），配合 lighting 的 normal offset 去掉 shadow acne
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(2.0f, 2.0f);
    }

    void end() {
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
}
