# Board 技术说明

[返回使用指南](README.md)

## 架构与机制细节

- **统一 `N >= 1` 无分支主线与唯一真源画布**：单页视觉图（`N = 1`）与多页提案（`N > 1`）共用 `slides/<page_key>.svg` 作为唯一矢量真源。
- **解耦主题与共享黄金版式，全令牌驱动插槽**：`assets/themes/` 仅存放纯视觉身份（`tokens.css`、`SPEC.md`、`manifest.json`），`assets/layouts/` 存放全库共享的主题无关骨架 SVG 与 `layouts.json`；内置 `diagram`（`elkjs`）与 `chart`（`Vega-Lite` 5 种预设）插槽全量消费 `tokens.css` 视觉造型语法（Surface Grammar）变量，工作台直接实时渲染矢量缩略图并支持零模型 `Instant Reskin`。
- **非对称双守卫与自由排版**：`Text Guard` 保护确认稿正文与工作台人工直改/删除不被覆盖，画布新增短引导词透明回显；`Asset Guard` 保护冻结图片资产，同时支持自由重排与重算布局坐标。
- **公共模组解析**：`scripts/lib/planners_modules.py` 按 `$PLANNERS_MODULES_HOME`、兄弟/分类目录、`~/.planners-modules` 与标准运行时技能目录（`~/.agents|~/.codex|~/.claude|~/.gemini/config/skills`）只读解析 `planners-review-core` 与 `planners-fact-check`（不自动克隆）。
- **核心术语与裁决**：词表见 [GLOSSARY.md](GLOSSARY.md)，架构决策记录见 `docs/adr/0001..0012.md`，后端名片见 [review-backend.json](review-backend.json)。

## 命令行工具（`python3 scripts/board.py <subcmd>`）

```bash
# 1. 初始化项目（N = 1 单页或 N > 1 受控逐页稿 / pages.json / 图片目录）
python3 scripts/board.py init /path/to/project --title "系统治理架构"
python3 scripts/board.py init /path/to/project --source /path/to/by-page.md

# 2. 列出/应用主题、提取外部参考（PPTX / PDF / 图片目录）或清零换肤巡检
python3 scripts/board.py theme list
python3 scripts/board.py theme apply /path/to/project --theme-id editorial-wireframe
python3 scripts/board.py theme extract /path/to/ref.pptx --project /path/to/project
python3 scripts/board.py theme audit-done /path/to/project --note "已完成换肤视觉巡检"

# 3. 编译 diagram / chart 插槽并注入页面
python3 scripts/board.py slot diagram --project /path/to/project --page p01 --spec /path/to/diagram.json
python3 scripts/board.py slot chart --project /path/to/project --page p01 --spec /path/to/chart.json

# 4. 原子入库、守卫与门禁校验及渲染 PNG/总览图
python3 scripts/board.py check /path/to/project --summary

# 5. 打开 Workbench 审阅（DSH 侧栏加 --surface-only）与处理反馈结项
python3 scripts/board.py review /path/to/project
python3 scripts/board.py resolve --root /path/to/project --task-id <id> --note "已落实批注"

# 6. 基于冻结快照导出可编辑 PPTX 与矢量 PDF
python3 scripts/board.py export /path/to/project --format both
```

## 目录结构

```text
planners-board/
├── SKILL.md
├── GLOSSARY.md
├── review-backend.json          # planners-board/1 后端发现名片
├── assets/
│   ├── themes/                  # 解耦 Theme（tokens.css / SPEC.md / manifest.json）
│   ├── layouts/                 # 全库共享 Golden Layout（layouts.json + 纯令牌 SVG）
│   └── workbench/               # Workbench 实时矢量前端与样式
├── references/                  # design_craft.md / slots.md / workflow.md
├── docs/                        # ADR 0001..0012 与迭代规范
├── scripts/
│   ├── board.py                 # 统一 CLI 入口
│   ├── requirements.txt         # Python 渲染与 PPTX/PDF 导出依赖
│   ├── slot_src/                # elkjs / Vega-Lite 单文件插槽源码与 bundle
│   └── test/                    # 核心、守卫、导出、卫生与浏览器测试
└── evals/                       # 行为回归用例
```

## 回归测试

```bash
BOARD_BROWSER_TESTS=1 python3 -B -m unittest discover -s scripts/test -v
```

## 兼容入口

已有逐页撰写流程可继续使用 [Bypage](https://github.com/thePlannerIvan/planners-bypage)。

## English Summary

Planners Board is a general commercial visual canvas system for single-page infographics, architecture diagrams, and multi-slide decks. Using controllable SVG canvases, themeable diagram/chart slots, and an interactive browser Workbench, it lets humans directly refine layouts and export editable PPTX or vector PDFs on demand.
