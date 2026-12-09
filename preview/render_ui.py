#!/usr/bin/env python3
"""Draw RG DS dual-screen previews in the BananaOS pixel-menu style.

This is a layout preview, not the firmware. GitHub Actions runs it headlessly
and uploads the PNGs.
"""

import argparse
import os
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H = 640, 480

INK = (23, 22, 28)
BEZEL = (14, 13, 16)
DOT = (32, 30, 36)
TEAL = (84, 108, 111)
TEAL_DARK = (62, 84, 86)
CREAM = (226, 216, 196)
PAPER = (236, 226, 204)
PAPER_INK = (42, 36, 28)
YELLOW = (240, 180, 41)
YELLOW_DEEP = (214, 150, 24)
WHITE = (244, 240, 232)
MUTED = (176, 168, 150)
CARD = (36, 34, 42)
ROW = (48, 46, 54)


def find_font():
    env = os.environ.get("BBS_FONT")
    candidates = [
        env,
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/opentype/noto/NotoSerifCJK-Regular.ttc",
        "/usr/share/fonts/truetype/noto/NotoSansCJK-Regular.ttc",
        "/System/Library/Fonts/Hiragino Sans GB.ttc",
        "/System/Library/Fonts/STHeiti Light.ttc",
    ]
    for path in candidates:
        if path and Path(path).is_file():
            return path
    raise SystemExit("no CJK font found; set BBS_FONT")


def font(path, size):
    return ImageFont.truetype(path, size, index=0)


def dotted(base, color, dot, step=4):
    px = base.load()
    w, h = base.size
    for y in range(h):
        for x in range(w):
            px[x, y] = dot if (x + y) % step == 0 else color


def round_rect(draw, box, radius, fill, outline=None, width=1):
    draw.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=width)


def text(draw, xy, s, fnt, fill):
    draw.text(xy, s, font=fnt, fill=fill)


def center_text(draw, box, s, fnt, fill):
    x0, y0, x1, y1 = box
    bbox = draw.textbbox((0, 0), s, font=fnt)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    text(draw, (x0 + (x1 - x0 - tw) / 2, y0 + (y1 - y0 - th) / 2 - 1), s, fnt, fill)


def screen():
    img = Image.new("RGB", (W, H), BEZEL)
    dotted(img, BEZEL, DOT, 4)
    return img, ImageDraw.Draw(img)


def header(draw, fnt, title, badge):
    text(draw, (16, 10), title, fnt, CREAM)
    bb = draw.textbbox((0, 0), badge, font=fnt)
    bw = bb[2] - bb[0] + 16
    round_rect(draw, (W - 16 - bw, 8, W - 16, 32), 4, YELLOW)
    center_text(draw, (W - 16 - bw, 8, W - 16, 32), badge, fnt, INK)


def hint(draw, fnt, keys):
    x = 12
    y = H - 42
    for key, label in keys:
        kw = 28 if len(key) > 1 else 22
        round_rect(draw, (x, y, x + kw, y + 26), 4, WHITE, INK, 1)
        center_text(draw, (x, y, x + kw, y + 26), key, fnt, INK)
        text(draw, (x + kw + 6, y + 3), label, fnt, CREAM)
        gap = draw.textbbox((0, 0), label, font=fnt)
        x += kw + 8 + (gap[2] - gap[0]) + 16


def sources_top(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "书源", "RG DS")
    round_rect(d, (14, 44, W - 14, H - 14), 10, TEAL, CREAM, 3)
    text(d, (36, 64), "示例书源", f_title, CREAM)
    text(d, (36, 108), "ex.example  ·  静态规则", f_body, MUTED)
    lines = [
        "搜索、目录、正文都是 CSS 规则。",
        "这台 3 GB 的 RG DS 还会收下脚本和 WebView。",
        "Plus 只保留这一层，带 <js> 的源会标成不支持。",
    ]
    y = 160
    for line in lines:
        text(d, (36, y), line, f_body, WHITE)
        y += 36
    round_rect(d, (36, 300, 210, 344), 6, TEAL_DARK, CREAM, 2)
    center_text(d, (36, 300, 210, 344), "可导入", f_body, CREAM)
    round_rect(d, (224, 300, 420, 344), 6, YELLOW)
    center_text(d, (224, 300, 420, 344), "3 GB 脚本档", f_small, INK)
    img.save(path)


def sources_bot(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "我的书源", "4")
    rows = [
        ("示例书源", "静态", True),
        ("笔趣阁", "静态", False),
        ("脚本源", "需要脚本", False),
        ("网页源", "需要 WebKit", False),
    ]
    y = 52
    for name, tag, on in rows:
        box = (18, y, W - 18, y + 72)
        if on:
            round_rect(d, box, 8, YELLOW, CREAM, 2)
            name_c, tag_c = INK, (90, 60, 10)
        else:
            round_rect(d, box, 8, ROW, None, 0)
            name_c, tag_c = CREAM, MUTED
        text(d, (36, y + 18), name, f_title, name_c)
        tb = d.textbbox((0, 0), tag, font=f_small)
        text(d, (W - 36 - (tb[2] - tb[0]), y + 24), tag, f_small, tag_c)
        y += 82
    hint(d, f_small, [("A", "打开"), ("B", "返回"), ("Y", "检测")])
    img.save(path)


def read_top(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "三体", "12 / 48")
    round_rect(d, (14, 44, W - 14, H - 14), 10, PAPER, CREAM, 3)
    text(d, (36, 62), "第一章", f_title, PAPER_INK)
    body = [
        "红岸基地的黄昏很长。叶文洁沿着铁轨",
        "走，风把天线的影子拉过整面山坡。",
        "她不知道这封信会走多远，只知道再",
        "不发出去，就没有下一次黄昏了。",
    ]
    y = 118
    for line in body:
        text(d, (36, y), line, f_body, PAPER_INK)
        y += 40
    text(d, (36, H - 58), "示例书源", f_small, (120, 96, 70))
    img.save(path)


def read_bot(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "目录", "正文")
    chapters = ["序", "第一章", "第二章", "第三章"]
    y = 52
    for i, name in enumerate(chapters):
        on = i == 1
        box = (18, y, W - 18, y + 64)
        round_rect(d, box, 8, YELLOW if on else ROW, CREAM if on else None, 2 if on else 0)
        text(d, (36, y + 16), name, f_title, INK if on else CREAM)
        y += 72
    hint(d, f_small, [("L", "上一页"), ("R", "下一页"), ("B", "书源")])
    img.save(path)


def stack(top_path, bot_path, out_path):
    top = Image.open(top_path)
    bot = Image.open(bot_path)
    gap = 18
    canvas = Image.new("RGB", (W, H * 2 + gap), (8, 8, 10))
    canvas.paste(top, (0, 0))
    canvas.paste(bot, (0, H + gap))
    canvas.save(out_path)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default="preview/shots")
    args = parser.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    face = find_font()
    f_title = font(face, 28)
    f_body = font(face, 22)
    f_small = font(face, 18)
    sources_top(out / "sources-top.png", f_title, f_body, f_small)
    sources_bot(out / "sources-bot.png", f_title, f_body, f_small)
    read_top(out / "read-top.png", f_title, f_body, f_small)
    read_bot(out / "read-bot.png", f_title, f_body, f_small)
    stack(out / "sources-top.png", out / "sources-bot.png", out / "sources.png")
    stack(out / "read-top.png", out / "read-bot.png", out / "reading.png")
    print(f"font={face}")
    for name in ("sources.png", "reading.png"):
        print(out / name)


if __name__ == "__main__":
    main()
