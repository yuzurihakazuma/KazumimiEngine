# -*- coding: utf-8 -*-
"""
ブメリン（奥のレールから葉っぱのブーメランを投げてくるキツネ）のモデルを作る（ブメリン 企画書）。

  "C:\\Program Files\\Blender Foundation\\Blender 4.4\\blender.exe" --background --python tools/enemy/make_boomerin.py
  python tools/enemy/bake_enemy_palette.py     （色を小さな画像にして貼る。この後に必ず流す）
  python tools/enemy/make_boomerang_leaf.py    （頭の葉っぱ＝ブーメランは別のモデル）

  tools/enemy/source/enemy_thrower.glb に書く（ほかの敵と同じ形：Rig の下に、骨とスキン付きのメッシュ 1 つ。色は材質の色だけ）。
  ・見た目は、ほかの敵（ドングリン・フワリン・カミバナ）にそろえる：丸い粘土のような形・淡い色・白目と黒目とハイライトの大きな目・ピンクのほっぺ。
      淡いオレンジの丸い体と頭、クリーム色のおなか・鼻先・しっぽの先、角の丸い三角の耳、ふさふさのしっぽ
      （はじめは段ボールの箱の形で作ったが、ほかの敵と並ぶと 1 体だけ角ばって色も濃く、雰囲気が合わなかった）
  ・向き：Y 上・+Z 前（Blender では Z 上・-Y 前）。足元が原点。頭のてっぺんは 0.925m（ここに葉っぱを載せる）
  ・骨：Root → Body → Head / Arm / Tail、Root → Foot_L / Foot_R。部品ごとに 1 本の骨へ重み 1（丸い部品を重ねてあるので、つなぎ目は見えない）
  ・クリップ（24fps）：Idle・Walk（歩く）・Windup（構える：身を反らす）・Throw（投げる）・Wait（投げた後、頭に葉っぱが無いまま待つ）・
      Catch（キャッチ）・Down（倒れる）
"""
import math
import os

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "source", "enemy_thrower.glb")
FPS = 24


def to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


# 材質（見た目の色＝sRGB。Blender には linear で入れる）。色と、ざらつき（目だけ少しつやを出す）は、ほかの敵と同じ決め方
COLORS = [
    ("Fur", (0.98, 0.74, 0.52), 0.75),       # 体・頭・耳・しっぽ（淡いオレンジ）
    ("Cream", (0.99, 0.95, 0.86), 0.75),     # おなか・鼻先・しっぽの先
    ("EarIn", (0.99, 0.85, 0.80), 0.75),     # 耳の内側
    ("EyeWhite", (0.99, 0.99, 0.99), 0.35),  # 白目
    ("Pupil", (0.25, 0.22, 0.22), 0.35),     # 黒目
    ("Shine", (1.0, 1.0, 1.0), 0.2),         # 目のハイライト
    ("Cheek", (0.99, 0.78, 0.76), 0.75),     # ほっぺ
    ("Nose", (0.50, 0.36, 0.33), 0.5),       # 鼻
    ("Sock", (0.80, 0.60, 0.46), 0.75),      # 手の先・足（少し濃い茶）
]
BONES = ["Root", "Body", "Head", "Arm", "Tail", "Foot_L", "Foot_R"]

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = FPS

materials = {}
for name, color, roughness in COLORS:
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    bsdf = next(node for node in material.node_tree.nodes if node.type == "BSDF_PRINCIPLED")  # 名前は Blender の表示の言葉で変わるので、種類で探す
    bsdf.inputs["Base Color"].default_value = tuple(to_linear(c) for c in color) + (1.0,)
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = 0.0
    materials[name] = material

# ---- メッシュ ----
mesh = bpy.data.meshes.new("EnemyThrowerMesh")
body = bpy.data.objects.new("EnemyThrower", mesh)
scene.collection.objects.link(body)
for name, _, _ in COLORS:
    mesh.materials.append(materials[name])
for name in BONES:
    body.vertex_groups.new(name=name)

bm = bmesh.new()
deform = bm.verts.layers.deform.verify()
bm.loops.layers.uv.verify()
material_index = {name: i for i, (name, _, _) in enumerate(COLORS)}
bone_index = {name: i for i, name in enumerate(BONES)}


def blob(bone, material, center, radii, rot=(0.0, 0.0, 0.0), taper=0.0, segments=20, rings=12):
    """丸い部品（だ円の球）を 1 つ足して、骨と材質を付ける。taper＝上へ行くほど細くする割合（耳を、角の丸い三角にする）"""
    matrix = Matrix.Translation(center) @ Euler(rot, "XYZ").to_matrix().to_4x4()
    verts = bmesh.ops.create_uvsphere(bm, u_segments=segments, v_segments=rings, radius=1.0)["verts"]
    for v in verts:
        narrow = 1.0 - taper * (v.co.z + 1.0) * 0.5
        v.co = matrix @ Vector((v.co.x * radii[0] * narrow, v.co.y * radii[1] * narrow, v.co.z * radii[2]))
        v[deform][bone_index[bone]] = 1.0
    chosen = set(verts)
    for face in bm.faces:
        if all(v in chosen for v in face.verts):
            face.material_index = material_index[material]
            face.smooth = True


SMALL = dict(segments=12, rings=8)  # 小さい部品は、面を減らす
# 体とおなか
blob("Body", "Fur", (0.0, 0.0, 0.31), (0.235, 0.21, 0.25))
blob("Body", "Cream", (0.0, -0.075, 0.29), (0.165, 0.155, 0.19))
# 頭（横に少し広い丸）・鼻先・鼻
blob("Head", "Fur", (0.0, -0.01, 0.68), (0.30, 0.255, 0.245), segments=24, rings=14)
blob("Head", "Cream", (0.0, -0.20, 0.615), (0.15, 0.105, 0.095))
blob("Head", "Nose", (0.0, -0.305, 0.645), (0.038, 0.03, 0.03), **SMALL)
TAIL_TILT = 0.5  # しっぽを上へ向ける角度(rad)
for side in (-1.0, 1.0):
    # 目（白目・黒目・ハイライト）とほっぺ
    blob("Head", "EyeWhite", (side * 0.13, -0.222, 0.715), (0.076, 0.04, 0.088), **SMALL)
    blob("Head", "Pupil", (side * 0.13, -0.251, 0.71), (0.052, 0.022, 0.064), **SMALL)
    blob("Head", "Shine", (side * 0.13 - 0.02, -0.27, 0.738), (0.018, 0.014, 0.018), **SMALL)
    blob("Head", "Cheek", (side * 0.215, -0.175, 0.615), (0.05, 0.025, 0.034), **SMALL)
    # 耳（角の丸い三角。少し外へ開く）と、その内側
    blob("Head", "Fur", (side * 0.18, 0.0, 0.92), (0.115, 0.06, 0.15), rot=(0.0, side * 0.3, 0.0), taper=0.68, **SMALL)
    blob("Head", "EarIn", (side * 0.18, -0.032, 0.92), (0.075, 0.04, 0.11), rot=(0.0, side * 0.3, 0.0), taper=0.68, **SMALL)
    # 腕と手の先（-X が投げる方＝骨 Arm。もう片方は体に付ける）
    arm_bone = "Arm" if side < 0 else "Body"
    blob(arm_bone, "Fur", (side * 0.245, -0.02, 0.36), (0.062, 0.062, 0.115), **SMALL)
    blob(arm_bone, "Sock", (side * 0.248, -0.02, 0.265), (0.052, 0.052, 0.05), **SMALL)
    # 足
    blob("Foot_L" if side > 0 else "Foot_R", "Sock", (side * 0.115, -0.045, 0.055), (0.085, 0.125, 0.055), **SMALL)
# しっぽ（ふさふさ。後ろの上へ）と、その先
blob("Tail", "Fur", (0.0, 0.31, 0.33), (0.115, 0.19, 0.115), rot=(TAIL_TILT, 0.0, 0.0))
blob("Tail", "Cream", (0.0, 0.31 + 0.15 * math.cos(TAIL_TILT), 0.33 + 0.15 * math.sin(TAIL_TILT)), (0.085, 0.10, 0.085), rot=(TAIL_TILT, 0.0, 0.0), **SMALL)

bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
bm.to_mesh(mesh)
bm.free()

# ---- 骨 ----
armature = bpy.data.armatures.new("Rig")
rig = bpy.data.objects.new("Rig", armature)
scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode="EDIT")


def bone(name, head, tail, parent=None):
    b = armature.edit_bones.new(name)
    b.head, b.tail = head, tail
    if parent:
        b.parent = armature.edit_bones[parent]


bone("Root", (0.0, 0.0, 0.0), (0.0, 0.0, 0.12))
bone("Body", (0.0, 0.0, 0.12), (0.0, 0.0, 0.5), "Root")
bone("Head", (0.0, 0.0, 0.5), (0.0, 0.0, 0.92), "Body")
bone("Arm", (-0.245, -0.02, 0.45), (-0.245, -0.02, 0.25), "Body")
bone("Tail", (0.0, 0.17, 0.25), (0.0, 0.5, 0.45), "Body")
bone("Foot_L", (0.115, 0.0, 0.12), (0.115, 0.0, 0.0), "Root")
bone("Foot_R", (-0.115, 0.0, 0.12), (-0.115, 0.0, 0.0), "Root")
bpy.ops.object.mode_set(mode="OBJECT")

body.parent = rig
modifier = body.modifiers.new("Armature", "ARMATURE")
modifier.object = rig

# ---- クリップ ----
#   姿勢は「世界の軸での回し方」で書く（X を正に回すと前へおじぎ・負で後ろへ反る。前＝-Y）
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode="POSE")
rig.animation_data_create()
REST = {"rot": (0.0, 0.0, 0.0), "loc": (0.0, 0.0, 0.0), "scale": (1.0, 1.0, 1.0)}


def apply_pose(frame, poses):
    for name in BONES:
        pb = rig.pose.bones[name]
        pose = dict(REST)
        pose.update(poses.get(name, {}))
        rest = pb.bone.matrix_local.to_3x3()
        world = Euler([math.radians(a) for a in pose["rot"]], "XYZ").to_matrix()
        pb.rotation_mode = "QUATERNION"
        pb.rotation_quaternion = (rest.inverted() @ world @ rest).to_quaternion()
        pb.location = rest.inverted() @ Vector(pose["loc"])
        # 伸び縮みは「世界の X・Y・Z」で書く。骨の軸へ直す（骨は Y が長さの向き）
        sx, sy, sz = pose["scale"]
        axes = [rest.inverted() @ Vector(axis) for axis in ((1, 0, 0), (0, 1, 0), (0, 0, 1))]
        scale = [1.0, 1.0, 1.0]
        for world_scale, axis in zip((sx, sy, sz), axes):
            k = max(range(3), key=lambda i: abs(axis[i]))
            scale[k] = world_scale
        pb.scale = scale
        pb.keyframe_insert("rotation_quaternion", frame=frame)
        pb.keyframe_insert("location", frame=frame)
        pb.keyframe_insert("scale", frame=frame)


def clip(name, keys):
    action = bpy.data.actions.new(name)
    rig.animation_data.action = action
    for frame, poses in keys:
        apply_pose(frame, poses)
    track = rig.animation_data.nla_tracks.new()
    track.name = name
    last = max(frame for frame, _ in keys)
    strip = track.strips.new(name, 0, action)
    strip.action_frame_start, strip.action_frame_end = 0, last
    track.mute = True
    rig.animation_data.action = None


SWAY = 12.0
clip("Idle", [
    (0, {"Tail": {"rot": (0, 0, -SWAY)}}),
    (24, {"Body": {"scale": (1.0, 1.0, 1.04)}, "Head": {"loc": (0, 0, 0.015), "rot": (0, 0, 4)}, "Tail": {"rot": (0, 0, SWAY)}}),
    (48, {"Tail": {"rot": (0, 0, -SWAY)}}),
])
STEP = 0.07
clip("Walk", [
    (0, {"Foot_L": {"loc": (0, -STEP, 0.0)}, "Foot_R": {"loc": (0, STEP, 0.03)}, "Body": {"rot": (4, 0, 5)}, "Tail": {"rot": (0, 0, -SWAY)}}),
    (6, {"Foot_L": {"loc": (0, 0, 0.0)}, "Foot_R": {"loc": (0, 0, 0.06)}, "Body": {"rot": (4, 0, 0), "loc": (0, 0, 0.02)}}),
    (12, {"Foot_L": {"loc": (0, STEP, 0.03)}, "Foot_R": {"loc": (0, -STEP, 0.0)}, "Body": {"rot": (4, 0, -5)}, "Tail": {"rot": (0, 0, SWAY)}}),
    (18, {"Foot_L": {"loc": (0, 0, 0.06)}, "Foot_R": {"loc": (0, 0, 0.0)}, "Body": {"rot": (4, 0, 0), "loc": (0, 0, 0.02)}}),
    (24, {"Foot_L": {"loc": (0, -STEP, 0.0)}, "Foot_R": {"loc": (0, STEP, 0.03)}, "Body": {"rot": (4, 0, 5)}, "Tail": {"rot": (0, 0, -SWAY)}}),
])
WINDUP = {"Body": {"rot": (-26, 0, 0)}, "Head": {"rot": (-12, 0, 0)}, "Arm": {"rot": (150, 0, 0)}, "Tail": {"rot": (20, 0, 0)}}
clip("Windup", [
    (0, {}),
    (5, {"Body": {"rot": (6, 0, 0), "scale": (1.0, 1.0, 0.94)}, "Arm": {"rot": (40, 0, 0)}}),
    (12, WINDUP),
    (16, {"Body": {"rot": (-30, 0, 0)}, "Head": {"rot": (-14, 0, 0)}, "Arm": {"rot": (160, 0, 0)}, "Tail": {"rot": (24, 0, 0)}}),
])
WAIT = {"Body": {"rot": (-6, 0, 0)}, "Head": {"rot": (-14, 0, 0)}, "Arm": {"rot": (-55, 0, 0)}}
clip("Throw", [
    (0, WINDUP),
    (4, {"Body": {"rot": (30, 0, 0)}, "Head": {"rot": (10, 0, 0)}, "Arm": {"rot": (-80, 0, 0)}, "Tail": {"rot": (-20, 0, 0)}}),
    (10, WAIT),
])
clip("Wait", [
    (0, WAIT),
    (24, {"Body": {"rot": (-6, 0, 0), "scale": (1.0, 1.0, 1.03)}, "Head": {"rot": (-18, 0, 5)}, "Arm": {"rot": (-65, 0, 0)}, "Tail": {"rot": (0, 0, SWAY)}}),
    (48, WAIT),
])
clip("Catch", [
    (0, WAIT),
    (4, {"Root": {"loc": (0, 0, 0.10)}, "Body": {"scale": (1.0, 1.0, 1.06)}, "Arm": {"rot": (-170, 0, 0)}, "Head": {"rot": (-8, 0, 0)}}),
    (8, {"Body": {"scale": (1.05, 1.05, 0.90)}, "Head": {"loc": (0, 0, -0.03)}, "Arm": {"rot": (-30, 0, 0)}}),
    (12, {}),
])
clip("Down", [
    (0, {}),
    (5, {"Root": {"rot": (-40, 0, 0), "loc": (0, 0, 0.06)}, "Arm": {"rot": (-120, 0, 0)}}),
    (12, {"Root": {"rot": (-88, 0, 0), "loc": (0, 0.05, 0.02)}, "Arm": {"rot": (-150, 0, 0)}, "Head": {"rot": (-10, 0, 0)}}),
])
apply_pose(0, {})
bpy.ops.object.mode_set(mode="OBJECT")
rig.animation_data.action = None

os.makedirs(os.path.dirname(OUT), exist_ok=True)
bpy.ops.export_scene.gltf(
    filepath=OUT, export_format="GLB", export_yup=True, export_skins=True, export_apply=False,
    export_animations=True, export_animation_mode="NLA_TRACKS", export_force_sampling=True,
    export_optimize_animation_size=False, export_materials="EXPORT", export_cameras=False, export_lights=False)
print("wrote", OUT)
