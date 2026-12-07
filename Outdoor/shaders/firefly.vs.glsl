#version 460 core
// C：螢火蟲方塊（cube.obj），instancing：第 i 個 instance = 第 i 隻可見的螢火蟲
layout(location = 0) in vec3 aPos;

struct Cube {
    mat4 model;            // 框架算好的 model matrix（Framework::frame.lights[i].model）
    vec4 colorIntensity;
};
layout(std430, binding = 4) readonly buffer Cubes { Cube cubes[]; };

uniform mat4 uVP;
uniform vec3 uEye;

out vec3 vColor;

void main() {
    Cube c = cubes[gl_InstanceID];
    vec4 wp = c.model * vec4(aPos, 1.0);
    // 發光：顏色 × 強度（遠大於 1，bloom 擷取得到），一樣套霧
    float fog = clamp((400.0 - length(wp.xyz - uEye)) / 50.0, 0.0, 1.0);
    vColor = c.colorIntensity.rgb * c.colorIntensity.w * fog * fog;
    gl_Position = uVP * wp;
}
