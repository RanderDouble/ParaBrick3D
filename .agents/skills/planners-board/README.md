[Planner’s Desk 总览](https://github.com/thePlannerIvan)　/　核心工作流 · 设计

# <img src="assets/planners-board.svg" width="32" alt="" /> Board

Board 把文稿排成可编辑的演示文档。你可以在画布上直接改字、移动图表，也可以圈出一块区域写下意见，交给 AI 修改。定稿后可导出 PowerPoint 或 PDF。

[![Board · 把文稿排成可编辑的提案。](https://demyth.info/skills/media/desk/planners-board.webp)](https://demyth.info/skills/#planners-board)

片中用框选重现整页批注，结尾为两轮修改后的结果。

<details>
<summary>English · First example</summary>

Board turns a draft into editable slides. Edit text and move charts on the canvas, or mark an area and ask your AI assistant to revise it. Export the deck as PowerPoint or PDF.

> Use planners-board. Create an editable page comparing unsweetened tea and functional drinks. Put health concerns and competition from made-to-order drinks on the left and the two categories on the right. Open the canvas and wait for my comments.

</details>

[Planner’s Desk](https://demyth.info/skills/) · 阿祖不看 TVC · [AGPL-3.0](LICENSE)

## 安装

在项目文件夹里，把下面这段话发给有终端权限的 AI 助手。

> 请在当前项目安装 planners-review-core、planners-fact-check、planners-board。从 github.com/thePlannerIvan 下的同名仓库逐个用 npx skills add 安装。使用 Node.js 20+ 和 Python 3.10+。画布需要 Review Core、Fact Check 和浏览器。请在独立 Python 环境装齐 Board 的 scripts/requirements.txt，安装 Playwright Chromium 用于预览检查和 PDF 导出，检查 python-pptx 可用于导出。 请检查依赖和工具能否运行，再告诉我怎样打开结果。

使用 DeepSeek Harness 时，可在 [Planners Form](https://github.com/thePlannerIvan/planners-form) 勾选 Board。请先准备 Python 3.10+ 或 uv。插件会自动安装 Review Core 和 Fact Check，创建独立 Python 环境，并安装导出依赖和 Playwright Chromium。若安装中断，请在插件里点击「检查 / 修复」。

<details>
<summary>手动安装（macOS / Linux，项目根目录）</summary>

使用 Node.js 20+ 和 Python 3.10+。画布需要 Review Core、Fact Check 和浏览器。请在独立 Python 环境装齐 Board 的 scripts/requirements.txt，安装 Playwright Chromium 用于预览检查和 PDF 导出，检查 python-pptx 可用于导出。

```bash
npx skills add https://github.com/thePlannerIvan/planners-review-core --skill planners-review-core -y
npx skills add https://github.com/thePlannerIvan/planners-fact-check --skill planners-fact-check -y
npx skills add https://github.com/thePlannerIvan/planners-board --skill planners-board -y
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r .agents/skills/planners-board/scripts/requirements.txt
python -m playwright install chromium
```

</details>

## 第一次使用

> 用 $planners-board 做一页「瓶装饮料，一端越来越接近水，另一端越来越接近保健品」。左列写健康诉求带来的动力、现制茶饮与咖啡带来的阻力。右侧并排放自然减法（无糖茶、中式养生水）和科技加法（功能饮料、浓缩饮品）。打开工作台，等我框选批注。提交后我会回到对话请你读取任务。

圈选市场模型，批注「上面一横列先把动力阻力讲清楚，然后导出到下面一个大的横轴」。提交后回到对话，请助手处理这条意见。重开画布，看看自然减法与科技加法是否分列横轴两端。

确认后可以导出 PowerPoint 和 PDF。文字和普通图形可继续编辑，复杂图表可能转成图片，请保留画布。

已有文稿时，直接把文件交给 Board，指定先排哪几页。需要重写主线时可以另用 [Proposal](https://github.com/thePlannerIvan/planners-proposal)。

找不到模块时，确认三个 Skill 在同一安装目录。若宿主使用其他位置，请把命令中的 .agents/skills 换成实际目录。遇到 Python 缺包，重新激活环境并运行上面的 pip 命令。提示找不到 Chromium 时重跑最后一行，并让助手使用这个环境里的 Python。

## 主题与快捷键

- **开箱自带 3 套极简商业主题，工作台一键即时换肤**：

| 主题 ID | 风格定位 | 视觉特征 |
| --- | --- | --- |
| `editorial-wireframe` | 框线印刷 | 直角细线、高留白秩序、单点朱红破局 |
| `soft-bento` | 柔润 Bento | 无描边浮岛、大圆角呼吸、冷雾底衬与钴蓝焦点 |
| `dark-cockpit` | 暗色座舱 | 深空曜黑阶梯、精密微框线、演播高对比焦点 |

- **浏览器工作台直接动手改（常用快捷键）**：

| 操作 / 快捷键 | 功能说明 |
| --- | --- |
| `V` | 切换到**选择模式**：单击选中元素，空白拖拽蓝框多选，`Shift+点击` 增减选区 |
| `M` | 切换到**空间批注模式**：连续框选或点选区域、附加参考图并写修改意见 |
| `Esc` | 取消批注弹窗并返回选择模式，或退出当前编辑态 |
| 拖拽 + 按住 `Alt` | 拖拽元素自动触发磁力对齐参考线；按住 `Alt` 临时屏蔽磁力吸附 |
| `方向键` / `Shift+方向键` | 以 1px（配合 `Shift` 为 10px）微调选中元素位置 |
| `Delete` / `Backspace` | 删除选中元素并自动登记 |
| `Cmd/Ctrl+Z` / `Cmd/Ctrl+Shift+Z` | 撤销 / 重做当前画布编辑 |
| `Cmd/Ctrl+F` | 打开查找与替换面板，快速定位并改字 |
| 双击文字 / 单击图片 | 双击文字原地改字自动保存；单击图片一键换图、裁切缩放与恢复历史版本 |

[技术说明](TECHNICAL.md) · [使用规则](SKILL.md)

## 品牌边界、开源协议与商业合作

- **许可协议**：以 [AGPL-3.0-only](LICENSE) 发布，可商业使用；修改版或通过网络提供的服务须公开对应源码。第三方开源核（如 `elkjs`、`Vega-Lite`）版权说明见 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)。
- **署名与商标**：请保留 [NOTICE](NOTICE) 中的作者与来源信息；署名保留在 Skill 与审阅工作台，默认不写入客户最终 PPTX、导出 PDF/SVG 或 PNG。修改或衍生版本请标注 fork 且不得暗示官方背书，详见 [TRADEMARK.md](TRADEMARK.md)。
- **商业支持**：企业专属主题与模板体系定制、私有部署或闭源授权，请联系 `Lawyif@163.com` 或访问 [demyth.info](https://demyth.info)，详见 [COMMERCIAL.md](COMMERCIAL.md)。

## 相关项目

[Proposal](https://github.com/thePlannerIvan/planners-proposal) · [Review Core](https://github.com/thePlannerIvan/planners-review-core) · [Fact Check](https://github.com/thePlannerIvan/planners-fact-check)
