# -*- coding: utf-8 -*-
"""
stage1 の列車パートの敵のウェーブ・車両の上のたまご花・区間ごとのカメラを置く（列車パート（カメラとシューティング）企画書）。何度流しても同じ結果になる。

  python tools/train/make_train_targets.py

  列車の道のり（線路の距離）：駅 0 → はじめの直線（東へ）44 → 右のカーブ 84 → 手前の直線（西へ）150 → 左のカーブ 222 → 奥の直線（東へ）300 → 向こうの駅 361

  ・背景の手直し resources/map/stage1_backdrop_edit.json の "added" に、group 7200 の物を書く（前の group 7200 は消してから）
      地面に立てる的（風船の的・大きな的）は、2026-12-13 にやめた（TARGETS が空）。置く仕組みは残してある
    置く所は、決めた所の近くで「まわりの地面が平ら・木や柵や道に重ならない・線路から見て木のかげにならない」所を探す
    （前は真下の地面の高さだけ見ていたので、段差や切り通しのふち・ブロックの角に立っていた）
    奥の直線の的は x 127〜171 に置かない（はじめの直線で、線路の 9m 外にいるカメラのすぐ前に来る）
  ・マップ resources/map/stage1.json
      "enemies" に、列車で飛び出す敵（popTrain あり）を 4 匹（前の飛び出す敵は消してから）。手前の直線の内側の道（レール 13・8）
      "railTrains"[16] の "waves" に、列車の敵のウェーブ（敵はステージに置かず、列車が通った時にその場で生まれる）
      "eggFlowers" に、車両（レール 16）の上のたまご花を 2 本（前の、レール 16 の花は消してから）。乗っている間ずっと卵を補充できる
      "railTrains"[16] に "targetGame": 1（的当てあり）
      "railCameras"[16] の "sections"（区間ごとのカメラ）
        駅を出てすぐは、列車カメラの初めの設定（外側 9m・高さ 5m）。駅の決まった画（線路の南）から、列車の後ろを回って外側（北）へ移る。
        この移る時間（railCameras[16] の blendSec）を 5 秒にして、ゆっくり回す
        （内側から撮り続けて右のカーブで外側へ移る形も試したが、列車の前を通ると機関車の煙が画面をふさぐのでやめた）
        奥の直線は、真上からではなく高めの斜め（真上からだと、立っている的が板に見えない）
        終わりの 60m は、列車の後ろを回って内側（南）へ。向こうの駅の決まった画（"station1"）も同じ側＝降りた後のいつものカメラと同じ向き
        （着いた時と降りた時に、カメラが大きく動かない）
  置いた後はエディタで動かしてよい（背景エディタ・敵エディタ・配置エディタ・レールのカメラ）。もう一度流すと、ここに書いた値に戻る。
"""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
MAP = os.path.normpath(os.path.join(HERE, "..", "..", "project", "resources", "map"))
STAGE = os.path.join(MAP, "stage1.json")
BACKDROP = os.path.join(MAP, "stage1_backdrop.json")
EDIT = os.path.join(MAP, "stage1_backdrop_edit.json")

TRAIN = 16            # 列車の足場のレール
GROUP = 7200          # この道具が置く背景の物のまとまり
GROUND_TOP = 0.62     # ground_block_step の高さ（倍率 1 の時。底が原点）
GROUND_HALF = 1.005   # ground_block_step の半分の幅（倍率 1 の時）
# 的を置ける所の決まり（置く所は、決めた所の近くから探す）
FOOT_PER_SCALE = 0.7   # 的のまわりで「平ら」を求める半径(m)＝大きさ × これ（大きさ 2.2 で 1.5m）
FLAT_TOLERANCE = 0.06  # その中の地面の高さの差がこれ以下なら平ら(m)
WALL_CLEAR = 1.0       # 平らな半径に足して、この中に高い壁・深い段差が無いこと(m)
WALL_MAX = 0.8         # 壁・段差とみなす高さの差(m)。低い段々はよい
OBJECT_CLEAR = 0.8     # 木・岩・看板などから、平らな半径に足して離す(m)
SMALL_CLEAR = -0.6     # 花・柵は低いので、平らな半径より内側まで近くてよい(m)
ROOF_HALF = 0.9        # 車両の屋根の半分の幅(m)
FACE_BOTTOM = 0.44     # 的の絵の下のふちの、地面からの高さ（倍率 1 の時。m）
ROAD_CLEAR = 1.6       # 道（上にブロックや敵が載る）から、平らな半径に足して離す(m)
TREE_SHADE = 1.3       # 線路と的を結ぶ線から、木がこれより近いと木のかげ(m)
TARGET_SPACING = 7.0   # 的どうしの間(m)
SEARCH_STEP = 0.5      # 線路に沿って探す刻み(m)
SEARCH_ALONG = 20      # 線路に沿って前後に探す回数（± 10m）
SEARCH_OUT_STEP = 0.25 # 線路から離す向きに探す刻み(m)
SEARCH_OUT = 20        # 離す向きに探す回数（+5m まで）
OUT_COST = 2.0         # 離す 1m を、沿う 2m と同じ重さで数える

# 置く物：(線路の距離 m, 内側へ離す m（負＝外側へ）, モデル, 大きさ, 大きな的か)
TARGETS = [
    # 2026-12-13：地面に立てる的はやめた（ユーザー「想像している物ではない。浮いている所へ卵を投げたい」）。
    #   置く仕組みは残してあるので、ここに行を書けばまた置ける。例：(88.0, 4.5, "train_target", 2.2, False)
]
# 飛び出す敵：(レール, 距離, 種類 0 ドングリン / 1 カミバナ / 2 フワリン, 立っている秒, 列車がどれだけ手前に来たら立つか m)
# 2026-12-13：ユーザー「一旦、的の部分と敵を消して」→ 今は 1 つも置かない。前の並びは下に残してある（# を外せば戻る）
POPUPS = []
#   POPUPS = [
#       (13, 14.0, 0, 3.5, 9.0),
#       (13, 7.5, 2, 3.5, 9.0),
#       (13, 1.0, 1, 3.5, 9.0),
#       (8, 2.0, 0, 4.0, 11.0),
#   ]
POPUP_SCALE = 2.0
# 列車の敵のウェーブ（列車パート 企画書）：列車が線路の「出る所」を通ると、敵がその場で生まれる（ステージには置かない）。
#   (出る所 m, 種類 0 ドングリン / 1 カミバナ / 2 フワリン / 3 ブメリン, 数, 間隔 秒, 方向, 飛び方, いる秒, 大きさ)
#   方向   0 内側の奥 / 1 空の上 / 2 前から / 3 後ろから
#   飛び方 0 並んで体当たり / 1 横切る / 2 編隊 / 3 回り込む / 4 正面から突っ込む / 5 運んで落とす / 6 列車に乗る（屋根の上。出る所 0＝発車の時から）
#   体力は書かない＝自動（大きさ 2.5 以上は卵 3 回）。足場（レール 16）は、まっすぐな 4 両（このスクリプトは足場を書き換えない）
#   一周で 27 体（企画書の「20〜30 体」）。エディタ：列車のレール → 動きタブ →「列車の敵（ウェーブ）」で変えられる
WAVES = [
    (0.0, 0, 2, 0.0, 2, 6, 4.0, 1.0),     # 発車の時から：ドングリン 2 体が、前の 2 両の屋根に乗っている（歩く・踏める）
    (30.0, 2, 3, 0.0, 0, 0, 4.0, 1.5),    # はじめの直線：3 体が横に並ぶ（やり方が分かるように、ゆっくり）
    (62.0, 2, 4, 0.0, 2, 2, 3.0, 1.5),    # 右のカーブ：前から、4 体の編隊が飛び抜ける
    (95.0, 2, 2, 0.0, 1, 5, 2.0, 1.5),    # 手前の直線：空の上から、ドングリンを運んで来て落とす（予測線が出る。前は「1 体ずつ横切る ×3」）
    (125.0, 2, 2, 0.0, 3, 3, 4.0, 1.5),   # 手前の直線：後ろから回り込んで、前に出る
    (140.0, 3, 1, 0.0, 3, 6, 4.0, 1.0),   # 手前の直線の終わり：ブメリンが、いちばん後ろの車両の屋根に降りて来る（駅に着くまで、ブーメランを投げて来る）
    (160.0, 2, 4, 0.0, 3, 2, 3.0, 1.5),   # 左のカーブ：後ろから、4 体の編隊
    (200.0, 2, 1, 0.0, 1, 0, 5.0, 3.0),   # 左のカーブの出口：大きな敵が 1 体（空の上から降りて来て、体当たり）
    (235.0, 2, 3, 0.0, 0, 5, 1.5, 1.5),   # 奥の直線（見下ろし）：3 体がドングリンを運んで来て、順に落とす（前は「3 体が横に並ぶ」）
    (265.0, 2, 2, 0.0, 2, 4, 0.0, 1.5),   # 奥の直線：正面から突っ込んで来る
    (298.0, 2, 3, 0.5, 0, 1, 2.5, 1.5),   # 向こうの駅の手前：横切る
]
# 車両の上のたまご花：(足場のレールの上の距離 m, 実るまでの秒)。足場の両はしの車両に 1 本ずつ
FLOWERS = [(0.9, 1.0), (7.1, 1.0)]
RUN_CAMERA = (9.0, 5.0)  # 列車カメラの初めの設定（区間の前）：(外へ離れる m, 高さ m)
STATION_BLEND_SEC = 5.0  # 駅の決まった画 ⇔ 走っている間のカメラの、移る秒（発車の回り込みをゆっくり）
# 区間ごとのカメラ：(始まりの距離 m, 種類 0 外側から追う / 1 見下ろし, 外へ離れる m, 高さ m, 先を見る m, 真ん中へ向ける割合, 移る秒, 視野角)
#   区間の前（駅を出てすぐ）は、列車カメラの初めの設定（外側 9m・高さ 5m）
SECTIONS = [
    (44.0, 0, 11.0, 6.5, 4.0, 0.45, 2.0, 45.0),   # 右のカーブ：少し上に引く
    (84.0, 0, 9.0, 4.5, 6.0, 0.3, 1.5, 45.0),     # 手前の直線：横からの低め
    (150.0, 0, 12.0, 7.0, 4.0, 0.5, 1.5, 45.0),   # 左のカーブ：少し上に引く
    (222.0, 1, 8.0, 10.0, 5.0, 0.3, 2.0, 50.0),   # 奥の直線：高めの斜めから見下ろす
    (300.0, 0, -9.0, 5.0, 5.0, 0.0, 3.5, 45.0),   # 向こうの駅へ：列車の後ろを回って内側（南）へ。降りた後のカメラと同じ側
]
# 向こうの駅に着いた時の決まった画：(位置, 見る所)。線路の終わりの点からのずれ(m)。
#   列車が止まる所（終わりの点の 7.75m 手前が足場の真ん中）を、降りた後のいつものカメラ（南から 10m・高さ 3.5m）と同じ向きで見る。
#   前は北東から畑の真ん中の方を向く画で、着く→その画へ動く→降りるといつものカメラへ戻る、とカメラが 2 回大きく動いていた
STATION1_SHOT = ((-7.75, 4.0, -11.0), (-7.75, 1.0, 0.0))



def point(p):
    return (p["x"], p["y"], p["z"]) if isinstance(p, dict) else tuple(p)


def catmull(p0, p1, p2, p3, t):
    return tuple(0.5 * ((2 * b) + (-a + c) * t + (2 * a - 5 * b + 4 * c - e) * t * t + (-a + 3 * b - 3 * c + e) * t ** 3)
                 for a, b, c, e in zip(p0, p1, p2, p3))


def sample_rail(nodes, step_per_segment=200):
    """線路を細かく区切って (距離, 点) の並びにする（ゲームと同じ Catmull-Rom。長さはゲームとほぼ同じになる）"""
    out = [(0.0, nodes[0])]
    total, prev = 0.0, nodes[0]
    for i in range(len(nodes) - 1):
        p0, p1, p2, p3 = nodes[max(i - 1, 0)], nodes[i], nodes[i + 1], nodes[min(i + 2, len(nodes) - 1)]
        for k in range(1, step_per_segment + 1):
            q = catmull(p0, p1, p2, p3, k / step_per_segment)
            total += math.dist(q, prev)
            prev = q
            out.append((total, q))
    return out


def at_distance(samples, d):
    for (d0, p0), (d1, p1) in zip(samples, samples[1:]):
        if d1 >= d:
            t = 0.0 if d1 == d0 else (d - d0) / (d1 - d0)
            return tuple(a + (b - a) * t for a, b in zip(p0, p1)), (p1[0] - p0[0], p1[2] - p0[2])
    return samples[-1][1], (1.0, 0.0)


def main():
    stage_raw = open(STAGE, "rb").read().decode("utf-8")
    stage = json.loads(stage_raw)
    guide_index = stage["railGuideRails"][TRAIN]
    guide = sample_rail([point(p) for p in stage["railLines"][guide_index]])
    center = (sum(p[0] for _, p in guide) / len(guide), sum(p[2] for _, p in guide) / len(guide))

    edit_raw = open(EDIT, "rb").read().decode("utf-8")
    edit = json.loads(edit_raw)
    generated = json.load(open(BACKDROP, encoding="utf-8"))["objects"]
    removed = {(r["model"], tuple(round(v, 2) for v in r["pos"])) for r in edit.get("removed", [])}
    grounds, others = [], []
    for o in generated + [a for a in edit["added"] if a.get("group") != GROUP]:
        if "pos" not in o or (o["model"], tuple(round(v, 2) for v in o["pos"])) in removed:
            continue
        if o["model"].startswith("ground_block"):
            if o.get("rot", [0.0])[0] == 0.0:
                grounds.append(o)
        elif not o["model"].startswith(("grass", "hill", "sky", "cloud", "ground")):
            others.append(o)

    def ground_y(x, z):
        best = None
        for g in grounds:
            sx, sy, sz = g["scale"] if isinstance(g["scale"], list) else (g["scale"],) * 3
            if abs(g["pos"][0] - x) <= sx * GROUND_HALF and abs(g["pos"][2] - z) <= sz * GROUND_HALF:
                top = g["pos"][1] + sy * GROUND_TOP
                best = top if best is None else max(best, top)
        if best is None:  # 地面のはし・すき間：一番近い地面の高さ
            near = min(grounds, key=lambda g: (g["pos"][0] - x) ** 2 + (g["pos"][2] - z) ** 2)
            sy = near["scale"][1] if isinstance(near["scale"], list) else near["scale"]
            best = near["pos"][1] + sy * GROUND_TOP
            print(f"  (no ground under ({x:.1f}, {z:.1f}) : nearest {math.hypot(near['pos'][0] - x, near['pos'][2] - z):.1f}m)")
        return best

    # ほかの道（見えている道。上にブロックや敵も載る）
    roads = []
    for index, line in enumerate(stage["railLines"]):
        if index in (TRAIN, guide_index) or not stage["railVisible"][index] or len(line) < 2:
            continue
        roads += [q for _, q in sample_rail([point(q) for q in line], 12)]

    def cells(x, z, radius):
        """(x, z) を中心にした半径 radius の円にかかる地面の、上の面の高さの並び"""
        tops = []
        for g in grounds:
            sx, sy, sz = g["scale"] if isinstance(g["scale"], list) else (g["scale"],) * 3
            dx = max(abs(g["pos"][0] - x) - sx * GROUND_HALF, 0.0)
            dz = max(abs(g["pos"][2] - z) - sz * GROUND_HALF, 0.0)
            if math.hypot(dx, dz) <= radius:  # 半径 0 なら、真下の地面だけ
                tops.append(g["pos"][1] + sy * GROUND_TOP)
        return tops

    def near_segment(o, ax, az, bx, bz):
        """物 o と、線分 (a→b) の間の距離"""
        vx, vz = bx - ax, bz - az
        t = max(0.0, min(1.0, ((o["pos"][0] - ax) * vx + (o["pos"][2] - az) * vz) / max(vx * vx + vz * vz, 1e-6)))
        return math.hypot(o["pos"][0] - (ax + vx * t), o["pos"][2] - (az + vz * t))

    def camera_at(dist):
        """線路の距離 dist の所のカメラ：(外へ離れる m, 高さ m)"""
        out, height = RUN_CAMERA
        for start, _, section_out, section_height, *_ in SECTIONS:
            if dist >= start:
                out, height = section_out, section_height
        return out, height

    def good_spot(x, z, radius, track, placed, dist, off, scale):
        """的を置ける所か：まわりの地面が平ら・物や道に重ならない・線路から見て木のかげにならない・ほかの的から離れている・
           カメラから見て、絵が車両の屋根の向こうに沈まない"""
        under = cells(x, z, 0.0)
        tops = cells(x, z, radius)
        if not under or max(tops) - min(tops) > FLAT_TOLERANCE:
            return False  # 段差・切り通しのふち・地面のすき間（ブロックの角に立って見える）
        wide = cells(x, z, radius + WALL_CLEAR)
        if max(wide) - max(under) > WALL_MAX or max(under) - min(wide) > WALL_MAX:
            return False  # すぐ横が壁（下がった地面の中）・がけのふち
        cam_out, cam_height = camera_at(dist)
        if (cam_out > 0.0) == (off > 0.0):  # カメラは線路の向こう側：屋根のふちをかすめる視線より、絵の下のふちが上にあること
            sight = track[1] - cam_height / (abs(cam_out) + ROOF_HALF) * (abs(off) - ROOF_HALF)
            if max(under) + FACE_BOTTOM * scale < sight:
                return False  # 低い所（線路より下がった地面）で、絵が車両やブロックのかげになる
        for o in others:
            reach = SMALL_CLEAR if o["model"].startswith(("flower", "fence")) else OBJECT_CLEAR
            if math.hypot(o["pos"][0] - x, o["pos"][2] - z) < radius + reach:
                return False
            if o["model"].startswith("tree") and near_segment(o, x, z, track[0], track[2]) < TREE_SHADE:
                return False
        if any(math.hypot(q[0] - x, q[2] - z) < radius + ROAD_CLEAR for q in roads):
            return False
        return all(math.hypot(q[0] - x, q[1] - z) >= TARGET_SPACING for q in placed)

    added = [a for a in edit["added"] if a.get("group") != GROUP]
    placed = []
    for d, offset, model, scale, big in TARGETS:
        away = 1.0 if offset >= 0.0 else -1.0
        radius = scale * FOOT_PER_SCALE
        best = None
        # 決めた所（線路の距離 d・離す offset）に近い順に、置ける所を探す
        for along in range(-SEARCH_ALONG, SEARCH_ALONG + 1):
            dd = d + along * SEARCH_STEP
            if dd < 0.0 or dd > guide[-1][0]:
                continue
            p, (tx, tz) = at_distance(guide, dd)
            length = math.hypot(tx, tz)
            nx, nz = -tz / length, tx / length  # 線路の横
            if nx * (center[0] - p[0]) + nz * (center[1] - p[2]) < 0.0:
                nx, nz = -nx, -nz  # 内側（フィールドの真ん中の方）へ
            for out in range(SEARCH_OUT + 1):
                off = offset + away * out * SEARCH_OUT_STEP
                x, z = p[0] + nx * off, p[2] + nz * off
                cost = abs(along) * SEARCH_STEP + out * SEARCH_OUT_STEP * OUT_COST
                if (best is None or cost < best[0]) and good_spot(x, z, radius, p, placed, dd, off, scale):
                    best = (cost, x, z, nx * away, nz * away, dd, off)
        if best is None:
            print(f"target {model:16s} d={d:5.1f} : 置ける所が見つからない（とばした）")
            continue
        _, x, z, fx, fz, dd, off = best
        rot_y = math.degrees(math.atan2(-fx, -fz))  # 顔（モデルの +Z）を線路の方へ
        item = {"group": GROUP, "model": model, "pos": [round(x, 3), round(ground_y(x, z), 3), round(z, 3)],
                "rot": [0.0, round(rot_y, 3), 0.0], "scale": [scale, scale, scale], "trainTarget": True}
        if big:
            item["trainBig"] = True
        added.append(item)
        placed.append((x, z))
        print(f"target {model:16s} d={d:5.1f}→{dd:5.1f} off={off:5.2f} pos=({x:7.2f}, {item['pos'][1]:5.2f}, {z:7.2f}) rotY={rot_y:6.1f}")
    edit["added"] = added
    text = json.dumps(edit, indent=1, ensure_ascii=False, sort_keys=True).replace("\n", "\r\n")
    open(EDIT, "wb").write(text.encode("utf-8"))

    # ===== マップ：飛び出す敵と的当て =====
    enemies = [e for e in stage["enemies"] if e.get("popTrain", -1) < 0]
    for rail, dist, kind, stay, lead in POPUPS:
        enemy_at = sample_rail([point(p) for p in stage["railLines"][rail]])
        e, _ = at_distance(enemy_at, dist)
        # 列車が「敵の横の点」より lead だけ手前（元の駅の側）に来たら立つ
        side = min(guide, key=lambda s: (s[1][0] - e[0]) ** 2 + (s[1][2] - e[2]) ** 2)[0]
        pop_dist = max(0.0, side - lead)
        enemies.append({"biteRange": -1.0, "bobAmp": 0.0, "bobSpeed": 2.0, "chaseRange": 0.0, "chaseSpeedMul": 1.5,
                        "distance": dist, "hoverHeight": -1.0, "name": "", "patrol": 0, "patrolMax": -1.0, "patrolMin": -1.0,
                        "popDist": round(pop_dist, 2), "popStay": stay, "popTrain": TRAIN, "railIndex": rail, "scale": POPUP_SCALE,
                        "speed": 0.0, "startDir": 1, "turnWait": 0.0, "type": kind})
        print(f"popup rail {rail} d={dist:5.1f} at=({e[0]:7.2f}, {e[2]:7.2f}) side={side:6.1f} popDist={pop_dist:6.1f}")

    nl = "\r\n" if "\r\n" in stage_raw else "\n"

    def array_span(text, key):
        start = text.index(f'"{key}": [')
        i = text.index("[", start)
        depth = 0
        for k in range(i, len(text)):
            if text[k] == "[":
                depth += 1
            elif text[k] == "]":
                depth -= 1
                if depth == 0:
                    return i, k + 1
        raise ValueError(key)

    a, b = array_span(stage_raw, "enemies")
    body = json.dumps(enemies, indent=4, ensure_ascii=False, sort_keys=True).replace("\n", nl + " " * 4)
    stage_raw = stage_raw[:a] + body + stage_raw[b:]
    # 車両の上のたまご花（"eggFlowers" が無い古い保存には、"enemies" の前に足す）
    flowers = [f for f in stage.get("eggFlowers", []) if f.get("rail") != TRAIN]
    flowers += [{"dist": dist, "height": 0.0, "rail": TRAIN, "regrow": regrow, "side": 0.0} for dist, regrow in FLOWERS]
    body = json.dumps(flowers, indent=4, ensure_ascii=False, sort_keys=True).replace("\n", nl + " " * 4)
    if '"eggFlowers": [' in stage_raw:
        a, b = array_span(stage_raw, "eggFlowers")
        stage_raw = stage_raw[:a] + body + stage_raw[b:]
    else:
        a = stage_raw.index('"enemies": [')
        stage_raw = stage_raw[:a] + '"eggFlowers": ' + body + "," + nl + " " * 4 + stage_raw[a:]
    # 区間ごとのカメラ
    a, b = array_span(stage_raw, "railCameras")
    cameras = json.loads(stage_raw[a:b])
    cameras[TRAIN]["blendSec"] = STATION_BLEND_SEC
    cameras[TRAIN]["station1"] = {"look": list(STATION1_SHOT[1]), "pos": list(STATION1_SHOT[0])}
    cameras[TRAIN]["sections"] = [
        {"blendSec": blend, "centerMix": mix, "dist": dist, "fov": fov, "height": height, "kind": kind, "lookAhead": ahead, "start": start}
        for start, kind, dist, height, ahead, mix, blend, fov in SECTIONS]
    body = json.dumps(cameras, indent=4, ensure_ascii=False, sort_keys=True).replace("\n", nl + " " * 4)
    stage_raw = stage_raw[:a] + body + stage_raw[b:]
    # 列車の設定：的当てあり
    a, b = array_span(stage_raw, "railTrains")
    trains = json.loads(stage_raw[a:b])
    trains[TRAIN]["targetGame"] = 1
    trains[TRAIN]["waves"] = [
        {"count": count, "dist": dist, "from": from_side, "interval": interval, "move": move, "scale": scale, "stay": stay, "type": kind}
        for dist, kind, count, interval, from_side, move, stay, scale in WAVES]
    if not WAVES:
        del trains[TRAIN]["waves"]
    body = json.dumps(trains, indent=4, ensure_ascii=False, sort_keys=True).replace("\n", nl + " " * 4)
    stage_raw = stage_raw[:a] + body + stage_raw[b:]
    json.loads(stage_raw)
    open(STAGE, "wb").write(stage_raw.encode("utf-8"))
    print(f"wrote {len(placed)} targets (group {GROUP}), {len(POPUPS)} popups, {len(WAVES)} waves ({sum(w[2] for w in WAVES)} enemies), {len(FLOWERS)} flowers, {len(SECTIONS)} camera sections; railTrains[{TRAIN}].targetGame = 1")


if __name__ == "__main__":
    main()
