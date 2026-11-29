# 入口坐标映射：Assembly-CSharp.dll 的静态 CIL

## 身份和证据

原样本：`Patrick's Parabox/Patrick's Parabox_Data/Managed/Assembly-CSharp.dll`，256000 字节，SHA-256 `907cbd6a550611549ef2f4de3f97ec1842a9a024b1e96430f1d6b710c20ee9aa`，PE/CLI，PE 架构 x86，CLR 元数据 `v4.0.30319`，MVID `1100b4f2-24d9-4548-b385-602613b8f400`。本分析未运行游戏。REA 托管成员证据 `ev_4c0dc95e49e934c2f0ced54db5ef30b344f8e7868daee5064d479c423996dfca`，另有 Move 字段证据 `ev_c4c3aa1a34063ac7684c1b58a3d0a2a30844efbfe07580a472d2ff047245a4d1`。路径与 token 均属于此样本；下列 IL 偏移是相对方法体 IL 起点，不是运行时地址。程序集无固定运行时加载基址；方法 RVA 是 PE 映像内坐标。

`Movement.ComputeEnterTargetPos` MethodDef `0x060000e3`，static，签名 `void(Block, Block, int, int, int&, int&)`；方法 RVA `0x17c5c`，方法头文件偏移 `0x15e5c`，627 字节 IL 的 SHA-256 `23ae303219c5600c9e2dd2ce19a73cf77da60417cf65a66792cfe35d9c325e11`。字段和调用均按原 token 保留，完整解码见下文。`AttemptToEnter` MethodDef `0x060000e4` 的 IL SHA-256 `4a9f98288da8ecf0e2d63057acf87af54d5399b8f90508a845da5d854a41eb89`。

## 公式与方向

记参数 `(moving, target, dx, dy, out x, out y)`；这是依调用栈和字段读取得出的角色命名。`W=target.SubLevel.width`，`H=target.SubLevel.height`。先由下述历史链得到浮点比例 `t`，然后若 `dy != 0 && target.TempFlipH` 则 `t = 1 - t`。最终：

- `dx != 0`：`x = dx < 0 ? W-1 : 0`，`y = (int)Mathf.Floor(t * H)`。
- `dx == 0`：`y = dy < 0 ? H-1 : 0`，`x = (int)Mathf.Floor(t * W)`。

因此右移从左边界进入、左移从右边界进入；按坐标数值，`dy>0` 从 y=0 进入，`dy<0` 从 y=H-1 进入。两个分量同时非零时以 dx 分支为准，但最终翻转仍依据 dy；两者均零时走第二分支。调用方是否总传单位轴向向量尚未证明。

初值 `t=0.5f`、`first=true`，按 `Movement.moves` 枚举顺序，只处理 `move.block == moving`。对于 `moveType == 2`：若 `dx != 0` 则令 `i=fromY, N=fromLevel.height`，否则若 `dy != 0` 则令 `i=fromX, N=fromLevel.width`；有对应轴时，`first` 为真使用 `(float(i)+0.5f)/float(N)`，否则使用 `Mathf.Lerp(float(i)/N, float(i+1)/N, t)`。即使没有方向轴也置 `first=false`。之后独立判断：若 `dy != 0 && fromLevelBlock.FlipH` 则 `t=1-t`。这一步使用 **FlipH** 而非 TempFlipH。

对于 `moveType == 1`：先在 `dy != 0 && toLevelBlock.TempFlipH` 时执行 `t=1-t`。然后若 `dx != 0` 使用 `i=toY, N=toLevel.height`，否则若 `dy != 0` 使用 `i=toX, N=toLevel.width`；有对应轴时 `t=Mathf.InverseLerp(float(i)/N, float(i+1)/N, t)`。其它 moveType 忽略；这些历史移动与最终进入方向不必相同。这里保持 Unity 方法调用本身，避免把数学等式当作逐位浮点等价实现。

证明：IL_0035–IL_0143 按数值 2、first、方向、格中心和 `Lerp` 分支更新；IL_0143–IL_0199 的十进制偏移 325–409 执行类型 1 的翻转与边界计算，随后 IL 偏移 412/476 调用 `InverseLerp`；偏移 510–528 是目标临时翻转；偏移 544–626 将乘积传给 `Mathf.Floor` 并写两个输出。下方逐条 IL 用十六进制标签，分支目标同样是方法内十六进制偏移。

无相关历史记录时 t=0.5，长度 `N=2k` 得 `floor(N/2)=k`；如 N=4 为索引 2，N=6 为 3。若 `N=2k+1` 则落在 k。此默认值不是 `(N-1)/2` 的整数除法；任何历史链或翻转都可能改变 t。数学模型中 `Lerp(i/N,(i+1)/N,t)` 把局部比例送入格 i，`InverseLerp` 在标准 Unity 实现下执行相反的区间归一化并夹紧；实际边界精度、夹紧和相等端点行为依赖此游戏附带 UnityEngine 中实现，此处未验证该外部程序集。特别是 t=1 时直算 `Floor(N)` 为 N，本方法没有显式把它钳到 N-1；不能单凭此方法断言调用方永不传入端点或会接受该坐标。计算采用 CIL `conv.r4` 与 Unity API，靠近整数边界时应保留单精度运行时语义，勿仅用有理数化简代替。

## 调用点与翻转

`AttemptToEnter` 在 IL_0028–IL_0046 测试第二个 Block (`target`) 的 `TempFlipH`；为真时将第五个参数（调用中传作 dx）乘以 -1，反转第一个 Block (`moving`) 的 `TempFlipH` 并将局部标志置 1。IL_0047–IL_0051 随后按 `moving,target,dx,dy,&local1,&local2` 压栈调用 `0x060000e3`。因此水平方向翻转发生在坐标计算之前；函数内部对于竖向边坐标的比例翻转仍是独立步骤。此结论直接来自 CIL，未声称游戏运行轨迹已经验证。

主要 token：`0x04000280` Movement.moves；`0x04000489` Move.block；`0x0400048a` moveType；`0x0400048b` fromLevel；`0x0400048c` fromLevelBlock；`0x0400048d/8e` fromX/fromY；`0x0400048f/90` toLevel/toLevelBlock；`0x04000491/92` toX/toY；`0x04000493/94` dx/dy；`0x04000253/254` Level.width/height；`0x040001c8` Block.SubLevel；`0x040001cf` FlipH；`0x040001d0` TempFlipH。调用：`0x0a00002a` Mathf.Lerp，`0x0a0000ce` Mathf.InverseLerp，`0x0a0000a6` Mathf.Floor。数值 1、2 的枚举名尚未独立核实，报告保留数值。

## 完整方法 CIL

以下是 REA 文件支持的方法体全部 252 条 CIL 指令。token 操作数和分支坐标原样保留；branch 的十进制值转换为十六进制 IL 标签。该转录不是机器码，不依赖映像加载基址。

```il
IL_0000: ldc.r4         0.5
IL_0005: stloc.0        
IL_0006: ldc.i4.1       
IL_0007: stloc.1        
IL_0008: ldsfld         0x04000280
IL_000d: callvirt       0x0a00012a
IL_0012: stloc.3        
IL_0013: br             IL_01e2
IL_0018: ldloca.s       3
IL_001a: call           0x0a00012b
IL_001f: stloc.s        4
IL_0021: ldloc.s        4
IL_0023: ldfld          0x04000489
IL_0028: ldarg.0        
IL_0029: bne.un         IL_01e2
IL_002e: ldloc.s        4
IL_0030: ldfld          0x0400048a
IL_0035: ldc.i4.2       
IL_0036: bne.un         IL_0138
IL_003b: ldloc.1        
IL_003c: brfalse.s      IL_0090
IL_003e: ldloc.s        4
IL_0040: ldfld          0x04000493
IL_0045: brfalse.s      IL_0066
IL_0047: ldloc.s        4
IL_0049: ldfld          0x0400048e
IL_004e: conv.r4        
IL_004f: ldc.r4         0.5
IL_0054: add            
IL_0055: ldloc.s        4
IL_0057: ldfld          0x0400048b
IL_005c: ldfld          0x04000254
IL_0061: conv.r4        
IL_0062: div            
IL_0063: stloc.0        
IL_0064: br.s           IL_008c
IL_0066: ldloc.s        4
IL_0068: ldfld          0x04000494
IL_006d: brfalse.s      IL_008c
IL_006f: ldloc.s        4
IL_0071: ldfld          0x0400048d
IL_0076: conv.r4        
IL_0077: ldc.r4         0.5
IL_007c: add            
IL_007d: ldloc.s        4
IL_007f: ldfld          0x0400048b
IL_0084: ldfld          0x04000253
IL_0089: conv.r4        
IL_008a: div            
IL_008b: stloc.0        
IL_008c: ldc.i4.0       
IL_008d: stloc.1        
IL_008e: br.s           IL_010e
IL_0090: ldloc.s        4
IL_0092: ldfld          0x04000493
IL_0097: brfalse.s      IL_00d0
IL_0099: ldloc.s        4
IL_009b: ldfld          0x0400048e
IL_00a0: conv.r4        
IL_00a1: ldloc.s        4
IL_00a3: ldfld          0x0400048b
IL_00a8: ldfld          0x04000254
IL_00ad: conv.r4        
IL_00ae: div            
IL_00af: ldloc.s        4
IL_00b1: ldfld          0x0400048e
IL_00b6: ldc.i4.1       
IL_00b7: add            
IL_00b8: conv.r4        
IL_00b9: ldloc.s        4
IL_00bb: ldfld          0x0400048b
IL_00c0: ldfld          0x04000254
IL_00c5: conv.r4        
IL_00c6: div            
IL_00c7: ldloc.0        
IL_00c8: call           0x0a00002a
IL_00cd: stloc.0        
IL_00ce: br.s           IL_010e
IL_00d0: ldloc.s        4
IL_00d2: ldfld          0x04000494
IL_00d7: brfalse.s      IL_010e
IL_00d9: ldloc.s        4
IL_00db: ldfld          0x0400048d
IL_00e0: conv.r4        
IL_00e1: ldloc.s        4
IL_00e3: ldfld          0x0400048b
IL_00e8: ldfld          0x04000253
IL_00ed: conv.r4        
IL_00ee: div            
IL_00ef: ldloc.s        4
IL_00f1: ldfld          0x0400048d
IL_00f6: ldc.i4.1       
IL_00f7: add            
IL_00f8: conv.r4        
IL_00f9: ldloc.s        4
IL_00fb: ldfld          0x0400048b
IL_0100: ldfld          0x04000253
IL_0105: conv.r4        
IL_0106: div            
IL_0107: ldloc.0        
IL_0108: call           0x0a00002a
IL_010d: stloc.0        
IL_010e: ldloc.s        4
IL_0110: ldfld          0x04000494
IL_0115: brfalse        IL_01e2
IL_011a: ldloc.s        4
IL_011c: ldfld          0x0400048c
IL_0121: ldfld          0x040001cf
IL_0126: brfalse        IL_01e2
IL_012b: ldc.r4         1
IL_0130: ldloc.0        
IL_0131: sub            
IL_0132: stloc.0        
IL_0133: br             IL_01e2
IL_0138: ldloc.s        4
IL_013a: ldfld          0x0400048a
IL_013f: ldc.i4.1       
IL_0140: bne.un         IL_01e2
IL_0145: ldloc.s        4
IL_0147: ldfld          0x04000494
IL_014c: brfalse.s      IL_0164
IL_014e: ldloc.s        4
IL_0150: ldfld          0x04000490
IL_0155: ldfld          0x040001d0
IL_015a: brfalse.s      IL_0164
IL_015c: ldc.r4         1
IL_0161: ldloc.0        
IL_0162: sub            
IL_0163: stloc.0        
IL_0164: ldloc.s        4
IL_0166: ldfld          0x04000493
IL_016b: brfalse.s      IL_01a4
IL_016d: ldloc.s        4
IL_016f: ldfld          0x04000492
IL_0174: conv.r4        
IL_0175: ldloc.s        4
IL_0177: ldfld          0x0400048f
IL_017c: ldfld          0x04000254
IL_0181: conv.r4        
IL_0182: div            
IL_0183: ldloc.s        4
IL_0185: ldfld          0x04000492
IL_018a: ldc.i4.1       
IL_018b: add            
IL_018c: conv.r4        
IL_018d: ldloc.s        4
IL_018f: ldfld          0x0400048f
IL_0194: ldfld          0x04000254
IL_0199: conv.r4        
IL_019a: div            
IL_019b: ldloc.0        
IL_019c: call           0x0a0000ce
IL_01a1: stloc.0        
IL_01a2: br.s           IL_01e2
IL_01a4: ldloc.s        4
IL_01a6: ldfld          0x04000494
IL_01ab: brfalse.s      IL_01e2
IL_01ad: ldloc.s        4
IL_01af: ldfld          0x04000491
IL_01b4: conv.r4        
IL_01b5: ldloc.s        4
IL_01b7: ldfld          0x0400048f
IL_01bc: ldfld          0x04000253
IL_01c1: conv.r4        
IL_01c2: div            
IL_01c3: ldloc.s        4
IL_01c5: ldfld          0x04000491
IL_01ca: ldc.i4.1       
IL_01cb: add            
IL_01cc: conv.r4        
IL_01cd: ldloc.s        4
IL_01cf: ldfld          0x0400048f
IL_01d4: ldfld          0x04000253
IL_01d9: conv.r4        
IL_01da: div            
IL_01db: ldloc.0        
IL_01dc: call           0x0a0000ce
IL_01e1: stloc.0        
IL_01e2: ldloca.s       3
IL_01e4: call           0x0a00012f
IL_01e9: brtrue         IL_0018
IL_01ee: leave.s        IL_01fe
IL_01f0: ldloca.s       3
IL_01f2: constrained.   0x1b000025
IL_01f8: callvirt       0x0a00000a
IL_01fd: endfinally     
IL_01fe: ldarg.3        
IL_01ff: brfalse.s      IL_0211
IL_0201: ldarg.1        
IL_0202: ldfld          0x040001d0
IL_0207: brfalse.s      IL_0211
IL_0209: ldc.r4         1
IL_020e: ldloc.0        
IL_020f: sub            
IL_0210: stloc.0        
IL_0211: ldarg.s        4
IL_0213: ldc.i4.0       
IL_0214: stind.i4       
IL_0215: ldarg.s        5
IL_0217: ldc.i4.0       
IL_0218: stind.i4       
IL_0219: ldarg.1        
IL_021a: ldfld          0x040001c8
IL_021f: stloc.2        
IL_0220: ldarg.2        
IL_0221: brfalse.s      IL_024b
IL_0223: ldarg.2        
IL_0224: ldc.i4.0       
IL_0225: bge.s          IL_0234
IL_0227: ldarg.s        4
IL_0229: ldloc.2        
IL_022a: ldfld          0x04000253
IL_022f: ldc.i4.1       
IL_0230: sub            
IL_0231: stind.i4       
IL_0232: br.s           IL_0238
IL_0234: ldarg.s        4
IL_0236: ldc.i4.0       
IL_0237: stind.i4       
IL_0238: ldarg.s        5
IL_023a: ldloc.0        
IL_023b: ldloc.2        
IL_023c: ldfld          0x04000254
IL_0241: conv.r4        
IL_0242: mul            
IL_0243: call           0x0a0000a6
IL_0248: conv.i4        
IL_0249: stind.i4       
IL_024a: ret            
IL_024b: ldarg.3        
IL_024c: ldc.i4.0       
IL_024d: bge.s          IL_025c
IL_024f: ldarg.s        5
IL_0251: ldloc.2        
IL_0252: ldfld          0x04000254
IL_0257: ldc.i4.1       
IL_0258: sub            
IL_0259: stind.i4       
IL_025a: br.s           IL_0260
IL_025c: ldarg.s        5
IL_025e: ldc.i4.0       
IL_025f: stind.i4       
IL_0260: ldarg.s        4
IL_0262: ldloc.0        
IL_0263: ldloc.2        
IL_0264: ldfld          0x04000253
IL_0269: conv.r4        
IL_026a: mul            
IL_026b: call           0x0a0000a6
IL_0270: conv.i4        
IL_0271: stind.i4       
IL_0272: ret            
```

## 调用方相关 CIL

```il
IL_0026: ldc.i4.0       
IL_0027: stloc.0        
IL_0028: ldarg.1        
IL_0029: ldfld          0x040001d0
IL_002e: brfalse.s      IL_0047
IL_0030: ldarg.s        5
IL_0032: ldc.i4.m1      
IL_0033: mul            
IL_0034: starg.s        5
IL_0036: ldarg.0        
IL_0037: ldarg.0        
IL_0038: ldfld          0x040001d0
IL_003d: ldc.i4.0       
IL_003e: ceq            
IL_0040: stfld          0x040001d0
IL_0045: ldc.i4.1       
IL_0046: stloc.0        
IL_0047: ldarg.0        
IL_0048: ldarg.1        
IL_0049: ldarg.s        5
IL_004b: ldarg.s        6
IL_004d: ldloca.s       1
IL_004f: ldloca.s       2
IL_0051: call           0x060000e3
IL_0056: ldnull         
```
