"""Puts Mixamo animations on the mechas of "Arena del Ronin" (run inside Blender 4.2+ / 5.x, in a background process).

    blender --background --python tools/mixamo_retarget.py -- <mixamo_folder> <models_in> <models_out>

<mixamo_folder> holds the Mixamo FBX files downloaded "Without Skin", named as Mixamo names them
("Sword And Shield Idle.fbx"). Each model in <models_in> (the .glb exported from Blender, no animations) is
imported, every clip of its list below is retargeted onto its skeleton and baked, and the model is written to
<models_out>/<folder>/<name>.glb with all its clips (one NLA track per clip, named as Ember expects: Idle, Walk, Attack1...).

Retargeting: for every mapped bone the target turns the way the Mixamo bone turns from its rest pose, after
first turning the target's rest bone onto the Mixamo rest bone's direction (so a T-pose and an A-pose match).
Unmapped bones (skirt plates, tails, the second half of an arm) follow their parent. The hips move by the
Mixamo hips, scaled by leg length; walk and run cycles are downloaded "In Place".
"""
import os
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

HUMAN = {
    "Hips": ["spine"], "Spine": ["spine.001"], "Spine1": ["spine.002"], "Spine2": ["spine.003"], "Neck": ["spine.004"],
    "Head": ["spine.006", "spine.005"],
}
for s, side in (("Left", "L"), ("Right", "R")):
    HUMAN.update({
        s + "Shoulder": ["shoulder.%s.001" % side, "shoulder.%s" % side], s + "Arm": ["upper_arm.%s" % side],
        s + "ForeArm": ["forearm.%s" % side], s + "Hand": ["hand.%s" % side],
        s + "UpLeg": ["thigh.%s" % side], s + "Leg": ["shin.%s" % side], s + "Foot": ["foot.%s" % side], s + "ToeBase": ["toe.%s" % side],
    })
    for f, rig in (("Index", "f_index"), ("Middle", "f_middle"), ("Ring", "f_ring"), ("Pinky", "f_pinky"), ("Thumb", "thumb")):
        HUMAN[s + "Hand%s1" % f] = ["%s.01.%s.002" % (rig, side), "%s.01.%s" % (rig, side)]
        HUMAN[s + "Hand%s2" % f] = ["%s.02.%s.001" % (rig, side), "%s.02.%s" % (rig, side)]
        HUMAN[s + "Hand%s3" % f] = ["%s.03.%s.001" % (rig, side), "%s.03.%s" % (rig, side)]

SWORD = {"Idle": "Sword And Shield Idle", "Walk": "Sword And Shield Walk", "Run": "Sword And Shield Run", "Jump": "Jump",
         "Fall": "Falling Idle", "Land": "Falling To Landing", "Glide": "Falling Idle", "Attack1": "Sword And Shield Slash",
         "Attack2": "Sword And Shield Attack", "Attack3": "Sword And Shield Power Slash", "Block": "Sword And Shield Block Idle",
         "Dodge": "Stand To Roll", "Dash": "Running Slide", "Special": "Great Sword High Spin Attack", "Hit": "Sword And Shield Impact",
         "Die": "Sword And Shield Death"}
CLIPS = {
    "Ronin.glb": ("ronin/ronin.glb", SWORD),
    "Shogun_Sombra.glb": ("bosses/shogun_sombra.glb", dict(SWORD, Intro="Standing Taunt Battlecry", Iai="Transition From Standing To Drawing Sword",
                                                           Guard="Sword And Shield Block Idle", Wave="Great Sword Slash")),
    "Ashigaru_Bot.glb": ("enemies/ashigaru_bot.glb", {"Idle": "Sword And Shield Idle", "Walk": "Sword And Shield Walk", "Run": "Sword And Shield Run",
                                 "Attack": "Advancing And Stabbing With Rifle Bayonet Or Spear", "Hit": "Hit Reaction", "Die": "Dying",
                                 "Rise": "Getting Up"}),
    "Oni_Pesado.glb": ("enemies/oni_pesado.glb", {"Idle": "Mutant Breathing Idle", "Walk": "Mutant Walking", "Run": "Mutant Run", "Stomp": "Stomping",
                               "Charge": "Mutant Run", "Rage": "Mutant Roaring", "Hit": "Hit To Body", "Die": "Mutant Dying"}),
    "Kitsune_MkII.glb": ("bosses/kitsune_mk2.glb", {"Intro": "Taunt", "Idle": "Fight Idle", "Run": "Fast Run", "DashSlash": "Sword And Shield Slash",
                               "Cast": "Standing 1H Magic Attack 01", "Hit": "Head Hit", "Die": "Dying"}),
    "Gashadokuro_03.glb": ("bosses/gashadokuro_03.glb", {"Intro": "Mutant Flexing Muscles", "Idle": "Mutant Idle", "Walk": "Mutant Walking",
                                  "Slam": "Standing Melee Attack Downward", "Sweep": "Mutant Swiping", "Stuck": "Mutant Breathing Idle",
                                  "Roar": "Mutant Roaring", "Hit": "Hit To Body", "Die": "Mutant Dying"}),
}
IN_PLACE = {"Sword And Shield Walk", "Sword And Shield Run", "Mutant Walking", "Mutant Run", "Fast Run"}   # download these "In Place"


def clean(name):
    return name.split(":")[-1]


def rest_world(arm, bone):
    return arm.matrix_world @ bone.matrix_local


def retarget(src, dst, clip):
    """Bakes the source armature's action onto dst as a new action named `clip`, pushed to an NLA track."""
    sb = {clean(b.name): b for b in src.data.bones}
    pairs = {}
    for m, names in HUMAN.items():
        if m not in sb: continue
        for n in names:
            if n in dst.data.bones:
                pairs[n] = m
                break
    rot_w = lambda M: M.to_3x3().normalized().to_quaternion()
    align, src_rest, dst_rest = {}, {}, {}
    for t, m in pairs.items():
        sr, tr = rest_world(src, sb[m]), rest_world(dst, dst.data.bones[t])
        src_rest[t], dst_rest[t] = rot_w(sr), rot_w(tr)
        ds, dt = (rot_w(sr) @ Vector((0, 1, 0))), (rot_w(tr) @ Vector((0, 1, 0)))
        align[t] = dt.rotation_difference(ds)
    hips_s = sb.get("Hips")
    hips_t = "spine" if "spine" in pairs else None
    ratio = 1.0
    if hips_s and hips_t:
        hs = rest_world(src, hips_s).translation.z - src.matrix_world.translation.z
        ht = rest_world(dst, dst.data.bones[hips_t]).translation.z - dst.matrix_world.translation.z
        ratio = ht / hs if abs(hs) > 1e-4 else 1.0
    act_s = src.animation_data.action
    f0, f1 = [int(round(v)) for v in act_s.frame_range]
    act = bpy.data.actions.new(clip)
    act.use_fake_user = True
    if not dst.animation_data: dst.animation_data_create()
    dst.animation_data.action = act
    for pb in dst.pose.bones:
        pb.rotation_mode = "QUATERNION"
    order = [b for b in dst.data.bones]   # bones come parents first
    dst_inv = dst.matrix_world.inverted()
    dst_rot_inv = rot_w(dst.matrix_world).inverted()
    scn = bpy.context.scene
    for f in range(f0, f1 + 1):
        scn.frame_set(f)
        pose = {}
        for b in order:
            rest = b.matrix_local
            if b.parent:
                base = pose[b.parent.name] @ (b.parent.matrix_local.inverted() @ rest)
            else:
                base = rest.copy()
            if b.name in pairs:
                spb = src.pose.bones[sb[pairs[b.name]].name]
                ws = rot_w(src.matrix_world @ spb.matrix)
                delta = ws @ src_rest[b.name].inverted()
                wt = delta @ align[b.name] @ dst_rest[b.name]
                q = dst_rot_inv @ wt
                pos = base.translation.copy()
                if b.name == hips_t:
                    d = (src.matrix_world @ spb.matrix).translation - rest_world(src, hips_s).translation
                    pos = rest.translation + (dst_inv.to_3x3() @ (d * ratio))
                M = Matrix.Translation(pos) @ q.to_matrix().to_4x4()
                # keep the bone's own scale (rest scale is 1 for these rigs)
                pose[b.name] = M
                basis = base.inverted() @ M
                pb = dst.pose.bones[b.name]
                pb.rotation_quaternion = basis.to_quaternion()
                pb.keyframe_insert("rotation_quaternion", frame=f - f0 + 1, group=b.name)
                if b.name == hips_t:
                    pb.location = basis.translation
                    pb.keyframe_insert("location", frame=f - f0 + 1, group=b.name)
            else:
                pose[b.name] = base
    dst.animation_data.action = None
    track = dst.animation_data.nla_tracks.new()
    track.name = clip
    track.strips.new(clip, 1, act)
    return f1 - f0 + 1


def import_mixamo(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False, ignore_leaf_bones=True)
    new = [o for o in bpy.data.objects if o not in before]
    arm = next(o for o in new if o.type == "ARMATURE")
    return arm, new


def main(mixamo_dir, models_in, models_out):
    log = []
    for model, (out_name, clips) in CLIPS.items():
        src_path = os.path.join(models_in, model)
        if not os.path.exists(src_path):
            log.append("missing model " + model)
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.scene.render.fps = 30
        bpy.ops.import_scene.gltf(filepath=src_path, bone_heuristic="BLENDER")
        dst = next(o for o in bpy.data.objects if o.type == "ARMATURE")
        for pb in dst.pose.bones:
            pb.matrix_basis = Matrix()
        done = []
        for clip, source in clips.items():
            fbx = os.path.join(mixamo_dir, source + ".fbx")
            if not os.path.exists(fbx):
                log.append("%s: no %s" % (model, source))
                continue
            src, objs = import_mixamo(fbx)
            n = retarget(src, dst, clip)
            for o in objs:
                bpy.data.objects.remove(o, do_unlink=True)
            done.append("%s(%d)" % (clip, n))
        for pb in dst.pose.bones:
            pb.matrix_basis = Matrix()
        out = os.path.join(models_out, out_name)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        for o in bpy.data.objects: o.select_set(o.type in ("ARMATURE", "MESH", "EMPTY"))
        bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", use_selection=True, export_animations=True,
                                  export_animation_mode="NLA_TRACKS", export_force_sampling=True, export_frame_step=1,
                                  export_skins=True, export_yup=True, export_apply=False, export_materials="EXPORT")
        log.append("%s: %s" % (model, " ".join(done)))
    return log


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(argv) == 3:
        for line in main(*argv):
            print(line)
