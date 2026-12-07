#define _CRT_SECURE_NO_WARNINGS   // getenv
#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "DebugCapture.h"
#include "Renderer.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace debugcap {
    static std::string opts;
    static int frame = 0;

    static bool get(const std::string& key, std::string* value = nullptr) {
        std::stringstream ss(opts);
        std::string tok;
        while (std::getline(ss, tok, ',')) {
            const size_t eq = tok.find('=');
            if (tok.substr(0, eq) == key) {
                if (value)
                    *value = eq == std::string::npos ? "" : tok.substr(eq + 1);
                return true;
            }
        }
        return false;
    }

    static bool getVec3(const char* key, glm::vec3& out) {
        std::string v;
        return get(key, &v) && std::sscanf(v.c_str(), "%f:%f:%f", &out.x, &out.y, &out.z) == 3;
    }

    void applyOptions(glm::vec3& eye, glm::vec3& center) {
        if (const char* o = std::getenv("GPA_OPTS"))
            opts = o;
        std::string v;
        if (get("view", &v)) settings.gbufferView = std::atoi(v.c_str());
        if (get("npr")) settings.npr = true;
        if (get("nossao")) settings.ssao = false;
        if (get("nobloom")) settings.bloom = false;
        if (get("nossr")) settings.ssr = false;
        if (get("nofxaa")) settings.fxaa = false;
        if (get("noarea")) settings.areaLight = false;
        if (get("nodir")) settings.dirShadow = false;
        if (get("nopoint")) settings.pointShadow = false;
        if (get("novol")) settings.volumetric = false;
        getVec3("eye", eye);
        getVec3("center", center);
        getVec3("light", settings.lightPos);
        getVec3("point", settings.pointLightPos);
    }

    static uint32_t crc32(const unsigned char* p, size_t n) {
        uint32_t c = 0xFFFFFFFFu;
        for (size_t i = 0; i < n; i++) {
            c ^= p[i];
            for (int k = 0; k < 8; k++)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        }
        return c ^ 0xFFFFFFFFu;
    }

    static void put32(std::vector<unsigned char>& v, uint32_t x) {
        for (int s = 24; s >= 0; s -= 8)
            v.push_back((unsigned char)(x >> s));
    }

    static void chunk(std::vector<unsigned char>& out, const char* type, const std::vector<unsigned char>& data) {
        std::vector<unsigned char> td(type, type + 4);
        td.insert(td.end(), data.begin(), data.end());
        put32(out, (uint32_t)data.size());
        out.insert(out.end(), td.begin(), td.end());
        put32(out, crc32(td.data(), td.size()));
    }

    // rgb：由上到下的列
    static bool writePNG(const std::string& path, int w, int h, const unsigned char* rgb) {
        std::vector<unsigned char> raw;
        for (int y = 0; y < h; y++) {
            raw.push_back(0);
            raw.insert(raw.end(), rgb + (size_t)y * w * 3, rgb + (size_t)(y + 1) * w * 3);
        }
        std::vector<unsigned char> z = {0x78, 0x01};
        for (size_t pos = 0; pos < raw.size();) {
            const size_t n = std::min<size_t>(65535, raw.size() - pos);
            z.push_back(pos + n == raw.size() ? 1 : 0);
            z.push_back((unsigned char)(n & 255));
            z.push_back((unsigned char)(n >> 8));
            z.push_back((unsigned char)(~n & 255));
            z.push_back((unsigned char)((~n >> 8) & 255));
            z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
            pos += n;
        }
        uint32_t a = 1, b = 0;
        for (unsigned char c : raw) {
            a = (a + c) % 65521;
            b = (b + a) % 65521;
        }
        put32(z, (b << 16) | a);
        std::vector<unsigned char> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
        std::vector<unsigned char> ihdr;
        put32(ihdr, (uint32_t)w);
        put32(ihdr, (uint32_t)h);
        ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
        chunk(png, "IHDR", ihdr);
        chunk(png, "IDAT", z);
        chunk(png, "IEND", {});
        std::ofstream f(path, std::ios::binary);
        f.write((const char*)png.data(), (std::streamsize)png.size());
        return (bool)f;
    }

    void afterRender(GLFWwindow* window, int w, int h) {
        const char* path = std::getenv("GPA_CAPTURE");
        if (!path || ++frame != 30 || w < 1 || h < 1)
            return;
        std::vector<unsigned char> px((size_t)w * h * 3), flipped(px.size());
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glReadBuffer(GL_BACK);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
        for (int y = 0; y < h; y++)   // OpenGL 第 0 列在最下面
            std::copy(px.begin() + (size_t)(h - 1 - y) * w * 3, px.begin() + (size_t)(h - y) * w * 3,
                      flipped.begin() + (size_t)y * w * 3);
        const std::string file = std::string(path) + ".png";
        writePNG(file, w, h, flipped.data());
        printf("[capture] %s (%dx%d)\n", file.c_str(), w, h);
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}
