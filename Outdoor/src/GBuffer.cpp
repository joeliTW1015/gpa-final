#include "GBuffer.h"
#include "GLUtil.h"

#include <cstdio>

void GBuffer::init() {
    showProg = glutil::program("shaders/fullscreen.vs.glsl", "shaders/gbuf_show.fs.glsl");
    glCreateVertexArrays(1, &emptyVao);
}

void GBuffer::resize(int w, int h) {
    if (fbo && w == width && h == height)
        return;
    if (fbo) {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(5, tex);
        glDeleteTextures(1, &depth);
    }
    width = w;
    height = h;

    const GLenum formats[5] = {GL_RGBA32F, GL_RGBA16F, GL_RGBA8, GL_RGBA8, GL_RGBA16F};
    glCreateFramebuffers(1, &fbo);
    GLenum drawBuffers[5];
    for (int i = 0; i < 5; i++) {
        glCreateTextures(GL_TEXTURE_2D, 1, &tex[i]);
        glTextureStorage2D(tex[i], 1, formats[i], w, h);
        glTextureParameteri(tex[i], GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(tex[i], GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTextureParameteri(tex[i], GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(tex[i], GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0 + i, tex[i], 0);
        drawBuffers[i] = GL_COLOR_ATTACHMENT0 + i;
    }
    glNamedFramebufferDrawBuffers(fbo, 5, drawBuffers);   // MRT：一次寫 5 張

    glCreateTextures(GL_TEXTURE_2D, 1, &depth);
    glTextureStorage2D(depth, 1, GL_DEPTH_COMPONENT32F, w, h);
    glTextureParameteri(depth, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(depth, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, depth, 0);

    if (glCheckNamedFramebufferStatus(fbo, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        fprintf(stderr, "[GBuffer] FBO incomplete\n");
}

void GBuffer::bindAndClear() const {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float one = 1.0f;
    for (int i = 0; i < 5; i++)
        glClearNamedFramebufferfv(fbo, GL_COLOR, i, zero);
    glClearNamedFramebufferfv(fbo, GL_DEPTH, 0, &one);
}

void GBuffer::show(int mode) const {
    if (mode < 1 || mode > 5)
        return;
    glUseProgram(showProg);
    glUniform1i(glutil::loc(showProg, "uMode"), mode);
    glBindTextureUnit(8, tex[mode - 1]);
    glBindVertexArray(emptyVao);
    glDisable(GL_DEPTH_TEST);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);
}
