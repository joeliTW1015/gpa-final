// =====================================================================
// 場景資料：用 Assimp 讀 OBJ / MTL，轉成 OpenGL 的 VAO 與貼圖
//   - 房間 Grey_White_Room.obj（model matrix = 單位矩陣）
//   - trice.obj（規格：位置 (2.05, 0.628725, -1.9)、scale 0.001，帶 normal map）
//   - 另外自己產生的幾何：Bloom 點光源的發光球、面光源的矩形
// =====================================================================
#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <vector>

// 一個材質 = MTL 裡一個 newmtl（Blinn-Phong 需要的四個參數 + 貼圖）
struct Material
{
	glm::vec3 Ka{ 1.0f }, Kd{ 0.8f }, Ks{ 0.0f };   // ambient / diffuse / specular 係數
	float Ns = 1.0f;                                // shininess（Blinn-Phong 的指數 n）
	GLuint diffuseTex = 0;                          // map_Kd；0 表示沒有 → 改用 Kd
	GLuint normalTex = 0;                           // map_Bump（只有 trice 有 tricnorm.jpg）
	bool isFloor = false;                           // 木地板（Wood_Floor）：SSR 只在這種材質上做
};

// 一個 mesh = 一組 VAO + 它用的材質 + 它的 model matrix
// 頂點格式（交錯排在同一個 VBO）：位置 3 + 法線 3 + uv 2 + tangent 3 = 11 個 float
struct Mesh
{
	GLuint vao = 0;
	GLsizei indexCount = 0;
	unsigned material = 0;
	glm::mat4 model{ 1.0f };
};

// 只有位置與法線的簡單幾何（發光球、面光源矩形），用 glDrawElements 畫
struct SimpleMesh
{
	GLuint vao = 0;
	GLsizei indexCount = 0;
};

extern std::vector<Material> materials;
extern std::vector<Mesh> meshes;

// 讀一個 OBJ，把它的材質與 mesh 加到上面兩個 vector；model 是這個物件的 model matrix
void loadModel(const std::string& path, const glm::mat4& model);
// 半徑 radius、以原點為中心的 UV 球
SimpleMesh createSphere(float radius, int stacks, int slices);
// xy 平面上 [-0.5, 0.5]^2 的單位正方形，法線 +z（面光源的發光面朝 +z）
SimpleMesh createQuad3D();
