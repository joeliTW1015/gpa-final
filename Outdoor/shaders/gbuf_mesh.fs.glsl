#version 460 core
// B：魔法石、飛機寫進 G-buffer；魔法石有 normal mapping（規格：StylMagicRocks_NormalOpenGL.png，可開關）
in vec3 vWorldPos;
in vec3 vNormal;
in vec4 vTangent;
in vec2 vUV;

layout(binding = 6) uniform sampler2D uAlbedo;
layout(binding = 7) uniform sampler2D uNormalMap;
uniform bool uUseNormalMap;
uniform vec3 uKs;      // 規格：飛機、魔法石 Ks = (1, 1, 1)
uniform float uNs;     // 規格：shininess 32

layout(location = 0) out vec4 gPosition;
layout(location = 1) out vec4 gNormal;
layout(location = 2) out vec4 gAmbient;
layout(location = 3) out vec4 gDiffuse;
layout(location = 4) out vec4 gSpecular;

void main() {
    vec3 albedo = texture(uAlbedo, vUV).rgb;
    vec3 N = normalize(vNormal);
    if (uUseNormalMap) {
        // 貼圖存 tangent space 的法線（[0,1] → [-1,1]），TBN 轉到 world：
        // T 先對 N 做 Gram-Schmidt 讓它垂直，B = N x T（乘上手性）
        vec3 T = normalize(vTangent.xyz - dot(vTangent.xyz, N) * N);
        vec3 B = cross(N, T) * vTangent.w;
        vec3 n = texture(uNormalMap, vUV).rgb * 2.0 - 1.0;
        N = normalize(mat3(T, B, N) * n);
    }
    gPosition = vec4(vWorldPos, 1.0);
    gNormal = vec4(N, 0.0);
    gAmbient = vec4(albedo, 1.0);   // 規格：ambient = diffuse = 貼圖
    gDiffuse = vec4(albedo, 1.0);
    gSpecular = vec4(uKs, uNs);
}
