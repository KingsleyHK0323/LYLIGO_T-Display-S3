#!/usr/bin/env python3
"""
從 C/C++ 原始碼（預設 src/i18n.cpp）的字串常值中擷取所有非 ASCII 字元，
產生 12x12 1-bit 點陣字型標頭檔 src/cjk_font12.h。

使用方式（於專案根目錄執行）：
    python tools/gen_font.py
    python tools/gen_font.py --src src/i18n.cpp src/other.cpp
    python tools/gen_font.py --font "C:\\Windows\\Fonts\\msjhbd.ttc" --threshold 95
"""

import argparse
import os
import sys
from pathlib import Path
from typing import List, Optional, Set

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    print("需要安裝 Pillow，請先執行：pip install pillow", file=sys.stderr)
    sys.exit(1)

DEFAULT_FONTS = [
    r"C:\Windows\Fonts\mingliu.ttc",   # 細明體（12px 點陣最清晰）
    r"C:\Windows\Fonts\msjhbd.ttc",    # 微軟正黑體 粗體
    r"C:\Windows\Fonts\msjh.ttc",      # 微軟正黑體 標準
    "/System/Library/Fonts/PingFang.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/truetype/noto/NotoSansTC-Regular.ttf",
]


def extract_non_ascii_from_strings(source: str) -> Set[str]:
    """掃描 C/C++ 原始碼，蒐集雙引號字串常值內所有不重複的非 ASCII 字元。"""
    chars: Set[str] = set()
    i = 0
    n = len(source)
    in_str = False
    in_char = False
    in_line_comment = False
    in_block_comment = False

    while i < n:
        ch = source[i]
        nxt = source[i + 1] if i + 1 < n else ""

        if in_line_comment:
            if ch == "\n":
                in_line_comment = False
            i += 1
            continue

        if in_block_comment:
            if ch == "*" and nxt == "/":
                in_block_comment = False
                i += 2
            else:
                i += 1
            continue

        if in_char:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == "'":
                in_char = False
            i += 1
            continue

        if in_str:
            if ch == "\\" and i + 1 < n:
                i += 2
                continue
            if ch == '"':
                in_str = False
            elif ord(ch) >= 0x80:
                chars.add(ch)
            i += 1
            continue

        if ch == "/" and nxt == "/":
            in_line_comment = True
            i += 2
        elif ch == "/" and nxt == "*":
            in_block_comment = True
            i += 2
        elif ch == "'":
            in_char = True
            i += 1
        elif ch == '"':
            in_str = True
            i += 1
        else:
            i += 1

    return chars


def find_font(override: Optional[str]) -> str:
    if override:
        if os.path.isfile(override):
            return override
        raise FileNotFoundError(f"找不到指定字型檔：{override}")
    for path in DEFAULT_FONTS:
        if os.path.isfile(path):
            return path
    raise FileNotFoundError(
        "找不到可用的繁體中文系統字型，請使用 --font <字型路徑> 手動指定。"
    )


def render_glyph_12x12(ch: str, font: ImageFont.FreeTypeFont, threshold: int) -> List[int]:
    canvas_size = 24
    img = Image.new("L", (canvas_size, canvas_size), 0)
    draw = ImageDraw.Draw(img)
    draw.text((4, 4), ch, fill=255, font=font)

    bbox = img.point(lambda p: 255 if p >= threshold else 0).getbbox()
    out = Image.new("L", (12, 12), 0)
    if bbox:
        cropped = img.crop(bbox)
        w, h = cropped.size
        if w > 12 or h > 12:
            cropped = cropped.resize((min(w, 12), min(h, 12)), Image.Resampling.BILINEAR)
            w, h = cropped.size
        dx = (12 - w) // 2
        dy = (12 - h) // 2
        out.paste(cropped, (dx, dy))

    rows: List[int] = []
    px = out.load()
    for y in range(12):
        bits = 0
        for x in range(12):
            if px[x, y] >= threshold:
                bits |= 1 << (15 - x)
        rows.append(bits)
    return rows


def main() -> None:
    parser = argparse.ArgumentParser(
        description="從 C/C++ 字串常值擷取非 ASCII 字元並產生 src/cjk_font12.h"
    )
    parser.add_argument(
        "--src",
        nargs="+",
        default=["src/i18n.cpp"],
        help="要掃描的原始碼路徑，可指定多個（預設：src/i18n.cpp）",
    )
    parser.add_argument("--out", default="src/cjk_font12.h", help="輸出標頭檔路徑")
    parser.add_argument("--font", default=None, help="TTF/TTC 中文字型檔路徑")
    parser.add_argument("--index", type=int, default=0, help="TTC 字型索引（預設 0）")
    parser.add_argument("--size", type=int, default=12, help="點陣字級（預設 12）")
    parser.add_argument("--threshold", type=int, default=100, help="二值化門檻 0-255")
    args = parser.parse_args()

    all_chars: Set[str] = set()
    src_paths: List[Path] = []
    for raw_path in args.src:
        p = Path(raw_path)
        if not p.is_file():
            print(f"找不到原始碼檔案：{p}", file=sys.stderr)
            sys.exit(1)
        src_paths.append(p)
        all_chars.update(extract_non_ascii_from_strings(p.read_text(encoding="utf-8")))

    chars = sorted(all_chars, key=ord)
    if not chars:
        print("在字串常值中未找到任何非 ASCII 字元。", file=sys.stderr)
        sys.exit(1)

    font_path = find_font(args.font)
    font = ImageFont.truetype(font_path, args.size, index=args.index)
    font_label = font.getname()[0] if hasattr(font, "getname") else Path(font_path).name
    print(f"來源：{', '.join(str(p) for p in src_paths)}")
    print(f"字型：{font_path} [index={args.index}, {font_label}] (size={args.size}, threshold={args.threshold})")
    print(f"字數：{len(chars)} -> {args.out}")
    print(f"字元：{''.join(chars)}")

    lines = [
        "#pragma once",
        "#include <stdint.h>",
        "",
        f"// Auto-generated by tools/gen_font.py ({len(chars)} glyphs from {Path(font_path).name})",
        "struct CjkGlyph12 {",
        "  uint32_t codepoint;",
        "  uint16_t rows[12];  // bits 15..4 = x 0..11",
        "};",
        "",
        "static const CjkGlyph12 cjkGlyphs12[] = {",
    ]

    for ch in chars:
        rows = render_glyph_12x12(ch, font, args.threshold)
        hex_rows = ", ".join(f"0x{r:04X}" for r in rows)
        lines.append(f"  {{0x{ord(ch):06X}UL, {{{hex_rows}}}}},  // {ch}")

    lines += [
        "};",
        "",
        f"static const uint16_t cjkGlyphCount12 = {len(chars)};",
        "",
    ]

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    with out_path.open("w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print(f"完成！字型資料大小約 {len(chars) * 28} bytes。")


if __name__ == "__main__":
    main()