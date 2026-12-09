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
    if not badge:
        return
    bb = draw.textbbox((0, 0), badge, font=fnt)
    bw = bb[2] - bb[0] + 16
    round_rect(draw, (W - 16 - bw, 8, W - 16, 32), 4, YELLOW)
    center_text(draw, (W - 16 - bw, 8, W - 16, 32), badge, fnt, INK)


def hint(draw, fnt, keys):
    x = 12
    y = H - 42
    for key, label in keys:
        bb = draw.textbbox((0, 0), key, font=fnt)
        kw = max(22, bb[2] - bb[0] + 12)
        round_rect(draw, (x, y, x + kw, y + 26), 4, WHITE, INK, 1)
        center_text(draw, (x, y, x + kw, y + 26), key, fnt, INK)
        text(draw, (x + kw + 6, y + 3), label, fnt, CREAM)
        gap = draw.textbbox((0, 0), label, font=fnt)
        x += kw + 8 + (gap[2] - gap[0]) + 16


def row(draw, box, title, tag, on, f_title, f_small):
    if on:
        round_rect(draw, box, 8, YELLOW, CREAM, 2)
        name_c, tag_c = INK, (90, 60, 10)
    else:
        round_rect(draw, box, 8, ROW)
        name_c, tag_c = CREAM, MUTED
    x0, y0, x1, y1 = box
    text(draw, (x0 + 18, y0 + (y1 - y0 - 28) / 2), title, f_title, name_c)
    tb = draw.textbbox((0, 0), tag, font=f_small)
    text(draw, (x1 - 18 - (tb[2] - tb[0]), y0 + (y1 - y0 - 18) / 2), tag, f_small, tag_c)


def library_top(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "书库", "3 本")
    round_rect(d, (14, 44, W - 14, H - 14), 10, TEAL, CREAM, 3)
    round_rect(d, (36, 72, 196, 332), 6, PAPER, CREAM, 3)
    center_text(d, (36, 150, 196, 210), "三体", f_title, PAPER_INK)
    text(d, (224, 84), "三体", f_title, CREAM)
    text(d, (224, 132), "刘慈欣", f_body, WHITE)
    text(d, (224, 176), "读到  第一章", f_body, MUTED)
    text(d, (224, 230), "12 / 48", f_body, CREAM)
    round_rect(d, (224, 274, W - 48, 292), 4, TEAL_DARK)
    round_rect(d, (224, 274, 224 + 150, 292), 4, YELLOW)
    img.save(path)


def library_bot(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "书架", "")
    books = [
        ("三体", "第一章", True),
        ("基地", "未读", False),
        ("流浪地球", "已读完", False),
    ]
    y = 52
    for name, tag, on in books:
        row(d, (18, y, W - 18, y + 86), name, tag, on, f_title, f_small)
        y += 98
    hint(d, f_small, [("A", "阅读"), ("Y", "设置"), ("B", "返回")])
    img.save(path)


def read_top(path, f_title, f_body, f_small):
    img, d = screen()
    round_rect(d, (8, 8, W - 8, H - 8), 8, PAPER, CREAM, 2)
    text(d, (40, 36), "第一章", f_title, PAPER_INK)
    body = [
        "红岸基地的黄昏很长。叶文洁沿着",
        "铁轨走，风把天线的影子拉过整面",
        "山坡。她不知道这封信会走多远，",
        "只知道再不发出去，就没有下一次",
        "黄昏了。",
    ]
    y = 96
    for line in body:
        text(d, (40, y), line, f_body, PAPER_INK)
        y += 46
    page = "12"
    pb = d.textbbox((0, 0), page, font=f_small)
    text(d, (W - 48 - (pb[2] - pb[0]), H - 48), page, f_small, (140, 116, 88))
    img.save(path)


def read_bot(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "三体", "阅读")
    menus = [("目录", True), ("书签", False), ("进度", False)]
    x = 18
    for name, on in menus:
        w = 120
        round_rect(d, (x, 48, x + w, 88), 6, YELLOW if on else ROW, CREAM if on else None, 2 if on else 0)
        center_text(d, (x, 48, x + w, 88), name, f_small, INK if on else CREAM)
        x += w + 12
    chapters = ["序", "第一章", "第二章", "第三章"]
    y = 102
    for i, name in enumerate(chapters):
        row(d, (18, y, W - 18, y + 64), name, "", i == 1, f_title, f_small)
        y += 72
    hint(d, f_small, [("A", "跳转"), ("L", "上页"), ("R", "下页"), ("B", "书库")])
    img.save(path)


def settings_top(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "设置", "书源")
    round_rect(d, (14, 44, W - 14, H - 14), 10, TEAL, CREAM, 3)
    text(d, (36, 68), "示例书源", f_title, CREAM)
    text(d, (36, 116), "ex.example", f_body, WHITE)
    text(d, (36, 160), "搜索、目录、正文都是静态规则。", f_body, MUTED)
    chips = [("已启用", True), ("静态规则", False)]
    x = 36
    y = 230
    for label, on in chips:
        bb = d.textbbox((0, 0), label, font=f_small)
        w = bb[2] - bb[0] + 28
        if x + w > W - 36:
            x = 36
            y += 52
        round_rect(d, (x, y, x + w, y + 40), 6, YELLOW if on else TEAL_DARK, None if on else CREAM, 0 if on else 2)
        center_text(d, (x, y, x + w, y + 40), label, f_small, INK if on else CREAM)
        x += w + 12
    img.save(path)


def settings_bot(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "书源", "4")
    rows = [
        ("示例书源", "已启用", True),
        ("笔趣阁", "已启用", False),
        ("脚本源", "需要脚本", False),
        ("网页源", "需要 WebKit", False),
    ]
    y = 48
    for name, tag, on in rows:
        row(d, (18, y, W - 18, y + 72), name, tag, on, f_title, f_small)
        y += 80
    hint(d, f_small, [("X", "新建"), ("Y", "导入"), ("A", "启用"), ("B", "返回")])
    img.save(path)


def compose_top(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "新建书源", "拼音")
    fields = [
        ("名称", "书", True),
        ("网址", "https://ex.example", False),
        ("搜索", "/search?q={{key}}", False),
        ("列表", ".book-item", False),
        ("书名", "h3 a@text", False),
        ("正文", "#content@text", False),
    ]
    y = 48
    for label, value, on in fields:
        box = (18, y, W - 18, y + 64)
        round_rect(d, box, 8, YELLOW if on else ROW, CREAM if on else None, 2 if on else 0)
        text(d, (32, y + 16), label, f_small, INK if on else MUTED)
        shown = value + ("shu" if on else "")
        text(d, (120, y + 14), shown, f_title, INK if on else CREAM)
        y += 70
    img.save(path)


def compose_bot(path, f_title, f_body, f_small):
    img, d = screen()
    header(d, f_small, "系统词库", "shu")
    words = ["书", "树", "数", "输", "熟", "属", "术", "述", "束"]
    x = 16
    for i, word in enumerate(words):
        w = 64
        on = i == 0
        round_rect(d, (x, 46, x + w, 96), 6, YELLOW if on else ROW, CREAM if on else None, 2 if on else 0)
        center_text(d, (x, 46, x + w, 96), word, f_title, INK if on else CREAM)
        x += w + 6
    rows = ["qwertyuiop", "asdfghjkl", "zxcvbnm"]
    y = 118
    for ri, row_keys in enumerate(rows):
        key_w = 56
        span = len(row_keys) * key_w + (len(row_keys) - 1) * 6
        x = (W - span) / 2
        for ch in row_keys:
            on = ch == "u"
            round_rect(d, (x, y, x + key_w, y + 64), 6, YELLOW if on else CARD, CREAM if on else None, 2 if on else 0)
            center_text(d, (x, y, x + key_w, y + 64), ch, f_body, INK if on else CREAM)
            x += key_w + 6
        y += 72
    hint(d, f_small, [("A", "键入"), ("B", "删除"), ("Y", "选词"), ("START", "保存")])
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
    library_top(out / "library-top.png", f_title, f_body, f_small)
    library_bot(out / "library-bot.png", f_title, f_body, f_small)
    read_top(out / "read-top.png", f_title, f_body, f_small)
    read_bot(out / "read-bot.png", f_title, f_body, f_small)
    settings_top(out / "settings-top.png", f_title, f_body, f_small)
    settings_bot(out / "settings-bot.png", f_title, f_body, f_small)
    compose_top(out / "compose-top.png", f_title, f_body, f_small)
    compose_bot(out / "compose-bot.png", f_title, f_body, f_small)
    stack(out / "library-top.png", out / "library-bot.png", out / "library.png")
    stack(out / "read-top.png", out / "read-bot.png", out / "reading.png")
    stack(out / "settings-top.png", out / "settings-bot.png", out / "settings.png")
    stack(out / "compose-top.png", out / "compose-bot.png", out / "compose.png")
    print(f"font={face}")
    for name in ("library.png", "reading.png", "settings.png", "compose.png"):
        print(out / name)


if __name__ == "__main__":
    main()
