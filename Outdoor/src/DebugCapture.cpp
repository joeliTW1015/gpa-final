#include "DebugCapture.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

namespace debugcap {
    static uint32_t crc32(const unsigned char* p, size_t n) {
        static uint32_t table[256];
        static bool ready = false;
        if (!ready) {
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t c = i;
                for (int k = 0; k < 8; k++)
                    c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                table[i] = c;
            }
            ready = true;
        }
        uint32_t c = 0xFFFFFFFFu;
        for (size_t i = 0; i < n; i++)
            c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
        return c ^ 0xFFFFFFFFu;
    }

    static void put32(std::vector<unsigned char>& v, uint32_t x) {
        v.push_back((unsigned char)(x >> 24));
        v.push_back((unsigned char)(x >> 16));
        v.push_back((unsigned char)(x >> 8));
        v.push_back((unsigned char)x);
    }

    // PNG chunk：長度、類型、資料、CRC（算類型 + 資料）
    static void chunk(std::vector<unsigned char>& out, const char* type,
                      const std::vector<unsigned char>& data) {
        std::vector<unsigned char> td(type, type + 4);
        td.insert(td.end(), data.begin(), data.end());
        put32(out, (uint32_t)data.size());
        out.insert(out.end(), td.begin(), td.end());
        put32(out, crc32(td.data(), td.size()));
    }

    bool writePNG(const std::string& path, int w, int h, const unsigned char* rgb) {
        // 每列前面加一個 filter byte（0 = 不過濾）
        std::vector<unsigned char> raw;
        raw.reserve((size_t)(w * 3 + 1) * h);
        for (int y = 0; y < h; y++) {
            raw.push_back(0);
            raw.insert(raw.end(), rgb + (size_t)y * w * 3, rgb + (size_t)(y + 1) * w * 3);
        }
        // zlib 串流：標頭 + 不壓縮的 deflate block（每塊最多 65535 byte）+ Adler-32
        std::vector<unsigned char> z = {0x78, 0x01};
        size_t pos = 0;
        while (pos < raw.size()) {
            const size_t n = std::min<size_t>(65535, raw.size() - pos);
            const bool last = pos + n == raw.size();
            z.push_back(last ? 1 : 0);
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
        ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});   // 8 bit、RGB、deflate、標準 filter、不交錯
        chunk(png, "IHDR", ihdr);
        chunk(png, "IDAT", z);
        chunk(png, "IEND", {});

        std::ofstream f(path, std::ios::binary);
        if (!f)
            return false;
        f.write((const char*)png.data(), (std::streamsize)png.size());
        return (bool)f;
    }

    bool saveHDRTexture(GLuint tex, const std::string& path, bool raw) {
        GLint w = 0, h = 0;
        glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_WIDTH, &w);
        glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_HEIGHT, &h);
        if (w < 1 || h < 1)
            return false;
        std::vector<float> px((size_t)w * h * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glGetTextureImage(tex, 0, GL_RGBA, GL_FLOAT, (GLsizei)(px.size() * sizeof(float)), px.data());
        std::vector<unsigned char> rgb((size_t)w * h * 3);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                for (int c = 0; c < 3; c++) {
                    // OpenGL 第 0 列在最下面，PNG 第 0 列在最上面
                    float v = std::max(px[((size_t)(h - 1 - y) * w + x) * 4 + c], 0.0f);
                    if (!raw)
                        v = std::pow(v / (1.0f + v), 1.0f / 2.2f);
                    rgb[((size_t)y * w + x) * 3 + c] = (unsigned char)std::lround(std::min(v, 1.0f) * 255.0f);
                }
        return writePNG(path, w, h, rgb.data());
    }
}
