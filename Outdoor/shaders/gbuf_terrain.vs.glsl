#version 460 core
// B：地形的 geometry pass VS（從 template 的 terrainProcess 改）
// 依 world xz 查高度圖得到 y；輸出 world 位置與高度圖 uv
// 所有 uniform 都要指定 location，而且要和框架 SceneManager 的編號一樣：
// TerrainSceneObject::update() 會直接用 location 設 0（model）、9（uv 矩陣），還會設 location 2 = 7
// （template 的 pixelProcessId）。如果讓 linker 自動配 location，sampler 可能剛好被配到 2，
// 就會被框架改成讀 texture unit 7 → 高度圖讀錯、地形變成平的
layout(location = 0) in vec3 v_vertex;

layout(location = 0) uniform mat4 modelMat;
layout(location = 7) uniform mat4 viewMat;
layout(location = 8) uniform mat4 projMat;
layout(location = 9) uniform mat4 terrainVToUVMat;
layout(location = 5, binding = 3) uniform sampler2D elevationMap;   // 框架：高度圖在 texture unit 3

invariant gl_Position;   // G-buffer 與只寫深度的 program 算出相同深度（Hi-Z 的 occluder）

out vec3 vWorldPos;
out vec2 vUV;

void main() {
    vec4 worldV = modelMat * vec4(v_vertex, 1.0);
    vec4 uv = terrainVToUVMat * worldV;
    uv.y = uv.z;
    worldV.y = texture(elevationMap, uv.xy).r;
    vWorldPos = worldV.xyz;
    vUV = uv.xy;
    gl_Position = projMat * viewMat * worldV;
}
