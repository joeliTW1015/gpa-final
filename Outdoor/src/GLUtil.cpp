#include "GLUtil.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <initializer_list>
#include <sstream>

#define STB_IMAGE_IMPLEMENTATION   // 整個 Outdoor 專案只在這個 .cpp 定義一次
#include "stb_image.h"

#ifndef GL_TEXTURE_MAX_ANISOTROPY
#define GL_TEXTURE_MAX_ANISOTROPY 0x84FE   // OpenGL 4.6 core（舊版 glad 標頭可能沒有這個名字）
#endif

namespace glutil {
    static std::string readFile(const char* path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) {
            fprintf(stderr, "[GLUtil] cannot open %s\n", path);
            return std::string();
        }
        std::stringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }

    static GLuint compile(GLenum type, const char* path) {
        const std::string src = readFile(path);
        const char* s = src.c_str();
        GLuint sh = glCreateShader(type);
        glShaderSource(sh, 1, &s, nullptr);
        glCompileShader(sh);
        GLint ok = GL_FALSE;
        glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[4096];
            glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
            fprintf(stderr, "[GLUtil] compile %s:\n%s\n", path, log);
        }
        return sh;
    }

    static GLuint link(std::initializer_list<GLuint> shaders, const char* name) {
        GLuint p = glCreateProgram();
        for (GLuint s : shaders)
            glAttachShader(p, s);
        glLinkProgram(p);
        GLint ok = GL_FALSE;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[4096];
            glGetProgramInfoLog(p, sizeof(log), nullptr, log);
            fprintf(stderr, "[GLUtil] link %s:\n%s\n", name, log);
        }
        for (GLuint s : shaders)
            glDeleteShader(s);   // link 完 program 裡已經有編好的程式，shader 物件可以刪
        return p;
    }

    GLuint program(const char* vsPath, const char* fsPath) {
        return link({compile(GL_VERTEX_SHADER, vsPath), compile(GL_FRAGMENT_SHADER, fsPath)}, fsPath);
    }

    GLuint compute(const char* csPath) {
        return link({compile(GL_COMPUTE_SHADER, csPath)}, csPath);
    }

    int mipLevels(int w, int h) {
        return 1 + (int)std::floor(std::log2((double)std::max(std::max(w, h), 1)));
    }

    bool loadImageRGBA(const std::string& path, std::vector<unsigned char>& pixels, int& w, int& h) {
        int n = 0;
        stbi_set_flip_vertically_on_load(true);
        unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);   // 一律轉成 RGBA，葉子的 alpha 要用
        if (!data) {
            fprintf(stderr, "[GLUtil] stbi_load failed: %s\n", path.c_str());
            return false;
        }
        pixels.assign(data, data + (size_t)w * h * 4);
        stbi_image_free(data);
        return true;
    }

    GLuint loadTexture2D(const std::string& path) {
        std::vector<unsigned char> px;
        int w = 0, h = 0;
        if (!loadImageRGBA(path, px, w, h))
            return 0;
        GLuint tex = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &tex);
        glTextureStorage2D(tex, mipLevels(w, h), GL_RGBA8, w, h);
        glTextureSubImage2D(tex, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glGenerateTextureMipmap(tex);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameterf(tex, GL_TEXTURE_MAX_ANISOTROPY, 8.0f);
        return tex;
    }
}
