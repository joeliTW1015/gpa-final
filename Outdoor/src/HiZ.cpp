#define GLM_ENABLE_EXPERIMENTAL
#include "HiZ.h"
#include "GLUtil.h"

#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cstdio>

namespace hiz {
    using glutil::loc;

    static GLuint fbo = 0, depthTex = 0, pyr = 0;
    static GLuint buildProg = 0, showProg = 0, emptyVao = 0;
    static int W = 0, H = 0, numLevels = 0;

    void init() {
        buildProg = glutil::compute("shaders/hiz_build.cs.glsl");
        showProg = glutil::program("shaders/fullscreen.vs.glsl", "shaders/hiz_show.fs.glsl");
        glCreateVertexArrays(1, &emptyVao);
        glCreateFramebuffers(1, &fbo);
        glNamedFramebufferDrawBuffer(fbo, GL_NONE);
        glNamedFramebufferReadBuffer(fbo, GL_NONE);
    }

    void resize(int w, int h) {
        w = std::max(w, 1);
        h = std::max(h, 1);
        if (depthTex && w == W && h == H)
            return;
        if (depthTex) {
            glDeleteTextures(1, &depthTex);
            glDeleteTextures(1, &pyr);
        }
        W = w;
        H = h;
        numLevels = glutil::mipLevels(w, h);   // 規格：floor(log2(max(w, h))) + 1

        glCreateTextures(GL_TEXTURE_2D, 1, &depthTex);
        glTextureStorage2D(depthTex, 1, GL_DEPTH_COMPONENT32F, w, h);
        glTextureParameteri(depthTex, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(depthTex, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, depthTex, 0);
        if (glCheckNamedFramebufferStatus(fbo, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            fprintf(stderr, "[HiZ] FBO incomplete\n");

        glCreateTextures(GL_TEXTURE_2D, 1, &pyr);
        glTextureStorage2D(pyr, numLevels, GL_R32F, w, h);
        glTextureParameteri(pyr, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
        glTextureParameteri(pyr, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTextureParameteri(pyr, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(pyr, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    void beginOccluders() {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, W, H);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        const float one = 1.0f;
        glClearNamedFramebufferfv(fbo, GL_DEPTH, 0, &one);
    }

    void build() {
        glUseProgram(buildProg);
        // 第 0 層：從 occluder 的 depth texture 複製
        glUniform1i(loc(buildProg, "uMode"), 0);
        glBindTextureUnit(14, depthTex);
        glBindImageTexture(0, pyr, 0, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
        glBindImageTexture(1, pyr, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
        glDispatchCompute((W + 7) / 8, (H + 7) / 8, 1);

        // 第 L 層 = 第 L-1 層的 2x2（邊長奇數時最後一列 / 行包 3 個）取最大值
        glUniform1i(loc(buildProg, "uMode"), 1);
        int w = W, h = H;
        for (int level = 1; level < numLevels; level++) {
            glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);   // 上一層寫完才能讀
            w = std::max(w / 2, 1);
            h = std::max(h / 2, 1);
            glBindImageTexture(0, pyr, level - 1, GL_FALSE, 0, GL_READ_ONLY, GL_R32F);
            glBindImageTexture(1, pyr, level, GL_FALSE, 0, GL_WRITE_ONLY, GL_R32F);
            glDispatchCompute((w + 7) / 8, (h + 7) / 8, 1);
        }
        // culling 的 compute shader 用 texelFetch 讀
        glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    }

    void show(int level, const glm::ivec4& vp, const glm::mat4& proj) {
        level = std::clamp(level, 0, numLevels - 1);
        glViewport(vp.x, vp.y, vp.z, vp.w);
        glUseProgram(showProg);
        glUniform1i(loc(showProg, "uLevel"), level);
        glUniform4i(loc(showProg, "uViewport"), vp.x, vp.y, vp.z, vp.w);
        const glm::mat4 invProj = glm::inverse(proj);
        glUniformMatrix4fv(loc(showProg, "uInvProj"), 1, GL_FALSE, glm::value_ptr(invProj));
        glBindTextureUnit(14, pyr);
        glBindVertexArray(emptyVao);
        glDisable(GL_DEPTH_TEST);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glEnable(GL_DEPTH_TEST);
    }

    GLuint pyramid() { return pyr; }
    GLuint occluderDepth() { return depthTex; }
    int levels() { return numLevels; }
    glm::ivec2 size() { return glm::ivec2(W, H); }
    glm::ivec2 levelSize(int level) { return glm::ivec2(std::max(W >> level, 1), std::max(H >> level, 1)); }
}
