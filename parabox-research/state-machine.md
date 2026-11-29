# 递归移动、边界、环与撤销：静态证据

## 样本与方法

研究对象是 [Assembly-CSharp.dll](</home/rander/Project/Lab/CG/Final/Patrick's Parabox/Patrick's Parabox_Data/Managed/Assembly-CSharp.dll>)，256000 字节，SHA-256 `907cbd6a550611549ef2f4de3f97ec1842a9a024b1e96430f1d6b710c20ee9aa`，MVID `1100b4f2-24d9-4548-b385-602613b8f400`。REA 判断为 PE32、CLI IL-only、Unity Mono、托管架构 AnyCPU；DLL 本身没有 CLI 入口点，PE 的 x86 标记不代表游戏进程必为 32 位。证据 `ev_496b3e23cca8baf76fea342c3da042d8a12c26c43c00a82fa7ed6affceb76cfc`、`ev_c4f44ae4825f22533c9bf10b750209d9fbe908ab71cfe9e5d7e3082ac3e8a095`。未运行游戏，结论来自 CIL、元数据及随包说明；未改动游戏。程序集与成员的完整父级证据见 [state-machine-evidence.json](</home/rander/Project/Lab/CG/Final/parabox-research/state-machine-evidence.json>)。下文引用的字段和 `InBounds` 视图可用该父级证据重新查询。

以下 `IL+N` 是相应方法体内 CIL 指令偏移；RVA 相对该 DLL 的 PE 声明基址 `0x10000000`，文件偏移从 DLL 文件开头计算。MethodDef token 仅对上述哈希和 MVID 有效。REA 文件偏移指向方法头。另从原始 DLL 提取 `Level`、`Movement`、`UndoManager` 三个类型的 45 个方法的 CIL 字节，逐项核对了 REA `il_sha256`。运行时实际加载地址未采集。

## 状态表示与边界

`Level` 有 `width`、`height`、二维 `blocks`、`floors`，以及引用此内部关卡的多个 block、无限进出记录。`Movement.Move` 保存对象、源/目的 level 与对应 level block、源/目的坐标、方向及无限进出相关字段。参考 `ev_b6ba55a9873a3b447ab9b7658ff07dc02b6bd79f9519f75a84ec7167f0769171`。这种结构需要把关卡身份和所在引用对象都保留：一个 level 可以被多个引用指向；单纯 `(x,y)` 或只用一棵父子树不足以表示这些关系。

`Level.InBounds`（token `0x060000dd`、RVA `0x16c15`、文件偏移 `0x14e15`）的完整 29 字节 CIL 明确实现 `0 <= x < width && 0 <= y < height`，参见 `ev_8d6b85345834ae56e4364e669ba1bfcae28cf37e7c96bb81a262f426538ae920`。`Movement.AttemptToMoveToSpot` 在 IL+1107 调用 `InBounds`，在 IL+1191 调用 `AttemptToExit`；调用顺序可确认，全部分支条件仍需更细验证。

随包[关卡格式说明](</home/rander/Project/Lab/CG/Final/Patrick's Parabox/extras/custom_levels_documentation.html#L221>)第 225–227 行定义可配置的 `attempt_order push,enter,eat,possess`，Priority 区可使用 `enter,eat,push,possess`，以及 `shed`、`inner_push` 选项。第 234–263 行说明 `Block` 有内部子对象，`Ref` 按 ID 引用别处定义的 Block，另带 `exitblock`、`infexit/infexitnum` 与 `infenter/infenternum/infenterid`。这些是格式语义，不足以单独证明每个求解分支。

## 一次移动和递归

下列调用均为程序集静态 CIL 中直接调用，引用 `ev_c4f44ae4825f22533c9bf10b750209d9fbe908ab71cfe9e5d7e3082ac3e8a095`：

1. `Movement.Impulse`（`0x060000e0`，RVA `0x16e34`）调用 `ResetAttemptState`（IL+84）、`AttemptToSlide`（IL+274），成功路径附近调用 `UndoManager.TurnCompleted`（IL+607）；另有碰撞动画路径。单次输入与多角色的准确提交条件仍待运行验证。
2. `AttemptToSlide`（`0x060000e2`，RVA `0x17b2c`）IL+190 调用 `PushMove`，IL+286 调用 `AttemptToMoveToSpot`。`AttemptToMoveToSpot`（`0x060000e1`，方法头文件偏移 `0x15404`）又在 IL+1055 调用 `AttemptToSlide`、IL+1191 调用 `AttemptToExit`，并在多处调用 `PopMove`，构成有显式候选栈的递归搜索。
3. `AttemptToEnter`（`0x060000e4`，方法头文件偏移 `0x160f8`）调用 `ComputeEnterTargetPos`（IL+81），再在 IL+336 压入 move、IL+435 调用 `AttemptToMoveToSpot`。`ComputeEnterTargetPos` 使用 `Lerp`、`InverseLerp` 和 `Floor`，说明跨层落点涉及映射和取整；末端坐标公式及镜像分支见下表，逐层比例传播另有专项静态推导。
4. `AttemptToExit`（`0x060000e5`，方法头文件偏移 `0x162d4`）调用 `GetInfExitBlock`，可调用 `CreateInfExitZone`、`GetExitBlock`，随后通过 `PushMove` 和 `AttemptToMoveToSpot` 或 `AttemptToSlide` 继续。普通出界并非必然阻挡：该方法的存在及其调用链明确区分出界后尝试跨层的路径，具体条件未完整判定。
5. `PushMove` 调用 `List.Add`，`PopMove` 根据列表计数调用 `RemoveAt`；`AttemptToMoveToSpot` 的多个失败分支调用 `PopMove`。`ResolveMove` 的 IL+382/558 调用 `UndoManager.RegisterMove`。这是候选搜索栈和提交到撤销记录的不同层次；目前尚未证明所有失败路径都完全无副作用。

## 环和无限区域

`ResetAttemptState`（`0x060000df`，方法头文件偏移 `0x14f88`）的 IL+29/35 和 IL+41/47 分别将 `InfExitUnwinding`、`InfEnterUnwinding` 清零，将对应 `UnwindTo` 设为 -1；IL+53/59 清除预览和检测标志。`AttemptToMoveToSpot` 在 IL+245–266 设置出口展开状态及回退目标并弹出候选，在 IL+393–414 对入口做类似处理；IL+1213–1260 检查出口回退状态和目标栈深度并清理状态。此证据说明实现显式检测/传播无限进出展开状态，不能将遇到重复节点一律视为墙。具体何种位置与方向组合构成重复，以及每一处优先级仍未完成证明。

`AttemptToMoveToSpot` 还访问 `Level.firstInfExitDX`（IL+224、1129、1148），`AttemptToExit` 处理无限出口和预览；字段名称与指令支持方向参与处理，但尚不足以断言完整判环键为 `(level, direction)`。图结构必须允许自引用和多层循环，测试应包括自环、两节点环、相同 level 不同进入方向、出口/入口度数不同及预览与实际移动一致性。

## 撤销和重做

`UndoManager` 有 `CurrentTurn`、`past`、`future`，`Turn` 包含 moves、playerSwitches、镜头翻转、动画长度、无限区域变化、步数等；`UndoManager.Move` 保存 block、源/目的 level、坐标、水平翻转、方向等，见 `ev_b6ba55a9873a3b447ab9b7658ff07dc02b6bd79f9519f75a84ec7167f0769171`。不要将移动记录简化成仅坐标：跨层和镜像状态需要保留。

`TurnCompleted`（`0x06000176`，方法头文件偏移 `0x1f9d0`）IL+20 清空 future，IL+35 将 CurrentTurn 压入 past，IL+47 调用 `DoRedo`，然后新建 Turn。`Undo`（`0x0600016a`）包含栈 Pop/Push 和 `DoUndo` 调用，`Redo`（`0x0600016b`）对应调用 `DoRedo`；`DoUndo`、`DoRedo` 均调用 `Movement.MoveBlock`，随后重算 block 列表、胜利条件、玩家和无限出口预览。证据为上述完整方法及调用边；未验证复杂多角色、重启、动画分支的逐项执行次序，因此切勿假设只需反转对象坐标即可。

## 可转写为 C++ 的行为约束

以下按 DLL 中可直接核对的分支整理。用稳定 `BlockId` 和 `LevelId` 表示对象身份，用有符号整数保存方向和网格坐标。候选栈记录 `Slide=0`、`Enter=1`、`Exit=2`，动作顺序列表按 `Push=0`、`Enter=1`、`Eat=2`、`Possess=3` 分派。枚举常量出自 CIL 元数据，分派见 `AttemptToMoveToSpot` IL+2084–2315。各动作在返回成功时短路；全失败时在 IL+2306 弹出当前候选。

| 分支 | CIL 证据与行为约束 |
| --- | --- |
| 空目标格 | `AttemptToMoveToSpot` IL+1353–1535：检查占用后检查地板。若地板是 `LevelPortal=2`，只有该方块是玩家且 portal 已解锁才走成功分支。反例：无方块的目标格仍可拒绝移动。 |
| 推箱 | `Movement` 闭包 `b__0`，token `0x0600020a`、RVA `0x281a4`、方法头文件偏移 `0x263a4`，IL+0–42 检查内推链和无限进入回退标志，随后递归尝试滑动目标对象，成功才在 IL+80 注册当前对象的移动。 |
| 进入与吞入 | `b__2`（`0x0600020b`、RVA `0x2820c`、文件偏移 `0x2640c`）IL+0–47 对目标的内部 level 递归尝试进入；`b__3`（`0x0600020c`、RVA `0x28390`、文件偏移 `0x26590`）IL+0–73 要求双方都有内部 level，以反向向量尝试让目标进入移动者。反例：`Eat(A,B,d)` 在参数上是 `Enter(B,A,-d)`，不是 `Enter(A,B,d)` 的同义项；吞入成功后还有移动者自身落位。 |
| 入口投影末端 | `ComputeEnterTargetPos`（`0x060000e3`、RVA `0x17c5c`、文件偏移 `0x15e5c`）从 `t=0.5` 开始，遍历当前候选栈转换比例。IL+510–528 在 `dy != 0 && destination.TempFlipH` 时取 `1-t`。IL+544–626 给出横向落点 `(dx>0 ? 0 : width-1, floor(t*height))`，纵向落点 `(floor(t*width), dy>0 ? 0 : height-1)`；调用前的入口镜像还可取反 `dx` 并切换移动者 `TempFlipH`（`AttemptToEnter` IL+38–81）。反例：宽 5、高 2 的盒子上，`t=0.65` 时横向落在行 1，纵向落在列 3。若纵向镜像，列改为 1。以上将 `t` 作为末端投影输入，逐层传播的静态推导见 [entry-mapping.md](</home/rander/Project/Lab/CG/Final/parabox-research/entry-mapping.md>)，端点边界仍待运行验证。 |
| 普通出口 | `AttemptToExit` IL+9–95：`infExitNum=-1` 走 `GetExitBlock`，其余走 `GetInfExitBlock`，可创建对应区域。在 IL+158–176，以出口对象坐标加方向得到外侧目标。反例：即使两个引用共享一个内部 level，出界目标仍取决于其选中的出口对象及该对象坐标。 |
| 出口环 | `AttemptToMoveToSpot` IL+123–290：当前帧为 Exit 时，按候选栈正序查找**同一 block、同为 Exit、同一 fromLevel、同 dx** 的旧帧，还要求 `dx == fromLevel.firstInfExitDX` 或 `fromLevel.width == 1`。设置 `unwindTo=旧帧索引-1`，弹栈并返回失败；出界处理 IL+1213–1308 仅在 `top==unwindTo` 时清除标志并递增出口编号重试，从普通出口 `-1` 开始，最多 20 次编号递增后取消。反例：相同 level 和方向但换一个移动对象，不能通过这条重复条件；同一对象上下移动时也不能凭空增加对 `dy` 的相等要求。 |
| 入口环 | `AttemptToMoveToSpot` IL+292–434：当前帧为 Enter 时，重复要求**同一 block、同为 Enter、同一 toLevel、同 toX 和 toY**，该比较没有方向条件。`b__19_1`（`0x06000210`、RVA `0x28938`、文件偏移 `0x26b38`）IL+0–43 仅在 `top==unwindTo` 时清标志；`b__2`、`b__3` 的后续路径按编号取得或创建无限入口并尝试进入，各有 10 次计数上限。反例：同一对象同一 level 不同落点，不能只按 level 检测；同一落点方向变化也不能擅自避开这条检测。 |
| 有界处理 | `AttemptToMoveToSpot` IL+50–99 检查 `moves.Count > 200`，触发时设置 `CancelAllMovement` 并返回。200 与 201 应分别测试；这是该方法的候选列表阈值。 |
| 提交和撤销 | `DoUndo` IL+69–138、`DoRedo` IL+91–146 均直接使用列表的正向枚举器；撤销写 `from`，重做写 `to`。`MoveBlock`（`0x060000e9`，RVA `0x18414`，文件偏移 `0x16614`）IL+0–126 只在旧格仍指向本对象时清除旧格，然后改所属 level、坐标并写目标格。反例：对象甲原在格 1、乙原在格 2，甲写入格 2 后乙搬到格 3，若乙无条件清空格 2 会删除甲；交换位置也需要测此条件。 |

上表的 `TempFlipH`、预览、内推和吞入路径都可能涉及试探期状态，当前没有证据支持把整份静态模型视为逐行为等价实现。使用临时状态和显式提交是独立实现的可选设计；若目标是与样本行为逐项比较，需要补上实际轨迹。由于本任务交付的是证据分析，示例只以分支条件与可检验反例呈现。

## 编辑器随包证据

[parabox_editor_project.zip](</home/rander/Project/Lab/CG/Final/Patrick's Parabox/extras/parabox_editor_project.zip>) SHA-256 `d81bf26c3b22e5d1fce5d7246755469ef694d351e7fc7ab2349798f3029126d2`，REA `ev_1fd5ed0d98ec7c587b555685bb5f6519b48fa586a8d027014c360dbffeca0cd8` 及其目录视图 `ev_068d8a1627da7a718f6d6001173b6bf0081c7606d13bdcefa203afceda5524bd` 完整列出 118 个 occurrence（含根）。`Assets/Code` 中可见编辑器导入、导出、场景和引用代码，目录没有 `Movement.cs` 或 `UndoManager.cs`。根目录的 `iiexit_intro.txt`、`infenter_line.txt`、`order_elbow_push.txt` 和 `hungry_flip.txt` 可分别作为样本行为验证的输入候选，输入输出尚未在游戏执行中记录。

## 待验证的可区分测试

- 空地、墙、普通箱、箱内空位分别以单步输入观察源/目标 level、网格、动作次序，验证优先级与所有失败分支回滚。
- 宽高不同的嵌套关卡从四方向进入和退出，比较落点与 `ComputeEnterTargetPos` 的 `Lerp`/`InverseLerp`/`Floor`，包括水平镜像与边角。
- 自引用、两个 level 互相引用以及不同方向重复进入，记录无限进出编号、栈深与最终落点，区分环检测与展开规则。
- 对普通推箱、跨层、多对象联动、无限区域、镜像、角色切换逐一执行移动→撤销→重做，比较全部对象位置、朝向、所属 level、玩家、步数与胜利状态；撤销后走新一步确认 redo 栈行为。

本环境未找到 `ilspycmd`、`monodis`、`dotnet`；未获得 C# 反编译或运行时轨迹。技能所指 sample/casefile 脚本在指定安装路径缺失；样本身份及证据以本报告和 REA 导出留存。