#version 460 core
// C：植物與建築的 instanced VS（G-buffer、shadow map、Hi-Z occluder 共用）
// instance 資料不放 vertex attribute：gl_BaseInstance + gl_InstanceID 是「可見清單」的位置，
// 查到 instance 編號後，再到全部 instance 的 SSBO 讀位置與旋轉（四元數）
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;

struct Instance {
    vec4 posType;   // xyz 位置、w 種類（= Texture2DArray 的 layer）
    vec4 quat;      // 旋轉四元數 (x, y, z, w)
};
layout(std430, binding = 0) readonly buffer Instances { Instance instances[]; };
layout(std430, binding = 2) readonly buffer Visible { uint visible[]; };

uniform mat4 uVP;

// 同一個 VS 會和不同的 FS link（G-buffer / 只寫深度）：invariant 保證兩個 program 算出完全相同的深度，
// Hi-Z 的 occluder 深度才會和畫面上的一致
invariant gl_Position;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
flat out float vLayer;
flat out float vMarked;   // 除錯：被 Hi-Z 剔除、但為了檢查而照畫的 instance（最高位元 = 1）

// 單位四元數旋轉向量：v' = v + 2 q.xyz x (q.xyz x v + q.w v)
vec3 rotateByQuat(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

void main() {
    uint entry = visible[gl_BaseInstance + gl_InstanceID];
    Instance inst = instances[entry & 0x7FFFFFFFu];
    vMarked = (entry >> 31) != 0u ? 1.0 : 0.0;
    vec3 wp = inst.posType.xyz + rotateByQuat(inst.quat, aPos);
    vWorldPos = wp;
    vNormal = rotateByQuat(inst.quat, aNormal);
    vUV = aUV;
    vLayer = inst.posType.w;
    gl_Position = uVP * vec4(wp, 1.0);
}
