#!/usr/bin/env python3
"""Generate the 8-slide 16:9 editable PPTX deck for ParaBrick 3D from repo assets."""
import argparse
from pathlib import Path
from pptx import Presentation
from pptx.dml.color import RGBColor
from pptx.enum.shapes import MSO_SHAPE
from pptx.enum.text import MSO_ANCHOR, PP_ALIGN
from pptx.util import Inches, Pt

REPO_ROOT = Path(__file__).resolve().parents[2]
RAW_DIR = REPO_ROOT / "docs" / "showcase" / "raw"
DEFAULT_OUT = REPO_ROOT / "docs" / "ParaBrick3D_课堂汇报.pptx"

# Palette aligned with ParaBrick 3D engine HUD
BG = RGBColor(0x0D, 0x14, 0x20)
CARD = RGBColor(0x14, 0x1F, 0x30)
CARD_ALT = RGBColor(0x10, 0x26, 0x33)
BORDER = RGBColor(0x28, 0x3C, 0x56)
MINT = RGBColor(0x4F, 0xF5, 0xCC)
AMBER = RGBColor(0xF7, 0xA9, 0x28)
SKY = RGBColor(0x66, 0xB8, 0xFF)
VIOLET = RGBColor(0xB1, 0x8C, 0xFF)
WHITE = RGBColor(0xF0, 0xF6, 0xFF)
MUTED = RGBColor(0x9E, 0xB4, 0xCE)


def set_bg(slide, color=BG):
    fill = slide.background.fill
    fill.solid()
    fill.fore_color.rgb = color


def add_rect(slide, x, y, w, h, fill=CARD, line=BORDER, line_pt=1.0, rounded=True):
    shape_type = MSO_SHAPE.ROUNDED_RECTANGLE if rounded else MSO_SHAPE.RECTANGLE
    shp = slide.shapes.add_shape(shape_type, Inches(x), Inches(y), Inches(w), Inches(h))
    if rounded:
        try:
            shp.adjustments[0] = 0.04
        except Exception:
            pass
    if fill is None:
        shp.fill.background()
    else:
        shp.fill.solid()
        shp.fill.fore_color.rgb = fill
    if line is None:
        shp.line.fill.background()
    else:
        shp.line.color.rgb = line
        shp.line.width = Pt(line_pt)
    return shp


def add_text(slide, x, y, w, h, text, font_name, size=14, color=WHITE, bold=False,
             align=PP_ALIGN.LEFT, valign=MSO_ANCHOR.TOP, line_spacing=1.18):
    tb = slide.shapes.add_textbox(Inches(x), Inches(y), Inches(w), Inches(h))
    tf = tb.text_frame
    tf.word_wrap = True
    tf.vertical_anchor = valign
    tf.margin_left = Inches(0.04)
    tf.margin_right = Inches(0.04)
    tf.margin_top = Inches(0.02)
    tf.margin_bottom = Inches(0.02)
    for idx, line in enumerate(text.split("\n")):
        p = tf.paragraphs[0] if idx == 0 else tf.add_paragraph()
        p.alignment = align
        p.line_spacing = line_spacing
        run = p.add_run()
        run.text = line
        run.font.name = font_name
        run.font.size = Pt(size)
        run.font.bold = bold
        run.font.color.rgb = color
    return tb


def add_pill(slide, x, y, w, h, text, font_name, bg_color=CARD_ALT, fg_color=WHITE,
             border_color=MINT, size=11, bold=True):
    shp = add_rect(slide, x, y, w, h, fill=bg_color, line=border_color, line_pt=1.0, rounded=True)
    try:
        shp.adjustments[0] = 0.45
    except Exception:
        pass
    tf = shp.text_frame
    tf.word_wrap = False
    tf.vertical_anchor = MSO_ANCHOR.MIDDLE
    tf.margin_left = tf.margin_right = Inches(0.06)
    tf.margin_top = tf.margin_bottom = Inches(0.0)
    p = tf.paragraphs[0]
    p.alignment = PP_ALIGN.CENTER
    run = p.add_run()
    run.text = text
    run.font.name = font_name
    run.font.size = Pt(size)
    run.font.bold = bold
    run.font.color.rgb = fg_color
    return shp


def add_header(slide, title, subtitle, page_num, font_name, total=8):
    add_rect(slide, 0.55, 0.36, 0.08, 0.62, fill=MINT, line=None, rounded=False)
    add_text(slide, 0.74, 0.30, 10.6, 0.44, title, font_name, size=24, color=WHITE, bold=True)
    add_text(slide, 0.74, 0.74, 10.8, 0.30, subtitle, font_name, size=12, color=MUTED)
    add_pill(slide, 11.95, 0.40, 0.85, 0.34, f"0{page_num} / 0{total}", font_name,
             bg_color=CARD, fg_color=WHITE, border_color=BORDER, size=11)
    add_rect(slide, 0.55, 1.08, 12.23, 0.015, fill=BORDER, line=None, rounded=False)


def add_framed_image(slide, img_path: Path, x, y, w, font_name,
                     label=None, label_bg=CARD, label_fg=WHITE, border_color=BORDER):
    """Place a 4:3 image cleanly without distortion, with optional top caption bar."""
    if not img_path.is_file():
        raise FileNotFoundError(f"Missing slide image: {img_path}")
    img_h = w * 0.75  # exact 1024x768 (4:3)
    cap_h = 0.34 if label else 0.0
    total_h = cap_h + img_h
    add_rect(slide, x - 0.03, y - 0.03, w + 0.06, total_h + 0.06,
             fill=CARD, line=border_color, line_pt=1.25, rounded=False)
    if label:
        add_rect(slide, x, y, w, cap_h, fill=label_bg, line=None, rounded=False)
        add_text(slide, x + 0.08, y + 0.03, w - 0.16, cap_h - 0.04, label, font_name,
                 size=11.5, color=label_fg, bold=True, valign=MSO_ANCHOR.MIDDLE)
    slide.shapes.add_picture(str(img_path), Inches(x), Inches(y + cap_h),
                             width=Inches(w), height=Inches(img_h))
    return total_h


def add_card(slide, x, y, w, h, title, body, font_name, accent=MINT, title_size=13.5, body_size=11.5):
    add_rect(slide, x, y, w, h, fill=CARD, line=BORDER, line_pt=1.0, rounded=True)
    add_rect(slide, x + 0.14, y + 0.14, 0.06, 0.24, fill=accent, line=None, rounded=False)
    add_text(slide, x + 0.26, y + 0.11, w - 0.36, 0.30, title, font_name, size=title_size, color=WHITE, bold=True)
    add_text(slide, x + 0.16, y + 0.44, w - 0.30, h - 0.52, body, font_name,
             size=body_size, color=MUTED, line_spacing=1.22)


def set_notes(slide, text):
    slide.notes_slide.notes_text_frame.text = text


def build_deck(output_path: Path, font_name: str, raw_dir: Path = RAW_DIR):
    prs = Presentation()
    prs.slide_width = Inches(13.333)
    prs.slide_height = Inches(7.5)
    blank = prs.slide_layouts[6]

    # P1: Cover
    s1 = prs.slides.add_slide(blank)
    set_bg(s1)
    add_rect(s1, 0.0, 0.0, 0.12, 7.5, fill=MINT, line=None, rounded=False)
    add_pill(s1, 0.65, 0.95, 3.85, 0.38, "2026 计算机图形学课程大项目 · 选题三", font_name,
             bg_color=CARD_ALT, fg_color=WHITE, border_color=MINT, size=12)
    add_text(s1, 0.62, 1.55, 5.4, 0.95, "ParaBrick 3D", font_name, size=48, color=WHITE, bold=True)
    add_text(s1, 0.65, 2.58, 5.25, 0.95, "纯自研 C++17 / OpenGL ES 3.0\n双端 3D 递归解谜与关卡工坊", font_name,
             size=20, color=MINT, bold=True, line_spacing=1.30)
    add_text(s1, 0.65, 3.68, 5.30, 0.95,
             "零商用游戏引擎 · 离散递归推箱与真 3D 渲染融合\nLinux PC（1024×768）与 TrimUI ARM64 同源编译",
             font_name, size=13, color=MUTED, line_spacing=1.35)

    badges = [
        ("8,411 行", "纯自研 C++17 代码", MINT),
        ("7/7 + 7/8", "基础全满 · 高级覆盖", SKY),
        ("21 关", "含展厅 · 6 工具工坊", AMBER),
    ]
    for i, (val, desc, col) in enumerate(badges):
        bx = 0.65 + i * 1.78
        add_rect(s1, bx, 4.95, 1.65, 1.02, fill=CARD, line=BORDER, line_pt=1.0)
        add_text(s1, bx + 0.10, 5.05, 1.45, 0.42, val, font_name, size=16.5, color=col, bold=True, align=PP_ALIGN.CENTER)
        add_text(s1, bx + 0.08, 5.52, 1.49, 0.38, desc, font_name, size=10, color=MUTED, align=PP_ALIGN.CENTER)

    add_text(s1, 0.65, 6.55, 5.2, 0.35, "2026 学年课堂汇报   |   github.com/RanderDouble/ParaBrick3D",
             font_name, size=11, color=MUTED)
    add_framed_image(
        s1, raw_dir / "06_gallery_main.png", 6.22, 1.05, 6.55, font_name,
        label="第 21 关《图形学展厅》实景：6 体素 · 4 贴图 · OBJ · NURBS · PCF 软阴影",
        label_bg=CARD_ALT, label_fg=MINT, border_color=MINT
    )
    set_notes(s1, "【P1 · 15秒】各位老师好，这是我们的课程大项目 ParaBrick 3D——一款纯自研 C++17 + SDL2 + OpenGL ES 3.0 开发的双端 3D 递归解谜游戏与内置关卡工坊，PC 与 TrimUI Brick Pro 掌机同源运行，不用任何商用或开源游戏引擎。")

    # P2: Architecture & Coverage
    s2 = prs.slides.add_slide(blank)
    set_bg(s2)
    add_header(s2, "系统架构与课程要求覆盖", "游玩模式与工坊模式共享同一套场景数据，渲染与 OBJ 导出共用 RoomGeometry", 2, font_name)

    add_text(s2, 0.58, 1.24, 6.8, 0.30, "自研引擎四层架构（PC / TrimUI ARM64 同源）", font_name, size=13.5, color=MINT, bold=True)
    layers = [
        ("平台与应用层", "src/platform · src/app", "SDL2 + EGL/GLES3 窗口 · 双端输入映射（TrimUI 丝印校准）· 模式切换与回放", SKY),
        ("玩法与数据层", "src/gameplay", "PushSolver 离散递归推箱（进出箱/镜像/防死循环/Undo）· 双层 JSON 存取", AMBER),
        ("场景与几何层", "src/scene", "6 工具工坊 · 4×4 有理 NURBS · 漫游碰撞 · 手写 OBJ/MTL · RoomGeometry 共享", MINT),
        ("GLES 3.0 渲染层", "src/renderer", "1024² 软阴影 · maxDepth=3 递归 FBO · 法线贴图 · 虚影墙 · 粒子 · PNG/中文字库", VIOLET),
    ]
    for i, (lname, lpath, ldesc, accent) in enumerate(layers):
        ly = 1.64 + i * 1.32
        add_rect(s2, 0.58, ly, 7.15, 1.06, fill=CARD, line=BORDER, line_pt=1.0)
        add_rect(s2, 0.58, ly, 0.10, 1.06, fill=accent, line=None, rounded=False)
        add_text(s2, 0.80, ly + 0.10, 2.35, 0.32, lname, font_name, size=14, color=WHITE, bold=True)
        add_text(s2, 3.15, ly + 0.12, 4.45, 0.28, lpath, font_name, size=10.5, color=accent, align=PP_ALIGN.RIGHT)
        add_text(s2, 0.80, ly + 0.44, 6.80, 0.54, ldesc, font_name, size=11.5, color=MUTED, line_spacing=1.22)
        if i < 3:
            arr = s2.shapes.add_shape(MSO_SHAPE.DOWN_ARROW, Inches(4.04), Inches(ly + 1.08), Inches(0.24), Inches(0.20))
            arr.fill.solid()
            arr.fill.fore_color.rgb = BORDER
            arr.line.fill.background()

    for i, (num, lbl, col) in enumerate([("7 / 7", "基础要求全部完成", MINT), ("7 / 8", "高级要求深度覆盖", AMBER)]):
        kx = 8.05 + i * 2.42
        add_rect(s2, kx, 1.64, 2.30, 1.10, fill=CARD, line=col, line_pt=1.2)
        add_text(s2, kx + 0.10, 1.72, 2.10, 0.50, num, font_name, size=26, color=col, bold=True, align=PP_ALIGN.CENTER)
        add_text(s2, kx + 0.10, 2.28, 2.10, 0.34, lbl, font_name, size=11.5, color=WHITE, align=PP_ALIGN.CENTER)

    add_card(
        s2, 8.05, 2.94, 4.72, 1.92,
        "基础要求（35 分封顶全达标）",
        "• 6 基本体素程序化建模 + 门/窗/墙构件\n"
        "• 手写 OBJ/MTL 导入导出 + 双层 JSON 存取\n"
        "• 4 套无缝法线贴图材质 + 3D Gizmo TRS\n"
        "• 方向光/点光源编辑 + Orbit/Pan/Zoom/Fit\n"
        "• 步数回放动画 + 零依赖无损 RGBA PNG 截屏",
        font_name, accent=MINT, body_size=11.2
    )
    add_card(
        s2, 8.05, 5.02, 4.72, 1.92,
        "高级加分项（7 项落地，远超 +5 上限）",
        "• 4×4 双二次有理 NURBS（工坊编辑 + 入口能量膜）\n"
        "• 1024² DEPTH24 + 3×3 PCF 实时软阴影\n"
        "• 多级离屏 FBO 递归视窗 + 虚影剖切 + 实例化粒子\n"
        "• 漫游 3D 防穿地/防穿墙碰撞约束\n"
        "• TrimUI Brick Pro 嵌入式平台 + 21 关完整游戏",
        font_name, accent=AMBER, body_size=11.2
    )
    set_notes(s2, "【P2 · 35秒】引擎分四层，总计 8411 行纯自研代码。两个核心设计：一是游玩和工坊共用同一份双层 JSON 数据，在工坊改完按 Tab 就能直接试玩；二是渲染与 OBJ 导出共用 RoomGeometry 基类，导出的模型和屏幕所见严格一致。右侧对照课程评分，基础 7 项和高级 7 项已全部落地。")

    # P3: Recursive FBO & Mirror Rooms
    s3 = prs.slides.add_slide(blank)
    set_bg(s3)
    add_header(s3, "递归推箱机制与多级离屏 FBO 视窗", "离散网格规则规避连续物理穿模，maxDepth=3 离屏渲染呈现箱中箱与镜像空间", 3, font_name)

    add_framed_image(
        s3, raw_dir / "05_fbo_recursive_nest.png", 0.58, 1.24, 5.88, font_name,
        label="第 15 关《双套嵌套》：maxDepth=3 多级 FBO 实时渲染箱中箱视窗",
        label_bg=CARD_ALT, label_fg=MINT, border_color=MINT
    )
    add_framed_image(
        s3, raw_dir / "05_fbo_mirror_room.png", 6.86, 1.24, 5.88, font_name,
        label="第 17 关《镜中回廊》：左右镜像翻转空间 + 阴影与操控方向一致",
        label_bg=CARD, label_fg=SKY, border_color=SKY
    )
    add_card(s3, 0.58, 6.12, 3.88, 1.06, "1. 离散递归求解器 PushSolver",
             "支持连锁推箱、进出嵌套箱、左右镜像、自引用循环终止与无限步撤销/回放。",
             font_name, accent=MINT, title_size=12.5, body_size=10.8)
    add_card(s3, 4.71, 6.12, 3.88, 1.06, "2. FBO 纹理复用与明度自适应",
             "预分配 3 组 512² Mipmap FBO，同层兄弟箱安全复用；按投影占比对数补偿明度。",
             font_name, accent=SKY, title_size=12.5, body_size=10.8)
    add_card(s3, 8.84, 6.12, 3.90, 1.06, "3. 六面翻滚与稳角穿箱转场",
             "角色沿底棱 90° 滚转并同步旋转六面贴图；进出箱采用 0.20s 稳角交叉淡入防眩晕。",
             font_name, accent=AMBER, title_size=12.5, body_size=10.8)
    set_notes(s3, "【P3 · 45秒】核心玩法参考《帕特里克的箱子》，逻辑层用离散网格递归求解器处理进出箱、镜像和自引用防死循环；渲染层用 3 级 512² 离屏 FBO 实时拍出子房间贴到箱顶，同层兄弟箱复用同一张 FBO 省显存。右图第 17 关展示左右镜像房间，相机、移动方向和阴影全部同步镜像。")

    # P4: Shadows, Textures & Ghost Walls
    s4 = prs.slides.add_slide(blank)
    set_bg(s4)
    add_header(s4, "实时软阴影、程序化法线贴图与动态虚影剖切", "主视角 1024×1024 DEPTH24 + 3×3 PCF 软阴影，配合四套无缝贴图与视线防遮挡", 4, font_name)

    w3 = 3.88
    add_framed_image(s4, raw_dir / "01_shadow_before.png", 0.58, 1.26, w3, font_name,
                     label="Before（旧版 b94fdf9）：无阴影、顶光偏平",
                     label_bg=CARD, label_fg=MUTED, border_color=BORDER)
    add_framed_image(s4, raw_dir / "01_shadow_after.png", 4.72, 1.26, w3, font_name,
                     label="After：1024² 3×3 PCF 软阴影 + 斜侧光",
                     label_bg=CARD_ALT, label_fg=MINT, border_color=MINT)
    add_framed_image(s4, raw_dir / "03_cutaway_low_ghost.png", 8.86, 1.26, w3, font_name,
                     label="低视角：遮挡前墙自动转为带边线半透明虚影",
                     label_bg=CARD, label_fg=SKY, border_color=SKY)

    add_card(
        s4, 0.58, 4.72, 3.88, 2.38, "1024² 3×3 PCF 实时软阴影",
        "• 主视角先跑独立 DEPTH24 深度 Pass，由 roomBounds 紧包房间与展品；子 FBO 跳过阴影保障掌机帧率。\n"
        "• glPolygonOffset + 坡度 bias 消除条纹，1.35 texel 3×3 PCF 柔化边缘；镜像房间阴影同步反射。\n"
        "• 工坊转方向光时全场软阴影实时随动。",
        font_name, accent=MINT, title_size=13, body_size=11
    )
    add_card(
        s4, 4.72, 4.72, 3.88, 2.38, "4 套程序化漫反射 + 法线贴图",
        "• 启动时纯数学合成 512² 无缝石材、地砖、木纹、拉丝金属贴图与高度差分法线图，零外部图片资产。\n"
        "• 立方体走面投影 UV，球/柱/锥/曲面/OBJ 用三平面加权混合（Triplanar），消除经线接缝与极点畸变。\n"
        "• 切线法线扰动在斜侧光下层次分明。",
        font_name, accent=AMBER, title_size=13, body_size=11
    )
    add_card(
        s4, 8.86, 4.72, 3.88, 2.38, "动态虚影剖切与实例化粒子",
        "• wallOccludesFloor 从三层高墙中心与顶面四角沿视线步进检测，遮挡地板的墙体自动转半透明虚影。\n"
        "• 剔除相邻墙共享内面并以 fwidth 画逐层边线，保留立体盒感不挡操作。\n"
        "• 256 颗定长粒子池单次 glDrawArraysInstanced 绘制。",
        font_name, accent=SKY, title_size=13, body_size=11
    )
    set_notes(s4, "【P4 · 45秒】左图和中间图是真实旧版 b94fdf9 与当前版的同机位对比：加入 1024×1024 深度图与 3×3 PCF 软阴影并调优斜侧光比后，墙角、主角和木箱的立体投影一眼可见。右图展示低视角时前墙自动切换为带边线半透明虚影，同时保留了四套纯数学生成的无缝法线贴图质感。")

    # P5: Dual-Use Interactive NURBS
    s5 = prs.slides.add_slide(blank)
    set_bg(s5)
    add_header(s5, "双用途交互式 NURBS 曲面", "手写 4×4 双二次有理 B 样条：工坊拖拽控制点与有理权重，游玩驱动入口空间能量膜", 5, font_name)

    add_framed_image(s5, raw_dir / "04b_nurbs_before_edit.png", 0.58, 1.26, w3, font_name,
                     label="工坊 Before：初始双二次曲面与 4×4 控制网",
                     label_bg=CARD, label_fg=MUTED, border_color=BORDER)
    add_framed_image(s5, raw_dir / "04b_nurbs_after_edit.png", 4.72, 1.26, w3, font_name,
                     label="工坊 After：拉扯控制点 + 调节权重 w=4.0",
                     label_bg=CARD_ALT, label_fg=MINT, border_color=MINT)
    add_framed_image(s5, raw_dir / "04a_membrane_after.png", 8.86, 1.26, w3, font_name,
                     label="游玩复用：嵌套箱入口实时波动空间能量膜",
                     label_bg=CARD, label_fg=AMBER, border_color=AMBER)

    add_card(
        s5, 0.58, 4.72, 5.95, 2.38, "标准有理 B 样条数学实现（src/scene/Nurbs.cpp）",
        "• 4×4 控制点网格 + 钳制均匀节点向量 U = V = {0, 0, 0, 0.5, 1, 1, 1}（次数 p = q = 2）。\n"
        "• Cox-de Boor 递推同步求基函数与一阶导数，按有理商法则直接解析叉积求单位法线，退化时安全回退。\n"
        "• 12×12 细分生成 576 个双面三角面；单元测试验证分割单位性（ΣR = 1）、凸包性与权重单调拉近特性。",
        font_name, accent=MINT, title_size=13.5, body_size=11.3
    )
    add_card(
        s5, 6.80, 4.72, 5.94, 2.38, "工坊建模 + 游玩视觉双用途复用",
        "• 工坊交互：2 建模新增第 10 项“曲面”，3 变换开放“控制点”与“权重（0.2–5.0）”；借助 normalMatrix 转置反变换保证任意旋转后拖拽方向仍随视角一致；编辑后写盘进 JSON 与 OBJ。\n"
        "• 游玩复用：实时正弦驱动 4×4 内部控制点，在嵌套箱开放入口与子房间整格大拱门渲染加色混合动态空间能量膜，直观标示可穿行门洞。",
        font_name, accent=AMBER, title_size=13.5, body_size=11.3
    )
    set_notes(s5, "【P5 · 45秒】NURBS 曲面由 89 行 C++17 纯手写，采用双二次钳制节点与 Cox-de Boor 递推和解析法线。左中两图展示在工坊里实时拖拽 4×4 控制网并把有理权重调到 4.0 后曲面与地面投影同步变形；右图展示游玩模式下复用同一曲面内核驱动嵌套箱入口的波动空间能量膜。")

    # P6: 6-Tool Workshop, Camera Collision & I/O
    s6 = prs.slides.add_slide(blank)
    set_bg(s6)
    add_header(s6, "六工具内置工坊、漫游碰撞与零依赖存取", "PC 与掌机双端全操作覆盖，支持自定义递归关缩放、OBJ/JSON 读写、PNG 截屏与回放", 6, font_name)

    add_framed_image(s6, raw_dir / "07_workshop_model10.png", 0.58, 1.24, 5.88, font_name,
                     label="2 建模：独立视口 10 项 3D 预览条（6 体素 + 门窗墙 + 曲面）",
                     label_bg=CARD_ALT, label_fg=MINT, border_color=MINT)
    add_framed_image(s6, raw_dir / "07_workshop_file_io.png", 6.86, 1.24, 5.88, font_name,
                     label="6 存取：实时缩房（10×7）+ 导入 OBJ 水晶 + 整房导出 .obj/.mtl",
                     label_bg=CARD, label_fg=SKY, border_color=SKY)

    add_card(s6, 0.58, 6.12, 3.88, 1.06, "1–5 号建关与建模工具",
             "支持新建空白递归关、实时调房宽高（3–13×3–11）、3D 预览条、TRS Gizmo、材质与双光源。",
             font_name, accent=MINT, title_size=12.5, body_size=10.6)
    add_card(s6, 4.71, 6.12, 3.88, 1.06, "6 存取：手写 OBJ/MTL + JSON + PNG",
             "OBJ 导入支持负索引与扇形三角化；整房导出烘焙全部物体与材质；零依赖无损 RGBA PNG 与步数回放。",
             font_name, accent=SKY, title_size=12.5, body_size=10.6)
    add_card(s6, 8.84, 6.12, 3.90, 1.06, "漫游 3D 碰撞与离线中文字库",
             "OrbitCamera 约束焦点范围、防穿地（y ≥ 0.35）及镜像穿墙；490 字离线图集零依赖。",
             font_name, accent=AMBER, title_size=12.5, body_size=10.6)
    set_notes(s6, "【P6 · 40秒】工坊内置 6 大工具：左侧独立视口实时渲染 3D 预览缩略图，支持新建空图后按 WASD 实时缩放房间格子尺寸，并把导入的外部 OBJ、自定义体素、NURBS 曲面和光源一起存进双层 JSON，或一键导出标准 OBJ 和 MTL 文件、保存 PNG 截屏和回放解谜步骤。")

    # P7: Level 21 Gallery & TrimUI
    s7 = prs.slides.add_slide(blank)
    set_bg(s7)
    add_header(s7, "第 21 关《图形学展厅》与 TrimUI 嵌入式双端", "将全部图形学要素融入真实可玩递归关卡，同源交叉编译运行于 TrimUI Brick Pro", 7, font_name)

    add_framed_image(s7, raw_dir / "06_gallery_main.png", 0.58, 1.24, 5.88, font_name,
                     label="主展厅（按 [ 一键直达）：6 体素 · 4 贴图 · OBJ · 2 座 NURBS 雕塑",
                     label_bg=CARD_ALT, label_fg=MINT, border_color=MINT)
    add_framed_image(s7, raw_dir / "06_gallery_sanctum.png", 6.86, 1.24, 5.88, font_name,
                     label="秘境内室（11 步进箱通关）：整格大拱门波动能量膜 + 胜利粒子",
                     label_bg=CARD, label_fg=AMBER, border_color=AMBER)

    add_card(s7, 0.58, 6.12, 5.88, 1.06, "全要素融入真实关卡，而非藏在编辑器里",
             "双层 JSON 装饰层沿墙顶与两翼展台陈列全套素材；环绕至侧面时遮挡展品自动避让不挡推箱，按 Tab 可直接编辑展厅曲面控制点。",
             font_name, accent=MINT, title_size=12.5, body_size=10.8)
    add_card(s7, 6.86, 6.12, 5.88, 1.06, "TrimUI Brick Pro（ARM64 + PowerVR GE8300）真机适配",
             "Podman ARM64 容器交叉编译 + ADB 一键部署；定位驱动按 Xbox 覆盖设备名的问题，以 gamecontrollerdb.txt 自动校准任天堂 ABXY 丝印与 MENU 退出。",
             font_name, accent=AMBER, title_size=12.5, body_size=10.8)
    set_notes(s7, "【P7 · 40秒】为了让所有技术不只是藏在编辑器菜单里，我们专门做了第 21 关《图形学展厅》：按一次左方括号直达，一屏同时呈现 6 种体素、4 套贴图、OBJ 水晶与石柱、两座大型 NURBS 雕塑，11 步就能推进蓝箱进入秘境看大拱门波动能量膜。同时项目面向指定掌机 TrimUI Brick Pro 完成了 ARM64 交叉编译与实机键位排错。")

    # P8: AI Collaboration & Verification
    s8 = prs.slides.add_slide(blank)
    set_bg(s8)
    add_header(s8, "AI 协同开发实践与工程验证", "围绕今年课程主题：人定方向与体验验收，多模型分工实现与独立重审，自动化测试兜底", 8, font_name)

    collab = [
        (
            "01 · 架构先行与逆向边界",
            "• 先沉淀 7 份架构决策（ADR 0001–0007），明确 GLES3、双层 JSON、多级 FBO 与递归规则。\n"
            "• 使用 rea 工具定向分析原版《帕特里克的箱子》进出箱边界，构建独立求解器，不照搬商业引擎。",
            SKY
        ),
        (
            "02 · 人机分工与独立重审",
            "• 人类把关实机手感与每轮视频评审：纠偏 TrimUI ABXY 键位错位、指出软阴影偏淡与展厅展示需求。\n"
            "• 主控模型拆任务与独立重审，专职编码模型实施并自检，避免单模型盲点。",
            MINT
        ),
        (
            "03 · 机械验证与状态零泄漏",
            "• 全目标开启 -Wall -Wextra 零警告；真实渲染校验像素差异与 GL 状态恢复。\n"
            "• 每次核心迭代保留同机位 Before / After 对比图（docs/showcase/），视觉演进可追溯。",
            AMBER
        ),
    ]
    for i, (ctitle, cbody, accent) in enumerate(collab):
        add_card(s8, 0.58 + i * 4.14, 1.32, 3.92, 2.75, ctitle, cbody, font_name, accent=accent, title_size=14, body_size=11.5)

    stats = [
        ("0 警告", "PC Debug (-Wall -Wextra)", MINT),
        ("8 / 8 通过", "CTest 全量单元与集成测试", SKY),
        ("21 关 / 830 步", "PushSolver BFS 求解与逐步撤销", AMBER),
        ("0 GL 错误", "离屏 GLES 3.0 + ARM64 构建通过", VIOLET),
    ]
    for i, (val, desc, col) in enumerate(stats):
        sx = 0.58 + i * 3.10
        add_rect(s8, sx, 4.38, 2.92, 1.48, fill=CARD, line=col, line_pt=1.2)
        add_text(s8, sx + 0.12, 4.54, 2.68, 0.58, val, font_name, size=24, color=col, bold=True, align=PP_ALIGN.CENTER)
        add_text(s8, sx + 0.12, 5.20, 2.68, 0.50, desc, font_name, size=11.5, color=WHITE, align=PP_ALIGN.CENTER)

    add_rect(s8, 0.58, 6.22, 12.20, 0.78, fill=CARD_ALT, line=MINT, line_pt=1.0)
    add_text(s8, 0.80, 6.32, 7.6, 0.56, "感谢各位老师与助教指导！  欢迎提问与交流",
             font_name, size=18, color=WHITE, bold=True, valign=MSO_ANCHOR.MIDDLE)
    add_text(s8, 8.40, 6.32, 4.20, 0.56, "开源仓库：github.com/RanderDouble/ParaBrick3D",
             font_name, size=12, color=MINT, align=PP_ALIGN.RIGHT, valign=MSO_ANCHOR.MIDDLE)
    set_notes(s8, "【P8 · 25秒】最后总结一下 AI 协同开发与工程验证：我们用 ADR 和逆向分析先定清边界，编码和独立重审分模型执行，人类负责真机实测与视觉纠偏。最终通过 0 告警编译、8 项 CTest、21 关 830 步 BFS 验证与离屏 GLES 3.0 像素核验。谢谢老师！")

    output_path.parent.mkdir(parents=True, exist_ok=True)
    prs.save(output_path)
    print(f"Generated {output_path} ({output_path.stat().st_size / 1024:.1f} KB)")


def parse_args():
    parser = argparse.ArgumentParser(description="Build ParaBrick 3D 8-slide editable PPTX.")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT, help="Output .pptx path")
    parser.add_argument("--raw-dir", type=Path, default=RAW_DIR, help="Directory with 4:3 raw showcase PNGs")
    parser.add_argument("--font", default="Sarasa UI SC", help="Font family for slides (e.g. 'Microsoft YaHei', 'Noto Sans CJK SC')")
    return parser.parse_args()


if __name__ == "__main__":
    args = parse_args()
    build_deck(args.out, args.font, args.raw_dir)
