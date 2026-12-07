#version 460 core
// Lighting pass：每個 pixel 從 G-buffer 讀出位置、法線、材質，算一次所有光源 → HDR
//   I = A * ambient * Ia                              （A 來自 SSAO）
//     + S * Blinn-Phong(主光源)                        （S：B 的方向光陰影 shadowFactor()）
//     + 衰減 * S_point * Blinn-Phong(Bloom 點光源)      （S_point：B 的點光源陰影 pointShadowFactor()）
//     + LTC 面光源
in vec2 vUV;
out vec4 fragColor;

layout(binding = 0) uniform sampler2D gPosition;
layout(binding = 1) uniform sampler2D gNormal;
layout(binding = 2) uniform sampler2D gAmbient;
layout(binding = 3) uniform sampler2D gDiffuse;
layout(binding = 4) uniform sampler2D gSpecular;
layout(binding = 5) uniform sampler2D uSSAO;
layout(binding = 6) uniform sampler2D uLTC1;   // LTC 反矩陣 M^-1 的 4 個參數
layout(binding = 7) uniform sampler2D uLTC2;   // x、y = Fresnel 用的兩項，w = 地平線裁切的 form factor

uniform vec3 uEye;
uniform vec3 uLightPos;        // 主光源（規格 (-2.845, 2.028, -1.293)）
uniform vec3 uPointLightPos;   // Bloom 點光源（規格 (1.87659, 0.4625, 0.103928)）
uniform bool uUseSSAO;
uniform bool uCel;             // NPR 的 cel shading
uniform bool uAreaOn;
uniform vec3 uAreaPoints[4];   // 面光源 4 個角（world space）
uniform vec3 uAreaColor;
uniform float uAreaIntensity;

// 規格的主光源強度
const vec3 Ia = vec3(0.1);
const vec3 Id = vec3(0.7);
const vec3 Is = vec3(0.2);
// 規格的點光源衰減：1 / (constant + linear * d + quadratic * d^2)
const float ATT_CONSTANT = 1.0, ATT_LINEAR = 0.7, ATT_QUADRATIC = 0.14;
// 點光源強度：規格沒寫，用白光
const vec3 POINT_ID = vec3(1.0);
const vec3 POINT_IS = vec3(0.5);

// ===================== B 的陰影：回傳 0（全在陰影裡）~ 1（完全照到）=====================
layout(binding = 8) uniform sampler2DShadow uShadowMap;    // 方向光 shadow map（compare mode：硬體 2x2 PCF）
layout(binding = 9) uniform samplerCube uPointShadowMap;   // 點光源 depth cubemap，存 到光源的距離 / far
uniform mat4 uLightSpace;     // 方向光的 ortho * lookAt
uniform vec3 uShadowDir;      // shadow map 的光線方向（指向光源）= normalize(eye - look-at)
uniform bool uDirShadowOn;
uniform bool uPointShadowOn;
uniform float uPointFar;      // 規格：10

// 方向光：轉到光源空間比深度
//   - 背對 shadow map 光線的面（例如右邊的牆、天花板）：shadow map 存的是它自己背面的深度，比了只會出現條紋；
//     A 的打光用「到光源位置的方向」，這些面仍會被照到 → 不做陰影測試，維持 A 的打光
//   - 去 shadow acne：表面和光線越接近平行，一個 shadow texel 範圍內的深度變化越大
//     → bias 依斜率放大：texel 寬 × (1 + 2 tanθ)（slope-scaled bias；2 倍涵蓋 PCF 的取樣範圍），再沿法線推出半個 texel
//   - 3x3 PCF（每次取樣本身是硬體 2x2 PCF）→ 影子邊緣柔和
const float SHADOW_TEXEL = 10.0 / 1024.0;   // 正交投影 [-5, 5] / 1024：一個 texel ≈ 1 cm
const float SHADOW_DEPTH_RANGE = 9.9;       // far 10 - near 0.1
float shadowFactor(vec3 worldPos, vec3 N, vec3 L) {
	if (!uDirShadowOn) return 1.0;
	float c = dot(N, uShadowDir);
	if (c <= 0.0) return 1.0;
	c = max(c, 0.1);
	float tanTheta = min(sqrt(1.0 - c * c) / c, 5.0);
	vec3 p = worldPos + N * SHADOW_TEXEL * 0.5;
	vec4 lp = uLightSpace * vec4(p, 1.0);
	vec3 sc = lp.xyz / lp.w * 0.5 + 0.5;
	if (sc.z > 1.0) return 1.0;   // 超過 far：沒有資料，當作照得到
	float bias = SHADOW_TEXEL * (1.0 + 2.0 * tanTheta) / SHADOW_DEPTH_RANGE;
	vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
	float lit = 0.0;
	for (int y = -1; y <= 1; y++)
		for (int x = -1; x <= 1; x++)
			lit += texture(uShadowMap, vec3(sc.xy + vec2(x, y) * texel, sc.z - bias));
	return lit / 9.0;
}

// 點光源：用「光源 → pixel」的方向查 cubemap 存的最近距離，比 pixel 自己的距離近 → 被擋住
// PCF：在方向附近取 20 個樣本（LearnOpenGL Point Shadows 的取樣方向），離光源越遠取樣範圍越大
const vec3 POINT_PCF[20] = vec3[](
	vec3(1, 1, 1), vec3(1, -1, 1), vec3(-1, -1, 1), vec3(-1, 1, 1),
	vec3(1, 1, -1), vec3(1, -1, -1), vec3(-1, -1, -1), vec3(-1, 1, -1),
	vec3(1, 1, 0), vec3(1, -1, 0), vec3(-1, -1, 0), vec3(-1, 1, 0),
	vec3(1, 0, 1), vec3(-1, 0, 1), vec3(1, 0, -1), vec3(-1, 0, -1),
	vec3(0, 1, 1), vec3(0, -1, 1), vec3(0, -1, -1), vec3(0, 1, -1));

float pointShadowFactor(vec3 worldPos, vec3 N) {
	if (!uPointShadowOn) return 1.0;
	vec3 toFrag = worldPos + N * 0.01 - uPointLightPos;   // 沿法線推出 1 cm 去掉 acne
	float current = length(toFrag);
	float radius = 0.005 + 0.02 * current / uPointFar;
	float lit = 0.0;
	for (int i = 0; i < 20; i++) {
		float closest = texture(uPointShadowMap, toFrag + POINT_PCF[i] * radius).r * uPointFar;
		lit += (current - 0.015 <= closest) ? 1.0 : 0.0;
	}
	return lit / 20.0;
}

// Cel shading（規格 step = 3）：N·L 量化成 0、0.5、1 三階
float celStep(float x) { return min(floor(x * 3.0) / 2.0, 1.0); }

// Blinn-Phong：diffuse = Kd * Id * (N·L)，specular = Ks * Is * (N·H)^Ns，H = L 與 V 的中間方向
vec3 blinnPhong(vec3 N, vec3 V, vec3 L, vec3 kd, vec3 ks, float ns, vec3 id, vec3 is)
{
	float diff = max(dot(N, L), 0.0);
	vec3 H = normalize(L + V);
	float spec = diff > 0.0 ? pow(max(dot(N, H), 0.0), ns) : 0.0;   // 背光面不該有高光
	if (uCel) { diff = celStep(diff); spec = step(0.5, spec); }    // 高光也只留「有 / 沒有」兩階
	return kd * id * diff + ks * is * spec;
}

// ===================== LTC 面光源（Heitz et al. 2016，參考 LearnOpenGL 的實作）=====================
// 想法：GGX 這種 BRDF 的形狀，可以由「餘弦分佈」經過一個 3x3 矩陣 M 變形而來。
// 所以把多邊形光源的 4 個角乘上 M^-1，就變成「對餘弦分佈積分一個多邊形」，這有解析解（沿邊積分）。
// M^-1 依 (粗糙度, 視角) 事先擬合好存在 uLTC1；diffuse 是 M = 單位矩陣的特例。
const float LUT_SIZE = 64.0;
const float LUT_SCALE = (LUT_SIZE - 1.0) / LUT_SIZE;
const float LUT_BIAS = 0.5 / LUT_SIZE;

// 單位球上一條邊 v1 → v2 對 form factor 的貢獻（向量形式）；用擬合式代替 acos 避免數值誤差
vec3 integrateEdgeVec(vec3 v1, vec3 v2)
{
	float x = dot(v1, v2);
	float y = abs(x);
	float a = 0.8543985 + (0.4965155 + 0.0145206 * y) * y;
	float b = 3.4175940 + (4.1616724 + y) * y;
	float v = a / b;
	float thetaSinTheta = (x > 0.0) ? v : 0.5 * inversesqrt(max(1.0 - x * x, 1e-7)) - v;
	return cross(v1, v2) * thetaSinTheta;
}

// 回傳這個點從面光源收到的量（還沒乘顏色與強度）
float ltcEvaluate(vec3 N, vec3 V, vec3 P, mat3 Minv)
{
	// 以 N 為 z 軸建正交座標 (T1, T2, N)，V 落在 T1-N 平面上（查表就是這樣擬合的）
	vec3 T1 = normalize(V - N * dot(V, N));
	vec3 T2 = cross(N, T1);
	Minv = Minv * transpose(mat3(T1, T2, N));

	// 4 個角：先移到以 P 為原點，再乘 M^-1 變回餘弦分佈的空間，投影到單位球
	vec3 L[4];
	for (int i = 0; i < 4; i++) L[i] = normalize(Minv * (uAreaPoints[i] - P));

	// 單面光源：光源法線 = (p1 - p0) x (p3 - p0) = 矩形的 +z；P 在背面就照不到
	vec3 lightNormal = cross(uAreaPoints[1] - uAreaPoints[0], uAreaPoints[3] - uAreaPoints[0]);
	bool behind = dot(uAreaPoints[0] - P, lightNormal) < 0.0;   // true = P 在光源正面那一側
	if (!behind) return 0.0;

	vec3 vsum = integrateEdgeVec(L[0], L[1]) + integrateEdgeVec(L[1], L[2])
	          + integrateEdgeVec(L[2], L[3]) + integrateEdgeVec(L[3], L[0]);
	float len = length(vsum);
	float z = -vsum.z / len;   // 因為從正面照過來，積分的方向是反的，z 要變號
	// 光源有一部分在地平線以下時，用查表的「球形近似」做裁切
	vec2 uv = vec2(z * 0.5 + 0.5, len) * LUT_SCALE + LUT_BIAS;
	return len * texture(uLTC2, uv).w;
}

vec3 areaLight(vec3 N, vec3 V, vec3 P, vec3 kd, vec3 ks, float ns)
{
	// Blinn-Phong 的 Ns 換成 GGX 的粗糙度：alpha = sqrt(2 / (Ns + 2))，查表的軸是 roughness = sqrt(alpha)
	float roughness = sqrt(sqrt(2.0 / (ns + 2.0)));
	float NdotV = clamp(dot(N, V), 0.0, 1.0);
	vec2 uv = vec2(roughness, sqrt(1.0 - NdotV)) * LUT_SCALE + LUT_BIAS;
	vec4 t1 = texture(uLTC1, uv);
	vec4 t2 = texture(uLTC2, uv);
	mat3 Minv = mat3(vec3(t1.x, 0, t1.y), vec3(0, 1, 0), vec3(t1.z, 0, t1.w));

	float diffuse = ltcEvaluate(N, V, P, mat3(1.0));
	float specular = ltcEvaluate(N, V, P, Minv);
	vec3 spec = specular * (ks * t2.x + (1.0 - ks) * t2.y);   // Fresnel（Schlick）用查表的兩項組合
	if (uCel) diffuse = celStep(diffuse);
	return uAreaColor * uAreaIntensity * (kd * diffuse + spec);
}

void main()
{
	vec4 wp = texture(gPosition, vUV);
	if (wp.a == 0.0) { fragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }   // 背景

	vec3 P = wp.xyz;
	vec3 N = normalize(texture(gNormal, vUV).xyz);
	vec3 ambient = texture(gAmbient, vUV).rgb;   // Ka x Kd
	vec3 kd = texture(gDiffuse, vUV).rgb;
	vec4 s = texture(gSpecular, vUV);
	vec3 ks = s.rgb;
	float ns = s.a;
	vec3 V = normalize(uEye - P);

	float A = uUseSSAO ? texture(uSSAO, vUV).r : 1.0;
	vec3 color = A * ambient * Ia;

	// 主光源（規格只給位置 → L 從表面指向光源）
	vec3 L = normalize(uLightPos - P);
	color += shadowFactor(P, N, L) * blinnPhong(N, V, L, kd, ks, ns, Id, Is);

	// Bloom 點光源：亮度隨距離 d 衰減
	vec3 Lp = uPointLightPos - P;
	float d = length(Lp);
	float att = 1.0 / (ATT_CONSTANT + ATT_LINEAR * d + ATT_QUADRATIC * d * d);
	color += att * pointShadowFactor(P, N) * blinnPhong(N, V, Lp / d, kd, ks, ns, POINT_ID, POINT_IS);

	if (uAreaOn) color += areaLight(N, V, P, kd, ks, ns);

	fragColor = vec4(color, 1.0);
}
