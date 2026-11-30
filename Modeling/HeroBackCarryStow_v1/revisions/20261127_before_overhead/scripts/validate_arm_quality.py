"""Guard against elbow/forearm flips and excessive wrist bends in the transfer."""
import json
from pathlib import Path

P = Path(__file__).resolve().parents[1]
catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
before = json.loads((P / 'arm_audit_before.json').read_text('utf-8'))
after = json.loads((P / 'arm_audit_after.json').read_text('utf-8'))
rows = {}
for clip in catalog['clips']:
    kind = clip['weapon_kind']
    side = clip['primary_hand']
    old_peak = before[kind]['maximum_rotation_speed_forearm_' + side]['degrees_per_second']
    new_peak = after[kind]['maximum_rotation_speed_forearm_' + side]['degrees_per_second']
    reduction = 1 - new_peak / old_peak
    assert reduction > .70, (kind, 'forearm flip reduction', reduction)
    largest_step = 0
    wrist_bend = 0
    for arm_side in ('l', 'r'):
        wrist_bend = max(wrist_bend, after[kind]['maximum_mid_wrist_bend_' + arm_side]['degrees'])
        for prefix in ('upper_arm_', 'forearm_', 'hand_'):
            for scope in ('maximum_rotation_speed_', 'maximum_world_rotation_speed_'):
                speed = after[kind][scope + prefix + arm_side]['degrees_per_second']
                largest_step = max(largest_step, speed / catalog['fps'])
    assert largest_step < 25, (kind, 'single-frame arm rotation', largest_step)
    assert wrist_bend < 65, (kind, 'wrist bend while transferring', wrist_bend)
    rows[kind] = dict(primary_forearm_peak_before_deg_s=old_peak,
        primary_forearm_peak_after_deg_s=new_peak, primary_forearm_peak_reduction=reduction,
        maximum_single_frame_arm_rotation_degrees=largest_step,
        maximum_wrist_bend_during_transfer_degrees=wrist_bend)
report = dict(date=catalog['date'], all_checks_passed=True, variants=rows,
    scope='120 fps reimported keys, local and world arm rotations. Wrist window is phase .22 to .77; inherited Ready/Idle poses and final Run remain unchanged.')
(P / 'arm_quality_validation.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps(report, ensure_ascii=False, indent=2))
