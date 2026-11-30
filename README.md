# ParaBrick 3D

ParaBrick 3D 是 2026 年计算机图形学课程大作业。玩家在三维房间中推箱，可以进入嵌套箱，再从箱内房间返回。项目使用 **C++17、SDL2 和 OpenGL ES 3.0**，目标设备为 TrimUI Brick Pro。目前可在 Linux PC 上运行 `1024×768`（4:3）的掌机模拟器，试玩内置双房间关卡。

## 构建与运行

Linux PC 需要 CMake 3.24 或更高版本、支持 C++17 的编译器、OpenGL ES 3.0 驱动以及 GLES 开发文件（`GLES3/gl3.h` 和 `libGLESv2`）。CMake 会优先使用系统 SDL2。若未找到，首次配置需要联网下载 SDL2 2.32.4，并使用 C 编译器构建静态库。

在仓库根目录执行这三条命令。

```bash
cmake -S ParaBrick3D -B ParaBrick3D/build -DCMAKE_BUILD_TYPE=Debug
cmake --build ParaBrick3D/build -j
./ParaBrick3D/build/parabrick3d
```

## 试玩与按键

程序启动后进入 Play。把普通箱推到箱目标格，再走向嵌套箱进入内室。箱目标格全部被箱子占据、玩家站到玩家目标格时，窗口标题显示 `Solved`。按 `Tab` 切到 Workshop，可以用方向键和鼠标调整相机，观察当前房间。

| 掌机按键 | PC 按键 | 当前功能 |
| --- | --- | --- |
| 十字键 | `W` `A` `S` `D` 或方向键 | Play 中移动玩家，Workshop 中平移相机 |
| A | `J`、`Enter` 或 `Space` | 在 Play 通关后重玩 |
| B | `K`、`Z` 或 `Backspace` | 撤销上一步 |
| X | `U` 或 `R` | 重开关卡 |
| Y | `I` 或 `F` | 将当前房间完整纳入视野 |
| L1 / R1 | `Q` / `E` | 向左或向右环绕 |
| Select | `Tab` | 切换 Play / Workshop |
| Start | `Esc` | 恢复默认相机视角 |

鼠标左键拖动可环绕，右键或中键拖动可平移，滚轮可缩放。

<details>
<summary>查看演示关走法</summary>

从出生点依次按 `D D S D D D D`。前两次右移把普通箱推到目标格，随后绕到嵌套箱入口，进入内室走到玩家目标格。

</details>

## 测试

```bash
ctest --test-dir ParaBrick3D/build --output-on-failure
./ParaBrick3D/build/parabrick3d --headless-smoke
```

`push_solver` 验证连锁推箱、进出箱、镜像、循环终止、胜利判定和撤销。`headless_smoke` 在无窗口模式下运行内置演示，检查推箱、进箱、通关和撤销。

## 目录结构

| 路径 | 内容 |
| --- | --- |
| [`ParaBrick3D/src/app/`](ParaBrick3D/src/app/) | 主循环、模式切换、玩法与相机联动 |
| [`ParaBrick3D/src/platform/`](ParaBrick3D/src/platform/) | SDL2 窗口、OpenGL ES 上下文和输入映射 |
| [`ParaBrick3D/src/math/`](ParaBrick3D/src/math/) | `Vec3`、`Mat4` 和投影变换 |
| [`ParaBrick3D/src/scene/`](ParaBrick3D/src/scene/) | 环绕相机及 `Room`、`Entity`、`Transform`、`Light`、`Material` 等共享类型 |
| [`ParaBrick3D/src/renderer/`](ParaBrick3D/src/renderer/) | 程序化网格、Blinn–Phong 着色与房间绘制 |
| [`ParaBrick3D/src/gameplay/`](ParaBrick3D/src/gameplay/) | C++17 `PushSolver` 和内置演示关 |
| [`ParaBrick3D/tests/`](ParaBrick3D/tests/) | 推箱规则和关卡状态测试 |
| [`parabox-research/`](parabox-research/) | REA 分析笔记、JSON 教学关草图和 C++20 参考求解器 |

## 协作与设计资料

- 默认分支为 `main`。功能分支使用 `feat/<模块>-<描述>`，例如 `feat/renderer-shadow-map`。
- 渲染、几何与平台同学负责 SDL2、相机数学、GLES 渲染与掌机编译。玩法与工坊同学负责推箱规则、关卡、模式和交互。
- 项目目标、分工和里程碑见[项目设计方案](ParaBrick3D_项目设计方案.md)。术语见[项目词汇表](GLOSSARY.md)，架构决定见 [ADR](docs/adr/)。
- `.gitignore` 已排除本地参考游戏目录 `Patrick's Parabox/` 和原始 `*-evidence.json` 文件。
