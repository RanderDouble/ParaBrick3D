# 0007: 递归推箱规则教学子集边界

Status: accepted (teaching subset; full original parity deferred)

对应项目 [ADR 0003](0003-json-dual-layer-and-obj-io.md) 与 [ADR 0005](0005-fbo-recursive-portal-rendering.md)，由 [parabox-research/ADR-recursive-rules.md](../../parabox-research/ADR-recursive-rules.md) 正式提升。

## Context
通过 `morluto/rea` 对 *Patrick's Parabox* 的静态 CIL 分析（详见 `parabox-research/` 下的 `state-machine.md`、`entry-mapping.md`、`input.md`、`visuals.md`、`levels.md`），我们明确了原版递归推箱的核心状态机、边界进入映射、镜像传播与自引用环终止策略。为确保 M2 阶段在课程周期内稳定闭环，需要明确本项目采用的教学子集边界。

## Decision
1. **状态分离与单出口简化**：世界状态分离房间定义、箱实例及位置；一个房间可有多个引用，玩法对象不可按房间 ID 隐式复制。每间房通过 `exit_box` 指定一个出口实例，根房间没有出口（教学子集简化，原版另有 `GetExitBlock` 和无限区域选择）。
2. **原子推挤与回滚**：单方向输入依次试推碰撞箱，再尝试进入该箱。每次移动在临时状态搜索，失败丢弃；成功按整轮原子提交并保留前后状态记录。墙、越界且无出口、被占据且无成功路径均阻挡。箱允许不可移动以表达教学关卡中的固定入口。
3. **边界进入映射**：横向进入子房间的相对边界 `x=0/width-1`，`y=floor(t*height)`；纵向进入 `y=0/height-1`，`x=floor(t*width)`。首次 `t=0.5`，偶数 `N` 为零基 `N/2`。路径上同一实体的进出事件按 `parabox-research/entry-mapping.md` 合成 `t`，并考虑水平翻转。`t=1` 导致边界外结果时教学子集判失败。
4. **出口跨越与镜像传播**：跨越出口时选当前房间的 `exit_box`，从出口实例所在父房间邻格继续递归推挤；传递镜像方向和实体镜像状态。
5. **自引用循环保护**：对教学子集的同一实体、状态类别和目标记录路径去重，候选栈上限 200，失败回滚。不模拟无限入口/出口，也不宣称与原版复杂环完全一致。
6. **原子撤销（Undo）**：记录每个移动对象的源和目的 `Spot`，整轮处理。

## Consequences
- 教学子集已由 `PushSolver` 验证覆盖普通多箱、四方向偶数边入口、出口推动、历史比例、水平镜像、阻挡回滚、进出自环、深度保护与撤销重做。
- 工程落地时将 `PushSolver` 迁移至 **C++17**（兼容 TrimUI A133P 交叉编译工具链），并补充 `isWin()` 胜利判定与重叠实体+目标格支持。
