#version 460 core
// 只寫深度（CSM 的 shadow map、Hi-Z 的 occluder），不需要顏色
// 規格：shadow pass 的灌木不做 alpha discard，所以這裡什麼都不用讀
void main() {}
