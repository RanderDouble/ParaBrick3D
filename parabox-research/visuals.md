# 视觉、输入与递归渲染研究

## 样本和证据

目标为原始安装目录 `Patrick's Parabox/Patrick's Parabox_Data/Managed/Assembly-CSharp.dll`，256000 字节，SHA-256 `907cbd6a550611549ef2f4de3f97ec1842a9a024b1e96430f1d6b710c20ee9aa`，PE32 i386 标记的 Mono/.NET 托管 DLL；MVID `1100b4f2-24d9-4548-b385-602613b8f400`。i386 是 PE 声明，不能据此断言实际 Unity 进程为 32 位。本记录均为 REA 静态元数据及 CIL，不是运行时观测；原游戏未修改。证据包为 `visuals-evidence.json`，主记录 `ev_c4f44ae4825f22533c9bf10b750209d9fbe908ab71cfe9e5d7e3082ac3e8a095`；它覆盖 93 个类型、564 个方法、1336 个字段，方法体仅限文件中可解码的 CIL。以下 `0x06...` 为此 DLL 内的 MethodDef token，`0x04...` 为 FieldDef token，均非文件偏移、VA 或运行时地址，只对上述哈希/MVID 有效。

## 推箱动画

**静态事实。** `Block` 同时持有格坐标 `xpos/ypos`、`Moving`、`AnimT/AnimLength`、绘制偏移的当前/起始/目标值以及 X/Y 缩放（字段 `0x040001c9`–`0x0400021e`）。其方法 `UpdateAnimation` (`0x060000c4`)、`DoBasicOffsetsLerp` (`0x060000c8`)、`DoLerp` (`0x060000c9`)、`DoSquishLerp` (`0x060000ca`) 和 `StopMoving` (`0x060000cb`) 与这些状态对应；存在独立投影方法 `Projection.DoNudgeAnim`、`DoBumpAnim`、`DoSquishInPlace`，绘制侧还有 `Draw.SquishySlideX/Y`。格状态和视觉状态使用独立字段。`UpdateAnimation` 的 `IL_0000–0017` 仅在 `Moving` 且调用者传入的更新开关为真时加上 `Time.deltaTime`，`IL_001c–005a` 在 `AnimT > AnimLength` 时通常调用 `StopMoving`，`JUMP_IN` 路径单独处理。来源：`ev_46740cfd76414780770adaeef3dbbc7d28a646b96d7996d90ad905070cb82baf`、`ev_98a8d121cb97ba372df991febe6238331fd528405afc9c55da8f1796ef32edca`。

**可直接读取的常量。** `Projection.SlideLength=0.1`、`TransferLength=0.2`、`EnterSkipLength=0.25`、`PossessLength=0.33`、`BumpLengthNormal=0.22`、`BumpLengthMulti=0.11`、`UndoSquishLength=0.125`；`Block.NudgeTimeFraction=0.25`、`NudgeDistFraction=0.12`、`BumpDistFraction=0.07`。数值为 float 声明，按语义名称推测时长单位为秒，尚待实际计时验证。`Projection.GetBumpLength` (`0x0600010a`) 的 IL 在 `DrawStyle` 为数值 1 或 2 时直接返回 0；其余路径依某个集合计数小于 4 选择 0.22，否则 0.11（`ev_1a035d02f936351aa1308d4b65796c09500590facc9fcef6205d0de0a4bd1f1a`）。不要把字段 `PossessLength=0.33` 当成实际返回值：`GetPossessLength` (`0x06000109`) 的 IL 直接调用 `GetEnterLength`。

`GetEnterLength` (`0x06000108`，方法体文件偏移 102880) 在 `TUI=1` 或 `TUI_COLOR=2` 返回 0.1（`IL_0000–0015`）。其余模式刷新镜头状态后，`Synced=0` 使用 `EnterLengths[Prefs.EnterSpeedIndex]`，其他镜头模式使用 `EnterLengths[0]`（`IL_0016–0035`）。`GetBumpLength` 的计数来自 `World.FindPlayerBlocks().Count`。

`Projection..cctor` (`0x0600010c`，方法体文件偏移 103000) 的 `IL_0000–0011` 将 FieldDef `0x040003c3` 传给 `RuntimeHelpers.InitializeArray` 后存入 `EnterLengths`。直接读取同一 DLL，FieldRVA 行文件偏移 `0x2e2c6` 给出 Field RID 963、RVA `0x3fe7c`，由 `.text` 的 RVA `0x2000`、原始偏移 `0x200` 换算到文件偏移 `0x3e07c`（PE 首选映像基址 `0x10000000`）。该处 16 字节为 `00 00 00 3f ab aa aa 3e 00 00 80 3e 00 00 40 3f`，按小端 IEEE 754 `float32[4]` 解出 `[0.5, 0.3333333432674408, 0.25, 0.75]`。字节 SHA-256 为 `b1863ef4252497be15689328bd27fea5b7255b6c8c1622af6d6d6f09d701a6f6`，与 FieldDef 元数据名称一致。`IL_0016–003c` 中同索引的显示名依次为 `1x`、`1.5x`、`2x`、`0.66x`。`IL_0041–0052` 从相邻的 `0x040003c2` 初始化界面顺序 `[3, 0, 1, 2]`，该字段的 FieldRVA 行在文件 `0x2e2c0`，字节在 `0x3e06c`。来源为原始 DLL 字节、REA 主记录的 FieldDef/用户字符串，以及 `ev_673df0e64096e69147b3ba73781ccabeb4767fb77ef4c2149fc18b66dce45834`。

**插值曲线。** `Block.DoLerp` (`0x060000c9`，方法体文件偏移 82880) 的 `IL_0001–0048` 对 X/Y 偏移各调用 `Mathf.Lerp(start, 0, t)`、对 X/Y 缩放各调用 `Mathf.Lerp(start, 1, t)`。`ENTER_EXIT` 的 `UpdateAnimation IL_0269–0384` 直接用 `t=AnimT/AnimLength`，经 `DoBasicOffsetsLerp` (`0x060000c8 IL_0000–001a`) 转发，或在刚进入且容器也在进出动画时调整起始偏移/缩放后直调 `DoLerp`。因此该段随输入进度线性插值，容器还在运动时起点会随之变化。

普通移动 `NORMAL=0` 使用 `DoSquishLerp(t, false)`（`UpdateAnimation IL_0246–0264`）。该方法 (`0x060000ca`) 的 `IL_004d–0087` 将起始偏移线性归零，并计算 `q=Util.QuadParabola(t)=4t(1-t)`（`0≤t≤1`，由 `0x06000186 IL_0000–002d` 与 `0x06000184 IL_0000–0008` 展开）。`IL_0088–00dd` 先把起始缩放线性插值到 1，再按方向乘上拉伸 `1+0.1q` 与压缩 `1-0.2q`（轴分支 `IL_00e2–016c`）。水平移动 X 拉伸、Y 压缩，垂直移动对调；在基础缩放为 1 的情况下，中点达到 1.10 和 0.80。`BUMP/BUMP_HALT` 另走 `Util.SmoothStepInOut`（`UpdateAnimation IL_03cd–03f6`）。以上依据主记录中的完整方法体，可用 MethodDef 与 IL 偏移复核。

## 输入与缓冲

**静态事实。** `Controls.Update` (`0x06000017`，方法体文件偏移 5320) 分别写入 `up/down/left/right` 与对应 `upPressed/downPressed/leftPressed/rightPressed`，同时读取 rebindable 和 nonrebindable 两组动作；它还读取 `stickN` 的二维输入，出现 45 和 90 的方向角计算（具体映射与冲突优先级需完整控制流复核）。`Movement` 定义 `WaitForMoveDirChange`、`moveDelayCounter`、`dxLast`、`dyLast` 和 `dirs`，相关入口为 `PlayerMovementLogic` (`0x060000ee`)。来源：`ev_56984fe09c75c46d1bd48aef04f1c3d64435a65a681ea0c70a4b912c576d0668`、`ev_46740cfd76414780770adaeef3dbbc7d28a646b96d7996d90ad905070cb82baf`。

**方向选择与计时。** `PlayerMovementLogic` (`0x060000ee IL_0013–0178`，方法体文件偏移 94208) 每次按上下左右的顺序，将当前按住而尚未在 `dirs` 中的方向追加，移除已释放的方向，并取列表末项。因此最近追加的仍按住方向优先，同一更新中新增多个方向时优先级为右、左、下、上。`IL_019f–020b` 在方向向量改变时清除 `WaitForMoveDirChange`、将计时器设为 1000，且只在 `!World.AnyBlockMoving` 时累加 `Time.deltaTime`，用严格大于 `Prefs.MoveDelay × 0.001` 放行动作。`MoveDelay>500` 时每次先把计时器置零，方向改变分支随后可以覆盖；`Impulse` (`0x060000e0 IL_0000–0017`) 通常重置为零，`QUICK_ANIM` 改为 −0.1。`Prefs.DefaultPrefs` (`0x06000136 IL_001a–0028`) 默认 `EnterSpeedIndex=0`、`MoveDelay=70` 毫秒、`AllowSkippingAnimation=false`。`PlayerMovementLogic IL_029a–02b7` 对上一批还在排队的多人动作施加门控，启用跳过动画时 `IL_033d–036e` 可完成待处理的多人冲量并停止动画；`IL_0429–0442` 保存当前冲量的方向及多人遍历状态。以上为主记录中的 CIL。

**剩余未知。** `dirs` 在此入口追踪当前保持的方向，`multiPlayerQueued` 路径调度同一动作涉及的玩家。动画中完全按下又释放的极短输入能否在其他入口保留，以及设备、帧采样与移动态共同作用下的端到端事件延迟，仍需运行时验证。

## 镜头、深度与配色

### 镜头

- `Draw.UpdateCameraMode` (`0x0600002d IL_0000–00a1`) 从上到下选择 `PerpetualZoomOut=2`（结局或特定关卡）、开发缩屏时的 `Synced=0`（结局仍先判定）、标题或语言启动动画的 `Title=3`、指定关卡的 `SpecificBlock=4`、`QUICK_ANIM` 的 `Gradual=1`，剩余为 `Synced=0`。`DrawBlocks IL_051f–059e` 明确给无限缩放镜头选择 `ZoomOutAnimFocusBlock`，标题选择玩家外层的 `GetExitBlock()`，`SpecificBlock` 选择首个 `SpecialEffect==1` 的块。多人常规路径取 `MultiplePlayerFocusBlock`（`IL_05a3–05b4`）。
- `SetCameraOffset` (`0x0600002e IL_0000–0026`) 跳过 `Title`，其余设 `cameraMoving=true` 并置零 `AnimT`，使用实参时长。在 `Synced/Gradual` 发生实际偏移或缩放变化时重置 `newCamT`，必要时反转 X，组合 `usedX/xScale+dx`、`usedY/yScale+dy` 及 `usedScale * scale`，并写入 `newX/newY/newXS/newYS`（`IL_003a–0106`）。启用跳过动画且上一个 `newCamT` 既非 0 也非 1 时改用 0.25 秒（`IL_010b–014e`）。`Draw.Update` (`0x06000034 IL_0338–03b9`) 将动画计时加上 `deltaTime` 并在结束时夹至 `AnimLength`。`newCamT` 在 `Synced` 按 `deltaTime/AnimLength` 推进，在 `Gradual` 按 `deltaTime/3` 推进，上限为 1。
- 常规构图分支，`DrawBlocks IL_0f95–107d` 取 `t=newCamT`，`Gradual` 通常绘制用 `t=0`，`Prefs.InstantZoom` 则覆盖为 `t=1`。X/Y 各轴缩放采用倒数域线性插值 `1 / Lerp(1/startScale, 1/targetScale, t)`，普通目标缩放使用焦点子关卡的 `CamZoomFactor`，偏移各轴 `Lerp(newOffset, 0, t)`。`IL_107f–10e8` 在水平镜像时反转 X 偏移，并将结果投影为 `screenCenter + offset × 当前投影尺寸`。独立的无限缩放分支在 `IL_0db2–0e46` 用 `startScale^(1-t)`，`t=ZoomOutAnimT/11`，结局分支改用 `/3.25`，以派生的缩放进度插值偏移。以上为 CIL 公式，运行时帧轨迹和特殊状态的完整过渡序列仍待测量。

### 递归绘制

- **硬深度上限。** `Draw.ProcessTicket` (`0x06000086`，方法体文件偏移 57580) 的 `IL_0003–000c` 读取 `DrawTicket.depth`，执行 `ldc.i4.s 15 → blt.s IL_000d → ret`。即深度 15 起整张票据跳过，最大可处理的票据编号为 14。普通子块和幻影分支分别在 `IL_0da7–0dae`、`IL_1427–142e` 写入 `parent.depth + 1`。可见层数还取决于起始深度及裁剪。
- **外层构图和绘制队列。** `Draw.DrawBlocks` (`0x0600004b`，文件偏移 17204) 在 `IL_010c–0147` 将 `numLevelsUp` 默认设为 3，Hub 的 `Area_Reception`、`Area_MultiInfinite` 设为 4，并有标题期归零分支（`IL_014c–0179`）。外层走 `GoOutOneLevel` 并递减剩余层数（`IL_1309–1327`）；其变换在 `0x0600004c IL_0000–00c3` 使用外层格坐标、块绘制偏移、缩放和镜像。`DrawBlocks IL_17b9–17cb` 的处理循环依次调用 `ProcessTicket`、清除裁剪状态、`Dequeue`，取空后退出。`Dequeue` (`0x0600004d IL_0000–0181`) 优先取 `qHighFloor → qStill → qBump → qPhant → qPhantMove → qPhantFace → qMove → qMoveSmall → qPortalMarker → qPossessable → qFace → qInfEffect → qShine → qLev → qInfo → qQuickAnimButtons`。各层级队列内部通过 `Queue.Dequeue` 取出。
- **像素尺寸门槛。** `DrawBlocks IL_0048–00f3` 默认设置块和粒子门槛为 `0.0005 × min(screenWidth, screenHeight)`。`3by3_fun_clone_heist` 改为 `0.013/0.01 × 短边`，并设 `maxDepthMovingBlocks=2`（默认 `-1`）。`infenter_zone_v2` 仅改块门槛为 `0.009 × 短边`。`iii` 对两者均设 `0.003 × 短边` 并打开 `Draw.iii` 分支。块门槛最终以 1 像素保底（`IL_00f8–0107`）。`ProcessTicket IL_00fb–0113`、`IL_08e0–08ea` 表明移动块限制在当前父票据 `depth>2` 时跳过移动子块，静止子块继续处理。`ProcessTicket IL_0143–0161` 按子关卡格数将父矩形分解成格宽/高；`IL_095e–098a` 将格宽/高乘子块绘制缩放，仅当投影宽和高**均小于**块门槛时跳过。粒子使用独立门槛（`IL_04e8–04f2`、`IL_15ab–15b5`）。
- **视口和嵌套裁剪。** `RectOnScreen` (`0x0600003a IL_0000–005c`) 用中心点及半宽/半高检测与屏幕矩形是否严格相交，贴边算在外。`ProcessTicket IL_00be–00fa` 以票据尺寸做视口测试，调用 `DrawThisTicket` 的分支为视口内或 `LevelPortal=6`，之后只有 `BlockBacking=0` 继续展开。普通子块在 `IL_0a0c–0a29` 用尺寸三倍做宽松屏幕剔除，`IL_0a7a–0b13` 再将子块矩形与四边各扩 2 像素的当前裁剪矩形做相交测试；这是入队前的剔除余量。`StackClampTicket` (`0x06000043 IL_0000–00c2`，文件偏移 15776) 用边界 `max(两个下界)`、`min(两个上界)` 形成实际裁剪交集，随后用差值计算宽/高。以上均可在主记录中按 MethodDef 和 IL 偏移复查。

### 配色

`Draw.DrawBlock` (`0x06000059 IL_0038–0089`) 将票据宽高平均值除以屏幕高度得到 `r`，方块截图模式再乘 0.7，然后传给 `ComputeBlockColor`。该方法 (`0x06000058 IL_003a–0094`) 令 `H=(Block.hue+hueOffset) % 1`、`S=Block.sat`，并令 `V=Block.val × 0.9 × (0.5 − 0.25 log₍₂₀₎(r+0.005))`。`IL_0096–00e1` 对无限退出块令 `V×0.55`，其他块按 `cloneIntensity` 为 V 加最多 0.42，S 乘 `Lerp(1,0.76,i)`。胜利时 V 向 `1.5V` 插值（`IL_00e2–0101`）。虽然调用传了 `depth`，这里的基本明暗变化由投影尺寸决定，方法体没有读取该形参。

`Draw.ComputeWallColor` (`0x06000054 IL_0028–00f2`) 使用同一对数因子，V 的基准倍数为 2；`FlatWalls` 时令 `S×1.15`。无限退出墙同样 `V×0.55`，其他墙克隆分支为 V 最多加 0.4、S 最多减至原值的 0.82。`SokobanReferenceColors` 分支覆盖 HSV 为 `(0.85,0.7,1)`。`HSVToRGBGUI` (`0x06000049 IL_0000–0048`) 调用 `Color.HSVToRGB` 后返还 RGB 各除以 2、alpha 为输入值的一半。实际像素还经过纹理及 GUI 绘制，屏幕取色、各关卡原始 HSV 调色盘及最终色彩空间尚未测量。证据为主记录中的方法体，字段表见 `ev_b1b988cdf27a6e505bd918104f1a5eb1c27caee61fc779280ee52057c79228ec`。

## 后续判别实验

1. 用相同固定窗口分辨率录制 60 fps 或更高的滑动、撞墙、进入、退出与短按序列，逐帧核对位移、缩放及事件间隔。
2. 对同一自包含关卡分别改变父盒缩放和窗口短边，核对可见层数何时由像素门槛截断，何时达到票据深度上限。
3. 对同一 HSV 块在不同投影大小下取样，核对明暗公式与纹理、混合、色彩空间对最终像素的影响。
