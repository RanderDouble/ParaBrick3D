#!/usr/bin/env python3
"""用 Pillow 离线生成 HUD 的单通道字形图集。"""

import argparse
import json
import struct
from pathlib import Path

from PIL import Image, ImageFont


ROOT = Path(__file__).resolve().parents[1]
DREAM = Path.home() / ".local/share/fonts/rander/dream-han-sans"
FONTS = (
    DREAM / "DreamHanSansCN-W5.ttf",
    DREAM / "DreamHanSansCN-W4.ttf",
    Path("/usr/share/fonts/google-droid-sans-fonts/DroidSansFallbackFull.ttf"),
    Path("/usr/share/fonts/wqy-zenhei-fonts/wqy-zenhei.ttc"),
)
SIZE = 26
WORKSHOP = (
    "体素立方体球体圆柱圆锥棱柱棱台曲面控制点权重材质纹理颜色纯色石材地砖木纹金属粗糙发光"
    "光照光源方向光点光源强度位置旋转缩放平移变换导入导出保存新建删除选中"
    "房间网格尺寸嵌套箱普通箱玩家目标墙体门洞视角环绕居中截屏回放菜单确认取消"
    "自建关卡"
    "上一关下一关重玩重置撤销步数游玩工坊已通关外廊前室里室工坊室环室内库上弯室下弯室主展厅秘境"
    "：！？，。、【】（）·—/「」"
)


def characters():
    chars = set(map(chr, range(0x20, 0x7F)))
    chars.update(WORKSHOP)
    for source in ("src/renderer/HudText.hpp", "src/scene/Workshop.hpp", "src/app/main.cpp"):
        labels = (ROOT / source).read_text(encoding="utf-8")
        chars.update(c for c in labels if not c.isascii())
    for path in (ROOT / "assets/levels").glob("*.json"):
        level = json.loads(path.read_text(encoding="utf-8"))
        chars.update(level["title"] + level["intent"])
    return sorted(c for c in chars if c.isprintable())


def glyph_mask(font, char):
    # 轻微加粗，缩到掌机状态栏的 20 像素时仍能看清细横。
    return font.getmask2(char, mode="L", anchor="ls", stroke_width=0 if char == " " else 0.25,
                         stroke_filled=True)


def bake(path):
    font = ImageFont.truetype(path, SIZE)
    missing = bytes(glyph_mask(font, "\U0010ffff")[0])
    fallback = None
    ascent, descent = font.getmetrics()
    atlas = Image.new("L", (512, 2048))
    atlas.paste(255, (0, 0, 2, 2))  # 面板在左上角采样纯白。
    x, y, row_height = 3, 1, 2
    table = bytearray()
    chars = characters()
    for char in chars:
        face = font
        mask, offset = glyph_mask(face, char)
        if bytes(mask) == missing and char != " ":
            # Droid Sans Fallback 缺少拉丁字母和部分标点。
            if fallback is None:
                fallback = ImageFont.truetype("DejaVuSans.ttf", SIZE)
            face = fallback
            mask, offset = glyph_mask(face, char)
            if bytes(mask) == bytes(glyph_mask(face, "\U0010ffff")[0]):
                raise ValueError(f"{path} 缺少字形 {char!r} (U+{ord(char):04X})")
        w, h = mask.size
        if char != " " and not mask.getbbox():
            raise ValueError(f"{path} 字形为空 {char!r}")
        if x + w >= atlas.width:
            x, y, row_height = 1, y + row_height + 1, 0
        if x + w >= atlas.width or y + h >= atlas.height:
            raise ValueError("字形超出图集尺寸")
        if h:
            atlas.paste(Image.frombytes("L", mask.size, bytes(mask)), (x, y))
        table.extend(struct.pack("<I4H2hH", ord(char), x, y, w, h, offset[0], -offset[1],
                                 round(face.getlength(char))))
        x += w + 1
        row_height = max(row_height, h)

    atlas = atlas.crop((0, 0, atlas.width, y + row_height + 1))
    header = struct.pack("<4s7H", b"PBHF", 1, *atlas.size, SIZE, ascent + descent, ascent, len(chars))
    return header + table + atlas.tobytes()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--font", type=Path, help="指定中文字体文件")
    args = parser.parse_args()
    source = args.font or next((p for p in FONTS if p.is_file()), None)
    if not source:
        parser.error("未找到中文字体，请用 --font 指定字体文件")
    data = bake(source)
    output = ROOT / "assets/fonts/hud_font.bin"
    output.parent.mkdir(exist_ok=True)
    output.write_bytes(data)
    print(f"{source} → {output} ({len(data)} 字节)")
