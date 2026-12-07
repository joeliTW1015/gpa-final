#define GLM_ENABLE_EXPERIMENTAL
#include "Lighting.h"
#include "CSM.h"
#include "GLUtil.h"

#include <glm/gtc/type_ptr.hpp>

namespace lighting {
    using glutil::loc;
    static GLuint prog = 0;

    void init() {
        prog = glutil::compute("shaders/lighting.cs.glsl");
    }

    void run(const GBuffer& g, GLuint outputTexture, const View& v, const Options& o) {
        glUseProgram(prog);
        for (int i = 0; i < 5; i++)
            glBindTextureUnit(8 + i, g.tex[i]);
        glBindTextureUnit(13, csm::texture());
        glBindImageTexture(0, outputTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, o.lightBuffer);

        glUniform4i(loc(prog, "uViewport"), v.viewport.x, v.viewport.y, v.viewport.z, v.viewport.w);
        glUniform3fv(loc(prog, "uEye"), 1, glm::value_ptr(v.eye));
        glUniformMatrix4fv(loc(prog, "uView"), 1, GL_FALSE, glm::value_ptr(v.view));
        glUniformMatrix4fv(loc(prog, "uProj"), 1, GL_FALSE, glm::value_ptr(v.proj));
        const glm::vec3 L = csm::lightDir();
        glUniform3fv(loc(prog, "uLightDir"), 1, glm::value_ptr(L));
        glUniform1i(loc(prog, "uLightCount"), o.lightCount);

        glUniform1i(loc(prog, "uShadowOn"), o.shadows);
        glUniform1i(loc(prog, "uShowCascades"), o.showCascades);
        glUniformMatrix4fv(loc(prog, "uPlayerView"), 1, GL_FALSE, glm::value_ptr(o.playerView));
        glUniformMatrix4fv(loc(prog, "uPlayerViewProj"), 1, GL_FALSE, glm::value_ptr(o.playerViewProj));
        glm::mat4 vps[csm::NUM_CASCADES];
        float cascadeEnd[csm::NUM_CASCADES], texel[csm::NUM_CASCADES], range[csm::NUM_CASCADES];
        for (int c = 0; c < csm::NUM_CASCADES; c++) {
            vps[c] = csm::lightViewProj(c);
            cascadeEnd[c] = csm::cascadeFar(c);
            texel[c] = csm::texelWorld(c);
            range[c] = csm::depthRange(c);
        }
        glUniformMatrix4fv(loc(prog, "uShadowVP"), csm::NUM_CASCADES, GL_FALSE, glm::value_ptr(vps[0]));
        glUniform1fv(loc(prog, "uCascadeFar"), csm::NUM_CASCADES, cascadeEnd);
        glUniform1fv(loc(prog, "uShadowTexel"), csm::NUM_CASCADES, texel);
        glUniform1fv(loc(prog, "uShadowRange"), csm::NUM_CASCADES, range);

        glDispatchCompute((v.viewport.z + 15) / 16, (v.viewport.w + 15) / 16, 1);
    }
}
