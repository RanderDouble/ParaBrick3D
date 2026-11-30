# 0007: 递归推箱教学子集规则边界

Status: accepted

基于 `morluto/rea` 对原版 *Patrick's Parabox*（`Assembly-CSharp.dll` 静态 CIL 与资源记录）的定向逆向分析（详见 `parabox-research/`），我们正式锁定 M2 递归推箱求解器的教学子集规则边界：

- **实体与房间分离**：房间定义与箱实例分离；每个非根房间通过 `exit_box` 指定一个出口箱实例，支持箱体不可移动标记以表达固定入口。
- **动作顺序与原子提交**：单步输入先尝试推挤阻挡箱，再尝试进入其内部房间；搜索在临时状态进行，失败完全回滚，成功按整轮原子提交，并保留每步对象的源/目标 `Spot` 以支持原子撤销（Undo）与重做（Redo）。
- **入口落点与比例传递**：横向进入落 `x = 0 / W-1, y = floor(t * H)`，纵向进入落 `y = 0 / H-1, x = floor(t * W)`；首次 `t = 0.5`（偶数边长零基 `N/2`），连续跨层按 `Lerp`/`InverseLerp` 继承比例并支持水平镜像 `flip`。
- **保守防环与预算**：采用路径去重 + 候选栈上限 200 步保守终止，防止自引用死循环。

## Considered Options
- **完整复刻原版全部拓扑悖论（Eat / Possess / Infinity / Epsilon / Clone / 多玩家切换）**：状态机与渲染分支极其庞大，超出双人图形学大程范围且分散 3D 渲染精力。

## Consequences
- 已由 `parabox-research/PushSolver.hpp` 与 `test_push_solver.cpp` 验证核心逻辑（编译零警告且 UBSan 全通过）。
- 集成进主引擎时需将 `PushSolver.hpp` 微调为 C++17 兼容（或确认交叉编译器支持 C++20），并补齐胜利判定 `isWin()` 与关卡可解性回归测试。
