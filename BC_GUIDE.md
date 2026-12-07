# B、C 部分說明（`BC` 分支）

這個分支有 B、C 的所有項目：Indoor B、Outdoor B、Outdoor C。它是從 `A` 分支最新的 commit（`a5490c7`）開出來的。

- **A 的演算法都沒改。** 只在 A 留的接口接上 B 的陰影和體積光。改到 A 檔案的每一處，都列在第 5 節「改到 A 的地方」。
- **框架檔案完全沒動**，例如 Outdoor 的 `main.cpp`、`Framework.*`、`MyCameraManager.*`。助教跑排名時會換回原版框架，不受影響。
- 在 GitHub 上看全部改動：<https://github.com/joeliTW1015/gpa-final/compare/A...BC>

## 1. 取得分支

```powershell
git fetch origin
git switch BC
```

## 2. 建置

需要：Windows、Visual Studio（安裝時勾「使用 C++ 的桌面開發」）、CMake、支援 OpenGL 4.6 的顯卡。

Indoor 和 Outdoor 是兩個獨立的專案，步驟一樣，在各自的資料夾裡執行：

```powershell
cd Outdoor   # 或 cd Indoor
cmake -S builder -B build "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" -DASSIMP_BUILD_TESTS=OFF -DASSIMP_BUILD_ASSIMP_TOOLS=OFF
cmake --build build --config Release --parallel
```

- 第一次建置要編 assimp，會比較久。
- 新加的 `.cpp` 會被 CMake 自動抓進來（`GLOB_RECURSE`），不用改 CMakeLists。
- `"-DCMAKE_POLICY_VERSION_MINIMUM=3.5"` 在 PowerShell 裡要加引號。不加的話會被拆成 `=3` 和 `.5`，CMake 4.x 會在第三方函式庫的 `cmake_minimum_required` 報錯。
- 根目錄 README 寫的 `builder/build.ps1` 有兩個問題，建議改用上面的指令：
  - 沒有 `--config Release`，用 Visual Studio 產生器時會建成 Debug，FPS 低很多。
  - 沒有上面那個 policy 參數。
- 也可以用 Visual Studio 開：
  1. 開 `build\CG2026.slnx`（舊版 VS 是 `CG2026.sln`）。
  2. 切到 Release。
  3. 按 F5。啟動專案和工作目錄 CMake 都已經設好。

## 3. 執行

**一定要在專案資料夾裡執行**，因為程式用相對路徑讀 `shaders/` 和 `assets/`。

```powershell
cd Outdoor
.\build\Release\CG2026.exe                 # 左邊 god view、右邊 player view
.\build\Release\CG2026.exe --player_only   # 整個視窗都是 player view
```

```powershell
cd Indoor
.\build\Release\CG2026.exe
```

| 操作 | Outdoor | Indoor |
|---|---|---|
| 滑鼠 | god view：左鍵拖曳旋轉，右鍵拖曳平移 | 左鍵拖曳轉動視角 |
| 鍵盤 | W/A/S/D 移動 player，Z/X 升降 | W/A/S/D 前後左右，Z/X 上下 |
| 指定視角 | ImGui 的 Teleport 0/1/2 | ImGui 的 Camera 區塊直接輸入 eye、center |

## 4. 做了哪些項目

### Indoor B（13 分）

- 開關都在 ImGui 的「Shadows & volumetric light」區塊。
- 光源位置在 A 的「Lights」區塊拖動。陰影每幀重畫，會即時跟著動。

| 項目 | 分數 | ImGui | 實作 |
|---|---|---|---|
| 方向光陰影 | 3 | Directional light shadow、Shadow look-at | `Shadow.*`、`shadow_dir.*.glsl`：1024² 正交 shadow map。`lighting.fs.glsl` 的 `shadowFactor()`：3×3 PCF，bias 隨表面斜率加大。 |
| 點光源陰影 | 5 | Point light shadow | `Shadow.*`、`shadow_point.*.glsl`：depth cubemap（far = 10）。`pointShadowFactor()`：20 個取樣的 PCF。 |
| 體積光 | 5 | Volumetric light、Follow Blinn-Phong light | `Volumetric.*`、`volumetric_*.fs.glsl`：GPU Gems 3 第 13 章的螢幕空間光散射，半解析度。光源預設是主光源座標 × (5, 2.5, 5)（規格）。 |

### Outdoor B（19 分）、C（37 分）

每幀的順序：Hi-Z → GPU culling → CSM → G-buffer → lighting（compute shader）→ 螢火蟲、視錐線 → Bloom（A）。

流程寫在 `src/StudentRenderer.cpp`，實作分在各模組。

| 項目 | 分數 | ImGui | 實作 |
|---|---|---|---|
| Deferred shading | B 3 | G-buffer 下拉選單（Final + 5 張） | `GBuffer.*`、`gbuf_*.glsl` |
| Blinn-Phong | B 3 | 一直開著 | `Lighting.*`、`lighting.cs.glsl`：tiled deferred，16×16 tile |
| Normal mapping | B 3 | Normal mapping (magic rock) | `gbuf_mesh.*.glsl` |
| CSM | B 10 | Cascade shadow mapping、Show cascades (R/G/B) | `CSM.*`：3 層，3×3 PCF |
| 正確畫出場景（門檻） | C 3 | Teleport 0/1/2 | `SceneAssets.*`：地形、植物、建築、魔法石、飛機 |
| GPU culling + indirect draw | C 7 | 「GPU culling」區塊顯示每類可見的數量 | `Culling.*`、`cull.cs.glsl`：依序做距離 → 視錐 → Hi-Z 剔除，寫出 5 個 draw command，一次 `glMultiDrawElementsIndirect` 畫完 |
| 螢火蟲 | C 4 | Fireflies、Firefly count | `Fireflies.*`、`firefly.*.glsl`：只處理視錐內的 |
| Hi-Z occlusion culling | C 13 | Hi-Z occlusion culling、Draw occluded in red、Show depth mipmap | `HiZ.*`、`hiz_build.cs.glsl`、`hiz_show.fs.glsl` |
| Ranking | C 10 | — | RTX 3080 上，1920×1080、player only、1000 隻螢火蟲約 113 FPS |

## 5. 改到 A 的地方

### Indoor（4 個檔案）

都是在 A 留的接口接上 B。A 自己的計算都沒動，包括 SSAO、SSR、bloom、NPR、FXAA、面光源。

`shaders/lighting.fs.glsl`

- A 留的兩個空函式 `shadowFactor()`、`pointShadowFactor()` 原本固定回傳 1.0，現在換成真正的陰影計算。
- 新增兩個 shadow map sampler（binding 8、9）和 5 個 uniform。
- 兩個函式多了參數：
  - `shadowFactor(P)` → `shadowFactor(P, N, L)`
  - `pointShadowFactor(P)` → `pointShadowFactor(P, N)`

  多傳法線是為了算 bias，去掉 shadow acne。`main()` 裡的兩個呼叫也跟著改了。
- 檔頭註解改了兩行。

`src/Renderer.cpp`

- `rendererInit()`：加上 `shadow::init()`、`volumetric::init()`。
- `rendererResize()`：加上 `volumetric::resize(w, h)`。
- `lightingPass()`：設定陰影用的 uniform，把兩張 shadow map 綁到 texture unit 8、9。A 用的是 0–7，不會衝突。
- `renderFrame()`：
  - 一開始先畫 shadow map。
  - A 留的「（B）Volumetric light」註解改成呼叫 `volumetric::render(...)`，在 SSR、bloom 之前執行。

`src/Renderer.h`

- `Settings` 多了 6 個欄位：`dirShadow`、`pointShadow`、`volumetric`、`lightTarget`、`volumetricFollowLight`、`volumetricLightPos`。
- 檔頭的流程註解補上 B 的 pass。

`src/main.cpp`

- ImGui 多了「Shadows & volumetric light」區塊。
- 多了兩行開發用截圖的呼叫：`debugcap::applyOptions()`、`debugcap::afterRender()`。平常不會動作，見第 6 節。

只看這 4 個檔案的差異：

```powershell
git diff A BC -- Indoor/shaders/lighting.fs.glsl Indoor/src/Renderer.cpp Indoor/src/Renderer.h Indoor/src/main.cpp
```

### Outdoor（`src/StudentRenderer.cpp`）

- 這個檔案原本是 starter 的 forward 繪製加上 A 的 bloom，現在整個換成 deferred 的流程。
- A 的 `Bloom.cpp`、`Bloom.h` 和 4 個 `bloom_*.glsl` 都沒改。
  - `bloom.init()`、`bloom.apply()` 照樣呼叫，`apply()` 仍然在每幀最後。
  - Bloom 開關移到 ImGui 的「Fireflies & bloom」區塊。
  - 顯示 G-buffer 或 depth mipmap 時會跳過 bloom，因為這時要看原始值（框架的 `rawDebug`）。
- 刪掉一行重複的 `#define GLM_ENABLE_EXPERIMENTAL`。

## 6. 開發用程式（可以忽略）

下面這些是用來自動截圖、量 FPS 的：

- `DebugCapture.*`（Indoor、Outdoor 各一份）
- `StudentRenderer.cpp` 裡的 `struct Debug`

只有設定環境變數 `GPA_CAPTURE`、`GPA_OPTS`、`GPA_PERF` 時才會動作，平常執行沒有影響。交作業前可以刪掉。

在自己的電腦量 Outdoor 的 FPS：

```powershell
cd Outdoor
$env:GPA_OPTS = "fly=1000,size=1920x1080"; $env:GPA_PERF = "10"
.\build\Release\CG2026.exe --player_only
Remove-Item Env:GPA_OPTS, Env:GPA_PERF
```

程式跑 10 秒，印出平均 FPS 和各 pass 的 GPU 時間，然後自動關閉。

## 7. 還沒確認

- **Teleport 畫面還沒比對：** Teleport 0/1/2 還沒跟規格截圖逐張對過。這是門檻項目，沒過的話整個 Outdoor 場景 0 分。
- **Teleport 2 地面有條紋：**
  - 這個位置在 z = 940，超出地形貼圖的範圍（|x|、|z| ≤ 512），所以地面出現條紋。
  - 這是框架地形 shader 的行為，要對照規格截圖，確認原本是不是也這樣。
- **測機：** Demo 筆電上的 FPS 還沒量，12/9、12/16 測機時要量。
- **ImGui：** 介面還沒用滑鼠完整點過一輪。
- **AI 使用聲明：** B、C 的程式碼是用 Claude Code 協助寫的，報告記得寫。

## 8. 注意事項

- 有中文註解的 `.cpp`、`.h` 要存成 **UTF-8 with BOM**。沒有 BOM 的話，繁中 Windows 上的 MSVC 會當成 Big5 讀，編譯會失敗。
- `.glsl` **不要**加 BOM，`#version` 必須是檔案的第一個字。
- `BC` 是從 `A` 的 `a5490c7` 開出來的。`A` 之後如果再改第 5 節列的檔案，合併時可能會衝突，改之前先說一聲。
