#version 460 core
// B（方向光 Blinn-Phong、CSM、霧）＋ C（螢火蟲點光源）：tiled deferred shading
// 每個 16x16 的 tile 一個 workgroup：
//   1. 每個 thread 讀自己 pixel 的 G-buffer，求出 tile 的 view 深度範圍
//   2. 256 個 thread 分攤測試所有可見螢火蟲：光源球和 tile 的小視錐（4 個側面 + 深度範圍）相交，
//      才放進 tile 的清單（1000 隻螢火蟲時，每個 pixel 只需要算附近的幾隻）
//   3. 每個 pixel：ambient + 陰影 × (diffuse + specular) + 清單裡的點光源，最後乘上霧
layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 8) uniform sampler2D gPosition;
layout(binding = 9) uniform sampler2D gNormal;
layout(binding = 10) uniform sampler2D gAmbient;
layout(binding = 11) uniform sampler2D gDiffuse;
layout(binding = 12) uniform sampler2D gSpecular;
layout(binding = 13) uniform sampler2DArrayShadow uShadowMap;
layout(rgba16f, binding = 0) writeonly uniform image2D uOutput;   // 框架的 HDR 輸出

struct PointLight {
    vec4 positionRadius;   // xyz 位置、w 光源範圍
    vec4 colorIntensity;   // rgb 顏色、w 強度
};
layout(std430, binding = 3) readonly buffer Lights { PointLight lights[]; };

uniform int uLightCount;
uniform ivec4 uViewport;   // 這個 view 在視窗裡的範圍
uniform vec3 uEye;
uniform mat4 uView;
uniform mat4 uProj;
uniform vec3 uLightDir;    // 規格 L = (0.4, 0.5, 0.8)，正規化

uniform bool uShadowOn;
uniform bool uShowCascades;
uniform mat4 uPlayerView;
uniform mat4 uPlayerViewProj;   // cascade 視覺化只畫在 player 視錐裡（god view 才看得出 3 段）
uniform mat4 uShadowVP[3];
uniform float uCascadeFar[3];
uniform float uShadowTexel[3];   // 一個 shadow texel 在 world 的寬度
uniform float uShadowRange[3];   // 正交投影的深度範圍

const vec3 Ia = vec3(0.2);   // 規格
const vec3 Id = vec3(0.64);
const vec3 Is = vec3(0.16);
const vec3 CASCADE_COLOR[3] = vec3[](vec3(1.0, 0.0, 0.0), vec3(0.0, 1.0, 0.0), vec3(0.0, 0.0, 1.0));
const int MAX_TILE_LIGHTS = 256;

shared uint sMinDepth;
shared uint sMaxDepth;
shared uint sLightCount;
shared uint sLights[MAX_TILE_LIGHTS];

// 依 player 的 view 深度選 cascade（god view 的 pixel 也用 player 的深度，和 shadow map 的切法一致）
int cascadeOf(vec3 P) {
    float d = -(uPlayerView * vec4(P, 1.0)).z;
    for (int i = 0; i < 3; i++)
        if (d <= uCascadeFar[i])
            return i;
    return -1;
}

// 回傳 0（全在影子裡）~ 1（照得到）；這一層 shadow map 沒涵蓋這個點時回傳 -1
float shadowAt(int c, vec3 P, vec3 N, float NdotL) {
    // normal offset：沿法線推出約 1.5 個 texel，斜面才不會自己擋到自己（shadow acne）
    vec3 p = P + N * uShadowTexel[c] * 1.5;
    vec4 lp = uShadowVP[c] * vec4(p, 1.0);
    vec3 sc = lp.xyz / lp.w * 0.5 + 0.5;
    if (any(lessThan(sc, vec3(0.0))) || any(greaterThan(sc, vec3(1.0))))
        return -1.0;
    // 深度 bias：一個 texel 的寬度（越斜越大），換算成 [0, 1] 的深度
    float bias = uShadowTexel[c] * (1.0 + 2.0 * (1.0 - NdotL)) / uShadowRange[c];
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    float lit = 0.0;
    for (int y = -1; y <= 1; y++)   // 3x3 PCF（每次取樣本身又是硬體 2x2 PCF）
        for (int x = -1; x <= 1; x++)
            lit += texture(uShadowMap, vec4(sc.xy + vec2(x, y) * texel, float(c), sc.z - bias));
    return lit / 9.0;
}

void main() {
    uint lid = gl_LocalInvocationIndex;
    if (lid == 0u) {
        sMinDepth = 0x7F7FFFFFu;   // FLT_MAX 的 bit pattern
        sMaxDepth = 0u;
        sLightCount = 0u;
    }
    barrier();

    ivec2 local = ivec2(gl_GlobalInvocationID.xy);
    bool inside = local.x < uViewport.z && local.y < uViewport.w;
    ivec2 pix = uViewport.xy + local;
    vec4 P = inside ? texelFetch(gPosition, pix, 0) : vec4(0.0);
    bool hasGeometry = P.w > 0.0;
    if (hasGeometry) {
        // 正的 float，bit pattern 的大小順序和數值一樣，可以直接用整數 atomicMin / atomicMax
        float depth = -(uView * vec4(P.xyz, 1.0)).z;
        atomicMin(sMinDepth, floatBitsToUint(depth));
        atomicMax(sMaxDepth, floatBitsToUint(depth));
    }
    barrier();

    // ---- 篩出照得到這個 tile 的螢火蟲 ----
    if (sMaxDepth != 0u && uLightCount > 0) {
        float minDepth = uintBitsToFloat(sMinDepth);
        float maxDepth = uintBitsToFloat(sMaxDepth);
        // tile 的 4 個角在 NDC → view space 的射線方向（對稱透視投影：x / P00、y / P11）
        vec2 ndc0 = vec2(gl_WorkGroupID.xy * gl_WorkGroupSize.xy) / vec2(uViewport.zw) * 2.0 - 1.0;
        vec2 ndc1 = vec2((gl_WorkGroupID.xy + 1u) * gl_WorkGroupSize.xy) / vec2(uViewport.zw) * 2.0 - 1.0;
        vec3 c00 = vec3(ndc0.x / uProj[0][0], ndc0.y / uProj[1][1], -1.0);
        vec3 c10 = vec3(ndc1.x / uProj[0][0], ndc0.y / uProj[1][1], -1.0);
        vec3 c01 = vec3(ndc0.x / uProj[0][0], ndc1.y / uProj[1][1], -1.0);
        vec3 c11 = vec3(ndc1.x / uProj[0][0], ndc1.y / uProj[1][1], -1.0);
        // 4 個過原點的側面，法線朝 tile 內
        vec3 nLeft = normalize(cross(c00, c01));
        vec3 nRight = normalize(cross(c11, c10));
        vec3 nBottom = normalize(cross(c10, c00));
        vec3 nTop = normalize(cross(c01, c11));
        for (int i = int(lid); i < uLightCount; i += 256) {
            vec4 pr = lights[i].positionRadius;
            vec3 c = (uView * vec4(pr.xyz, 1.0)).xyz;
            float r = pr.w;
            float d = -c.z;
            if (d + r < minDepth || d - r > maxDepth)
                continue;
            if (dot(nLeft, c) < -r || dot(nRight, c) < -r || dot(nBottom, c) < -r || dot(nTop, c) < -r)
                continue;
            uint index = atomicAdd(sLightCount, 1u);
            if (index < uint(MAX_TILE_LIGHTS))
                sLights[index] = uint(i);
        }
    }
    barrier();
    if (!inside)
        return;

    vec3 color = vec3(0.0);   // 背景：黑（和框架清除的顏色、霧的顏色一樣）
    if (hasGeometry) {
        vec3 N = normalize(texelFetch(gNormal, pix, 0).xyz);
        vec3 ambient = texelFetch(gAmbient, pix, 0).rgb;
        vec3 kd = texelFetch(gDiffuse, pix, 0).rgb;
        vec4 spec = texelFetch(gSpecular, pix, 0);
        vec3 ks = spec.rgb;
        float shininess = max(spec.a, 1.0);
        vec3 V = normalize(uEye - P.xyz);

        // 方向光 Blinn-Phong：H = L 與 V 的中間方向
        float NdotL = max(dot(N, uLightDir), 0.0);
        float specular = 0.0;
        if (NdotL > 0.0)
            specular = pow(max(dot(N, normalize(uLightDir + V)), 0.0), shininess);

        int cascade = (uShadowOn || uShowCascades) ? cascadeOf(P.xyz) : -1;
        float shadow = 1.0;
        if (uShadowOn && cascade >= 0 && NdotL > 0.0) {
            float s = shadowAt(cascade, P.xyz, N, NdotL);
            if (s >= 0.0)
                shadow = s;
        }
        color = Ia * ambient + shadow * (Id * kd * NdotL + Is * ks * specular);

        // 螢火蟲：範圍 R 內才有光；強度 × (1 - (d/R)²)² / (1 + d²)：近處像平方反比，到 R 剛好平滑地變成 0
        uint n = min(sLightCount, uint(MAX_TILE_LIGHTS));
        for (uint k = 0u; k < n; k++) {
            PointLight L = lights[sLights[k]];
            vec3 toLight = L.positionRadius.xyz - P.xyz;
            float dist = length(toLight);
            float R = L.positionRadius.w;
            if (dist >= R)
                continue;
            vec3 Ld = toLight / dist;
            float x = dist / R;
            float window = (1.0 - x * x) * (1.0 - x * x);
            float att = L.colorIntensity.w * window / (1.0 + dist * dist);
            float nl = max(dot(N, Ld), 0.0);
            float sp = nl > 0.0 ? pow(max(dot(N, normalize(Ld + V)), 0.0), shininess) : 0.0;
            color += L.colorIntensity.rgb * att * (kd * nl + ks * sp);
        }

        if (uShowCascades && cascade >= 0) {
            vec4 clip = uPlayerViewProj * vec4(P.xyz, 1.0);
            if (clip.w > 0.0 && all(lessThanEqual(abs(clip.xyz), vec3(clip.w))))
                color = mix(color, CASCADE_COLOR[cascade], 0.35);   // 規格：cascade 視覺化時混入該層的顏色
        }

        // 霧（template 的 withFog）：距離 350 開始變暗，400 以外全黑
        float fog = clamp((400.0 - length(P.xyz - uEye)) / 50.0, 0.0, 1.0);
        color *= fog * fog;
    }
    imageStore(uOutput, pix, vec4(color, 1.0));
}
