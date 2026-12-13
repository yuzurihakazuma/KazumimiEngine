# -*- coding: utf-8 -*-
"""
ブメリンの頭の葉っぱ＝ブーメランのモデルを作る（ブメリン 企画書）。Blender は使わない。

  python tools/enemy/make_boomerang_leaf.py

  project/resources/enemy/boomerang_leaf.obj / .mtl / boomerang_leaf.png
  ・「く」の字に曲がった葉っぱ。真ん中がふくらんだ、ふちの丸い形（ほかの敵と同じ、粘土のような丸さ）。色は淡い緑（ドングリンの葉っぱの色）
  ・真ん中が原点・Y が上・長さは X の向き（およそ 0.7m）。絵は、上から見た形のまま貼る（淡い緑の地に、明るい葉脈）
"""
import math
import os

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "..", "project", "resources", "enemy"))
HALF_LENGTH = 0.36   # 葉っぱの長さの半分(m)
HALF_WIDTH = 0.14    # いちばん太い所の、幅の半分(m)
BEND = 0.13          # 「く」の字の曲がり（真ん中が前へ出る量 m）
PUFF_TOP = 0.075     # 上へのふくらみ(m)。横から見ても線にならないよう、厚めにする
PUFF_BOTTOM = 0.02   # 下へのふくらみ(m)
STEPS = 16           # 長さの向きの分け方
ACROSS = [-1.0, -0.8, -0.45, 0.0, 0.45, 0.8, 1.0]  # 幅の向きの分け方（ふちを細かく＝丸く見える）
TEXTURE = 128
LEAF = (182, 222, 160)   # 地の色（淡い緑）
EDGE = (160, 208, 142)   # ふちの色（少し濃い）
VEIN = (226, 242, 204)   # 葉脈（明るい）


def center(t):
    """葉っぱの芯（t＝-1〜1）。真ん中が +Z へ出る"""
    return (HALF_LENGTH * t, BEND * (1.0 - t * t) - BEND * 0.5)


def half_width(t):
    return HALF_WIDTH * max(0.0, 1.0 - t * t) ** 0.55


def point(t, u, top):
    """t＝長さの向き・u＝幅の向き（どちらも -1〜1）の所の点。top＝上の面か"""
    x, z = center(t)
    w = half_width(t)
    dome = math.sqrt(max(0.0, 1.0 - u * u)) * (w / HALF_WIDTH)  # ふちと両はしは 0
    return (x, (PUFF_TOP if top else -PUFF_BOTTOM) * dome, z + u * w)


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def main():
    os.makedirs(OUT, exist_ok=True)
    rows, cols = STEPS + 1, len(ACROSS)
    verts, uvs, faces = [], [], []
    min_x, max_x = -HALF_LENGTH, HALF_LENGTH
    zs = [point(-1.0 + 2.0 * i / STEPS, u, True)[2] for i in range(rows) for u in (-1.0, 1.0)]
    min_z, max_z = min(zs), max(zs)
    for top in (True, False):
        base = len(verts)
        for i in range(rows):
            t = -1.0 + 2.0 * i / STEPS
            for u in ACROSS:
                p = point(t, u, top)
                verts.append(p)
                uvs.append(((p[0] - min_x) / (max_x - min_x), (p[2] - min_z) / (max_z - min_z)))
        for i in range(rows - 1):
            for j in range(cols - 1):
                a, b = base + i * cols + j, base + i * cols + j + 1
                c, d = base + (i + 1) * cols + j + 1, base + (i + 1) * cols + j
                faces += [(a, b, c), (a, c, d)] if top else [(a, c, b), (a, d, c)]
    # 面の向きを、上の面は上・下の面は下にそろえる（X が長さ・Z が幅なので、最初の三角で確かめて、逆なら全部を裏返す）
    first = cross(sub(verts[faces[2][1]], verts[faces[2][0]]), sub(verts[faces[2][2]], verts[faces[2][0]]))
    if first[1] < 0.0:
        faces = [(a, c, b) for a, b, c in faces]
    # 頂点の向き＝まわりの面の向きの平均（なめらかに見える）。上と下は別の頂点なので、ふちに細い折り目が残る（葉っぱのふち）
    normals = [[0.0, 0.0, 0.0] for _ in verts]
    for a, b, c in faces:
        n = cross(sub(verts[b], verts[a]), sub(verts[c], verts[a]))
        for k in (a, b, c):
            for axis in range(3):
                normals[k][axis] += n[axis]
    lines = ["# tools/enemy/make_boomerang_leaf.py", "mtllib boomerang_leaf.mtl", "o BoomerangLeaf"]
    lines += [f"v {x:.5f} {y:.5f} {z:.5f}" for x, y, z in verts]
    lines += [f"vt {u:.5f} {v:.5f}" for u, v in uvs]
    for k, n in enumerate(normals):
        length = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2)
        if length < 1e-9:  # 両はしの 1 点に集まる所：上の面は上・下の面は下
            n, length = [0.0, 1.0 if k < len(verts) // 2 else -1.0, 0.0], 1.0
        lines.append(f"vn {n[0] / length:.5f} {n[1] / length:.5f} {n[2] / length:.5f}")
    lines += ["usemtl LeafMat", "s 1"]
    for a, b, c in faces:
        if len({verts[a], verts[b], verts[c]}) < 3:
            continue  # 両はしの、つぶれた三角は書かない
        lines.append(f"f {a + 1}/{a + 1}/{a + 1} {b + 1}/{b + 1}/{b + 1} {c + 1}/{c + 1}/{c + 1}")
    open(os.path.join(OUT, "boomerang_leaf.obj"), "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")
    open(os.path.join(OUT, "boomerang_leaf.mtl"), "w", encoding="utf-8", newline="\n").write(
        "newmtl LeafMat\nNs 30.0\nKa 1.0 1.0 1.0\nKs 0.1 0.1 0.1\nKe 0.0 0.0 0.0\nNi 1.45\nd 1.0\nillum 2\nmap_Kd boomerang_leaf.png\n")

    # 絵：ふちは少し濃く、芯と斜めの葉脈は明るく
    scale = 4
    size = TEXTURE * scale
    image = Image.new("RGB", (size, size), EDGE)
    draw = ImageDraw.Draw(image)

    def pixel(x, z):
        return ((x - min_x) / (max_x - min_x) * (size - 1), (1.0 - (z - min_z) / (max_z - min_z)) * (size - 1))  # 画像は上が v=1

    inner = []
    for u in (-0.82, 0.82):
        side = [pixel(*((lambda p: (p[0], p[2]))(point(-1.0 + 2.0 * i / 40, u, True)))) for i in range(41)]
        inner += side if u < 0 else side[::-1]
    draw.polygon(inner, fill=LEAF)
    draw.line([pixel(*center(-0.92 + 1.84 * i / 40)) for i in range(41)], fill=VEIN, width=3 * scale)
    for i in range(1, 8):
        t = -1.0 + 2.0 * i / 8
        x, z = center(t)
        w = half_width(t) * 0.72
        lean = 0.05 if t < 0 else -0.05
        for side in (-1.0, 1.0):
            draw.line([pixel(x, z), pixel(x + lean, z + side * w)], fill=VEIN, width=scale + 2)
    image = image.filter(ImageFilter.GaussianBlur(scale * 0.6)).resize((TEXTURE, TEXTURE), Image.LANCZOS)
    image.save(os.path.join(OUT, "boomerang_leaf.png"))
    print("wrote boomerang_leaf.obj / .mtl / .png", len(verts), "verts", len(faces), "faces")


if __name__ == "__main__":
    main()
