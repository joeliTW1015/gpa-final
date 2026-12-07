#version 460 core
// C：建 Hi-Z（depth mipmap，每個 texel 存這塊範圍內「最遠」的深度）
//   uMode 0：第 0 層 = 從 occluder 的 depth texture 複製
//   uMode 1：第 L 層 = 第 L-1 層的 2x2 取最大值；上一層的邊長是奇數時，
//            最後一行 / 列要多包含第 3 個 texel，否則那一排的深度會被漏掉（剔除就不保守了）
layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 14) uniform sampler2D uDepth;
layout(r32f, binding = 0) readonly uniform image2D uSrc;
layout(r32f, binding = 1) writeonly uniform image2D uDst;
uniform int uMode;

float src(ivec2 p, ivec2 size) {
    return imageLoad(uSrc, min(p, size - 1)).r;
}

void main() {
    ivec2 p = ivec2(gl_GlobalInvocationID.xy);
    ivec2 dstSize = imageSize(uDst);
    if (any(greaterThanEqual(p, dstSize)))
        return;
    if (uMode == 0) {
        imageStore(uDst, p, vec4(texelFetch(uDepth, p, 0).r));
        return;
    }
    ivec2 srcSize = imageSize(uSrc);
    ivec2 s = p * 2;
    float d = max(max(src(s, srcSize), src(s + ivec2(1, 0), srcSize)),
                  max(src(s + ivec2(0, 1), srcSize), src(s + ivec2(1, 1), srcSize)));
    bool extraX = (srcSize.x & 1) != 0 && p.x == dstSize.x - 1;
    bool extraY = (srcSize.y & 1) != 0 && p.y == dstSize.y - 1;
    if (extraX)
        d = max(d, max(src(s + ivec2(2, 0), srcSize), src(s + ivec2(2, 1), srcSize)));
    if (extraY)
        d = max(d, max(src(s + ivec2(0, 2), srcSize), src(s + ivec2(1, 2), srcSize)));
    if (extraX && extraY)
        d = max(d, src(s + ivec2(2, 2), srcSize));
    imageStore(uDst, p, vec4(d));
}
