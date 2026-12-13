# -*- coding: utf-8 -*-
"""
列車パート（的当て）の HUD 素材（make_combo_assets.py と同じ、フェルト・茶色のふち）。

  python tools/hud/make_train_target_assets.py

  project/resources/ui/hud_train_target.png  的（赤と白のフェルトの輪が 3 重・真ん中は赤）。「的 7/12」の左に出す
"""
import os
import random

from PIL import Image, ImageChops, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "project", "resources", "ui"))
BROWN = (70, 45, 20)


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

RED = (225, 70, 60)
WHITE = (250, 246, 236)


def save_train_target():
    size = 128
    sc = 4
    S = size * sc
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    c = S / 2
    rim = Image.new("L", (S, S), 0)
    outer = S * 0.46
    ImageDraw.Draw(rim).ellipse([c - outer, c - outer, c + outer, c + outer], fill=255)
    img.paste(BROWN + (255,), (0, 0), rim)
    # 外から 赤 → 白 → 赤 → 白 → 赤（真ん中）。輪のあいだに細い茶色の線
    radii = [0.42, 0.33, 0.24, 0.15, 0.07]
    for k, ratio in enumerate(radii):
        r = S * ratio
        line = Image.new("L", (S, S), 0)
        ImageDraw.Draw(line).ellipse([c - r - 2 * sc, c - r - 2 * sc, c + r + 2 * sc, c + r + 2 * sc], fill=255)
        img.paste(BROWN + (255,), (0, 0), line)
        ring = Image.new("L", (S, S), 0)
        ImageDraw.Draw(ring).ellipse([c - r, c - r, c + r, c + r], fill=255)
        img.alpha_composite(felt(ring, RED if k % 2 == 0 else WHITE, 31 + k))
    img = img.resize((size, size), Image.LANCZOS)
    path = os.path.join(OUT, "hud_train_target.png")
    img.save(path)
    print("wrote", path)


if __name__ == "__main__":
    save_train_target()
