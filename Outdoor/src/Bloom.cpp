#define GLM_ENABLE_EXPERIMENTAL   // Framework.h 會間接 include glm/gtx（和框架其他 .cpp 一樣）
#include "Bloom.h"
#include "framework/Framework.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

// 讀檔、編譯、link（路徑用正斜線，Windows 與 Linux 都可以）
static GLuint compile(GLenum type, const char* path)
{
	std::ifstream f(path);
	if (!f) fprintf(stderr, "Cannot open %s\n", path);
	std::stringstream ss; ss << f.rdbuf();
	std::string src = ss.str();
	const char* s = src.c_str();
	GLuint sh = glCreateShader(type);
	glShaderSource(sh, 1, &s, nullptr);
	glCompileShader(sh);
	GLint ok; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) { char log[2048]; glGetShaderInfoLog(sh, sizeof(log), nullptr, log); fprintf(stderr, "%s:\n%s\n", path, log); }
	return sh;
}

static GLuint program(const char* fsPath)
{
	GLuint vs = compile(GL_VERTEX_SHADER, "shaders/bloom_fullscreen.vs.glsl"), fs = compile(GL_FRAGMENT_SHADER, fsPath);
	GLuint p = glCreateProgram();
	glAttachShader(p, vs); glAttachShader(p, fs); glLinkProgram(p);
	glDeleteShader(vs); glDeleteShader(fs);
	return p;
}

void Bloom::init()
{
	brightProg = program("shaders/bloom_bright.fs.glsl");
	blurProg = program("shaders/bloom_blur.fs.glsl");
	addProg = program("shaders/bloom_add.fs.glsl");
	glGenVertexArrays(1, &vao);
}

// 依 outputFbo 的大小建立兩張半解析度的 HDR 貼圖
void Bloom::resize(int w, int h)
{
	if (fbo[0]) { glDeleteFramebuffers(2, fbo); glDeleteTextures(2, tex); }
	width = w; height = h;
	for (int i = 0; i < 2; i++)
	{
		glGenTextures(1, &tex[i]);
		glBindTexture(GL_TEXTURE_2D, tex[i]);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, std::max(w / 2, 1), std::max(h / 2, 1));
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);   // 加回全解析度時線性放大
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glGenFramebuffers(1, &fbo[i]);
		glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[i], 0);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
			fprintf(stderr, "Bloom FBO incomplete\n");
	}
}

void Bloom::apply()
{
	if (!enabled) return;

	// 1. 查出框架 outputFbo 的 color attachment（HDR 貼圖）與它的大小
	GLint hdr = 0, w = 0, h = 0;
	glGetNamedFramebufferAttachmentParameteriv(Framework::outputFbo, GL_COLOR_ATTACHMENT0,
		GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &hdr);
	if (hdr == 0) return;
	glGetTextureLevelParameteriv(hdr, 0, GL_TEXTURE_WIDTH, &w);
	glGetTextureLevelParameteriv(hdr, 0, GL_TEXTURE_HEIGHT, &h);
	if (w < 1 || h < 1) return;
	if (w != width || h != height) resize(w, h);

	glDisable(GL_DEPTH_TEST);
	glDisable(GL_BLEND);
	glBindVertexArray(vao);

	// 2. 亮部擷取 → tex[0]（半解析度）
	glViewport(0, 0, std::max(w / 2, 1), std::max(h / 2, 1));
	glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]);
	glUseProgram(brightProg);
	glBindTextureUnit(4, hdr);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	// 3. 16 次 blur（水平、垂直各 8 次），tex[0] 與 tex[1] 輪流當輸入與輸出
	glUseProgram(blurProg);
	GLint locHorizontal = glGetUniformLocation(blurProg, "uHorizontal");
	for (int i = 0; i < 16; i++)
	{
		int src = i % 2, dst = 1 - src;
		glBindFramebuffer(GL_FRAMEBUFFER, fbo[dst]);
		glUniform1i(locHorizontal, src == 0);
		glBindTextureUnit(4, tex[src]);
		glDrawArrays(GL_TRIANGLES, 0, 3);
	}

	// 4. 加法混合畫回 outputFbo：結果 = 場景 + 光暈（16 是偶數，最後的結果在 tex[0]）
	glBindFramebuffer(GL_FRAMEBUFFER, Framework::outputFbo);
	glViewport(0, 0, w, h);
	glEnable(GL_BLEND);
	glBlendFunc(GL_ONE, GL_ONE);
	glUseProgram(addProg);
	glBindTextureUnit(4, tex[0]);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	// 還原框架預期的狀態
	glDisable(GL_BLEND);
	glEnable(GL_DEPTH_TEST);
	glBindTextureUnit(4, 0);
}
