#define GLM_ENABLE_EXPERIMENTAL
#define _CRT_SECURE_NO_WARNINGS   // getenv
// =====================================================================
// Outdoor 的繪製流程（這個檔案只放流程，實作在各模組；AI 使用聲明見報告）
//   A：Bloom.*
//   B：GBuffer.*（5 張 G-buffer）、Lighting.*（Blinn-Phong + 霧 + 點光源，tiled deferred）、CSM.*
//   C：SceneAssets.*（模型與 57 萬個 instance）、Culling.*（GPU culling + 一次 indirect draw）、
//      HiZ.*（遮擋剔除）、Fireflies.*（螢火蟲）
// 每幀的順序：
//   1. Hi-Z：從 player 視角畫 occluder（地形、魔法石、飛機、建築）的深度 → 建 depth mipmap
//   2. GPU culling（player 視錐）：距離 → 視錐 → Hi-Z，寫出 5 個 draw command
//   3. CSM：3 層 shadow map（灌木、建築、魔法石、飛機）
//   4. Geometry pass：god view、player view 各畫一次進 G-buffer（植物 + 建築：一次 indirect draw）
//   5. Lighting（compute shader）：G-buffer → 框架的 HDR 輸出（Framework::outputFbo）
//   6. forward 疊上：螢火蟲方塊、player 視錐線（只在 god view）；最後 Bloom（A）
// 框架檔（main.cpp、Framework.* 等）都沒有改：助教跑排名時會換回原版
// =====================================================================
#include "SceneRenderer.h"
#include "MyCameraManager.h"
#include "terrain/MyTerrain.h"
#include "ViewFrustumSceneObject.h"
#include "framework/Framework.h"

#include "Bloom.h"
#include "CSM.h"
#include "Culling.h"
#include "DebugCapture.h"
#include "Fireflies.h"
#include "GBuffer.h"
#include "GLUtil.h"
#include "HiZ.h"
#include "Lighting.h"
#include "SceneAssets.h"

#include <GLFW/glfw3.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

extern ShaderProgram* defaultShaderProgram;   // template 的 program：畫 player 視錐線

namespace {
    using glutil::loc;

    // ImGui 面板的狀態
    struct Settings {
        int gbufferView = 0;        // 0 = 最終畫面；1~5 = 顯示第幾張 G-buffer
        bool normalMap = true;      // 魔法石的 normal mapping
        bool shadows = true;        // CSM
        bool showCascades = false;  // cascade 視覺化
        bool fireflies = true;
        bool occlusion = true;      // Hi-Z 遮擋剔除
        bool markOccluded = false;  // 除錯：被擋住的改畫成紅色
        bool showHiZ = false;       // 顯示 depth mipmap
        int hizLevel = 0;
    } S;

    const glm::vec3 ROCK_POSITION(25.92f, 18.27f, 11.75f);   // 規格：魔法石的位置

    SceneAssets assets;
    GBuffer gbuffer;
    Bloom bloom;   // A
    culling::Job mainJob;
    culling::Job shadowJobs[csm::NUM_CASCADES];
    bool ready = false;

    GLuint progTerrainG = 0, progTerrainDepth = 0;
    GLuint progMeshG = 0, progMeshDepth = 0;
    GLuint progInstG = 0, progInstDepth = 0;

    // ---------------- 開發用（只有設定環境變數時才會動作）----------------
    //   GPA_CAPTURE=路徑前綴：--smoke-test 時把第 12、18 幀存成 PNG
    //   GPA_OPTS=逗號分隔的設定，例如 gbuf=1,hiz=3,cascades,nocsm,noocc,nofly,fly=1000,tele=1
    //   GPA_PERF=秒數：一般模式跑這麼久後印出平均 FPS 與各 pass 的 GPU 時間，然後關閉視窗
    //                  （GPA_OPTS 加 notimer：不量 GPU 時間，只量 FPS）
    struct Debug {
        std::string capture, opts;
        double perfSeconds = 0.0;
        bool timersOn = false;
        bool applied = false;

        void read() {
            if (const char* c = std::getenv("GPA_CAPTURE"))
                capture = c;
            if (const char* o = std::getenv("GPA_OPTS"))
                opts = o;
            if (const char* p = std::getenv("GPA_PERF"))
                perfSeconds = std::atof(p);
            timersOn = perfSeconds > 0.0 && !get("notimer");
        }
        // 找 key 或 key=value；回傳是否有，value 放進 out
        bool get(const std::string& key, std::string* out = nullptr) const {
            std::stringstream ss(opts);
            std::string tok;
            while (std::getline(ss, tok, ',')) {
                const size_t eq = tok.find('=');
                if (tok.substr(0, eq) == key) {
                    if (out)
                        *out = eq == std::string::npos ? "" : tok.substr(eq + 1);
                    return true;
                }
            }
            return false;
        }
        void apply(INANOA::MyCameraManager* cameras) {
            if (applied)
                return;
            applied = true;
            std::string v;
            if (get("gbuf", &v)) S.gbufferView = std::atoi(v.c_str());
            if (get("hiz", &v)) { S.showHiZ = true; S.hizLevel = std::atoi(v.c_str()); }
            if (get("cascades")) S.showCascades = true;
            if (get("nocsm")) S.shadows = false;
            if (get("noocc")) S.occlusion = false;
            if (get("markocc")) S.markOccluded = true;
            if (get("nofly")) S.fireflies = false;
            if (get("nobloom")) bloom.enabled = false;
            if (get("nonormal")) S.normalMap = false;
            if (get("fly", &v)) Framework::frame.lightCount = std::atoi(v.c_str());
            if (get("tele", &v)) cameras->teleport(std::atoi(v.c_str()));
            if (get("size", &v)) {   // size=1920x1080
                int w = 0, h = 0;
                if (std::sscanf(v.c_str(), "%dx%d", &w, &h) == 2)
                    glfwSetWindowSize(glfwGetCurrentContext(), w, h);
            }
            if (get("god", &v)) {   // god=ex:ey:ez:tx:ty:tz
                float f[6] = {};
                if (std::sscanf(v.c_str(), "%f:%f:%f:%f:%f:%f", &f[0], &f[1], &f[2], &f[3], &f[4], &f[5]) == 6)
                    cameras->setGodDebugView(glm::vec3(f[0], f[1], f[2]), glm::vec3(f[3], f[4], f[5]));
            }
        }
    } dbg;

    // GPU 計時（只有 GPA_PERF 時用）：每個 pass 前後放 timestamp，晚兩幀再讀結果，不會卡住
    struct GpuTimers {
        static constexpr int N = 8;
        const char* names[N] = {"hiz", "cull", "csm", "gbuffer", "lighting", "forward", "bloom", "total"};
        GLuint q[2][N + 1] = {};
        double sum[N] = {};
        int frames = 0, slot = 0;
        bool started = false;

        void mark(int i) {
            if (!started) {
                glGenQueries(2 * (N + 1), &q[0][0]);
                started = true;
            }
            glQueryCounter(q[slot][i], GL_TIMESTAMP);
        }
        void endFrame() {
            slot ^= 1;
            if (frames++ < 2)
                return;
            GLuint64 t[N + 1];
            for (int i = 0; i <= N; i++)
                glGetQueryObjectui64v(q[slot][i], GL_QUERY_RESULT, &t[i]);
            for (int i = 0; i < N - 1; i++)
                sum[i] += (t[i + 1] - t[i]) * 1e-6;
            sum[N - 1] += (t[N - 1] - t[0]) * 1e-6;
        }
        void print() const {
            const int n = frames - 2;
            if (n <= 0)
                return;
            printf("[perf] GPU ms/frame:");
            for (int i = 0; i < N; i++)
                printf(" %s %.2f", names[i], sum[i] / n);
            printf("\n");
        }
    } timers;

    void markTimer(int i) {
        if (dbg.timersOn)
            timers.mark(i);
    }

    // ---------------- 畫各種物件 ----------------
    // 地形：用框架的 TerrainSceneObject::update()（它會綁地形的 VAO、unit 0/2/3 的貼圖、設 model 矩陣）
    void drawTerrain(GLuint prog, const glm::mat4& V, const glm::mat4& P, MyTerrain* terrain) {
        glUseProgram(prog);
        glUniformMatrix4fv(7, 1, GL_FALSE, glm::value_ptr(V));   // 和框架 SceneManager 相同的 location
        glUniformMatrix4fv(8, 1, GL_FALSE, glm::value_ptr(P));
        terrain->sceneObject()->update();
    }

    void drawMesh(GLuint prog, const SimpleGpuMesh& mesh, const glm::mat4& model) {
        glUniformMatrix4fv(loc(prog, "uModel"), 1, GL_FALSE, glm::value_ptr(model));
        glBindVertexArray(mesh.vao);
        glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
    }

    // 魔法石與飛機（gbuffer = false 時只畫深度：shadow map、occluder）
    void drawRockAndAirplane(GLuint prog, bool gbuffer, const glm::mat4& VP, const glm::mat4& airplaneModel) {
        glUseProgram(prog);
        glUniformMatrix4fv(loc(prog, "uVP"), 1, GL_FALSE, glm::value_ptr(VP));
        if (gbuffer) {
            glUniform3f(loc(prog, "uKs"), 1.0f, 1.0f, 1.0f);   // 規格：Ks (1,1,1)、shininess 32
            glUniform1f(loc(prog, "uNs"), 32.0f);
            glUniform1i(loc(prog, "uUseNormalMap"), S.normalMap);
            glBindTextureUnit(6, assets.rockAlbedo);
            glBindTextureUnit(7, assets.rockNormal);
        }
        drawMesh(prog, assets.rock, glm::translate(glm::mat4(1.0f), ROCK_POSITION));
        if (gbuffer) {
            glUniform1i(loc(prog, "uUseNormalMap"), 0);
            glBindTextureUnit(6, assets.airplaneAlbedo);
        }
        drawMesh(prog, assets.airplane, airplaneModel);
    }

    void drawInstances(GLuint prog, const culling::Job& job, const glm::mat4& VP) {
        glUseProgram(prog);
        glUniformMatrix4fv(loc(prog, "uVP"), 1, GL_FALSE, glm::value_ptr(VP));
        glBindTextureUnit(5, assets.albedoArray);
        culling::draw(job);   // 植物 + 建築：一次 glMultiDrawElementsIndirect
    }

    GLuint outputColorTexture(int& w, int& h) {
        GLint tex = 0;
        glGetNamedFramebufferAttachmentParameteriv(Framework::outputFbo, GL_COLOR_ATTACHMENT0,
                                                   GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &tex);
        w = h = 0;
        if (tex) {
            glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_WIDTH, &w);
            glGetTextureLevelParameteriv(tex, 0, GL_TEXTURE_HEIGHT, &h);
        }
        return (GLuint)tex;
    }

    void GLAPIENTRY onGlDebug(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* msg, const void*) {
        static std::vector<std::string> seen;   // 同一個訊息只印一次
        if (severity == GL_DEBUG_SEVERITY_NOTIFICATION)
            return;
        const std::string m(msg);
        for (const std::string& s : seen)
            if (s == m)
                return;
        seen.push_back(m);
        fprintf(stderr, "[GL %s] %s\n", type == GL_DEBUG_TYPE_ERROR ? "error" : "warn", msg);
    }
}

bool outdoorInitialize(GLuint) {
    dbg.read();
    if (std::getenv("GPA_GLDEBUG")) {
        glEnable(GL_DEBUG_OUTPUT);
        glDebugMessageCallback(onGlDebug, nullptr);
    }

    if (!assets.load())
        return false;
    progTerrainG = glutil::program("shaders/gbuf_terrain.vs.glsl", "shaders/gbuf_terrain.fs.glsl");
    progTerrainDepth = glutil::program("shaders/gbuf_terrain.vs.glsl", "shaders/depth_only.fs.glsl");
    progMeshG = glutil::program("shaders/gbuf_mesh.vs.glsl", "shaders/gbuf_mesh.fs.glsl");
    progMeshDepth = glutil::program("shaders/gbuf_mesh.vs.glsl", "shaders/depth_only.fs.glsl");
    progInstG = glutil::program("shaders/gbuf_inst.vs.glsl", "shaders/gbuf_inst.fs.glsl");
    progInstDepth = glutil::program("shaders/gbuf_inst.vs.glsl", "shaders/depth_only.fs.glsl");

    gbuffer.init();
    culling::init(&assets);
    mainJob = culling::createJob();
    for (culling::Job& job : shadowJobs)
        job = culling::createJob();
    hiz::init();
    csm::init();
    fireflies::init(&assets.cube);
    lighting::init();
    bloom.init();
    ready = true;
    return true;
}

void outdoorGui(INANOA::MyCameraManager* cameras) {
    if (ImGui::CollapsingHeader("Teleport", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (int i = 0; i < 3; i++) {
            if (i > 0)
                ImGui::SameLine();
            if (ImGui::Button(("Teleport " + std::to_string(i)).c_str()))
                cameras->teleport(i);
        }
    }
    if (ImGui::CollapsingHeader("Deferred shading & shadow", ImGuiTreeNodeFlags_DefaultOpen)) {
        const char* views[] = {"Final", "World position", "World normal", "Ambient", "Diffuse", "Specular"};
        ImGui::Combo("G-buffer", &S.gbufferView, views, IM_ARRAYSIZE(views));
        ImGui::Checkbox("Normal mapping (magic rock)", &S.normalMap);
        ImGui::Checkbox("Cascade shadow mapping", &S.shadows);
        ImGui::Checkbox("Show cascades (R/G/B)", &S.showCascades);
    }
    if (ImGui::CollapsingHeader("Fireflies & bloom", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Fireflies", &S.fireflies);
        ImGui::SliderInt("Firefly count", &Framework::frame.lightCount, 4, Framework::MaxFireflies);
        ImGui::Text("Visible fireflies: %d", fireflies::count());
        ImGui::Checkbox("Bloom", &bloom.enabled);
    }
    if (ImGui::CollapsingHeader("GPU culling", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Hi-Z occlusion culling", &S.occlusion);
        ImGui::Checkbox("Draw occluded in red (debug)", &S.markOccluded);
        ImGui::Checkbox("Show depth mipmap", &S.showHiZ);
        if (hiz::levels() > 0) {
            S.hizLevel = std::min(S.hizLevel, hiz::levels() - 1);
            const glm::ivec2 ls = hiz::levelSize(S.hizLevel);
            ImGui::SliderInt("Mip level", &S.hizLevel, 0, hiz::levels() - 1);
            ImGui::SameLine();
            ImGui::Text("%d x %d", ls.x, ls.y);
        }
        const char* names[NUM_TYPES] = {"grassB", "bush01", "bush05", "building V2", "building V1"};
        const GLuint* visible = culling::stats();
        GLuint sum = 0;
        for (int t = 0; t < NUM_TYPES; t++) {
            ImGui::Text("%-12s %7u / %u", names[t], visible[t], assets.typeCount[t]);
            sum += visible[t];
        }
        ImGui::Text("%-12s %7u / %u", "total", sum, assets.totalInstances);
    }
}

void outdoorDestroy() {}

void outdoorSmokeConfigure(int frame, INANOA::MyCameraManager* cameras) {
    if (frame == 0)
        dbg.apply(cameras);
}

// 開發用：比較 occluder pass 的深度和最終 G-buffer 的深度（player viewport 範圍）
// occluder 比最終畫面還近的 pixel = Hi-Z 裡有、畫面上卻沒有的遮擋物 → 會剔錯
static void compareOccluderDepth(const glm::ivec4& vp) {
    const glm::ivec2 hs = hiz::size();
    std::vector<float> occ((size_t)hs.x * hs.y), fin((size_t)gbuffer.width * gbuffer.height);
    glGetTextureImage(hiz::occluderDepth(), 0, GL_DEPTH_COMPONENT, GL_FLOAT, (GLsizei)(occ.size() * 4), occ.data());
    glGetTextureImage(gbuffer.depth, 0, GL_DEPTH_COMPONENT, GL_FLOAT, (GLsizei)(fin.size() * 4), fin.data());
    int nearer = 0, shown = 0;
    for (int y = 0; y < hs.y; y++)
        for (int x = 0; x < hs.x; x++) {
            const float o = occ[(size_t)y * hs.x + x];
            const float f = fin[(size_t)(y + vp.y) * gbuffer.width + (x + vp.x)];
            if (o < f) {
                nearer++;
                if (shown++ < 8)
                    printf("[depthcmp] (%d,%d) occluder %.7f final %.7f\n", x, y, o, f);
            }
        }
    printf("[depthcmp] %d of %d pixels: occluder pass nearer than final image\n", nearer, hs.x * hs.y);
    // 兩張深度存成灰階 PNG（view z / 200），左：occluder、右：最終
    if (!dbg.capture.empty()) {
        std::vector<unsigned char> rgb((size_t)hs.x * 2 * hs.y * 3);
        auto lin = [](float d) { return 0.1f * 700.0f / (700.0f - d * (700.0f - 0.1f)); };
        for (int y = 0; y < hs.y; y++)
            for (int x = 0; x < hs.x; x++) {
                const float o = lin(occ[(size_t)y * hs.x + x]);
                const float f = lin(fin[(size_t)(y + vp.y) * gbuffer.width + (x + vp.x)]);
                const size_t row = (size_t)(hs.y - 1 - y) * hs.x * 2;
                for (int c = 0; c < 3; c++) {
                    rgb[(row + x) * 3 + c] = (unsigned char)std::min(255.0f, o / 200.0f * 255.0f);
                    rgb[(row + hs.x + x) * 3 + c] = (unsigned char)std::min(255.0f, f / 200.0f * 255.0f);
                }
            }
        debugcap::writePNG(dbg.capture + "_depth.png", hs.x * 2, hs.y, rgb.data());
    }
}

bool outdoorSmokeCheck(int frame) {
    if (frame == 12 && dbg.get("depthcmp"))
        compareOccluderDepth(glm::ivec4(gbuffer.width - hiz::size().x, 0, hiz::size().x, hiz::size().y));
    // 開發用截圖：第 12 幀（原始大小）與第 18 幀（第 14 幀 resize 之後）
    if (!dbg.capture.empty() && (frame == 12 || frame == 18)) {
        int w = 0, h = 0;
        const GLuint tex = outputColorTexture(w, h);
        const std::string path = dbg.capture + (frame == 12 ? "_a.png" : "_b.png");
        debugcap::saveHDRTexture(tex, path, Framework::rawDebug);
        printf("[capture] %s (%dx%d)\n", path.c_str(), w, h);
    }
    return true;
}

void outdoorRender(MyTerrain* terrain, ViewFrustumSceneObject* frustum, INANOA::MyCameraManager* cameras) {
    if (!ready)
        return;
    dbg.apply(cameras);   // 一般模式下的 GPA_OPTS（只會套用一次）

    // ---- 0. 大小與相機 ----
    int W = 0, H = 0;
    const GLuint outputTex = outputColorTexture(W, H);
    if (!outputTex || W < 1 || H < 1)
        return;
    gbuffer.resize(W, H);
    const glm::ivec4 playerVp = cameras->playerViewport();
    const glm::ivec4 godVp = cameras->godViewport();
    const bool playerOnly = cameras->playerOnly();
    hiz::resize(playerVp.z, playerVp.w);   // 規格：occlusion map 的大小 = player viewport

    const glm::mat4 pV = cameras->playerViewMatrix();
    const glm::mat4 pP = cameras->playerProjectionMatrix();
    const glm::mat4 pVP = pP * pV;
    const glm::vec3 pEye = cameras->playerViewOrig();
    const glm::vec3 pDir = -glm::vec3(glm::transpose(pV)[2]);   // view 矩陣第 3 列 = -視線方向
    const glm::mat4 gV = cameras->godViewMatrix();
    const glm::mat4 gP = cameras->godProjectionMatrix();
    const glm::vec3 gEye = glm::vec3(glm::inverse(gV)[3]);
    const glm::mat4 airplaneModel = cameras->airplaneModelMatrix();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);   // 草與葉子是雙面的

    // ---- 1. Hi-Z：occluder 的深度 → depth mipmap ----
    markTimer(0);
    const bool useHiZ = S.occlusion;
    if (useHiZ) {
        hiz::beginOccluders();
        drawTerrain(progTerrainDepth, pV, pP, terrain);
        drawRockAndAirplane(progMeshDepth, false, pVP, airplaneModel);
        glUseProgram(progInstDepth);
        glUniformMatrix4fv(loc(progInstDepth, "uVP"), 1, GL_FALSE, glm::value_ptr(pVP));
        culling::drawAll(typeBit(BUILDING_V2) | typeBit(BUILDING_V1));
        hiz::build();
    }

    // ---- 2. GPU culling（player 視錐）----
    markTimer(1);
    CullParams cp;
    cp.viewProj = pVP;
    cp.typeMask = 0x1F;
    cp.distanceCull = true;
    cp.eye = pEye;
    cp.viewDir = pDir;
    cp.maxDepth = 400.0f;   // 規格：深度 > 400 不畫
    cp.hiz = useHiZ;
    cp.markOccluded = S.markOccluded;
    cp.hizTexture = hiz::pyramid();
    cp.hizLevels = hiz::levels();
    cp.hizSize = hiz::size();
    cp.view = pV;
    cp.proj = pP;
    cp.zNear = cameras->playerCameraNear();
    culling::run(mainJob, cp);
    culling::requestStats(mainJob);

    // ---- 3. CSM：每一層先用光源的正交視錐剔除投影物，再畫進 shadow map ----
    markTimer(2);
    if (S.shadows || S.showCascades) {
        csm::update(pV, pP);
        for (int c = 0; c < csm::NUM_CASCADES; c++) {
            CullParams sp;
            sp.viewProj = csm::lightViewProj(c);
            sp.typeMask = typeBit(BUSH01) | typeBit(BUSH05) | typeBit(BUILDING_V2) | typeBit(BUILDING_V1);
            culling::run(shadowJobs[c], sp);
        }
        for (int c = 0; c < csm::NUM_CASCADES; c++) {
            csm::beginCascade(c);
            drawRockAndAirplane(progMeshDepth, false, csm::lightViewProj(c), airplaneModel);
            glUseProgram(progInstDepth);
            glUniformMatrix4fv(loc(progInstDepth, "uVP"), 1, GL_FALSE, glm::value_ptr(csm::lightViewProj(c)));
            culling::draw(shadowJobs[c]);
        }
        csm::end();
    }

    // ---- 4. Geometry pass：兩個 view 各畫一次進 G-buffer ----
    markTimer(3);
    fireflies::update(pVP, S.fireflies);
    gbuffer.bindAndClear();
    auto geometryPass = [&](const glm::ivec4& vp, const glm::mat4& V, const glm::mat4& P) {
        glViewport(vp.x, vp.y, vp.z, vp.w);
        drawTerrain(progTerrainG, V, P, terrain);
        drawRockAndAirplane(progMeshG, true, P * V, airplaneModel);
        drawInstances(progInstG, mainJob, P * V);
    };
    if (!playerOnly)
        geometryPass(godVp, gV, gP);
    geometryPass(playerVp, pV, pP);

    // ---- 5. Lighting（或顯示 G-buffer）→ 框架的 HDR 輸出 ----
    markTimer(4);
    glBindFramebuffer(GL_FRAMEBUFFER, Framework::outputFbo);
    if (S.gbufferView > 0) {
        glViewport(0, 0, W, H);
        gbuffer.show(S.gbufferView);
    } else {
        lighting::Options o;
        o.shadows = S.shadows;
        o.showCascades = S.showCascades;
        o.lightBuffer = fireflies::lightBuffer();
        o.lightCount = fireflies::count();
        o.playerView = pV;
        o.playerViewProj = pVP;
        if (!playerOnly)
            lighting::run(gbuffer, outputTex, {godVp, gV, gP, gEye}, o);
        lighting::run(gbuffer, outputTex, {playerVp, pV, pP, pEye}, o);
        glMemoryBarrier(GL_FRAMEBUFFER_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    }

    // ---- 6. forward：G-buffer 的深度搬到輸出，再疊螢火蟲方塊與視錐線 ----
    markTimer(5);
    glBlitNamedFramebuffer(gbuffer.fbo, Framework::outputFbo, 0, 0, W, H, 0, 0, W, H, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, Framework::outputFbo);
    glEnable(GL_DEPTH_TEST);
    if (S.gbufferView == 0) {
        if (!playerOnly) {
            glViewport(godVp.x, godVp.y, godVp.z, godVp.w);
            fireflies::draw(gP * gV, gEye);
        }
        glViewport(playerVp.x, playerVp.y, playerVp.z, playerVp.w);
        fireflies::draw(pVP, pEye);
    }
    if (!playerOnly) {
        // player 視錐：只在 god view 畫（規格），用 template 的 shader（紅色 + 霧，不打光）
        glViewport(godVp.x, godVp.y, godVp.z, godVp.w);
        defaultShaderProgram->useProgram();
        glUniformMatrix4fv(7, 1, GL_FALSE, glm::value_ptr(gV));
        glUniformMatrix4fv(8, 1, GL_FALSE, glm::value_ptr(gP));
        glUniform1i(1, 0);   // vertexProcessIdx = commonProcess
        frustum->sceneObject()->update();
    }
    if (S.showHiZ && useHiZ)
        hiz::show(S.hizLevel, playerVp, pP);

    // G-buffer 與深度圖要顯示原始值：框架的 rawDebug 會跳過 tone mapping 與 gamma（規格）
    Framework::rawDebug = S.gbufferView > 0 || (S.showHiZ && useHiZ);

    // ---- 7. Bloom（A）----
    markTimer(6);
    if (!Framework::rawDebug)
        bloom.apply();
    markTimer(7);

    // 還原框架預期的狀態
    glBindFramebuffer(GL_FRAMEBUFFER, Framework::outputFbo);
    glViewport(0, 0, W, H);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);

    // ---- 開發用：效能量測 ----
    if (dbg.perfSeconds > 0.0) {
        if (dbg.timersOn) {
            markTimer(8);
            timers.endFrame();
        }
        static double start = glfwGetTime();
        static int frames = 0;
        static double warm = 0.0;
        const double now = glfwGetTime();
        if (now - start > 1.0) {   // 前 1 秒暖機不算
            if (warm == 0.0) {
                warm = now;
                frames = 0;
                timers.frames = 0;
                for (double& s : timers.sum)
                    s = 0.0;
            }
            frames++;
        }
        if (warm > 0.0 && now - warm > dbg.perfSeconds) {
            printf("[perf] %dx%d %s  avg FPS %.1f  visible fireflies %d  culled visible:",
                   W, H, playerOnly ? "player_only" : "split", frames / (now - warm), fireflies::count());
            for (int t = 0; t < NUM_TYPES; t++)
                printf(" %u", culling::stats()[t]);
            printf("\n");
            timers.print();
            glfwSetWindowShouldClose(glfwGetCurrentContext(), GLFW_TRUE);
            dbg.perfSeconds = -1.0;
        }
    }
}

// Optional renderer-history reset hook for instructor-host integration.
void outdoorReset() {}
