# 0001: 自研 C++17 + SDL2 + OpenGL ES 3.0 双模式一体引擎

Status: accepted

本课程大项目严禁使用商用或开源游戏引擎，且目标硬件为 TrimUI Brick Pro（Allwinner A133P ARM64 Linux + PowerVR GE8300 + 1GB RAM）。我们决定采用纯自研 C++17 + SDL2 + OpenGL ES 3.0 构建 PC 与掌机同源编译的引擎，并将课程要求的 7 项基础图形学功能与游戏合并为“游玩模式 + 工坊模式”一体化系统，共享同一套场景数据与渲染管线。

## Considered Options
- **分离式工具（独立建模器 + 独立游戏）**：开发双份 UI 与场景加载逻辑，双人工作量过大且答辩割裂。
- **Rust / Python**：在 TrimUI 私有 PowerVR GLES 库下的交叉编译或 1GB 内存性能开销不如 C++17 稳妥。
- **桌面 OpenGL 3.3 Core 主导**：移植回掌机 GLES 3.0 时容易遇到着色器与特性不兼容问题；统一写 GLES 3.0 可确保双端零差异。

## Consequences
- 90% 的开发与调试在 PC 端完成，阶段性通过 TrimUI `aarch64` SDK 交叉编译部署到掌机真机验证。
- 所有游戏元素和工坊编辑对象必须统一遵循同一套场景数据结构，不能把游戏渲染和建模渲染写成两套代码。
