"""Measure wrist bends, arm rotation jumps and elbow paths from the exported clips."""
import bpy
import json
import math
import sys
from pathlib import Path
from mathutils import Vector

P = Path(__file__).resolve().parents[1]
ASSETS = next((Path(a.split('=', 1)[1]) for a in sys.argv if a.startswith('assets=')), P)
catalog = json.loads((ASSETS / 'animation_catalog.json').read_text('utf-8'))
label = next((a.split('=', 1)[1] for a in sys.argv if a.startswith('label=')), 'current')
results = {}
for clip in catalog['clips']:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = catalog['fps']
    bpy.ops.import_scene.gltf(filepath=str(ASSETS / clip['file']))
    rig = next(o for o in scene.objects if o.type == 'ARMATURE')
    for track in rig.animation_data.nla_tracks:
        track.mute = True
        if track.name == clip['name']:
            strip = track.strips[0]
            rig.animation_data.action = strip.action
            rig.animation_data.action_slot = strip.action_slot
    previous = {}
    maxima = {}
    for i in range(clip['end_frame']):
        scene.frame_set(i)
        phase = i / (clip['end_frame'] - 1)
        for side in ('l', 'r'):
            forearm = rig.pose.bones['forearm_' + side]
            hand = rig.pose.bones['hand_' + side]
            bend = math.degrees((forearm.tail - forearm.head).angle(hand.tail - hand.head))
            key = 'maximum_wrist_bend_' + side
            if bend > maxima.get(key, {}).get('degrees', -1):
                maxima[key] = dict(degrees=bend, phase=phase)
            if .22 <= phase <= .77:
                key = 'maximum_mid_wrist_bend_' + side
                if bend > maxima.get(key, {}).get('degrees', -1):
                    maxima[key] = dict(degrees=bend, phase=phase)
            for prefix in ('upper_arm_', 'forearm_', 'hand_'):
                name = prefix + side
                bone = rig.pose.bones[name]
                q = bone.matrix_basis.to_quaternion()
                if name in previous:
                    speed = math.degrees(2 * math.acos(min(1, abs(q.dot(previous[name]))))) * catalog['fps']
                    key = 'maximum_rotation_speed_' + name
                    if speed > maxima.get(key, {}).get('degrees_per_second', -1):
                        maxima[key] = dict(degrees_per_second=speed, phase=phase)
                previous[name] = q.copy()
                q = bone.matrix.to_quaternion()
                key = 'world_' + name
                if key in previous:
                    speed = math.degrees(2 * math.acos(min(1, abs(q.dot(previous[key]))))) * catalog['fps']
                    metric = 'maximum_world_rotation_speed_' + name
                    if speed > maxima.get(metric, {}).get('degrees_per_second', -1):
                        maxima[metric] = dict(degrees_per_second=speed, phase=phase)
                previous[key] = q.copy()
    results[clip['weapon_kind']] = maxima
    print('ARMS', clip['weapon_kind'], json.dumps(maxima), flush=True)
(P / ('arm_audit_' + label + '.json')).write_text(json.dumps(results, ensure_ascii=False, indent=2), encoding='utf-8')
