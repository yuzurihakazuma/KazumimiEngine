# -*- coding: utf-8 -*-
"""
列車パートの的（列車パート 企画書 2026-12-12 の「止まっている的」「大きな的」）。
棒に付いた紙の看板（menu_target と同じ形）に、絵を表と裏の両方に貼って作る（形のデータは menu_target.bin に裏の面を足した train_target.bin）。

  python tools/train/make_train_target_models.py

  project/resources/craft/textures/train_target_face.png      段ボールの風船（赤い風船に白い的の輪・まわりに紙ふぶき）
  project/resources/craft/textures/train_target_big_face.png  大きな的（金のふちに赤と白の輪・真ん中に大きな星）
  project/resources/craft/models/train_target.gltf            menu_target.gltf の写し（顔の絵を差し替え、裏にも同じ絵）
  project/resources/craft/models/train_target_big.gltf        同上（置く時に 2.5 倍くらいにする）

モデル名が "train_target" で始まる物は、卵コンボで「風船」としてはじける（紙ふぶきの色。game/egg/EggCombo.cpp の TargetStyles）。
"""
import json
import math
import os
import random
import struct

from PIL import Image, ImageChops, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
CRAFT = os.path.normpath(os.path.join(HERE, "..", "..", "project", "resources", "craft"))
SIZE = (512, 512)
RED = (226, 70, 62)
WHITE = (250, 246, 236)
YELLOW = (250, 205, 60)
GOLD = (236, 176, 52)
BLUE = (88, 150, 222)
GREEN = (110, 186, 92)
BROWN = (80, 50, 25)
KRAFT = (196, 152, 104)


def grain(seed, scale=3):
    r = random.Random(seed)
    small = Image.new("L", (SIZE[0] // scale, SIZE[1] // scale))
    small.putdata([r.randint(0, 255) for _ in range(small.width * small.height)])
    return small.resize(SIZE, Image.BILINEAR).filter(ImageFilter.GaussianBlur(1.0))


def paper(color, seed):
    g = grain(seed).point(lambda v: 225 + v // 9)
    return Image.merge("RGB", [ImageChops.multiply(Image.new("L", SIZE, c), g) for c in color])


def cut(base, mask, color, seed, outline=4):
    """紙を切って貼る：少しずらした茶色の影 → 紙の色 → 茶色のふち"""
    shadow = mask.filter(ImageFilter.GaussianBlur(4))
    base.paste(BROWN, (4, 6), shadow.point(lambda v: v * 0.45))
    base.paste(paper(color, seed), (0, 0), mask)
    if outline:
        edge = ImageChops.subtract(mask, mask.filter(ImageFilter.MinFilter(outline * 2 + 1)))
        base.paste(BROWN, (0, 0), edge)


def ellipse_mask(box):
    mask = Image.new("L", SIZE, 0)
    ImageDraw.Draw(mask).ellipse(box, fill=255)
    return mask


def star_points(cx, cy, outer, inner, points=5):
    out = []
    for k in range(points * 2):
        a = -math.pi / 2 + k * math.pi / points
        rr = outer if k % 2 == 0 else inner
        out.append((cx + math.cos(a) * rr, cy + math.sin(a) * rr))
    return out


def balloon_face():
    base = paper(KRAFT, 3)  # 段ボールの地
    rng = random.Random(11)
    # まわりの紙ふぶき
    for i in range(26):
        x, y = rng.randint(30, 482), rng.randint(30, 482)
        if (x - 256) ** 2 / 190 ** 2 + (y - 220) ** 2 / 210 ** 2 < 1.0:
            continue
        w, h = rng.randint(14, 26), rng.randint(8, 14)
        mask = Image.new("L", SIZE, 0)
        a = rng.uniform(0, math.pi)
        pts = [(x + math.cos(a) * w - math.sin(a) * h, y + math.sin(a) * w + math.cos(a) * h),
               (x - math.cos(a) * w - math.sin(a) * h, y - math.sin(a) * w + math.cos(a) * h),
               (x - math.cos(a) * w + math.sin(a) * h, y - math.sin(a) * w - math.cos(a) * h),
               (x + math.cos(a) * w + math.sin(a) * h, y + math.sin(a) * w - math.cos(a) * h)]
        ImageDraw.Draw(mask).polygon([(px * 0.5 + x * 0.5, py * 0.5 + y * 0.5) for px, py in pts], fill=255)
        cut(base, mask, [YELLOW, BLUE, GREEN, WHITE][i % 4], 40 + i, outline=0)
    # ひも（くるっと巻いて下へ）
    draw = ImageDraw.Draw(base)
    string = [(256 + math.sin(t * 0.35) * 18, 400 + t * 4.2) for t in range(0, 26)]
    draw.line(string, fill=BROWN, width=5, joint="curve")
    # 風船（赤）と結び目
    cut(base, ellipse_mask([96, 40, 416, 400]), RED, 5)
    knot = Image.new("L", SIZE, 0)
    ImageDraw.Draw(knot).polygon([(256, 392), (236, 420), (276, 420)], fill=255)
    cut(base, knot, RED, 6, outline=3)
    # 的の輪（白・赤・白）と真ん中の星
    for i, (r, color) in enumerate([(116, WHITE), (84, RED), (52, WHITE)]):
        cut(base, ellipse_mask([256 - r, 220 - r, 256 + r, 220 + r]), color, 20 + i, outline=3)
    star = Image.new("L", SIZE, 0)
    ImageDraw.Draw(star).polygon(star_points(256, 220, 36, 16), fill=255)
    cut(base, star, YELLOW, 30, outline=3)
    # てかり（白い三日月）
    shine = ImageChops.subtract(ellipse_mask([136, 76, 236, 196]), ellipse_mask([152, 96, 252, 216]))
    base.paste(WHITE, (0, 0), shine.filter(ImageFilter.GaussianBlur(2)))
    base.save(os.path.join(CRAFT, "textures", "train_target_face.png"))


def big_face():
    base = paper(GOLD, 8)
    c = 256
    # ぎざぎざの金のふち
    scallop = Image.new("L", SIZE, 0)
    ImageDraw.Draw(scallop).polygon(star_points(c, c, 250, 222, points=18), fill=255)
    cut(base, scallop, GOLD, 9)
    rings = [(210, RED), (172, WHITE), (134, RED), (96, WHITE), (60, RED)]
    for i, (r, color) in enumerate(rings):
        cut(base, ellipse_mask([c - r, c - r, c + r, c + r]), color, 12 + i)
    star = Image.new("L", SIZE, 0)
    ImageDraw.Draw(star).polygon(star_points(c, c, 64, 28), fill=255)
    cut(base, star, YELLOW, 25)
    # 小さな星を 4 つ（ふちの上）
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        s = Image.new("L", SIZE, 0)
        ImageDraw.Draw(s).polygon(star_points(c + math.cos(a) * 190, c + math.sin(a) * 190, 24, 10), fill=255)
        cut(base, s, YELLOW, 50 + k, outline=3)
    base.save(os.path.join(CRAFT, "textures", "train_target_big_face.png"))


def model(name, face):
    g = json.loads(open(os.path.join(CRAFT, "models", "menu_target.gltf"), encoding="utf-8").read())
    for image in g["images"]:
        if image.get("uri", "").endswith("menu_placeholder.png"):
            image["uri"] = "../textures/" + face
    for node in g.get("nodes", []):
        if node.get("name") == "menu_target":
            node["name"] = name
    for mesh in g.get("meshes", []):
        if mesh.get("name") == "menu_target":
            mesh["name"] = name
    # 裏にも同じ絵を貼る：絵の面（最後の部品）を、板の真ん中を通る縦の軸で 180° 回した面を足す。
    #   列車は同じ的の横を、行きと帰りで反対側から通る（はじめの直線と奥の直線）。どちらから見ても的と分かるように
    #   形のデータ（.bin）は menu_target.bin に、足した面の位置と向きを続けて書いた train_target.bin（2 つのモデルで共有）
    data = bytearray(open(os.path.join(CRAFT, "models", "menu_target.bin"), "rb").read())
    primitives = g["meshes"][0]["primitives"]
    front = primitives[-1]
    position = g["accessors"][front["attributes"]["POSITION"]]
    normal = g["accessors"][front["attributes"]["NORMAL"]]
    board = g["accessors"][primitives[1]["attributes"]["POSITION"]]  # 紙の板（表と裏の面の z を取る）
    flip_z = board["min"][2] + board["max"][2]                       # 板の真ん中の 2 倍：z → flip_z - z で裏へ

    def read(accessor):
        view = g["bufferViews"][accessor["bufferView"]]
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        return list(struct.iter_unpack("<3f", bytes(data[start:start + accessor["count"] * 12])))

    def append(values, with_bounds):
        while len(data) % 4:
            data.append(0)
        g["bufferViews"].append({"buffer": 0, "byteOffset": len(data), "byteLength": len(values) * 12, "target": 34962})
        for v in values:
            data.extend(struct.pack("<3f", *v))
        accessor = {"bufferView": len(g["bufferViews"]) - 1, "componentType": 5126, "count": len(values), "type": "VEC3"}
        if with_bounds:
            accessor["min"] = [min(v[i] for v in values) for i in range(3)]
            accessor["max"] = [max(v[i] for v in values) for i in range(3)]
        g["accessors"].append(accessor)
        return len(g["accessors"]) - 1

    back_position = append([(-x, y, flip_z - z) for x, y, z in read(position)], True)
    back_normal = append([(-x, y, -z) for x, y, z in read(normal)], False)
    back = json.loads(json.dumps(front))
    back["attributes"]["POSITION"] = back_position
    back["attributes"]["NORMAL"] = back_normal
    primitives.append(back)
    g["buffers"][0] = {"byteLength": len(data), "uri": "train_target.bin"}
    open(os.path.join(CRAFT, "models", "train_target.bin"), "wb").write(bytes(data))
    json.dump(g, open(os.path.join(CRAFT, "models", name + ".gltf"), "w", encoding="utf-8"), indent=1)


balloon_face()
big_face()
model("train_target", "train_target_face.png")
model("train_target_big", "train_target_big_face.png")
print("wrote train_target / train_target_big (gltf + face png)")
