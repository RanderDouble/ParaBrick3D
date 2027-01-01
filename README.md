# ParaBrick 3D

ParaBrick 3D 是 2026 学年《计算机图形学》课程大项目，采用自研 **C++17 + SDL2 + OpenGL ES 3.0** 渲染与玩法引擎，不使用任何商用或开源游戏引擎。程序在 Linux PC（`1024×768` 4:3 掌机仿真窗口）和指定嵌入式平台 **TrimUI Brick Pro**（Allwinner A133P ARM64 + PowerVR GE8300）上同源编译运行，将 **3D 递归推箱游玩模式** 与 **内置 3D 关卡工坊模式** 融合在同一套场景数据中。

![图形学展厅与秘境对比](docs/showcase/compare_06_gallery_showcase.png)

## 核心特性与课程要求对照

- **基础要求（7/7）**
  1. **基本体素建模**：程序化生成立方体、球体、圆柱、圆锥、六棱柱、棱台（[Primitives.cpp](ParaBrick3D/src/renderer/Primitives.cpp)），既用于房间角柱、壁灯等建筑结构，也可在工坊中自由摆放。
  2. **三维存储与存取**：手写 `.obj` / `.mtl` 导入器与整房导出器（[ObjIO.cpp](ParaBrick3D/src/scene/ObjIO.cpp)），附带 `crystal.obj` 与 `pillar.obj` 示例模型；同时提供双层 `.json` 自定义关卡存取（[LevelLoader.cpp](ParaBrick3D/src/gameplay/LevelLoader.cpp)）。
  3. **材质与纹理编辑**：内置 4 套程序化无缝漫反射与法线贴图（石材、地砖、木纹、拉丝金属，[Textures.cpp](ParaBrick3D/src/renderer/Textures.cpp)），支持工坊实时切换配色、贴图、光泽度与自发光。
  4. **几何变换**：选中物体叠绘 3D 三轴 Gizmo，支持平移、旋转与缩放。
  5. **光照与光源编辑**：Blinn-Phong 光照加切线空间法线扰动；工坊可实时调整每个房间的方向光方向/颜色/强度与点光源位置/颜色/强度。
  6. **场景漫游**：支持 Orbit（环绕）、Pan（平移）、Zoom In/Out（缩放）与 Zoom To Fit（居中取景），游玩与编辑方向随相机偏航角自动对齐。
  7. **动画记录与截屏**：支持步数回放动画（按实际走法自动重演翻滚与穿箱转场）及零依赖无损 RGBA PNG 截屏（[Screenshot.cpp](ParaBrick3D/src/renderer/Screenshot.cpp)）。
- **高级特性（7/8）**
  - **交互式 NURBS 曲面**：标准 4×4 双二次有理 B 样条曲面与解析法线求值（[Nurbs.cpp](ParaBrick3D/src/scene/Nurbs.cpp)）。工坊可放置曲面、在 4×4 控制网上拖拽控制点并调节有理权重（`0.2–5.0`），支持 JSON 存取与 OBJ 导出；游玩中复用为嵌套箱入口和子房间大拱门的动态波浪空间能量膜。
  - **实时软阴影**：主视角 `1024×1024` `GL_DEPTH_COMPONENT24` 阴影贴图与 3×3 PCF 滤波（[Renderer.cpp](ParaBrick3D/src/renderer/Renderer.cpp)），支持镜像房间阴影与方向光实时旋转；子 FBO 跳过阴影以控制掌机开销。
  - **漫游碰撞检测**：约束相机高度不低于 `0.35`（防止穿地）、限制焦点在房间及展品包围盒内，并在触碰实心墙（含镜像房间）时抬高避让（[Camera.hpp](ParaBrick3D/src/scene/Camera.hpp)）。
  - **嵌入式硬件平台**：通过 Podman ARM64 交叉编译工具链原生构建并部署至 TrimUI Brick Pro，自动识别掌机环境并校准任天堂布局 ABXY 丝印与 `MENU` 键退出（[Window.cpp](ParaBrick3D/src/platform/Window.cpp)）。
  - **完整 3D 递归游戏**：内置 21 关（20 关经典递归推箱 + 第 21 关《图形学展厅》），覆盖连锁推箱、进出箱、多层嵌套、自引用、左右镜像、六面底棱翻滚与胜利粒子特效；支持从零新建自定义递归关卡并按 `Tab` 一键试玩。
  - **参数化对象表达与高级渲染**：门、窗、墙构件；`maxDepth = 3` 多级离屏 FBO 递归视窗；相机射线加四角透视动态半透明虚影剖切墙；256 颗定长粒子池单次实例化绘制；离线烘焙 UTF-8 中文字库（[HudFont.cpp](ParaBrick3D/src/renderer/HudFont.cpp)）。

更多同机位改动前后对比图见 [docs/showcase/README.md](docs/showcase/README.md)。

## 快速构建与运行（Linux PC）

环境要求：CMake 3.24+、C++17 编译器、OpenGL ES 3.0 驱动及头文件（`GLES3/gl3.h`、`libGLESv2`）。若系统未安装 SDL2 或 `nlohmann/json`，首次配置会自动通过 CMake FetchContent 拉取并编译。

```bash
cmake -S ParaBrick3D -B ParaBrick3D/build -DCMAKE_BUILD_TYPE=Debug
cmake --build ParaBrick3D/build -j
./ParaBrick3D/build/parabrick3d
```

启动参数：
- `--level <1..21|关卡ID>`：指定启动关卡，例如 `./ParaBrick3D/build/parabrick3d --level 21` 直达《图形学展厅》。
- `--headless-smoke`：无窗口逻辑冒烟，验证全部 21 关与中文字库加载、首关及展厅求解与撤销。
- `--smoke-render`：离屏 GLES 3.0 全链路渲染与像素校验。

## 关卡与操作指南

启动默认进入第 01/21 关《双侧入箱》，按一次 `[`（掌机 `L1`）即可直达第 21/21 关《图形学展厅》（集中展示 6 种体素、4 套贴图、门窗墙、外部 OBJ 水晶与石柱、2 座大型有理 NURBS 雕塑及 11 步进箱通关的《秘境》大拱门能量膜）。

### 游玩模式按键

| 功能 | PC 键盘 / 鼠标 | TrimUI 掌机 |
| :--- | :--- | :--- |
| 移动 / 推箱（随当前视角） | `W` `A` `S` `D` | 十字键 / 左摇杆 |
| 撤销上一步 / 重置本关 | `Z` / `R` | `B` / `X` |
| 通关后进下一关（末关重玩） | `空格` | `A` |
| 切换上一关 / 下一关 | `[` / `]` | `L1` / `R1`（或 L3/R3） |
| 环绕视角 / 居中 / 复位视角 | `Q` `E` 或鼠标左键 / `F` / `Esc` | 右摇杆 / `Y` / `Start` |
| 平移 / 缩放视角 | 鼠标右键或中键 / 滚轮 | 右摇杆 / 触发键 |
| 步数回放 / 保存截屏 | `H` / `P` | 通关后按 `Y` 回放（或经工坊存取） |
| 切换工坊模式 / 退出程序 | `Tab` / 关闭窗口 | `Select` / `MENU` |

### 工坊模式（按 `Tab` / `Select` 切换）

工坊提供 6 组工具，PC 按 `1`–`6` 直达，掌机按 `L1` / `R1` 循环切换：

1. **`1 建关`**：左侧 8 项 3D 预览（石墙、空地、木箱、玩家、箱目标、人目标、嵌套箱、**尺寸**）。选 `尺寸` 时按 `WASD` 实时调整房间宽高（`3..13 × 3..11`）；按 `V` / `Start` 新建自定义空白递归关卡。
2. **`2 建模`**：左侧 10 项 3D 预览（6 种基本体素 + 门/窗/墙构件 + **曲面** NURBS）；`空格`/`A` 放置，`Z`/`B` 删除，`.`/`Start` 选物，`V` 一键陈列 6 体素。
3. **`3 变换`**：`T`/`X` 切换 `平移 / 旋转 / 缩放`；选中 NURBS 曲面时额外解锁 **`控制点`**（`WASD` 拉动、`N/M` 或 `B/A` 升降、`.`/`Start` 换点）与 **`权重`**（`WASD` 选点、`N/M` 或 `B/A` 在 `0.2–5.0` 间调有理权重）。
4. **`4 材质`**：`A/D` 换配色，`T`/`X` 换纹理，`W/S` 调光泽度，`N/M`（`B/A`）调自发光。
5. **`5 光源`**：`T`/`X` 在点光源位置、点光源色温强度、方向光方向、方向光色温强度间切换，旋转方向光时软阴影实时转向。
6. **`6 存取`**：`保存关卡` / `读取关卡`（`ParaBrick3D/exports/custom_level.json`）、`导出模型`（整房 `.obj` + `.mtl`）、`导入模型`（循环导入 `assets/models/` 与 `exports/` 中的 `.obj`）、`保存截屏`（`shot_NNN.png`）、`步数回放`。

## 自动化测试

```bash
ctest --test-dir ParaBrick3D/build --output-on-failure
```

CTest 包含 8 项测试：`push_solver`、`headless_smoke`、`render_smoke`（Mesa 软件 GLES 3.0 离屏渲染与像素核验）、`levels`（21 关全部解出并逐步撤销）、`primitives_and_workshop`、`particles_and_colors`、`io_and_replay`、`nurbs_and_shadows`。

## TrimUI Brick Pro 交叉编译与部署

```bash
./ParaBrick3D/scripts/build_trimui.sh
./ParaBrick3D/scripts/deploy_trimui.sh
```

构建脚本通过 ARM64 容器工具链生成 `ParaBrick3D/build-arm64/parabrick3d`，部署脚本经 USB ADB 将可执行文件、21 关 JSON、示例 OBJ/MTL 模型与中文字库推送至掌机并配置启动入口。

## 课堂汇报 PPT 制作流程与内置 Skill

本仓库完整收纳了 8 页宽屏（`16:9`）汇报 PPT 的源画布工程（[`docs/slides-board/`](docs/slides-board/)）、大纲指引（[`docs/课堂汇报大纲与指引.md`](docs/课堂汇报大纲与指引.md)）以及所用的开源工作流 Skill **[`planners-board`](.agents/skills/planners-board/SKILL.md)**（连同其运行依赖的同级模组 `planners-review-core` 与 `planners-fact-check` 一并随仓打包，保留原作者署名与 AGPL-3.0 许可文件），克隆仓库后无需额外拉取外部 Skill 即可直接复现、改字、换肤或重新导出 PPTX：

1. **安装 Python 依赖**（Python 3.10+）：
   ```bash
   pip install -r .agents/skills/planners-board/scripts/requirements.txt
   playwright install chromium   # 仅首次本地渲染 PNG 预览时需要
   ```
2. **校验画布与渲染预览**：
   ```bash
   python3 .agents/skills/planners-board/scripts/board.py check docs/slides-board
   ```
3. **打开浏览器交互工作台**（支持所见即所得改字、批注与一键换肤，内置 `soft-bento` / `editorial-wireframe` / `dark-cockpit` 主题）：
   ```bash
   python3 .agents/skills/planners-board/scripts/board.py review docs/slides-board
   ```
4. **导出可编辑 PPTX / PDF**：
   ```bash
   python3 .agents/skills/planners-board/scripts/board.py export docs/slides-board --format pptx
   ```
   导出文件可直接覆盖更新 [`docs/ParaBrick3D_课堂汇报.pptx`](docs/ParaBrick3D_课堂汇报.pptx)；使用支持 `.agents/skills/` 发现的 AI 编程助手克隆本仓库时，也会自动加载 `planners-board` Skill 协助续改。

## 项目目录与文档

| 路径 | 说明 |
| :--- | :--- |
| [`ParaBrick3D/src/`](ParaBrick3D/src/) | C++17 核心源码（`app`、`platform`、`math`、`gameplay`、`scene`、`renderer`） |
| [`ParaBrick3D/assets/`](ParaBrick3D/assets/) | 21 关双层 JSON、离线中文字库 `hud_font.bin`、示例 OBJ/MTL 模型 |
| [`ParaBrick3D/tests/`](ParaBrick3D/tests/) | 8 项单元与集成测试 |
| [`ParaBrick3D/scripts/`](ParaBrick3D/scripts/) | 中文字库烘焙、ARM64 交叉编译与 ADB 部署脚本 |
| [`docs/ParaBrick3D_课堂汇报.pptx`](docs/ParaBrick3D_课堂汇报.pptx) | 8 页可编辑课堂汇报 PPT（`soft-bento` 柔润 Bento 主题，含演讲备注） |
| [`docs/slides-board/`](docs/slides-board/) | `planners-board` 源工程（SVG 画布、原生矢量插槽与素材清单） |
| [`.agents/skills/planners-board/`](.agents/skills/planners-board/) | 随仓附带的 `planners-board` 开源工作流 Skill（克隆即用） |
| [`docs/课堂汇报大纲与指引.md`](docs/课堂汇报大纲与指引.md) | 5 分钟 8 页课堂汇报逐页大纲、配图清单与视觉制作指引 |
| [`docs/系统设计说明文档.md`](docs/系统设计说明文档.md) | 课程提交用系统设计说明文档 |
| [`docs/答辩演示与源码问答手册.md`](docs/答辩演示与源码问答手册.md) | 5 分钟课堂演示路线与源码问答索引 |
| [`docs/AI协同开发记录.md`](docs/AI协同开发记录.md) | 人机协同开发历程、架构决策与排错记录 |
| [`docs/showcase/`](docs/showcase/) | 8 组 Before / After 高清对比图与 18 张原始渲染帧 |
| [`docs/adr/`](docs/adr/) | 架构决策记录（ADR 0001–0007） |
| [`parabox-research/`](parabox-research/) | 原版机制逆向分析笔记与 C++20 参考求解器 |
