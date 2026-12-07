#define GLM_ENABLE_EXPERIMENTAL
#include "Culling.h"
#include "GLUtil.h"

#include <glm/gtc/type_ptr.hpp>
#include <vector>

namespace culling {
    using glutil::loc;

    static const SceneAssets* A = nullptr;
    static GLuint prog = 0;
    static GLuint identityVisible = 0;           // visible[i] = i：drawAll 不剔除時用
    static GLuint drawAllCommands[32] = {};      // 依 typeMask 快取
    static GLuint readback[2] = {};
    static GLsync fences[2] = {};
    static int readbackSlot = 0;
    static GLuint lastCounts[NUM_TYPES] = {};

    static const GLsizeiptr COMMAND_BYTES = sizeof(DrawElementsIndirectCommand) * NUM_TYPES;

    void init(const SceneAssets* assets) {
        A = assets;
        prog = glutil::compute("shaders/cull.cs.glsl");

        std::vector<GLuint> ids(A->totalInstances);
        for (GLuint i = 0; i < A->totalInstances; i++)
            ids[i] = i;
        glCreateBuffers(1, &identityVisible);
        glNamedBufferStorage(identityVisible, ids.size() * sizeof(GLuint), ids.data(), 0);

        for (int i = 0; i < 2; i++) {
            glCreateBuffers(1, &readback[i]);
            glNamedBufferStorage(readback[i], COMMAND_BYTES, nullptr, 0);
        }
    }

    Job createJob() {
        Job job;
        glCreateBuffers(1, &job.commands);
        glNamedBufferStorage(job.commands, COMMAND_BYTES, A->typeCmd, GL_DYNAMIC_STORAGE_BIT);
        glCreateBuffers(1, &job.visible);
        glNamedBufferStorage(job.visible, (GLsizeiptr)A->totalInstances * sizeof(GLuint), nullptr, 0);
        return job;
    }

    // Gribb-Hartmann：VP 的第 4 列 ± 第 1~3 列就是 6 個平面（法線朝內），再正規化
    static void extractPlanes(const glm::mat4& vp, glm::vec4 planes[6]) {
        const glm::mat4 rows = glm::transpose(vp);
        for (int i = 0; i < 6; i++) {
            planes[i] = rows[3] + (i % 2 == 0 ? 1.0f : -1.0f) * rows[i / 2];
            planes[i] /= glm::length(glm::vec3(planes[i]));
        }
    }

    void run(const Job& job, const CullParams& p) {
        // instanceCount 歸零（其他欄位是固定的樣板）
        glNamedBufferSubData(job.commands, 0, COMMAND_BYTES, A->typeCmd);

        glm::vec4 planes[6];
        extractPlanes(p.viewProj, planes);

        glUseProgram(prog);
        glUniform1ui(loc(prog, "uInstanceCount"), A->totalInstances);
        glUniform1ui(loc(prog, "uTypeMask"), p.typeMask);
        glUniform4fv(loc(prog, "uPlanes"), 6, glm::value_ptr(planes[0]));
        glUniform4fv(loc(prog, "uSpheres"), NUM_TYPES, glm::value_ptr(A->typeSphere[0]));
        glUniform1uiv(loc(prog, "uTypeBase"), NUM_TYPES, A->typeStart);

        glUniform1i(loc(prog, "uDistanceCull"), p.distanceCull);
        glUniform3fv(loc(prog, "uEye"), 1, glm::value_ptr(p.eye));
        glUniform3fv(loc(prog, "uViewDir"), 1, glm::value_ptr(p.viewDir));
        glUniform1f(loc(prog, "uMaxDepth"), p.maxDepth);

        glUniform1i(loc(prog, "uHiZOn"), p.hiz);
        glUniform1i(loc(prog, "uMarkOccluded"), p.markOccluded);
        glUniform1ui(loc(prog, "uHiZTypeMask"), p.hizTypeMask);
        if (p.hiz) {
            glUniformMatrix4fv(loc(prog, "uView"), 1, GL_FALSE, glm::value_ptr(p.view));
            glUniformMatrix4fv(loc(prog, "uProj"), 1, GL_FALSE, glm::value_ptr(p.proj));
            glUniform1f(loc(prog, "uNear"), p.zNear);
            glUniform2f(loc(prog, "uHiZSize"), (float)p.hizSize.x, (float)p.hizSize.y);
            glUniform1i(loc(prog, "uHiZLevels"), p.hizLevels);
            glBindTextureUnit(14, p.hizTexture);
        }

        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, A->instanceSSBO);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, job.commands);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, job.visible);
        glDispatchCompute((A->totalInstances + 255) / 256, 1, 1);
        // 之後：draw command 被 indirect draw 讀、可見清單被 vertex shader 讀、統計用 copy 讀
        glMemoryBarrier(GL_COMMAND_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT | GL_BUFFER_UPDATE_BARRIER_BIT);
    }

    static void multiDraw(GLuint commands, GLuint visible) {
        glBindVertexArray(A->instVao);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, A->instanceSSBO);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, visible);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, commands);
        glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, nullptr, NUM_TYPES, 0);
        glBindBuffer(GL_DRAW_INDIRECT_BUFFER, 0);
    }

    void draw(const Job& job) {
        multiDraw(job.commands, job.visible);
    }

    void drawAll(unsigned typeMask) {
        typeMask &= 31u;
        if (!drawAllCommands[typeMask]) {
            DrawElementsIndirectCommand cmd[NUM_TYPES];
            for (int t = 0; t < NUM_TYPES; t++) {
                cmd[t] = A->typeCmd[t];
                cmd[t].instanceCount = (typeMask >> t) & 1u ? A->typeCount[t] : 0;
            }
            glCreateBuffers(1, &drawAllCommands[typeMask]);
            glNamedBufferStorage(drawAllCommands[typeMask], COMMAND_BYTES, cmd, 0);
        }
        multiDraw(drawAllCommands[typeMask], identityVisible);
    }

    void requestStats(const Job& job) {
        const int slot = readbackSlot % 2;
        if (fences[slot]) {
            const GLenum r = glClientWaitSync(fences[slot], 0, 0);
            if (r != GL_ALREADY_SIGNALED && r != GL_CONDITION_SATISFIED)
                return;   // GPU 還沒做完這一格：這幀先不更新
            DrawElementsIndirectCommand cmd[NUM_TYPES];
            glGetNamedBufferSubData(readback[slot], 0, COMMAND_BYTES, cmd);
            for (int t = 0; t < NUM_TYPES; t++)
                lastCounts[t] = cmd[t].instanceCount;
            glDeleteSync(fences[slot]);
            fences[slot] = nullptr;
        }
        glCopyNamedBufferSubData(job.commands, readback[slot], 0, 0, COMMAND_BYTES);
        fences[slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        readbackSlot++;
    }

    const GLuint* stats() {
        return lastCounts;
    }
}
