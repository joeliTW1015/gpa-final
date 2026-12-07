#include "Renderer.h"
#include "Scene.h"
#include "Shader.h"
#include "Shadow.h"       // B
#include "Volumetric.h"   // B

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <random>
#include <vector>

Settings settings;

// =====================================================================
// 1. GPU 物件
// =====================================================================
// shader program
static GLuint gbufferProg, ssaoProg, ssaoBlurProg, lightingProg, emissiveProg, ssrProg;
static GLuint brightProg, blurProg, compositeProg, fxaaProg, debugProg;

// G-buffer：5 張 color attachment + 一張 depth 貼圖
static GLuint gFbo = 0, gPosition, gNormal, gAmbient, gDiffuse, gSpecular, gDepth;
// SSAO：原始遮蔽量與 blur 後的結果（單通道）
static GLuint ssaoFbo = 0, ssaoTex, ssaoBlurFbo = 0, ssaoBlurTex;
static GLuint noiseTex;                      // 4x4 的隨機旋轉向量
static std::vector<glm::vec3> ssaoKernel;    // 64 個半球內的取樣點（tangent space）
// HDR：光照結果（RGBA16F，可以超過 1，bloom 才擷取得到亮部）；depth 直接共用 gDepth
static GLuint hdrFbo = 0, hdrTex;
static GLuint ssrFbo = 0, ssrTex;            // SSR 的輸出（也是 HDR）
// Bloom：半解析度，兩張貼圖輪流當輸入與輸出（ping-pong）
static GLuint bloomFbo[2] = { 0, 0 }, bloomTex[2];
// LDR：合成後、FXAA 前的最終影像
static GLuint ldrFbo = 0, ldrTex;
// LTC 面光源的兩張查表（64x64）
static GLuint ltc1Tex, ltc2Tex;

static GLuint screenVao;                     // 全螢幕三角形：頂點位置在 VS 用 gl_VertexID 算，VAO 是空的
static SimpleMesh sphere, quad3D;
static int width = 0, height = 0;

// 建一張螢幕大小的 2D 貼圖（FBO attachment 用），不需要 mipmap
static GLuint createTarget(GLenum internalFormat, int w, int h, GLenum filter)
{
	GLuint tex;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexStorage2D(GL_TEXTURE_2D, 1, internalFormat, w, h);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);   // 螢幕空間取樣超出邊界時用邊緣值
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	return tex;
}

// 讀 ltc_code 的 DDS 查表：128 byte 檔頭之後是 64x64 個 RGBA 半精度浮點數
static GLuint loadLtcTable(const char* path)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) { fprintf(stderr, "Cannot open %s\n", path); return 0; }
	std::vector<char> data(64 * 64 * 4 * 2);
	f.seekg(128);
	f.read(data.data(), data.size());
	GLuint tex;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 64, 64, 0, GL_RGBA, GL_HALF_FLOAT, data.data());
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);   // 查表值在格點之間線性內插
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	return tex;
}

static void checkFbo(const char* name)
{
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		fprintf(stderr, "FBO %s incomplete\n", name);
}

// =====================================================================
// 2. 初始化：shader、場景、SSAO kernel、LTC 查表
// =====================================================================
void rendererInit()
{
	gbufferProg = createProgram("shaders/gbuffer.vs.glsl", "shaders/gbuffer.fs.glsl");
	ssaoProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/ssao.fs.glsl");
	ssaoBlurProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/ssao_blur.fs.glsl");
	lightingProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/lighting.fs.glsl");
	emissiveProg = createProgram("shaders/emissive.vs.glsl", "shaders/emissive.fs.glsl");
	ssrProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/ssr.fs.glsl");
	brightProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/bloom_bright.fs.glsl");
	blurProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/blur.fs.glsl");
	compositeProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/composite.fs.glsl");
	fxaaProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/fxaa.fs.glsl");
	debugProg = createProgram("shaders/fullscreen.vs.glsl", "shaders/debug_gbuffer.fs.glsl");

	// 場景：房間 + trice（規格：位置 (2.05, 0.628725, -1.9)、scale 0.001）
	loadModel("assets/indoor_model/Grey_White_Room.obj", glm::mat4(1.0f));
	glm::mat4 triceModel = glm::translate(glm::mat4(1.0f), glm::vec3(2.05f, 0.628725f, -1.9f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(0.001f));
	loadModel("assets/indoor_model/trice.obj", triceModel);
	sphere = createSphere(0.22f, 24, 32);   // 規格：發光球半徑 0.22
	quad3D = createQuad3D();
	glGenVertexArrays(1, &screenVao);

	// SSAO kernel（講義 10 / LearnOpenGL）：64 個點在 z > 0 的半球內，越靠近中心越密
	std::mt19937 rng(1234);
	std::uniform_real_distribution<float> rnd(0.0f, 1.0f);
	for (int i = 0; i < 64; i++)
	{
		glm::vec3 s(rnd(rng) * 2.0f - 1.0f, rnd(rng) * 2.0f - 1.0f, rnd(rng));   // z 只取正 → 半球
		s = glm::normalize(s) * rnd(rng);
		float scale = (float)i / 64.0f;
		scale = 0.1f + 0.9f * scale * scale;                                      // 前面的樣本靠近中心
		ssaoKernel.push_back(s * scale);
	}
	// 4x4 的隨機向量（在切平面上，z = 0），用來把 kernel 繞法線轉不同角度，避免帶狀條紋
	std::vector<glm::vec3> noise;
	for (int i = 0; i < 16; i++)
		noise.push_back(glm::vec3(rnd(rng) * 2.0f - 1.0f, rnd(rng) * 2.0f - 1.0f, 0.0f));
	glGenTextures(1, &noiseTex);
	glBindTexture(GL_TEXTURE_2D, noiseTex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, 4, 4, 0, GL_RGB, GL_FLOAT, noise.data());
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);   // 在整個螢幕上重複鋪
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

	ltc1Tex = loadLtcTable("assets/ltc/ltc_1.dds");
	ltc2Tex = loadLtcTable("assets/ltc/ltc_2.dds");

	// B：陰影（固定 1024²）與體積光（螢幕大小的 buffer 在 rendererResize 建）
	shadow::init();
	volumetric::init();
}

// =====================================================================
// 3. 依視窗大小建立 FBO（resize 時刪掉舊的重建）
// =====================================================================
void rendererResize(int w, int h)
{
	if (gFbo)
	{
		GLuint fbos[] = { gFbo, ssaoFbo, ssaoBlurFbo, hdrFbo, ssrFbo, bloomFbo[0], bloomFbo[1], ldrFbo };
		GLuint texs[] = { gPosition, gNormal, gAmbient, gDiffuse, gSpecular, gDepth, ssaoTex, ssaoBlurTex,
			hdrTex, ssrTex, bloomTex[0], bloomTex[1], ldrTex };
		glDeleteFramebuffers(8, fbos);
		glDeleteTextures(13, texs);
	}
	width = w; height = h;

	// ---- G-buffer：一次 MRT 寫 5 張 ----
	glGenFramebuffers(1, &gFbo);
	glBindFramebuffer(GL_FRAMEBUFFER, gFbo);
	gPosition = createTarget(GL_RGBA32F, w, h, GL_NEAREST);   // world 位置：a = 1 表示有物件、0 表示背景
	gNormal = createTarget(GL_RGBA16F, w, h, GL_NEAREST);     // world 法線
	gAmbient = createTarget(GL_RGBA8, w, h, GL_NEAREST);      // Ka x 漫反射色（規格提示 Ka*Ia*Kd）；a = 地板遮罩（SSR）
	gDiffuse = createTarget(GL_RGBA8, w, h, GL_NEAREST);      // Kd 或 map_Kd 貼圖
	gSpecular = createTarget(GL_RGBA16F, w, h, GL_NEAREST);   // rgb = Ks、a = Ns（Ns 到 225，要用浮點）
	gDepth = createTarget(GL_DEPTH_COMPONENT32F, w, h, GL_NEAREST);
	GLuint gTex[] = { gPosition, gNormal, gAmbient, gDiffuse, gSpecular };
	GLenum drawBuffers[5];
	for (int i = 0; i < 5; i++)
	{
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, gTex[i], 0);
		drawBuffers[i] = GL_COLOR_ATTACHMENT0 + i;
	}
	glDrawBuffers(5, drawBuffers);   // 沒有這行只有 location 0 會被寫入
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, gDepth, 0);
	checkFbo("gbuffer");

	// ---- SSAO ----
	glGenFramebuffers(1, &ssaoFbo);
	glBindFramebuffer(GL_FRAMEBUFFER, ssaoFbo);
	ssaoTex = createTarget(GL_R16F, w, h, GL_NEAREST);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ssaoTex, 0);
	checkFbo("ssao");
	glGenFramebuffers(1, &ssaoBlurFbo);
	glBindFramebuffer(GL_FRAMEBUFFER, ssaoBlurFbo);
	ssaoBlurTex = createTarget(GL_R16F, w, h, GL_NEAREST);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ssaoBlurTex, 0);
	checkFbo("ssao blur");

	// ---- HDR：color 是自己的，depth 掛上 G-buffer 的 gDepth ----
	// 這樣 emissive pass 畫發光球時，會被場景中已經寫入 depth 的物件正確遮住
	glGenFramebuffers(1, &hdrFbo);
	glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo);
	hdrTex = createTarget(GL_RGBA16F, w, h, GL_LINEAR);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hdrTex, 0);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, gDepth, 0);
	checkFbo("hdr");

	glGenFramebuffers(1, &ssrFbo);
	glBindFramebuffer(GL_FRAMEBUFFER, ssrFbo);
	ssrTex = createTarget(GL_RGBA16F, w, h, GL_LINEAR);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ssrTex, 0);
	checkFbo("ssr");

	// ---- Bloom：半解析度（blur 範圍等於變兩倍，也比較快）----
	for (int i = 0; i < 2; i++)
	{
		glGenFramebuffers(1, &bloomFbo[i]);
		glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[i]);
		bloomTex[i] = createTarget(GL_RGBA16F, std::max(w / 2, 1), std::max(h / 2, 1), GL_LINEAR);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTex[i], 0);
		checkFbo("bloom");
	}

	// ---- LDR：FXAA 的輸入，要 GL_LINEAR 才能在 pixel 之間內插 ----
	glGenFramebuffers(1, &ldrFbo);
	glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo);
	ldrTex = createTarget(GL_RGBA8, w, h, GL_LINEAR);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, ldrTex, 0);
	checkFbo("ldr");

	volumetric::resize(w, h);   // B
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// =====================================================================
// 4. 每幀的各個 pass
// =====================================================================
static GLint loc(GLuint prog, const char* name) { return glGetUniformLocation(prog, name); }

// 畫一個蓋滿螢幕的三角形（全螢幕後處理用）
static void drawScreen()
{
	glBindVertexArray(screenVao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
}

// 面光源的 model matrix：平移 x 旋轉（依 x、y、z 軸）x 縮放成寬 x 高
static glm::mat4 areaLightModel()
{
	glm::mat4 M = glm::translate(glm::mat4(1.0f), settings.areaPos);
	M = glm::rotate(M, glm::radians(settings.areaRotDeg.x), glm::vec3(1, 0, 0));
	M = glm::rotate(M, glm::radians(settings.areaRotDeg.y), glm::vec3(0, 1, 0));
	M = glm::rotate(M, glm::radians(settings.areaRotDeg.z), glm::vec3(0, 0, 1));
	return glm::scale(M, glm::vec3(settings.areaSize, 1.0f));
}

// ---- Pass 1：Geometry pass，場景 → G-buffer ----
static void geometryPass(const glm::mat4& V, const glm::mat4& P)
{
	glBindFramebuffer(GL_FRAMEBUFFER, gFbo);
	glViewport(0, 0, width, height);
	glEnable(GL_DEPTH_TEST);
	glDepthMask(GL_TRUE);
	glClearColor(0.0f, 0.0f, 0.0f, 0.0f);   // 位置的 a = 0 → 後面的 pass 知道這個 pixel 是背景
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glUseProgram(gbufferProg);
	glUniformMatrix4fv(loc(gbufferProg, "uV"), 1, GL_FALSE, glm::value_ptr(V));
	glUniformMatrix4fv(loc(gbufferProg, "uP"), 1, GL_FALSE, glm::value_ptr(P));
	for (const Mesh& mesh : meshes)
	{
		const Material& m = materials[mesh.material];
		glUniformMatrix4fv(loc(gbufferProg, "uM"), 1, GL_FALSE, glm::value_ptr(mesh.model));
		glUniform3fv(loc(gbufferProg, "uKa"), 1, glm::value_ptr(m.Ka));
		glUniform3fv(loc(gbufferProg, "uKd"), 1, glm::value_ptr(m.Kd));
		glUniform3fv(loc(gbufferProg, "uKs"), 1, glm::value_ptr(m.Ks));
		glUniform1f(loc(gbufferProg, "uNs"), m.Ns);
		glUniform1i(loc(gbufferProg, "uHasDiffuseTex"), m.diffuseTex != 0);
		glUniform1i(loc(gbufferProg, "uUseNormalMap"), m.normalTex != 0 && settings.normalMap);
		glUniform1f(loc(gbufferProg, "uIsFloor"), m.isFloor ? 1.0f : 0.0f);
		glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, m.diffuseTex);
		glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, m.normalTex);
		glBindVertexArray(mesh.vao);
		glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
	}
}

// ---- Pass 2：SSAO（講義 10 半球取樣）+ 4x4 blur ----
static void ssaoPass(const glm::mat4& V, const glm::mat4& P)
{
	glDisable(GL_DEPTH_TEST);
	glBindFramebuffer(GL_FRAMEBUFFER, ssaoFbo);
	glUseProgram(ssaoProg);
	glUniformMatrix4fv(loc(ssaoProg, "uV"), 1, GL_FALSE, glm::value_ptr(V));
	glUniformMatrix4fv(loc(ssaoProg, "uP"), 1, GL_FALSE, glm::value_ptr(P));
	glUniform3fv(loc(ssaoProg, "uSamples"), 64, glm::value_ptr(ssaoKernel[0]));
	glUniform2f(loc(ssaoProg, "uNoiseScale"), width / 4.0f, height / 4.0f);   // noise 是 4x4，要在螢幕上重複 w/4 x h/4 次
	glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gPosition);
	glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, gNormal);
	glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, noiseTex);
	drawScreen();

	glBindFramebuffer(GL_FRAMEBUFFER, ssaoBlurFbo);
	glUseProgram(ssaoBlurProg);
	glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, ssaoTex);
	drawScreen();
}

// ---- Pass 3：Lighting pass，G-buffer → HDR ----
static void lightingPass(const glm::vec3& eye)
{
	glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo);
	glDisable(GL_DEPTH_TEST);   // 全螢幕三角形不需要 depth test，也不能改到 gDepth
	glUseProgram(lightingProg);
	glUniform3fv(loc(lightingProg, "uEye"), 1, glm::value_ptr(eye));
	glUniform3fv(loc(lightingProg, "uLightPos"), 1, glm::value_ptr(settings.lightPos));
	glUniform3fv(loc(lightingProg, "uPointLightPos"), 1, glm::value_ptr(settings.pointLightPos));
	glUniform1i(loc(lightingProg, "uUseSSAO"), settings.ssao);
	glUniform1i(loc(lightingProg, "uCel"), settings.npr);
	glUniform1i(loc(lightingProg, "uAreaOn"), settings.areaLight);

	// 面光源的 4 個角（world space），順序和 createQuad3D 一樣：逆時針，從 +z 看過去
	glm::mat4 M = areaLightModel();
	glm::vec3 corners[4] = {
		glm::vec3(M * glm::vec4(-0.5f, -0.5f, 0, 1)), glm::vec3(M * glm::vec4(0.5f, -0.5f, 0, 1)),
		glm::vec3(M * glm::vec4(0.5f, 0.5f, 0, 1)), glm::vec3(M * glm::vec4(-0.5f, 0.5f, 0, 1)) };
	glUniform3fv(loc(lightingProg, "uAreaPoints"), 4, glm::value_ptr(corners[0]));
	glUniform3fv(loc(lightingProg, "uAreaColor"), 1, glm::value_ptr(settings.areaColor));
	glUniform1f(loc(lightingProg, "uAreaIntensity"), settings.areaIntensity);

	GLuint tex[] = { gPosition, gNormal, gAmbient, gDiffuse, gSpecular, ssaoBlurTex, ltc1Tex, ltc2Tex };
	for (int i = 0; i < 8; i++) { glActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, tex[i]); }

	// B 的陰影：方向光 shadow map 在 unit 8、點光源 cubemap 在 unit 9
	glUniformMatrix4fv(loc(lightingProg, "uLightSpace"), 1, GL_FALSE, glm::value_ptr(shadow::lightSpaceMatrix()));
	glm::vec3 shadowDir = glm::normalize(settings.lightPos - settings.lightTarget);
	glUniform3fv(loc(lightingProg, "uShadowDir"), 1, glm::value_ptr(shadowDir));
	glUniform1i(loc(lightingProg, "uDirShadowOn"), settings.dirShadow);
	glUniform1i(loc(lightingProg, "uPointShadowOn"), settings.pointShadow);
	glUniform1f(loc(lightingProg, "uPointFar"), shadow::POINT_FAR);
	glActiveTexture(GL_TEXTURE8); glBindTexture(GL_TEXTURE_2D, shadow::directionalMap());
	glActiveTexture(GL_TEXTURE9); glBindTexture(GL_TEXTURE_CUBE_MAP, shadow::pointCubemap());
	drawScreen();
}

// ---- Pass 4：發光球與面光源矩形，直接用高亮 HDR 顏色畫進 hdrFbo（depth test 用 gDepth）----
static void emissivePass(const glm::mat4& V, const glm::mat4& P)
{
	glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo);
	glEnable(GL_DEPTH_TEST);
	glUseProgram(emissiveProg);

	// 點光源的球：白色、亮度 4（> 1，bloom 會擷取到）
	glm::mat4 MVP = P * V * glm::translate(glm::mat4(1.0f), settings.pointLightPos);
	glUniformMatrix4fv(loc(emissiveProg, "uMVP"), 1, GL_FALSE, glm::value_ptr(MVP));
	glUniform3f(loc(emissiveProg, "uFrontColor"), 4.0f, 4.0f, 4.0f);
	glUniform3f(loc(emissiveProg, "uBackColor"), 4.0f, 4.0f, 4.0f);
	glBindVertexArray(sphere.vao);
	glDrawElements(GL_TRIANGLES, sphere.indexCount, GL_UNSIGNED_INT, nullptr);

	// 面光源：只有正面（+z）發光，背面畫成深灰色，看得出它是單面光源
	if (settings.areaLight)
	{
		MVP = P * V * areaLightModel();
		glm::vec3 c = settings.areaColor * settings.areaIntensity;
		glUniformMatrix4fv(loc(emissiveProg, "uMVP"), 1, GL_FALSE, glm::value_ptr(MVP));
		glUniform3fv(loc(emissiveProg, "uFrontColor"), 1, glm::value_ptr(c));
		glUniform3f(loc(emissiveProg, "uBackColor"), 0.05f, 0.05f, 0.05f);
		glBindVertexArray(quad3D.vao);
		glDrawElements(GL_TRIANGLES, quad3D.indexCount, GL_UNSIGNED_INT, nullptr);
	}
	glDisable(GL_DEPTH_TEST);
}

// ---- Pass 5：SSR，HDR → ssrTex（只改地板 pixel，其餘照抄）----
static void ssrPass(const glm::mat4& V, const glm::mat4& P)
{
	glBindFramebuffer(GL_FRAMEBUFFER, ssrFbo);
	glUseProgram(ssrProg);
	glUniformMatrix4fv(loc(ssrProg, "uV"), 1, GL_FALSE, glm::value_ptr(V));
	glUniformMatrix4fv(loc(ssrProg, "uP"), 1, GL_FALSE, glm::value_ptr(P));
	GLuint tex[] = { hdrTex, gPosition, gNormal, gAmbient };
	for (int i = 0; i < 4; i++) { glActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, tex[i]); }
	drawScreen();
}

// ---- Pass 6：Bloom，擷取亮部後水平、垂直輪流 blur；回傳最後結果所在的貼圖 ----
static GLuint bloomPass(GLuint sceneTex)
{
	glViewport(0, 0, std::max(width / 2, 1), std::max(height / 2, 1));
	glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[0]);
	glUseProgram(brightProg);
	glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, sceneTex);
	drawScreen();

	glUseProgram(blurProg);
	for (int i = 0; i < 10; i++)   // 10 次 = 水平、垂直各 5 次
	{
		int src = i % 2, dst = 1 - src;
		glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo[dst]);
		glUniform1i(loc(blurProg, "uHorizontal"), src == 0);
		glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, bloomTex[src]);
		drawScreen();
	}
	glViewport(0, 0, width, height);
	return bloomTex[0];   // 10 是偶數，最後一次寫進 bloomTex[0]
}

void renderFrame(const glm::mat4& V, const glm::mat4& P, const glm::vec3& eye)
{
	if (width < 1 || height < 1) return;

	// B：陰影（光源隨時可能被拖動，每幀重畫；之後 geometryPass 會重設 FBO 與 viewport）
	if (settings.dirShadow) shadow::renderDirectional(settings.lightPos, settings.lightTarget);
	if (settings.pointShadow) shadow::renderPoint(settings.pointLightPos);

	geometryPass(V, P);

	// G-buffer 顯示模式：直接把選到的那張畫到螢幕，後面的 pass 都跳過
	if (settings.gbufferView > 0)
	{
		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glDisable(GL_DEPTH_TEST);
		glUseProgram(debugProg);
		glUniform1i(loc(debugProg, "uMode"), settings.gbufferView);
		GLuint tex[] = { gPosition, gNormal, gAmbient, gDiffuse, gSpecular };
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, tex[settings.gbufferView - 1]);
		drawScreen();
		return;
	}

	if (settings.ssao) ssaoPass(V, P);
	lightingPass(eye);
	emissivePass(V, P);
	// （B）Volumetric light：光束加到 HDR 上（在 SSR、bloom 之前）
	if (settings.volumetricFollowLight)
		settings.volumetricLightPos = settings.lightPos * glm::vec3(5.0f, 2.5f, 5.0f);   // 規格的換算
	if (settings.volumetric)
		volumetric::render(gPosition, hdrFbo, V, P, settings.volumetricLightPos, width, height);

	GLuint sceneTex = hdrTex;   // 目前最新的 HDR 結果在哪張貼圖
	if (settings.ssr) { ssrPass(V, P); sceneTex = ssrTex; }
	GLuint bloom = settings.bloom ? bloomPass(sceneTex) : 0;

	// ---- Pass 7：合成 HDR + bloom，加上 NPR 描邊 → LDR ----
	glBindFramebuffer(GL_FRAMEBUFFER, ldrFbo);
	glUseProgram(compositeProg);
	glUniform1i(loc(compositeProg, "uBloomOn"), settings.bloom);
	glUniform1i(loc(compositeProg, "uEdgeOn"), settings.npr);
	glUniformMatrix4fv(loc(compositeProg, "uV"), 1, GL_FALSE, glm::value_ptr(V));
	GLuint tex[] = { sceneTex, bloom, gPosition, gNormal };
	for (int i = 0; i < 4; i++) { glActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, tex[i]); }
	drawScreen();

	// ---- Pass 8：FXAA（永遠放最後，作用在最終 LDR 影像）→ 螢幕 ----
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glUseProgram(fxaaProg);
	glUniform1i(loc(fxaaProg, "uFxaaOn"), settings.fxaa);
	glUniform2f(loc(fxaaProg, "uTexel"), 1.0f / width, 1.0f / height);
	glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, ldrTex);
	drawScreen();
}
