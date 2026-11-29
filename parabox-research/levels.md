# Patrick’s Parabox：关卡数据与 Intro 区观察

## 证据与范围

- 游戏原文件 `Patrick’s Parabox_Data/resources.assets`，SHA-256 `5d2735f4cc51a46ef867ddc1832a8c5a628d8fdc13d929b93533fb66ea3be7b7`。以下偏移均为该文件的**字节偏移**，不是运行时地址。文件内 TextAsset 样式数据包含长度前缀和明文 `version 4`；通过小端长度和对齐后的名称识别记录，仅对下列记录作针对性检查。
- 内置资源中 `hub` 文本从文件偏移 103228 开始，其 Intro 对应的 `Block 0 23 1 ...` 从偏移 138703 开始。区域内可见 8 个教学关入口和一个 `lock_door` 入口。该区域的坐标布局可证，关卡的唯一线性顺序及实际解锁先后未作运行验证；下列顺序仅为阅读顺序，前三项名称有 first/second/third 标识。
- 游戏附带的 `extras/custom_levels_documentation.html` 第 204–270 行是**官方自定义关卡格式**；`extras/parabox_editor_project.zip` 的 SHA-256 为 `d81bf26c3b22e5d1fce5d7246755469ef694d351e7fc7ab2349798f3029126d2`，包含官方编辑器代码和示例。官方说明不是我们自造的 schema。
- REA 识别为 Unity Mono 候选（`ev_4fe43151b2070aea4893c07cee1f8785460262d8439f4a534cc6ebb172b45289`）；`Assembly-CSharp.dll` 的 SHA-256 `907cbd6a550611549ef2f4de3f97ec1842a9a024b1e96430f1d6b710c20ee9aa`，MVID `1100b4f2-24d9-4548-b385-602613b8f400`（静态元数据 Evidence `ev_c4f44ae4825f22533c9bf10b750209d9fbe908ab71cfe9e5d7e3082ac3e8a095`）。REA 证据另存 `levels-rea-evidence.json`。未运行游戏；以下设计意图属于推测。

## 官方格式：version 4

文本头部以 `#` 单独成行结束；`version 4` 是唯一必须项。其他官方头项包括 `attempt_order push,enter,eat,possess`、独立标志 `shed`/`inner_push`、`draw_style tui|grid|oldstyle`、`custom_level_music -1`、`custom_level_palette -1`。行以制表符缩进表达 Block 的孩子；坐标在直接父 Block 局部坐标系内。

```text
Block x y id width height hue sat val zoomfactor fillwithwalls player possessable playerorder fliph floatinspace specialeffect
Ref x y id exitblock infexit infexitnum infenter infenternum infenterid player possessable playerorder fliph floatinspace specialeffect
Wall x y player possessable playerorder
Floor x y type
```

`Block` 定义有内部空间的实体，ID 供 `Ref` 引用；`Ref` 指向别处定义的 Block，`exitblock`/`infexit`/`infenter` 及编号控制特殊引用。`fillwithwalls=1` 转换为包含墙的 1×1；`player`/`possessable` 表示玩家和可操控属性；`floatinspace=1` 表示在文件树内列出但实际无父级。`Floor` 官方公开类型为 `Button` 和 `PlayerButton`；文本同时允许同一坐标有地板和实体。各自运行时完成判定的精确逻辑未验证。

内置 `hub` 另有 `Floor x y Portal level_name`、`FastTravel`、`Info tip_name`，并有 Wall/Ref 行尾的标签等扩展，不能假定它们属于官方公开自定义格式的完整规范。坐标轴在屏幕上的方向、移动优先级和推箱失败回退等规则仍需运行或代码检验。

## Intro 区入口

以下坐标是 hub 的 Block ID 1 内局部坐标，不代表关卡本身的坐标或固定排序。

| 入口坐标 | 内置记录 | 观察/教学意图推测 |
|---|---|---|
| (6,6) | first_puzzle | 一块箱子、一个箱子目标和玩家目标；可能介绍推与落点。 |
| (5,6) | second_puzzle | 两块箱子和两个箱子目标；可能训练多目标安排。 |
| (4,6) | third_puzzle | 一箱一目标；玩家目标与箱子目标相邻，可能训练终局站位。 |
| (6,4) | enter_two_sides | 一个可进入的 5×5 内部箱，内部含箱子目标；可能训练从不同侧进入。 |
| (5,4) | separate | 箱子与含内部空间的方块同场，两个箱子目标；可能训练分离和重排。 |
| (4,4) | round_corners | 3×3 方块有内部墙，外层呈绕行空间；可能训练转角。 |
| (3,4) | elbow_finish_idiom | 3×3 方块与箱子目标、玩家目标，外层有拐角；可能训练出口位置。 |
| (2,4) | enter | 含内部墙的 5×5 箱与两个外层箱子目标；可能训练进入箱子解决空间障碍。 |

`lock_door` 位于 (7,4)，也是该区入口，但本表重点列出另外八个；不能仅凭坐标断定强制完成路径。

## 八个内置记录：可复核摘要

每个代码块只保留非墙记录；缩进保持原数据，用以展示真实嵌套和目标坐标。墙完整布局仍以原文件的记录正文为准。SHA-256 为从资源中按记录长度读取的原始文本字节，保留其原换行形式。

### first_puzzle

文件偏移 `454012`；文本长度 `870` 字节；SHA-256 `50c833fffeaeb8be7d832cd13d81e3c4c4827a8563e7ba17c8aeff78f53bd5e6`。

```text
Block -1 -1 0 7 7 0 0 0.8 1 0 0 0 0 0 0 0
	Floor 1 5 PlayerButton
	Floor 5 1 Button
	Block 2 2 2 5 5 0.9 1 0.7 1 1 1 1 0 0 0 0
	Block 5 3 1 5 5 0.1 0.8 1 1 0 0 0 0 0 0 0
```

### second_puzzle

文件偏移 `376632`；文本长度 `1667` 字节；SHA-256 `5c8263ee2599763de02e8c3b27035e108d75459adee492029cd5790e58974a9e`。

```text
Block -1 -1 0 9 9 0 0 0.8 1 0 0 0 0 0 0 0
	Floor 2 1 Button
	Floor 4 1 PlayerButton
	Floor 6 1 Button
	Block 4 2 2 5 5 0.9 1 0.7 1 1 1 1 0 0 0 0
	Block 4 4 1 5 5 0.1 0.8 1 1 0 0 0 0 0 0 0
	Block 4 5 3 5 5 0.1 0.8 1 1 0 0 0 0 0 0 0
```

### third_puzzle

文件偏移 `489068`；文本长度 `1304` 字节；SHA-256 `a597daf253121e4bfe53bbd6fe25b26ebb81c174952f79d958b3dc22e619d68e`。

```text
Block -1 -1 0 9 9 0.6 0 0.8 1 0 0 0 0 0 0 0
	Floor 2 6 PlayerButton
	Floor 3 6 Button
	Block 2 4 1 5 5 0.9 1 0.7 1 1 1 1 0 0 0 0
	Block 4 6 2 5 5 0.1 0.8 1 1 0 0 0 0 0 0 0
```

### enter_two_sides

文件偏移 `831424`；文本长度 `1137` 字节；SHA-256 `db46b3820e663c5724eecf7cad99b21ef8b3395f02783d1dcc9679c974602c50`。

```text
Block -1 -1 0 7 7 0 0 0.8 1 0 0 0 0 0 0 0
	Floor 2 2 PlayerButton
	Block 2 4 1 5 5 0.9 1 0.7 1 1 1 1 0 0 0 0
	Block 4 2 3 5 5 0.1 0.8 1 1 0 0 0 0 0 0 0
	Block 5 5 2 5 5 0.6 0.8 1 1 0 0 0 0 0 0 0
		Floor 1 1 Button
```

### separate

文件偏移 `745152`；文本长度 `1467` 字节；SHA-256 `d6e8fd67faab5017a448582f3fb890b7c9ad2e3d17e671088c816c73ee48daaa`。

```text
Block -1 -1 0 9 9 0.6 0 0.8 1 0 0 0 0 0 0 0
	Floor 1 2 PlayerButton
	Floor 2 5 Button
	Floor 4 5 Button
	Block 4 3 1 5 5 0.9 1 0.7 1 1 1 1 0 0 0 0
	Block 5 5 2 3 3 0.6 0.8 1 1 0 0 0 0 0 0 0
	Block 6 5 3 5 5 0.1 0.8 1 1 0 0 0 0 0 0 0
```

### round_corners

文件偏移 `857928`；文本长度 `1701` 字节；SHA-256 `fa2aef7cbf2a22de2cec472361fb61556f802a0c4c0534be350afc733e307c0a`。

```text
Block -1 -1 0 11 11 0.6 0 0.8 1 0 0 0 0 0 0 0
	Floor 6 6 Button
	Floor 9 4 PlayerButton
	Block 2 6 2 3 3 0.6 0.8 1 1 0 0 0 0 0 0 0
	Block 4 5 1 5 5 0.9 1 0.7 1 1 1 1 0 0 0 0
```

### elbow_finish_idiom

文件偏移 `856668`；文本长度 `1230` 字节；SHA-256 `9e8cb76c83bbf6c3025608a58cf9ab981a8126a76afc547530a0d3cc81fab5bf`。

```text
Block -1 -1 0 9 9 0.6 0 0.8 1 0 0 0 0 0 0 0
	Floor 4 3 Button
	Floor 6 5 PlayerButton
	Block 2 3 2 3 3 0.6 0.8 1 1 0 0 0 0 0 0 0
	Block 7 5 1 5 5 0.9 1 0.7 1 1 1 1 0 0 0 0
```

### enter

文件偏移 `771296`；文本长度 `1797` 字节；SHA-256 `f483c2021fd326d010bc0e0eee1f333eacc1132e045535fd62635a303269f4e1`。

```text
Block -1 -1 0 9 9 0 0 0.8 1 0 0 0 0 0 0 0
	Floor 4 2 PlayerButton
	Floor 6 2 Button
	Floor 6 7 Button
	Block 1 1 3 5 5 0.9 1 0.7 1 1 1 1 0 0 0 0
	Block 2 4 1 5 5 0.1 0.8 1 1 0 0 0 0 0 0 0
	Block 3 5 2 5 5 0.6 0.8 1 1 0 0 0 0 0 0 0
```

## 原创设计草图（不是原版）

可设计一个 7×7 外层：玩家在左下，一只 3×3 箱在中央，外层箱子目标在右侧；箱内部留一条可从左进入的通道，内部玩家目标在右端。预期教学点是先移动箱子对准外层目标，再进入箱子抵达内部目标。这个仅是设计概念，未生成可加载关卡、未验证可解或获胜条件。

## 后续判别实验

1. 在独立复制出的环境中加载各记录并记录起始画面、解锁关系与过关轨迹，以确定真实教程顺序与目标判定。
2. 将 `Button` 和 `PlayerButton` 分别与玩家、非玩家箱子重叠，检验各类占用条件与跨层完成条件。
3. 在一个最小自制 level 中只改变进入方向、目标箱尺寸及内部边界可通行位置，记录相应入口映射与失败后动作优先级。
