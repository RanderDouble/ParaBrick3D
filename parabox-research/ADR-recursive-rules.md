# 递归规则边界 ADR（研究目录草案）

状态：教学子集决定；原版全行为兼容待差分。对应项目 ADR 0003 与 0005。

## 决定

- 世界状态分离房间定义、箱实例及位置；一个房间可有多个引用，玩法对象不可按房间 ID 隐式复制。每间房通过 `exit_box` 指定一个出口实例，根房间没有出口。它是教学子集简化，原版另有 GetExitBlock 和无限区域选择。
- 单方向输入依次试推碰撞箱，再尝试进入该箱。每次移动在临时状态搜索，失败丢弃；成功按整轮原子提交并保留前后状态记录。墙、越界且无出口、被占据且无成功路径均阻挡。箱允许不可移动以表达教学关卡中的固定入口。
- 横向进入子房间的相对边界 `x=0/width-1`，`y=floor(t*height)`；纵向进入 `y=0/height-1`，`x=floor(t*width)`。首次 `t=0.5`，偶数 `N` 为零基 `N/2`。路径上同一实体的进出事件按 [entry-mapping.md](entry-mapping.md) 合成 t，并考虑水平翻转。`t=1` 导致边界外结果时教学子集判失败；该拒绝是项目选择。
- 跨越出口时选当前房间的 `exit_box`，从出口实例所在父房间邻格继续递归推挤；传递镜像方向和实体镜像状态。
- 自引用循环：对教学子集的同一实体、状态类别和目标记录路径去重，候选栈上限 200，失败回滚。原版 Enter/Exit 有不同的判环键、展开编号和 200 阈值的严格大于比较，见 [state-machine.md](state-machine.md)。当前实现不模拟无限入口/出口，也不宣称与原版的复杂环一致。
- Undo 记录每个移动对象的源和目的 Spot，整轮处理。原版使用更丰富的 turn/move 原子记录，还包含玩家切换、无限区域和镜像状态。

## 参考实现

[PushSolver.hpp](PushSolver.hpp) 是 C++20 的教学子集，约 160 行。它支持普通连推、进出房间、比例继承、镜像、保守环终止及原子撤销；不实现 eat/possess、无限区、门户、玩家切换、胜利逻辑、动画和原版全部出口分支。代码把选定出口和箱体可移动性作为输入。其正常出口后的翻转传播和复杂嵌套比例需要与原版轨迹进一步差分，因此该实现是可验证项目设计，而非逐指令复刻。

```sh
g++ -std=c++20 -Wall -Wextra -Wconversion -Werror test_push_solver.cpp -o /tmp/parabox-test
/tmp/parabox-test
```

在 Clang 22.1.8 上执行 UBSan 检查的命令如下。因为这份代码使用有符号整数 ID，Clang 编译时关闭了符号转换警告，其余启用的警告仍视为错误。所有用例通过，UBSan 未报告未定义行为。

```sh
test_binary=$(mktemp /tmp/parabox-ubsan.XXXXXX)
clang++ -std=c++20 -Wall -Wextra -Wconversion -Wno-sign-conversion -Werror \
  -fsanitize=undefined -fno-sanitize-recover=undefined -g \
  test_push_solver.cpp -o "$test_binary" && "$test_binary"
```

测试覆盖普通多箱、四方向偶数边入口、出口推动、历史比例、水平镜像、阻挡回滚、进出自环、深度保护与撤销重做。未执行原版，不等于验证原版同一轨迹；由 `MoveDelay`、动画时间、首次按键等产生的帧序也不属于这个离散求解器。
