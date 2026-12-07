// =====================================================================
// GPA 2026 Fall - Final Project：Indoor architecture rendering
// 從課程 template（final_indoor_student/src/main.cpp）改寫
// AI 使用聲明：本程式使用 Claude Code（Anthropic，模型 Claude Opus 5.5）協助撰寫，
//              所有 AI 生成的程式碼皆經組員逐行審閱與理解，並實際編譯、執行與測試
//
// 檔案分工：
//   main.cpp     ：視窗、相機（滑鼠 / 鍵盤）、ImGui 面板、render loop
//   Scene.*      ：Assimp 讀模型與材質、產生發光球與面光源矩形
//   Renderer.*   ：G-buffer、SSAO、光照、SSR、Bloom、NPR、FXAA 各個 pass
//   Shader.*     ：讀檔、編譯、link shader
// =====================================================================
#include <glad/glad.h>   // 【模板】一定要在 GLFW 之前 include
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Renderer.h"
#include "DebugCapture.h"   // 開發用截圖（只有設定環境變數 GPA_CAPTURE 時才動作）

// =====================================================================
// 相機：狀態是 eye 與 look-at center（規格要能讓使用者設定這兩個值）
// =====================================================================
// 規格的初始 view：eye (4, 1, -1.5)、center (3, 1, -1.5)、up (0, 1, 0)
glm::vec3 eye(4.0f, 1.0f, -1.5f);
glm::vec3 center(3.0f, 1.0f, -1.5f);
const glm::vec3 up(0.0f, 1.0f, 0.0f);
bool dragging = false;          // 左鍵拖曳中 → 旋轉視角
double lastX = 0.0, lastY = 0.0;

// 按住 W/A/S/D 沿視線前後左右平移、Z/X 上下；eye 與 center 一起移動，視線方向不變
void processInput(GLFWwindow* window, float dt)
{
	if (ImGui::GetIO().WantCaptureKeyboard) return;   // 正在 ImGui 裡輸入數字時不移動
	glm::vec3 front = glm::normalize(center - eye);
	glm::vec3 right = glm::normalize(glm::cross(front, up));
	glm::vec3 move(0.0f);
	if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) move += front;
	if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) move -= front;
	if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) move += right;
	if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) move -= right;
	if (glfwGetKey(window, GLFW_KEY_Z) == GLFW_PRESS) move += up;
	if (glfwGetKey(window, GLFW_KEY_X) == GLFW_PRESS) move -= up;
	glm::vec3 delta = move * 1.5f * dt;   // 每秒 1.5 公尺（房間只有幾公尺大），和 FPS 無關
	eye += delta;
	center += delta;
}

void mouse_button_callback(GLFWwindow* window, int button, int action, int mods)
{
	if (button != GLFW_MOUSE_BUTTON_LEFT) return;
	if (action == GLFW_RELEASE) { dragging = false; return; }
	if (ImGui::GetIO().WantCaptureMouse) return;   // 點在 ImGui 視窗上 → 交給 ImGui
	dragging = true;
	glfwGetCursorPos(window, &lastX, &lastY);
}

// 拖曳時繞 eye 旋轉視線：水平位移 → 繞 up 轉（yaw）、垂直位移 → 繞 right 轉（pitch）
void cursor_pos_callback(GLFWwindow* window, double x, double y)
{
	if (!dragging) return;
	float dx = (float)(x - lastX) * 0.005f, dy = (float)(y - lastY) * 0.005f;
	lastX = x; lastY = y;
	glm::vec3 dir = center - eye;
	glm::vec3 right = glm::normalize(glm::cross(dir, up));
	glm::mat4 R = glm::rotate(glm::mat4(1.0f), -dx, up) * glm::rotate(glm::mat4(1.0f), -dy, right);
	glm::vec3 newDir = glm::vec3(R * glm::vec4(dir, 0.0f));
	// 不讓視線轉到正上方或正下方（和 up 平行時 lookAt 會壞掉）
	if (std::fabs(glm::dot(glm::normalize(newDir), up)) < 0.99f)
		center = eye + newDir;
}

// =====================================================================
// ImGui 面板：每個技術一個開關、光源可即時移動、G-buffer 顯示、相機 eye / center
// =====================================================================
void on_gui()
{
	ImGuiIO& io = ImGui::GetIO();
	ImGui::Begin("Indoor", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
	ImGui::Text("%.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);

	if (ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat3("eye", &eye.x, 0.01f);
		ImGui::DragFloat3("center", &center.x, 0.01f);
		if (ImGui::Button("Reset view")) { eye = glm::vec3(4.0f, 1.0f, -1.5f); center = glm::vec3(3.0f, 1.0f, -1.5f); }
		ImGui::TextDisabled("drag: rotate  W/A/S/D/Z/X: move");
	}

	if (ImGui::CollapsingHeader("Deferred G-buffer", ImGuiTreeNodeFlags_DefaultOpen))
	{
		const char* views[] = { "Final", "World position", "World normal", "Ambient", "Diffuse", "Specular" };
		ImGui::Combo("Show", &settings.gbufferView, views, IM_ARRAYSIZE(views));
	}

	if (ImGui::CollapsingHeader("Effects", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Checkbox("Normal mapping", &settings.normalMap);
		ImGui::Checkbox("SSAO", &settings.ssao);
		ImGui::Checkbox("Bloom", &settings.bloom);
		ImGui::Checkbox("SSR (floor)", &settings.ssr);
		ImGui::Checkbox("NPR (cel + Sobel)", &settings.npr);
		ImGui::Checkbox("FXAA", &settings.fxaa);
	}

	if (ImGui::CollapsingHeader("Lights", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat3("Blinn-Phong light", &settings.lightPos.x, 0.01f);
		ImGui::DragFloat3("Point light", &settings.pointLightPos.x, 0.01f);
		ImGui::Checkbox("Area light", &settings.areaLight);
		ImGui::DragFloat3("Area position", &settings.areaPos.x, 0.01f);
		ImGui::DragFloat3("Area rotation", &settings.areaRotDeg.x, 0.5f);
	}

	// B：陰影與體積光（光源位置在上面的 Lights 拖動，陰影會即時跟著重畫）
	if (ImGui::CollapsingHeader("Shadows & volumetric light", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Checkbox("Directional light shadow", &settings.dirShadow);
		ImGui::DragFloat3("Shadow look-at", &settings.lightTarget.x, 0.01f);
		ImGui::Checkbox("Point light shadow", &settings.pointShadow);
		ImGui::Checkbox("Volumetric light", &settings.volumetric);
		ImGui::Checkbox("Follow Blinn-Phong light (x5, y2.5, z5)", &settings.volumetricFollowLight);
		if (settings.volumetricFollowLight)
			ImGui::Text("Volumetric light: (%.3f, %.3f, %.3f)", settings.volumetricLightPos.x, settings.volumetricLightPos.y, settings.volumetricLightPos.z);
		else
			ImGui::DragFloat3("Volumetric light", &settings.volumetricLightPos.x, 0.05f);
	}
	ImGui::End();
}

// 【模板】
static void glfw_error_callback(int error, const char* description)
{
	fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

int main(int, char**)
{
	glfwSetErrorCallback(glfw_error_callback);
	if (!glfwInit())
		return 1;

	// 【改】OpenGL 4.1 → 4.6 core（layout(binding)、glTexStorage2D 需要 4.2 以上；template 的 GLAD 已是 4.6）
	const char* glsl_version = "#version 460";
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
	glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

	float main_scale = ImGui_ImplGlfw_GetContentScaleForMonitor(glfwGetPrimaryMonitor());
	GLFWwindow* window = glfwCreateWindow((int)(1280 * main_scale), (int)(800 * main_scale), "GPA Final - Indoor", nullptr, nullptr);
	if (window == nullptr)
		return 1;
	glfwMakeContextCurrent(window);
	if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
	{
		fprintf(stderr, "Failed to initialize GLAD\n");
		return -1;
	}
	glfwSwapInterval(1); // Enable vsync

	// 【新增】滑鼠 callback 要在 ImGui_ImplGlfw_InitForOpenGL 之前註冊，ImGui 才會把事件轉傳過來
	glfwSetMouseButtonCallback(window, mouse_button_callback);
	glfwSetCursorPosCallback(window, cursor_pos_callback);

	// 【模板】Dear ImGui；【改】拿掉 NavEnableKeyboard，否則點過 ImGui 後 W/A/S/D 會被佔住
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGui::StyleColorsDark();
	ImGuiStyle& style = ImGui::GetStyle();
	style.ScaleAllSizes(main_scale);
	style.FontScaleDpi = main_scale;
	ImGui_ImplGlfw_InitForOpenGL(window, true);
	ImGui_ImplOpenGL3_Init(glsl_version);

	// 【新增】載入 shader 與場景（FBO 在 loop 第一幀依視窗大小建立）
	rendererInit();
	debugcap::applyOptions(eye, center);   // 開發用（環境變數 GPA_OPTS）

	double last = glfwGetTime();
	int fbW = 0, fbH = 0;   // 目前 FBO 的大小
	while (!glfwWindowShouldClose(window))
	{
		glfwPollEvents();
		if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0)
		{
			ImGui_ImplGlfw_Sleep(10);
			last = glfwGetTime();
			continue;
		}

		double now = glfwGetTime();
		processInput(window, (float)(now - last));
		last = now;

		// 【新增】第一幀、或視窗大小改變時，重建所有螢幕大小的 FBO（resize）
		int w, h;
		glfwGetFramebufferSize(window, &w, &h);
		if (w > 0 && h > 0 && (w != fbW || h != fbH))
		{
			rendererResize(w, h);
			fbW = w; fbH = h;
		}

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplGlfw_NewFrame();
		ImGui::NewFrame();
		on_gui();

		// 【新增】相機矩陣 → 整個 deferred 流程
		glm::mat4 V = glm::lookAt(eye, center, up);
		glm::mat4 P = glm::perspective(glm::radians(60.0f), (float)w / std::max(h, 1), 0.1f, 100.0f);
		glViewport(0, 0, w, h);
		renderFrame(V, P, eye);
		debugcap::afterRender(window, w, h);   // 開發用截圖（不含 ImGui）

		ImGui::Render();
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		glfwSwapBuffers(window);
	}

	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplGlfw_Shutdown();
	ImGui::DestroyContext();
	glfwDestroyWindow(window);
	glfwTerminate();
	return 0;
}
