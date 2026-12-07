#version 460 core
// C：GPU culling，一個 thread 處理一個 instance（規格的順序）：
//   1. 距離剔除：view 深度 - 半徑 > 400 → 不畫（400 以外霧是全黑）
//   2. 視錐剔除：bounding sphere 對 6 個平面
//   3. Hi-Z 遮擋剔除（只對草、bush01、bush05）
// 可見的 instance：先在 workgroup 裡用 shared memory 計數，每種只做一次全域 atomicAdd 拿到寫入位置
// （57 萬個 thread 都對同 5 個計數器做 atomic 會互相等），再把「instance 編號」寫進可見清單，
// 並把數量累加到 draw command 的 instanceCount
layout(local_size_x = 256) in;

struct Instance {
    vec4 posType;
    vec4 quat;
};
struct DrawCommand {
    uint count;
    uint instanceCount;
    uint firstIndex;
    int baseVertex;
    uint baseInstance;
};

layout(std430, binding = 0) readonly buffer Instances { Instance instances[]; };
layout(std430, binding = 1) buffer Commands { DrawCommand commands[]; };
layout(std430, binding = 2) writeonly buffer Visible { uint visible[]; };
layout(binding = 14) uniform sampler2D uHiZ;

uniform uint uInstanceCount;
uniform uint uTypeMask;
uniform vec4 uPlanes[6];     // world space，法線朝內、已正規化
uniform vec4 uSpheres[5];    // local 中心 xyz + 半徑
uniform uint uTypeBase[5];   // 每種在可見清單的起點

uniform bool uDistanceCull;
uniform vec3 uEye;
uniform vec3 uViewDir;
uniform float uMaxDepth;

uniform bool uHiZOn;
uniform bool uMarkOccluded;   // 除錯：被 Hi-Z 剔除的不丟掉，標記後照畫（畫成紅色），看得到紅色就是剔錯了
uniform uint uHiZTypeMask;
uniform mat4 uView;
uniform mat4 uProj;
uniform float uNear;
uniform vec2 uHiZSize;
uniform int uHiZLevels;

shared uint sCount[5];
shared uint sBase[5];

vec3 rotateByQuat(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

// 球完全被 occluder 擋住 → true
bool occluded(vec3 centerWorld, float radius) {
    vec3 c = (uView * vec4(centerWorld, 1.0)).xyz;   // view space，看向 -z
    if (-c.z - radius < uNear)
        return false;   // 球碰到 near plane：投影不可靠，保守當作看得到

    // 球的 view-space AABB 8 個角投影到螢幕，取矩形範圍
    vec2 lo = vec2(1e30), hi = vec2(-1e30);
    for (int i = 0; i < 8; i++) {
        vec3 corner = c + radius * vec3((i & 1) != 0 ? 1.0 : -1.0, (i & 2) != 0 ? 1.0 : -1.0, (i & 4) != 0 ? 1.0 : -1.0);
        vec4 clip = uProj * vec4(corner, 1.0);
        vec2 ndc = clip.xy / clip.w;
        lo = min(lo, ndc);
        hi = max(hi, ndc);
    }
    // 球離相機最近的點（z = c.z + r）的深度
    vec4 nearClip = uProj * vec4(0.0, 0.0, c.z + radius, 1.0);
    float nearestDepth = nearClip.z / nearClip.w * 0.5 + 0.5;

    // 選一層 mipmap，讓矩形在那一層最多蓋 2x2 個 texel
    vec2 pLo = clamp(lo * 0.5 + 0.5, 0.0, 1.0) * uHiZSize;
    vec2 pHi = clamp(hi * 0.5 + 0.5, 0.0, 1.0) * uHiZSize;
    vec2 extent = pHi - pLo;
    int level = clamp(int(ceil(log2(max(max(extent.x, extent.y), 1.0)))), 0, uHiZLevels - 1);
    ivec2 levelSize = textureSize(uHiZ, level);
    ivec2 t0 = clamp(ivec2(pLo) >> level, ivec2(0), levelSize - 1);
    ivec2 t1 = clamp(ivec2(pHi) >> level, ivec2(0), levelSize - 1);

    // 這幾個 texel 裡最遠的 occluder 深度；球最近的點還更遠 → 整顆球都在 occluder 後面
    float farthest = 0.0;
    for (int y = t0.y; y <= t1.y; y++)
        for (int x = t0.x; x <= t1.x; x++)
            farthest = max(farthest, texelFetch(uHiZ, ivec2(x, y), level).r);
    return nearestDepth > farthest;
}

void main() {
    uint id = gl_GlobalInvocationID.x;
    uint lid = gl_LocalInvocationIndex;
    if (lid < 5u)
        sCount[lid] = 0u;
    barrier();

    bool isVisible = false;
    bool marked = false;
    uint type = 0u;
    uint slot = 0u;
    if (id < uInstanceCount) {
        Instance inst = instances[id];
        type = uint(inst.posType.w + 0.5);
        if (((uTypeMask >> type) & 1u) != 0u) {
            vec4 s = uSpheres[type];
            vec3 center = inst.posType.xyz + rotateByQuat(inst.quat, s.xyz);
            float radius = s.w;
            isVisible = true;
            if (uDistanceCull && dot(center - uEye, uViewDir) - radius > uMaxDepth)
                isVisible = false;
            for (int i = 0; i < 6 && isVisible; i++)
                if (dot(uPlanes[i].xyz, center) + uPlanes[i].w < -radius)
                    isVisible = false;
            if (isVisible && uHiZOn && ((uHiZTypeMask >> type) & 1u) != 0u && occluded(center, radius)) {
                if (uMarkOccluded)
                    marked = true;
                else
                    isVisible = false;
            }
        }
        if (isVisible)
            slot = atomicAdd(sCount[type], 1u);
    }
    barrier();
    if (lid < 5u && sCount[lid] > 0u)
        sBase[lid] = atomicAdd(commands[lid].instanceCount, sCount[lid]);
    barrier();
    if (isVisible)
        visible[uTypeBase[type] + sBase[type] + slot] = marked ? (id | 0x80000000u) : id;
}
