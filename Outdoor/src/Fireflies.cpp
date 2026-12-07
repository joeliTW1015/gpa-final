#define GLM_ENABLE_EXPERIMENTAL
#include "Fireflies.h"
#include "GLUtil.h"
#include "framework/Framework.h"

#include <glm/gtc/type_ptr.hpp>
#include <vector>

namespace fireflies {
    using glutil::loc;

    struct GpuLight {
        glm::vec4 positionRadius;
        glm::vec4 colorIntensity;
    };
    struct GpuCube {
        glm::mat4 model;
        glm::vec4 colorIntensity;
    };

    static const SimpleGpuMesh* cubeMesh = nullptr;
    static GLuint lightsSSBO = 0, cubesSSBO = 0, prog = 0;
    static int visibleCount = 0;
    static std::vector<GpuLight> lights;
    static std::vector<GpuCube> cubes;

    void init(const SimpleGpuMesh* cube) {
        cubeMesh = cube;
        glCreateBuffers(1, &lightsSSBO);
        glNamedBufferStorage(lightsSSBO, sizeof(GpuLight) * Framework::MaxFireflies, nullptr, GL_DYNAMIC_STORAGE_BIT);
        glCreateBuffers(1, &cubesSSBO);
        glNamedBufferStorage(cubesSSBO, sizeof(GpuCube) * Framework::MaxFireflies, nullptr, GL_DYNAMIC_STORAGE_BIT);
        prog = glutil::program("shaders/firefly.vs.glsl", "shaders/firefly.fs.glsl");
    }

    void update(const glm::mat4& playerViewProj, bool enabled) {
        visibleCount = 0;
        if (!enabled)
            return;
        // 框架提供的保守測試：光源球（半徑 8）和 player 視錐相交的螢火蟲編號
        const std::vector<int> ids = Framework::visibleFireflies(playerViewProj);
        lights.clear();
        cubes.clear();
        for (int id : ids) {
            const Framework::Light& l = Framework::frame.lights[id];
            lights.push_back({l.positionRadius, l.colorIntensity});
            cubes.push_back({l.model, l.colorIntensity});
        }
        visibleCount = (int)ids.size();
        if (visibleCount > 0) {
            glNamedBufferSubData(lightsSSBO, 0, visibleCount * sizeof(GpuLight), lights.data());
            glNamedBufferSubData(cubesSSBO, 0, visibleCount * sizeof(GpuCube), cubes.data());
        }
    }

    int count() { return visibleCount; }
    GLuint lightBuffer() { return lightsSSBO; }

    void draw(const glm::mat4& viewProj, const glm::vec3& eye) {
        if (visibleCount == 0)
            return;
        glUseProgram(prog);
        glUniformMatrix4fv(loc(prog, "uVP"), 1, GL_FALSE, glm::value_ptr(viewProj));
        glUniform3fv(loc(prog, "uEye"), 1, glm::value_ptr(eye));
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, cubesSSBO);
        glBindVertexArray(cubeMesh->vao);
        glDrawElementsInstanced(GL_TRIANGLES, cubeMesh->indexCount, GL_UNSIGNED_INT, nullptr, visibleCount);
    }
}
