# -*- coding: utf-8 -*-
"""
列車パート（カメラとシューティング）の HUD 素材（make_combo_assets.py と同じ、フェルト・茶色のふち）。

  python tools/hud/make_train_target_assets.py

  project/resources/ui/hud_train_enemy.png  飛ぶ敵の顔（むらさきのフェルトの丸い体・白い羽・つり目）。「敵 7/12」の左に出す
  project/resources/ui/hud_perfect.png      「パーフェクト！」の札（金色のフェルトのリボンに、白い字・茶色のふち）
"""
import os
import random

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "project", "resources", "ui"))
FONT = r"C:\Windows\Fonts\BIZ-UDGothicB.ttc"
BROWN = (70, 45, 20)
PURPLE = (150, 110, 215)
WHITE = (250, 246, 236)
GOLD = (250, 200, 50)


# make_combo_assets.py と同じフェルトの質感（あちらは読み込むと全部の絵を書き直すので、写しておく）
def grain(size, seed, scale=2):
    r = random.Random(seed)
    small = Image.new("L", (max(1, size[0] // scale), max(1, size[1] // scale)))
    small.putdata([r.randint(0, 255) for _ in range(small.width * small.height)])
    return small.resize(size, Image.BILINEAR).filter(ImageFilter.GaussianBlur(0.7))


def felt(mask, color, seed):
    g = grain(mask.size, seed, 5).point(lambda v: 215 + v // 7)
    face = Image.merge("RGB", [ImageChops.multiply(Image.new("L", mask.size, c), g) for c in color])
    out = Image.new("RGBA", mask.size, (0, 0, 0, 0))
    out.paste(face, (0, 0), mask)
    return out


def shape(size, draw):
    """draw(ImageDraw) で白く塗った形のマスク"""
    m = Image.new("L", size, 0)
    draw(ImageDraw.Draw(m))
    return m


def grow(mask, px):
    """マスクを px だけ太らせる（茶色のふち用）"""
    return mask.filter(ImageFilter.MaxFilter(px * 2 + 1))


def save_train_enemy():
    size = 128
    sc = 4
    S = size * sc
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    c = S / 2
    rim = 5 * sc

    def part(draw, color, seed):
        m = shape((S, S), draw)
        img.paste(BROWN + (255,), (0, 0), grow(m, rim // 2))
        img.alpha_composite(felt(m, color, seed))

    # 羽（左右。体の後ろ）
    for sign in (-1, 1):
        def wing(d, sign=sign):
            x = c + sign * S * 0.30
            d.polygon([(x, c - S * 0.06), (x + sign * S * 0.17, c - S * 0.30), (x + sign * S * 0.13, c + S * 0.02)], fill=255)
            d.ellipse([x - S * 0.10, c - S * 0.16, x + S * 0.10, c + S * 0.08], fill=255)
        part(wing, WHITE, 41 + sign)
    # 体
    r = S * 0.30
    part(lambda d: d.ellipse([c - r, c - r * 0.92, c + r, c + r * 0.92], fill=255), PURPLE, 43)
    # つり目（白目に茶色の瞳。上を斜めに切る）
    d = ImageDraw.Draw(img)
    for sign in (-1, 1):
        ex = c + sign * S * 0.115
        ey = c - S * 0.03
        d.ellipse([ex - S * 0.075, ey - S * 0.085, ex + S * 0.075, ey + S * 0.085], fill=WHITE + (255,), outline=BROWN + (255,), width=2 * sc)
        d.ellipse([ex - S * 0.032 - sign * S * 0.012, ey - S * 0.02, ex + S * 0.032 - sign * S * 0.012, ey + S * 0.055], fill=BROWN + (255,))
        d.line([(ex - sign * S * 0.10, ey - S * 0.035), (ex + sign * S * 0.095, ey - S * 0.125)], fill=BROWN + (255,), width=6 * sc)
    # 口（への字）
    d.arc([c - S * 0.07, c + S * 0.10, c + S * 0.07, c + S * 0.20], 200, 340, fill=BROWN + (255,), width=4 * sc)
    img = img.resize((size, size), Image.LANCZOS)
    path = os.path.join(OUT, "hud_train_enemy.png")
    img.save(path)
    print("wrote", path)


def save_perfect():
    w, h = 760, 170
    s = 2
    img = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))

    # リボン：左右の端が切り込みになった帯（hud_combo.png と同じ形。金色）
    def ribbon(inset):
        m = Image.new("L", img.size, 0)
        d = ImageDraw.Draw(m)
        x0, x1, y0, y1 = (12 + inset) * s, (w - 12 - inset) * s, (22 + inset) * s, (h - 22 - inset) * s
        notch = 30 * s
        d.polygon([(x0, y0), (x1, y0), (x1 - notch, (y0 + y1) // 2), (x1, y1), (x0, y1), (x0 + notch, (y0 + y1) // 2)], fill=255)
        return m
    img.paste(BROWN + (255,), (0, 0), ribbon(0))
    img.alpha_composite(felt(ribbon(6), GOLD, 51))
    d = ImageDraw.Draw(img)
    for y in (36 * s, (h - 36) * s):
        for x in range(64 * s, (w - 64) * s, 22 * s):
            d.line([(x, y), (x + 11 * s, y)], fill=(255, 250, 235, 230), width=3 * s)
    font = ImageFont.truetype(FONT, 84 * s)
    text = "パーフェクト！"
    box = d.textbbox((0, 0), text, font=font, stroke_width=7 * s)
    tx = (img.width - (box[2] - box[0])) // 2 - box[0]
    ty = (img.height - (box[3] - box[1])) // 2 - box[1]
    d.text((tx, ty), text, font=font, fill=(255, 255, 255), stroke_width=7 * s, stroke_fill=BROWN)
    img = img.resize((w, h), Image.LANCZOS)
    path = os.path.join(OUT, "hud_perfect.png")
    img.save(path)
    print("wrote", path)


if __name__ == "__main__":
    save_train_enemy()
    save_perfect()
