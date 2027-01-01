# ParaBrick 3D 图形学技术演进与对比图素材库

本目录归档了 ParaBrick 3D 各项核心渲染与建模技术的 **真实同机位 Before / After 对比图**（`2116×922` 高清中文标注左右拼接图）以及对应的 `1024×768` 原始帧（位于 `raw/`），可直接用于课程答辩 PPT、系统设计说明文档与演示视频。

> **真实性说明**：历史对比中的 `Before` 帧均由改动前的真实提交 `b94fdf9` 引擎同机位离线渲染生成，或在同一引擎中关闭对应渲染/建模特性后同机位直出，无人工后期修图。

## 对比图索引

| 编号 | 对比图文件 | 对应课程评分项 / PPT 卖点 | 画面要点 |
| :---: | :--- | :--- | :--- |
| 01 | [`compare_01_shadow_mapping.png`](compare_01_shadow_mapping.png) | **高级：Shadow Mapping 实时软阴影** | 对比 `b94fdf9`（无阴影、顶光偏平）与当前版本（`1024×1024` `GL_DEPTH_COMPONENT24` + 3×3 PCF 软阴影 + 黄金斜侧光），墙壁、玩家、木箱斜向阴影明暗层次清晰 |
| 01b | [`compare_01b_shadow_dynamic_sun.png`](compare_01b_shadow_dynamic_sun.png) | **基础 5 光照 + 高级软阴影实时性** | 工坊 `5 光源` 实时旋转方向光向量，全房墙体与物体软阴影实时转向，证明非预烘焙贴图 |
| 02 | [`compare_02_procedural_textures.png`](compare_02_procedural_textures.png) | **基础 3 材质纹理 + 高级法线贴图** | 第 21 关《图形学展厅》同机位对比关闭纹理 vs 开启 4 套程序化无缝漫反射 + 法线贴图（石材 / 地砖 / 木纹 / 拉丝金属） |
| 03 | [`compare_03_ghost_wall_cutaway.png`](compare_03_ghost_wall_cutaway.png) | **高级 3D 游戏交互与可读性** | 高俯视角完整三层平顶墙 vs 低仰视角触发相机射线 + 四角透视动态半透明带边线虚影剖切，保留空间轮廓且不挡操作 |
| 04a | [`compare_04a_nurbs_energy_membrane.png`](compare_04a_nurbs_energy_membrane.png) | **高级：NURBS 曲面（游玩双用途）** | 对比 `b94fdf9`（嵌套箱入口暗槽、无阴影）与当前版本：嵌套箱开放入口悬挂实时波动的 3D NURBS 半透明发光空间能量膜与立体软阴影（子房间整格大拱门能量膜见 06 右图） |
| 04b | [`compare_04b_nurbs_interactive_edit.png`](compare_04b_nurbs_interactive_edit.png) | **高级：交互式 NURBS 曲面建模** | 工坊双二次有理 B 样条曲面初始形态 vs 拖拽 4×4 控制网控制点并调节有理权重（`w=4.0`）后的雕塑曲面与实时投影 |
| 05 | [`compare_05_recursive_fbo_and_mirror.png`](compare_05_recursive_fbo_and_mirror.png) | **高级：多级 FBO 递归视窗 + 镜像空间** | 第 15 关《双套嵌套》（`maxDepth=3` 实时箱中箱）与第 17 关《镜中回廊》（左右镜像房间 + 一致方向软阴影） |
| 06 | [`compare_06_gallery_showcase.png`](compare_06_gallery_showcase.png) | **综合演示关《图形学展厅》全景** | 第 21 关主展厅（6 种基本体素 + 4 贴图 + 门窗墙 + 外部 OBJ 水晶/石柱 + 2 座大型 NURBS 曲面 + PCF 软阴影）与 11 步进箱通关后的《秘境》内室（大拱门能量膜 + 胜利粒子） |

## 原始单帧目录

`raw/` 下保留了全部 18 张 `1024×768` 无损 PNG 原始帧（除上表对应帧外，另含 `06_gallery_workshop_nurbs.png` 展厅工坊曲面控制网、`07_workshop_model10.png` 建模 10 项预览条与 `07_workshop_file_io.png` 自建缩房与 `6 存取` 导出实景），供 [docs/scripts/build_slides.py](../scripts/build_slides.py) 直接拼装汇报 PPT 或在演示中单独裁剪使用。
