#include "Scene.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#define STB_IMAGE_IMPLEMENTATION          // 只能在一個 .cpp 定義一次
#include "stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

std::vector<Material> materials;
std::vector<Mesh> meshes;

// 讀圖檔 → texture（含 mipmap）；失敗回傳 0
static GLuint loadTexture(const std::string& path)
{
	int w, h, n;
	stbi_set_flip_vertically_on_load(true);   // 圖檔第一列在上，OpenGL 的 v = 0 在下
	unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);   // 一律轉成 RGBA，alpha 給葉子的 discard 用
	if (!data) { fprintf(stderr, "stbi_load failed: %s\n", path.c_str()); return 0; }
	GLuint tex;
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
	glGenerateMipmap(GL_TEXTURE_2D);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	stbi_image_free(data);
	return tex;
}

// MTL 的貼圖路徑相對於 .obj 所在資料夾；反斜線換成正斜線，Windows 與 Linux 都讀得到
static GLuint loadMaterialTexture(aiMaterial* mat, aiTextureType type, const std::string& dir)
{
	aiString p;
	if (mat->GetTexture(type, 0, &p) != AI_SUCCESS) return 0;
	std::string file = p.C_Str();
	std::replace(file.begin(), file.end(), '\\', '/');
	return loadTexture(dir + file);
}

void loadModel(const std::string& path, const glm::mat4& model)
{
	Assimp::Importer importer;
	const aiScene* scene = importer.ReadFile(path,
		aiProcess_Triangulate                 // 多邊形全部切成三角形
		| aiProcess_GenSmoothNormals          // 檔案沒有 normal 時自動產生
		| aiProcess_CalcTangentSpace          // 依 uv 算出 tangent，normal mapping 要用它組 TBN
		| aiProcess_JoinIdenticalVertices);   // 合併重複頂點，配合 EBO 使用
	if (!scene || !scene->mRootNode || (scene->mFlags & AI_SCENE_FLAGS_INCOMPLETE))
	{
		fprintf(stderr, "Assimp: %s\n", importer.GetErrorString());
		return;
	}
	std::string dir = path.substr(0, path.find_last_of('/') + 1);

	// ---- 材質：Ka / Kd / Ks / Ns 與貼圖，加在 materials 尾端 ----
	unsigned base = (unsigned)materials.size();   // 這個檔案的材質編號要加上 base 才是全域編號
	for (unsigned i = 0; i < scene->mNumMaterials; i++)
	{
		aiMaterial* am = scene->mMaterials[i];
		Material m;
		aiColor3D c;
		if (am->Get(AI_MATKEY_COLOR_AMBIENT, c) == AI_SUCCESS) m.Ka = glm::vec3(c.r, c.g, c.b);
		if (am->Get(AI_MATKEY_COLOR_DIFFUSE, c) == AI_SUCCESS) m.Kd = glm::vec3(c.r, c.g, c.b);
		if (am->Get(AI_MATKEY_COLOR_SPECULAR, c) == AI_SUCCESS) m.Ks = glm::vec3(c.r, c.g, c.b);
		am->Get(AI_MATKEY_SHININESS, m.Ns);
		m.diffuseTex = loadMaterialTexture(am, aiTextureType_DIFFUSE, dir);      // map_Kd
		m.normalTex = loadMaterialTexture(am, aiTextureType_NORMALS, dir);       // norm
		if (!m.normalTex) m.normalTex = loadMaterialTexture(am, aiTextureType_HEIGHT, dir);   // Assimp 把 OBJ 的 map_Bump 歸類成 HEIGHT
		aiString name;
		am->Get(AI_MATKEY_NAME, name);
		m.isFloor = std::string(name.C_Str()) == "Wood_Floor";
		materials.push_back(m);
	}

	// ---- mesh：每個頂點 11 個 float，交錯排在同一個 VBO ----
	for (unsigned k = 0; k < scene->mNumMeshes; k++)
	{
		const aiMesh* am = scene->mMeshes[k];
		std::vector<float> v;
		v.reserve(am->mNumVertices * 11);
		for (unsigned i = 0; i < am->mNumVertices; i++)
		{
			v.push_back(am->mVertices[i].x); v.push_back(am->mVertices[i].y); v.push_back(am->mVertices[i].z);
			v.push_back(am->mNormals[i].x);  v.push_back(am->mNormals[i].y);  v.push_back(am->mNormals[i].z);
			if (am->HasTextureCoords(0)) { v.push_back(am->mTextureCoords[0][i].x); v.push_back(am->mTextureCoords[0][i].y); }
			else { v.push_back(0.0f); v.push_back(0.0f); }
			if (am->HasTangentsAndBitangents()) { v.push_back(am->mTangents[i].x); v.push_back(am->mTangents[i].y); v.push_back(am->mTangents[i].z); }
			else { v.push_back(1.0f); v.push_back(0.0f); v.push_back(0.0f); }
		}
		std::vector<unsigned> idx;
		idx.reserve(am->mNumFaces * 3);
		for (unsigned f = 0; f < am->mNumFaces; f++)
			for (unsigned j = 0; j < am->mFaces[f].mNumIndices; j++)
				idx.push_back(am->mFaces[f].mIndices[j]);

		Mesh mesh;
		mesh.indexCount = (GLsizei)idx.size();
		mesh.material = base + am->mMaterialIndex;
		mesh.model = model;
		GLuint vbo, ebo;
		glGenVertexArrays(1, &mesh.vao);
		glBindVertexArray(mesh.vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STATIC_DRAW);
		glGenBuffers(1, &ebo);
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(unsigned), idx.data(), GL_STATIC_DRAW);
		GLsizei stride = 11 * sizeof(float);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);                     // location 0：位置
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));   // location 1：法線
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));   // location 2：uv
		glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, stride, (void*)(8 * sizeof(float)));   // location 3：tangent
		for (int a = 0; a < 4; a++) glEnableVertexAttribArray(a);
		glBindVertexArray(0);
		meshes.push_back(mesh);
	}
	printf("%s: %u meshes, %u materials\n", path.c_str(), scene->mNumMeshes, scene->mNumMaterials);
}

// 把「位置 + 法線」陣列與 index 陣列包成 VAO（location 0 位置、1 法線）
static SimpleMesh uploadSimple(const std::vector<float>& v, const std::vector<unsigned>& idx)
{
	SimpleMesh m;
	m.indexCount = (GLsizei)idx.size();
	GLuint vbo, ebo;
	glGenVertexArrays(1, &m.vao);
	glBindVertexArray(m.vao);
	glGenBuffers(1, &vbo);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STATIC_DRAW);
	glGenBuffers(1, &ebo);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(unsigned), idx.data(), GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glBindVertexArray(0);
	return m;
}

// 規格說用 assets 的 Sphere.obj，但 template 沒有附，所以用經緯線自己產生球
SimpleMesh createSphere(float radius, int stacks, int slices)
{
	const float PI = 3.14159265f;
	std::vector<float> v;
	std::vector<unsigned> idx;
	for (int i = 0; i <= stacks; i++)
	{
		float phi = PI * i / stacks;                 // 從北極 (0) 到南極 (π)
		for (int j = 0; j <= slices; j++)
		{
			float theta = 2.0f * PI * j / slices;    // 繞 y 軸一圈
			glm::vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
			glm::vec3 p = n * radius;
			v.insert(v.end(), { p.x, p.y, p.z, n.x, n.y, n.z });
		}
	}
	for (int i = 0; i < stacks; i++)
		for (int j = 0; j < slices; j++)
		{
			unsigned a = i * (slices + 1) + j, b = a + slices + 1;   // a 在上一圈、b 在下一圈
			idx.insert(idx.end(), { a, b, a + 1, a + 1, b, b + 1 });
		}
	return uploadSimple(v, idx);
}

SimpleMesh createQuad3D()
{
	std::vector<float> v = {
		-0.5f, -0.5f, 0.0f, 0, 0, 1,
		 0.5f, -0.5f, 0.0f, 0, 0, 1,
		 0.5f,  0.5f, 0.0f, 0, 0, 1,
		-0.5f,  0.5f, 0.0f, 0, 0, 1,
	};
	std::vector<unsigned> idx = { 0, 1, 2, 0, 2, 3 };
	return uploadSimple(v, idx);
}
