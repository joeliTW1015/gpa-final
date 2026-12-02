#include "Shader.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

// 讀整個文字檔（shader 原始碼）
static std::string readFile(const char* path)
{
	std::ifstream f(path);
	if (!f) fprintf(stderr, "Cannot open %s\n", path);
	std::stringstream ss; ss << f.rdbuf();
	return ss.str();
}

// 編譯一個 shader，失敗時印出檔名與錯誤訊息
static GLuint compileShader(GLenum type, const char* path)
{
	std::string src = readFile(path);
	const char* s = src.c_str();
	GLuint sh = glCreateShader(type);
	glShaderSource(sh, 1, &s, nullptr);
	glCompileShader(sh);
	GLint ok; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) { char log[4096]; glGetShaderInfoLog(sh, sizeof(log), nullptr, log); fprintf(stderr, "%s:\n%s\n", path, log); }
	return sh;
}

GLuint createProgram(const char* vsPath, const char* fsPath)
{
	GLuint vs = compileShader(GL_VERTEX_SHADER, vsPath), fs = compileShader(GL_FRAGMENT_SHADER, fsPath);
	GLuint p = glCreateProgram();
	glAttachShader(p, vs); glAttachShader(p, fs); glLinkProgram(p);
	GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok);
	if (!ok) { char log[4096]; glGetProgramInfoLog(p, sizeof(log), nullptr, log); fprintf(stderr, "link %s + %s:\n%s\n", vsPath, fsPath, log); }
	glDeleteShader(vs); glDeleteShader(fs);   // link 完 shader 物件就可以刪，program 裡已有編好的程式
	return p;
}
