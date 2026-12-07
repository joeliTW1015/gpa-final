#include "Volumetric.h"
#include "Shader.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>

namespace volumetric {
    static GLuint occFbo = 0, occTex = 0, scatterFbo = 0, scatterTex = 0;
    static GLuint occProg = 0, scatterProg = 0, addProg = 0, emptyVao = 0;
    static int halfW = 0, halfH = 0;

    // 光源畫成半徑 1 m 的發光球（規格提示：可重用 HW1 的球）；在螢幕上就是一個圓
    static const float LIGHT_RADIUS = 1.0f;

    static GLint loc(GLuint prog, const char* name) { return glGetUniformLocation(prog, name); }

    void init() {
        occProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/volumetric_occlusion.fs.glsl");
        scatterProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/volumetric_scatter.fs.glsl");
        addProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/volumetric_add.fs.glsl");
        glGenVertexArrays(1, &emptyVao);
    }

    static GLuint makeTarget(GLuint& fbo, int w, int h) {
        GLuint tex;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        // 取樣走出螢幕外時讀到黑色（不是邊緣的顏色），光源在畫面外時才不會拉出假的光條
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        const float black[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, black);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        return tex;
    }

    void resize(int w, int h) {
        if (occFbo) {
            GLuint fbos[] = {occFbo, scatterFbo};
            GLuint texs[] = {occTex, scatterTex};
            glDeleteFramebuffers(2, fbos);
            glDeleteTextures(2, texs);
        }
        halfW = std::max(w / 2, 1);   // 半解析度：100 次取樣的成本變成 1/4，光束本來就是模糊的
        halfH = std::max(h / 2, 1);
        occTex = makeTarget(occFbo, halfW, halfH);
        scatterTex = makeTarget(scatterFbo, halfW, halfH);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void render(GLuint gPosition, GLuint hdrFbo, const glm::mat4& V, const glm::mat4& P,
                const glm::vec3& lightPos, int w, int h) {
        // 光源的螢幕位置（規格提示：gluProject）；在相機後面就沒有光束
        const glm::vec4 clip = P * V * glm::vec4(lightPos, 1.0f);
        if (clip.w <= 0.0f)
            return;
        const glm::vec2 lightUV = glm::vec2(clip) / clip.w * 0.5f + 0.5f;
        // 半徑 LIGHT_RADIUS 的球投影到螢幕的半徑（以半解析度的 pixel 計）
        const float radiusPx = LIGHT_RADIUS * P[1][1] / clip.w * 0.5f * halfH;

        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glBindVertexArray(emptyVao);
        glViewport(0, 0, halfW, halfH);

        // 1. occlusion：窗外 = 背景色、光源 = 亮圓、物體 = 黑
        glBindFramebuffer(GL_FRAMEBUFFER, occFbo);
        glUseProgram(occProg);
        glUniform2f(loc(occProg, "uLightPx"), lightUV.x * halfW, lightUV.y * halfH);
        glUniform1f(loc(occProg, "uLightRadiusPx"), radiusPx);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, gPosition);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // 2. scatter：往光源方向取 100 個樣本
        glBindFramebuffer(GL_FRAMEBUFFER, scatterFbo);
        glUseProgram(scatterProg);
        glUniform2f(loc(scatterProg, "uLightUV"), lightUV.x, lightUV.y);
        glBindTexture(GL_TEXTURE_2D, occTex);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // 3. 加法混合到 A 的 HDR（hdrFbo 掛著 G-buffer 的 depth，這裡不能做 depth test）
        glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo);
        glViewport(0, 0, w, h);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glUseProgram(addProg);
        glBindTexture(GL_TEXTURE_2D, scatterTex);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDisable(GL_BLEND);
    }
}
