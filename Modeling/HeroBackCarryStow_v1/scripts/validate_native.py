"""Compare native Blender actions with the delivered equipped skin transforms."""
import bpy
import json
from pathlib import Path

P = Path(__file__).resolve().parents[1]
catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
bpy.ops.wm.open_mainfile(filepath=str(P / catalog['native_file']))
scene = bpy.context.scene
rig = bpy.data.objects[catalog['rig']]
for track in rig.animation_data.nla_tracks:
    track.mute = True
reference = {}
sample_frames = {}
for clip in catalog['clips']:
    action = bpy.data.actions[clip['name']]
    rig.animation_data.action = action
    rig.animation_data.action_slot = action.slots[0]
    count = clip['end_frame'] - 1
    frames = sorted({0, 12, 38, round(.44 * count), round(.64 * count), round(.78 * count), count - 1, count})
    sample_frames[clip['weapon_kind']] = frames
    poses = {}
    for frame in frames:
        scene.frame_set(frame + 1)
        poses[frame] = {bone.name: rig.matrix_world @ bone.matrix @ rig.data.bones[bone.name].matrix_local.inverted() @ rig.matrix_world.inverted()
                        for bone in rig.pose.bones}
    reference[clip['weapon_kind']] = poses
results = {}
for clip in catalog['clips']:
    kind = clip['weapon_kind']
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = catalog['fps']
    bpy.ops.import_scene.gltf(filepath=str(P / clip['file']))
    rig = next(o for o in scene.objects if o.type == 'ARMATURE')
    for track in rig.animation_data.nla_tracks:
        track.mute = True
        if track.name == clip['name']:
            strip = track.strips[0]
            rig.animation_data.action = strip.action
            rig.animation_data.action_slot = strip.action_slot
    maximum = 0
    for frame in sample_frames[kind]:
        scene.frame_set(frame)
        for bone in rig.pose.bones:
            actual = rig.matrix_world @ bone.matrix @ rig.data.bones[bone.name].matrix_local.inverted() @ rig.matrix_world.inverted()
            expected = reference[kind][frame][bone.name]
            maximum = max(maximum, max(abs(actual[r][c] - expected[r][c]) for r in range(4) for c in range(4)))
    results[kind] = dict(sampled_poses=len(sample_frames[kind]), maximum_skin_matrix_error=maximum)
    print('NATIVE', kind, maximum, flush=True)
report = dict(date=catalog['date'], all_checks_passed=all(row['maximum_skin_matrix_error'] < .00006 for row in results.values()), variants=results)
(P / 'native_validation.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print('NATIVE_PASSED', report['all_checks_passed'], flush=True)
