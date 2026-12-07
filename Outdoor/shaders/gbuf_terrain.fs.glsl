#version 460 core
// B：地形寫進 G-buffer。法線從框架的法線貼圖逐 pixel 讀（比 template 逐頂點讀平滑）
in vec3 vWorldPos;
in vec2 vUV;

// location 和 template 一樣（4、6），不讓 linker 自動配到框架會設值的 location 2（見 VS 的說明）
layout(location = 4, binding = 0) uniform sampler2D albedoTexture;   // 框架：unit 0
layout(location = 6, binding = 2) uniform sampler2D normalMap;       // 框架：unit 2

layout(location = 0) out vec4 gPosition;
layout(location = 1) out vec4 gNormal;
layout(location = 2) out vec4 gAmbient;
layout(location = 3) out vec4 gDiffuse;
layout(location = 4) out vec4 gSpecular;

void main() {
    vec3 albedo = texture(albedoTexture, vUV).rgb;
    vec3 N = normalize(texture(normalMap, vUV).rgb * 2.0 - 1.0);
    gPosition = vec4(vWorldPos, 1.0);
    gNormal = vec4(N, 0.0);
    gAmbient = vec4(albedo, 1.0);            // 規格：ambient = diffuse = 貼圖
    gDiffuse = vec4(albedo, 1.0);
    gSpecular = vec4(0.0, 0.0, 0.0, 1.0);    // 規格：地形 Ks = 0、shininess = 1
}
