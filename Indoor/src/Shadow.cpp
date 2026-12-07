#include "Shadow.h"
#include "Scene.h"
#include "Shader.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cmath>

namespace shadow {
    static GLuint dirFbo = 0, dirTex = 0, pointFbo = 0, pointTex = 0;
    static GLuint dirProg = 0, pointProg = 0;
    static glm::mat4 lightSpace(1.0f);

    static GLint loc(GLuint prog, const char* name) { return glGetUniformLocation(prog, name); }

    void init() {
        dirProg = createProgram("shaders/shadow_dir.vs.glsl", "shaders/shadow_dir.fs.glsl");
        pointProg = createProgram("shaders/shadow_point.vs.glsl", "shaders/shadow_point.fs.glsl");

        // ---- 方向光：depth texture + compare mode → lighting 用 sampler2DShadow（硬體 2x2 PCF）----
        glGenTextures(1, &dirTex);
        glBindTexture(GL_TEXTURE_2D, dirTex);
        glTexStorage2D(GL_TEXTURE_2D, 1, GL_DEPTH_COMPONENT32F, SIZE, SIZE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        const float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};   // 正交投影範圍外：深度 1 = 沒東西擋 → 照得到
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glGenFramebuffers(1, &dirFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, dirFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dirTex, 0);
        glDrawBuffer(GL_NONE);   // 只有 depth，沒有顏色
        glReadBuffer(GL_NONE);

        // ---- 點光源：depth cubemap（不開 compare mode：lighting 讀出距離自己比，做多點 PCF）----
        glGenTextures(1, &pointTex);
        glBindTexture(GL_TEXTURE_CUBE_MAP, pointTex);
        glTexStorage2D(GL_TEXTURE_CUBE_MAP, 1, GL_DEPTH_COMPONENT32F, SIZE, SIZE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &pointFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, pointFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X, pointTex, 0);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // 畫整個場景（房間 + trice）；有貼圖的材質把 alpha < 0.5 的地方丟掉，盆栽葉子的影子才有鏤空
    static void drawScene(GLuint prog) {
        const GLint locM = loc(prog, "uM"), locHasTex = loc(prog, "uHasDiffuseTex");
        for (const Mesh& mesh : meshes) {
            const Material& m = materials[mesh.material];
            glUniformMatrix4fv(locM, 1, GL_FALSE, glm::value_ptr(mesh.model));
            glUniform1i(locHasTex, m.diffuseTex != 0);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, m.diffuseTex);
            glBindVertexArray(mesh.vao);
            glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
        }
    }

    void renderDirectional(const glm::vec3& eye, const glm::vec3& target) {
        glm::vec3 up(0.0f, 1.0f, 0.0f);
        if (std::fabs(glm::dot(glm::normalize(target - eye), up)) > 0.99f)
            up = glm::vec3(0.0f, 0.0f, 1.0f);   // 光從正上方照下來時 lookAt 的 up 不能和視線平行
        const glm::mat4 V = glm::lookAt(eye, target, up);
        const glm::mat4 P = glm::ortho(-DIR_RANGE, DIR_RANGE, -DIR_RANGE, DIR_RANGE, DIR_NEAR, DIR_FAR);
        lightSpace = P * V;

        glBindFramebuffer(GL_FRAMEBUFFER, dirFbo);
        glViewport(0, 0, SIZE, SIZE);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glClear(GL_DEPTH_BUFFER_BIT);
        // slope-scaled bias：越斜的面深度推越多，和 lighting 的 normal offset 一起去掉 shadow acne
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.5f, 2.0f);
        glUseProgram(dirProg);
        glUniformMatrix4fv(loc(dirProg, "uLightSpace"), 1, GL_FALSE, glm::value_ptr(lightSpace));
        drawScene(dirProg);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }

    void renderPoint(const glm::vec3& pos) {
        // cubemap 6 個面的方向與 up（OpenGL cubemap 的慣例）
        const glm::vec3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        const glm::vec3 ups[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
        const glm::mat4 P = glm::perspective(glm::radians(90.0f), 1.0f, POINT_NEAR, POINT_FAR);

        glBindFramebuffer(GL_FRAMEBUFFER, pointFbo);
        glViewport(0, 0, SIZE, SIZE);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glUseProgram(pointProg);
        glUniform3fv(loc(pointProg, "uLightPos"), 1, glm::value_ptr(pos));
        glUniform1f(loc(pointProg, "uFar"), POINT_FAR);
        const GLint locVP = loc(pointProg, "uVP");
        for (int face = 0; face < 6; face++) {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, pointTex, 0);
            glClear(GL_DEPTH_BUFFER_BIT);
            const glm::mat4 VP = P * glm::lookAt(pos, pos + dirs[face], ups[face]);
            glUniformMatrix4fv(locVP, 1, GL_FALSE, glm::value_ptr(VP));
            drawScene(pointProg);
        }
    }

    glm::mat4 lightSpaceMatrix() { return lightSpace; }
    GLuint directionalMap() { return dirTex; }
    GLuint pointCubemap() { return pointTex; }
}
