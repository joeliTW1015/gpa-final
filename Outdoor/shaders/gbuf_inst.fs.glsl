#version 460 core
// C：植物與建築寫進 G-buffer；5 種的貼圖在同一張 Texture2DArray（layer = 種類）
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
flat in float vLayer;
flat in float vMarked;

layout(binding = 5) uniform sampler2DArray uAlbedoArray;

layout(location = 0) out vec4 gPosition;
layout(location = 1) out vec4 gNormal;
layout(location = 2) out vec4 gAmbient;
layout(location = 3) out vec4 gDiffuse;
layout(location = 4) out vec4 gSpecular;

void main() {
    vec4 albedo = texture(uAlbedoArray, vec3(vUV, vLayer));
    if (albedo.a < 0.5)
        discard;   // 葉子的透明部分
    if (vMarked > 0.5)   // 除錯：被 Hi-Z 判定擋住的 instance（草紅、bush01 洋紅、bush05 黃）
        albedo.rgb = vLayer < 0.5 ? vec3(1.0, 0.0, 0.0) : (vLayer < 1.5 ? vec3(1.0, 0.0, 1.0) : vec3(1.0, 1.0, 0.0));
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing)
        N = -N;    // 草和葉子是雙面的面片：看到背面時法線要翻過來
    gPosition = vec4(vWorldPos, 1.0);
    gNormal = vec4(N, 0.0);
    gAmbient = vec4(albedo.rgb, 1.0);        // 規格：ambient = diffuse = 貼圖
    gDiffuse = vec4(albedo.rgb, 1.0);
    gSpecular = vec4(0.0, 0.0, 0.0, 1.0);    // 規格：植物、建築 Ks = 0、shininess = 1
}
