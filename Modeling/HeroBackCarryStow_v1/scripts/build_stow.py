"""Keyframe held-to-back transfers ending on the existing back carry run phase zero."""
import bpy
import hashlib
import json
import math
import runpy
from pathlib import Path
from mathutils import Matrix, Quaternion, Vector

P = Path(__file__).resolve().parents[1]
BASE = P.parent
RUN = BASE / 'HeroBackCarryRun_v1'
for folder in ('equipped', 'previews'):
    (P / folder).mkdir(parents=True, exist_ok=True)
catalog = json.loads((RUN / 'animation_catalog.json').read_text('utf-8'))
bpy.ops.wm.open_mainfile(filepath=str(RUN / catalog['native_file']))
scene = bpy.context.scene
rig = bpy.data.objects[catalog['rig']]
rest = {b.name: b.matrix_local.copy() for b in rig.data.bones}
run_action = bpy.data.actions[catalog['clip']['name']]
FPS = 120
scene.render.fps = FPS

def update():
    bpy.context.view_layer.update()

def world(name, matrix):
    rig.pose.bones[name].matrix = matrix
    update()

def transform(point, rotation):
    matrix = rotation.to_matrix().to_4x4()
    matrix.translation = point
    return matrix

def ease(value):
    value = min(1, max(0, value))
    return value * value * (3 - 2 * value)

def blend_matrix(first, second, amount):
    a, ar, az = first.decompose()
    b, br, bz = second.decompose()
    return Matrix.LocRotScale(a.lerp(b, amount), ar.slerp(br, amount), az.lerp(bz, amount))

def pose_basis(values):
    rig.animation_data_clear()
    for bone in rig.pose.bones:
        bone.matrix_basis = values[bone.name]
    update()

def action_pose(action, frame):
    rig.animation_data_clear()
    rig.animation_data_create()
    rig.animation_data.action = action
    rig.animation_data.action_slot = action.slots[0]
    scene.frame_set(int(frame), subframe=frame % 1)
    update()
    return {bone.name: bone.matrix_basis.copy() for bone in rig.pose.bones}

run_samples = [action_pose(run_action, i + 1) for i in range(81)]
def run_pose(seconds_to_end):
    frame = (seconds_to_end * FPS) % 80
    lo = int(frame)
    weight = frame - lo
    return {name: blend_matrix(run_samples[lo][name], run_samples[lo + 1][name], weight) for name in rest}

source_blend = BASE / 'HeroWeaponAnimations_v1/hero_weapon_animations_v1.blend'
prefixes = {'longsword': 'Sword', 'warhammer': 'Hammer'}
start_names = {v['weapon_kind']: 'HERO_Idle' if v['weapon_kind'] == 'longsword' else
               'HERO_' + prefixes.get(v['weapon_kind'], v['weapon_kind'].title()) + '_Ready' for v in catalog['variants']}
start_names['spear'] = 'HERO_Spear_Guard'
with bpy.data.libraries.load(str(source_blend), link=False) as (source, target):
    target.actions = [name for name in source.actions if name in start_names.values()]
start_actions = {a.name: a for a in target.actions}
starts = {kind: action_pose(start_actions[name], 1) for kind, name in start_names.items()}
pose_basis(run_samples[0])
end_world = {b.name: b.matrix.copy() for b in rig.pose.bones}

def align(name, start, end):
    bone = rig.data.bones[name]
    rotation = (bone.tail_local - bone.head_local).rotation_difference(end - start)
    world(name, transform(start, rotation @ rest[name].to_quaternion()))

arm_frames = {}
arm_bends = {}
roll_errors = {}

def transport(direction, orientation):
    old_direction = orientation @ Vector((0, 1, 0))
    return old_direction.rotation_difference(direction) @ orientation

def arm(side, desired_hand, pole, contact_rest, strength, recovery_alpha, run_targets):
    shoulder = rig.pose.bones['upper_arm_' + side].head.copy()
    first = rig.data.bones['upper_arm_' + side].length
    second = rig.data.bones['forearm_' + side].length
    limit = first + second - .0001
    hand_name = 'hand_' + side
    marker = rest[hand_name].inverted() @ contact_rest
    contact = desired_hand @ marker
    raw_rotation = desired_hand.to_quaternion()
    rotation = raw_rotation.copy()

    def elbow_for(wrist):
        delta = wrist - shoulder
        distance = min(delta.length, limit)
        axis = delta.normalized()
        bend = pole - shoulder - axis * (pole - shoulder).dot(axis)
        if bend.length < .0001:
            bend = Vector((1 if side == 'l' else -1, 0, 0))
        bend.normalize()
        previous = arm_bends[side] - axis * arm_bends[side].dot(axis)
        if previous.length > .0001:
            previous.normalize()
            turn = math.atan2(axis.dot(previous.cross(bend)), previous.dot(bend))
            bend = Quaternion(axis, max(-math.radians(6), min(math.radians(6), turn))) @ previous
        along = (first * first - second * second + distance * distance) / (2 * distance)
        return shoulder + axis * along + bend * math.sqrt(max(0, first * first - along * along))

    # Rotate the closed hand around its contact point, rather than forcing the
    # wrist to inherit the shaft orientation. Keep the forearm/hand bend in a cone.
    for iteration in range(7):
        wrist = contact - rotation @ marker
        elbow = elbow_for(wrist)
        forward = (wrist - elbow).normalized()
        hand_axis = raw_rotation @ Vector((0, 1, 0))
        angle = forward.angle(hand_axis)
        maximum = math.radians(48)
        limited = raw_rotation.copy()
        if angle > maximum:
            perpendicular = hand_axis - forward * hand_axis.dot(forward)
            old_axis = arm_frames['hand_' + side] @ Vector((0, 1, 0))
            old_perpendicular = old_axis - forward * old_axis.dot(forward)
            if perpendicular.length < .00001:
                perpendicular = old_perpendicular.copy()
            perpendicular.normalize()
            if old_perpendicular.length > .00001:
                old_perpendicular.normalize()
                turn = math.atan2(forward.dot(old_perpendicular.cross(perpendicular)), old_perpendicular.dot(perpendicular))
                perpendicular = Quaternion(forward, max(-math.radians(7), min(math.radians(7), turn))) @ old_perpendicular
            permitted = forward * math.cos(maximum) + perpendicular * math.sin(maximum)
            limited = hand_axis.rotation_difference(permitted) @ raw_rotation
        candidate = raw_rotation.slerp(limited, strength)
        for _ in range(8):
            target = contact - candidate @ marker
            if (target - shoulder).length <= limit:
                break
            candidate = candidate.slerp(raw_rotation, .35)
        rotation = rotation.slerp(candidate, .8)
    wrist = contact - rotation @ marker
    previous_hand = arm_frames['hand_' + side]
    turn = 2 * math.acos(min(1, abs(previous_hand.dot(rotation))))
    if turn > math.radians(15):
        rotation = previous_hand.slerp(rotation, math.radians(15) / turn)
        wrist = contact - rotation @ marker
    elbow = elbow_for(wrist)
    upper_direction = (elbow - shoulder).normalized()
    fore_direction = (wrist - elbow).normalized()
    upper_q = transport(upper_direction, arm_frames['upper_arm_' + side])
    fore_q = transport(fore_direction, arm_frames['forearm_' + side])
    neutral = fore_q @ rest['forearm_' + side].to_quaternion().inverted() @ rest[hand_name].to_quaternion()
    relative = neutral.rotation_difference(rotation)
    twist = 2 * math.atan2(relative.y, relative.w)
    twist = (twist + math.pi) % (2 * math.pi) - math.pi
    roll = max(-math.radians(3.5), min(math.radians(3.5), twist * strength))
    fore_q = Quaternion(fore_direction, roll) @ fore_q
    if recovery_alpha:
        corrected = []
        for name, direction, orientation in [('upper_arm_' + side, upper_direction, upper_q),
                                              ('forearm_' + side, fore_direction, fore_q)]:
            target = transport(direction, run_targets[name].to_quaternion())
            delta = orientation.rotation_difference(target)
            angle = (2 * math.atan2(delta.y, delta.w) + math.pi) % (2 * math.pi) - math.pi
            previous_error = roll_errors.get(name, angle)
            angle = previous_error + (angle - previous_error + math.pi) % (2 * math.pi) - math.pi
            corrected.append(orientation @ Quaternion((0, 1, 0), angle * recovery_alpha))
            roll_errors[name] = angle * (1 - recovery_alpha)
        upper_q, fore_q = corrected
    world('upper_arm_' + side, transform(shoulder, upper_q))
    world('forearm_' + side, transform(elbow, fore_q))
    world(hand_name, transform(wrist, rotation))
    arm_frames['upper_arm_' + side] = upper_q.copy()
    arm_frames['forearm_' + side] = fore_q.copy()
    arm_frames['hand_' + side] = rotation.copy()
    reach_axis = (wrist - shoulder).normalized()
    arm_bends[side] = (elbow - shoulder) - reach_axis * (elbow - shoulder).dot(reach_axis)
    arm_bends[side].normalize()
    return max(0, (wrist - shoulder).length - limit)

def curve(keys, phase):
    for (ta, a), (tb, b) in zip(keys, keys[1:]):
        if phase <= tb:
            return blend_matrix(a, b, ease((phase - ta) / (tb - ta)))
    return keys[-1][1].copy()

def vector_curve(keys, phase):
    for (ta, a), (tb, b) in zip(keys, keys[1:]):
        if phase <= tb:
            return a.lerp(b, ease((phase - ta) / (tb - ta)))
    return keys[-1][1].copy()

def recovery_basis(start, target, anchor, amount):
    position, rotation, scale = start.decompose()
    target_position, target_rotation, target_scale = target.decompose()
    anchor_rotation = anchor.to_quaternion()
    if rotation.dot(anchor_rotation) < 0:
        rotation = -rotation
    if target_rotation.dot(anchor_rotation) < 0:
        target_rotation = -target_rotation
    dot = min(1, max(-1, rotation.dot(target_rotation)))
    theta = math.acos(dot)
    if theta < .0001:
        mixed = rotation.copy()
    else:
        a = math.sin((1 - amount) * theta) / math.sin(theta)
        b = math.sin(amount * theta) / math.sin(theta)
        mixed = Quaternion([a * rotation[j] + b * target_rotation[j] for j in range(4)])
        mixed.normalize()
    return Matrix.LocRotScale(position.lerp(target_position, amount), mixed, scale.lerp(target_scale, amount))

durations = dict(longsword=1.40, staff=1.50, bow=1.40, mace=1.50,
                 axe=1.50, warhammer=1.60, spear=1.60, dagger=1.30)
slides = dict(staff=.34, spear=.58)
clips = []
actions = {}
metrics = {}
MOVE_FULL_SPEED = .30
GAIT_SETTLED = .32

def movement_clock(time):
    if time >= MOVE_FULL_SPEED:
        return time - MOVE_FULL_SPEED / 2
    phase = max(0, time / MOVE_FULL_SPEED)
    return MOVE_FULL_SPEED * (phase ** 3 - .5 * phase ** 4)

def gait_clock(time, duration):
    return movement_clock(time) - movement_clock(duration)

def legs(start_world, run_world, time, lead_side):
    if time >= GAIT_SETTLED:
        return
    targets = {}
    for side in ('l', 'r'):
        begin = 0 if side == lead_side else .08
        weight = ease((time - begin) / .24)
        foot = blend_matrix(start_world['foot_' + side], run_world['foot_' + side], weight)
        foot.translation.z += .045 * math.sin(math.pi * weight)
        boot = bpy.data.objects['HERO_FOOT_' + side.upper() + '_00_TravelBoot']
        skin = foot @ rest['foot_' + side].inverted()
        lowest = min((skin @ v.co).z for v in boot.data.vertices)
        foot.translation.z += max(0, .001 - lowest)
        targets[side] = foot
    lowering = 0
    for side, foot in targets.items():
        hip = rig.pose.bones['thigh_' + side].head
        limit = rig.data.bones['thigh_' + side].length + rig.data.bones['shin_' + side].length - .001
        planar = (hip.x - foot.translation.x) ** 2 + (hip.y - foot.translation.y) ** 2
        lowering = max(lowering, hip.z - foot.translation.z - math.sqrt(max(.01, limit * limit - planar)))
    if lowering > 0:
        hips = rig.pose.bones['hips'].matrix.copy()
        hips.translation.z -= lowering
        world('hips', hips)
    for side, foot in targets.items():
        start = rig.pose.bones['thigh_' + side].head.copy()
        target = foot.translation
        delta = target - start
        distance = delta.length
        axis = delta.normalized()
        first = rig.data.bones['thigh_' + side].length
        second = rig.data.bones['shin_' + side].length
        pole = Vector((target.x, -.7, .4))
        bend = pole - start - axis * (pole - start).dot(axis)
        bend.normalize()
        along = (first * first - second * second + distance * distance) / (2 * distance)
        knee = start + axis * along + bend * math.sqrt(max(0, first * first - along * along))
        align('thigh_' + side, start, knee)
        align('shin_' + side, knee, target)
        world('foot_' + side, foot)

for variant in catalog['variants']:
    kind = variant['weapon_kind']
    duration = durations[kind]
    steps = round(duration * FPS)
    side = 'l' if kind == 'bow' else 'r'
    opposite = 'r' if side == 'l' else 'l'
    sign = 1 if side == 'l' else -1
    bone = variant['weapon_bone']
    origin = rest[bone].translation
    adjustment = Matrix(variant['mesh_bind_adjustment_blender'])
    pose_basis(starts[kind])
    initial = {b.name: b.matrix.copy() for b in rig.pose.bones}
    pose_basis(run_pose(gait_clock(.18, duration)))
    lead_side = max(('l', 'r'), key=lambda foot_side: rig.pose.bones['foot_' + foot_side].head.z)
    arm_frames = {name: initial[name].to_quaternion() for name in rest if name.startswith(('upper_arm_', 'forearm_', 'hand_'))}
    arm_bends = {}
    for arm_side in ('l', 'r'):
        shoulder = initial['upper_arm_' + arm_side].translation
        axis = (initial['hand_' + arm_side].translation - shoulder).normalized()
        toward = initial['forearm_' + arm_side].translation - shoulder
        arm_bends[arm_side] = (toward - axis * toward.dot(axis)).normalized()
    roll_errors = {}
    start_chest = initial['chest'] @ rest['chest'].inverted()
    start_s = initial[bone] @ rest[bone].inverted() @ Matrix.Translation(origin)
    start_local = start_chest.inverted() @ start_s
    end_chest = end_world['chest'] @ rest['chest'].inverted()
    end_s = end_world[bone] @ rest[bone].inverted() @ adjustment @ Matrix.Translation(origin)
    end_local = end_chest.inverted() @ end_s
    slide = slides.get(kind, 0)
    end_grip = end_local @ Matrix.Translation((0, 0, slide))
    end_q = end_local.to_quaternion()
    start_q = start_local.to_quaternion()
    side_q = end_q
    if kind in ('axe', 'warhammer'):
        side_q = Quaternion((0, 1, 0), math.radians(-18))
        if kind == 'axe':
            side_q = side_q @ Quaternion((0, 0, 1), math.pi)
    if kind == 'bow':
        side_q = Quaternion((0, 1, 0), math.radians(-22)) @ Quaternion((0, 0, 1), math.pi / 2)
    width = .49 if kind == 'bow' else .48
    insertion_stroke = .08 if kind == 'longsword' else .18 if kind == 'spear' else .24
    insertion_axis = Quaternion(catalog['back_mount_blender_rest']['quaternion']) @ Vector((0, 0, 1))
    above_socket = end_grip.copy()
    above_socket.translation += insertion_axis * insertion_stroke
    if kind in ('warhammer', 'mace'):
        clearance_tilt = 15 if kind == 'warhammer' else 10
        above_socket = transform(above_socket.translation, Quaternion((0, 1, 0), math.radians(clearance_tilt)) @ end_q)
    overhead_point = Vector((sign * .25, -.055, 2.0))
    keys = [(0, start_local), (.10, start_local),
        (.28, transform(Vector((sign * width, -.29, 1.50)), side_q)),
        (.44, transform(overhead_point, side_q if kind == 'bow' else end_q)),
        (.56, transform(Vector((sign * .31, .40, 1.84)), side_q if kind == 'bow' else end_q)),
        (.64, above_socket), (.78, end_grip), (1, end_grip)]
    support_relative = start_s.inverted() @ initial['hand_' + opposite]
    primary_relative = start_s.inverted() @ initial['hand_' + side]
    grip_marker_rest = rest['hand_' + side] @ primary_relative.inverted().translation
    if kind == 'bow':
        support_marker_rest = rest['hand_' + opposite].translation.copy()
    elif kind in ('warhammer', 'spear'):
        support_center = initial['hand_' + opposite] @ rest['hand_' + opposite].inverted() @ rest['weapon_' + opposite].translation
        shaft_z = (start_s.inverted() @ support_center).z
        support_marker_rest = rest['hand_' + opposite] @ initial['hand_' + opposite].inverted() @ (start_s @ Vector((0, 0, shaft_z)))
    else:
        support_marker_rest = rest['hand_l'] @ initial['hand_l'].inverted() @ initial['lamp_pivot'].translation
    lamp_hand_relative = initial['lamp_pivot'].inverted() @ initial['hand_l']
    initial_lamp_local = start_chest.inverted() @ initial['lamp_pivot']
    one_handed = kind not in ('bow', 'warhammer', 'spear')
    samples = []
    release_pose = None
    release_phase = None
    worst_reach = 0
    for i in range(steps + 1):
        u = i / steps
        t = i / FPS
        running = run_pose(gait_clock(t, duration))
        pose_basis(running)
        run_world = {b.name: b.matrix.copy() for b in rig.pose.bones}
        if u >= .98:
            samples.append({b.name: b.matrix_basis.copy() for b in rig.pose.bones})
            continue
        weight = ease(t / .24)
        values = {name: blend_matrix(starts[kind][name], running[name], weight) for name in rest}
        pose_basis(values)
        legs(initial, run_world, t, lead_side)
        chest = rig.pose.bones['chest'].matrix @ rest['chest'].inverted()
        hip = rig.pose.bones['hips'].matrix @ rest['hips'].inverted()
        elevation = ease((u - .18) / .22) * (1 - ease((u - .64) / .14))
        clavicle_name = 'clavicle_' + side
        clavicle = rig.pose.bones[clavicle_name].matrix.copy()
        lift = Quaternion(chest.to_quaternion() @ Vector((0, 1, 0)), -sign * math.radians(25) * elevation)
        world(clavicle_name, transform(clavicle.translation, lift @ clavicle.to_quaternion()))
        run_chest = run_world['chest'] @ rest['chest'].inverted()
        run_targets = {name: chest @ run_chest.inverted() @ run_world[name] for name in arm_frames}
        neutral_weight = ease(t / .24)
        run_free = {}
        run_poles = {}
        for arm_side in ('l', 'r'):
            hand_sign = 1 if arm_side == 'l' else -1
            relaxed = end_chest.inverted() @ end_world['hand_' + arm_side]
            relaxed.translation = Vector((hand_sign * .31, -.07, 1.075))
            hand_local = blend_matrix(relaxed,
                run_chest.inverted() @ run_world['hand_' + arm_side], neutral_weight)
            run_free[arm_side] = chest @ hand_local
            neutral_elbow = Vector((hand_sign * .37, .035, 1.16))
            moving_elbow = run_chest.inverted() @ run_world['forearm_' + arm_side].translation
            run_poles[arm_side] = chest @ neutral_elbow.lerp(moving_elbow, neutral_weight)
        amount = slide * ease((u - .10) / .30)
        grip_frame = chest @ curve(keys, u)
        s = grip_frame @ Matrix.Translation((0, 0, -amount))
        main_hand = s @ Matrix.Translation((0, 0, amount)) @ primary_relative
        release = ease((u - .79) / .19)
        main_hand = blend_matrix(main_hand, run_free[side], release)
        main_hand.translation += chest.to_quaternion() @ Vector((sign * .23, .10, .015)) * math.sin(math.pi * release)
        start_pole_local = start_chest.inverted() @ initial['forearm_' + side].translation
        pole_keys = [(0, start_pole_local), (.12, start_pole_local),
            (.28, Vector((sign * .42, -.10, 1.32))),
            (.44, Vector((sign * .36, -.10, 1.70))),
            (.56, Vector((sign * .43, .15, 1.66))),
            (.64, Vector((sign * .43, .26, 1.42))),
            (.78, Vector((sign * .38, .23, 1.18))), (1, Vector((sign * .38, .23, 1.18)))]
        pole = chest @ vector_curve(pole_keys, u)
        pole = pole.lerp(run_poles[side], release)
        wrist_strength = ease(u / .22) * (1 - ease((u - .84) / .10))
        recovery = ease((u - .64) / .30)
        last_recovery = ease(((i - 1) / steps - .64) / .30)
        recovery_alpha = (recovery - last_recovery) / max(.00001, 1 - last_recovery)
        if release_pose is None:
            worst_reach = max(worst_reach, arm(side, main_hand, pole, grip_marker_rest, wrist_strength, recovery_alpha, run_targets))

        # The opposite hand hooks the lantern before the weapon reaches the back,
        # or releases its support grip before a two-handed weapon moves around the shoulder.
        lamp_q = hip.to_quaternion() @ rest['lamp_pivot'].to_quaternion()
        lamp_target = transform(hip @ Vector(catalog['lamp_mount_blender_rest']), lamp_q)
        if one_handed:
            lamp = blend_matrix(chest @ initial_lamp_local, lamp_target, ease((u - .015) / .235))
            support = lamp @ lamp_hand_relative
            support_release = ease((u - .26) / .21)
        else:
            lamp = lamp_target
            support = s @ support_relative
            support_release = ease((u - .025) / .13)
        support = blend_matrix(support, run_free[opposite], support_release)
        old_pole = chest @ (start_chest.inverted() @ initial['forearm_' + opposite].translation)
        support_pole = old_pole.lerp(run_poles[opposite], support_release)
        if release_pose is None:
            worst_reach = max(worst_reach, arm(opposite, support, support_pole, support_marker_rest, wrist_strength, recovery_alpha, run_targets))
        world(bone, s @ Matrix.Translation(-origin) @ adjustment.inverted() @ rest[bone])
        # Empty weapon socket on the free side converges with the next run, too.
        other = 'weapon_' + opposite
        target_other = chest @ run_chest.inverted() @ run_world[other]
        world(other, blend_matrix(initial[other], target_other, ease(u / .7)))
        lamp_run = chest @ run_chest.inverted() @ run_world['lamp_pivot']
        lamp = blend_matrix(lamp, lamp_run, ease((u - .76) / .16))
        world('lamp_pivot', lamp)
        world('lamp_body', lamp @ rest['lamp_pivot'].inverted() @ rest['lamp_body'])
        if u >= .79:
            if release_pose is None:
                release_pose = {name: rig.pose.bones[name].matrix_basis.copy() for name in arm_frames}
                release_phase = u
            amount = ease((u - release_phase) / (.98 - release_phase))
            attachments = {name: rig.pose.bones[name].matrix.copy() for name in ('weapon_r', 'weapon_l', 'lamp_pivot', 'lamp_body')}
            for name in arm_frames:
                rig.pose.bones[name].matrix_basis = recovery_basis(release_pose[name], running[name], run_samples[0][name], amount)
            update()
            for arm_side in ('l', 'r'):
                arm_sign = 1 if arm_side == 'l' else -1
                name = 'upper_arm_' + arm_side
                matrix = rig.pose.bones[name].matrix.copy()
                abduction, sweep = .25, 0
                if arm_side == side:
                    abduction, sweep = {'staff': (.52, .65), 'mace': (.44, .40), 'spear': (.55, .10)}.get(kind, (.25, 0))
                arc = math.sin(math.pi * amount)
                outward = Quaternion(chest.to_quaternion() @ Vector((0, 0, 1)), -arm_sign * sweep * arc) @ Quaternion(chest.to_quaternion() @ Vector((0, 1, 0)), -arm_sign * abduction * arc)
                world(name, transform(matrix.translation, outward @ matrix.to_quaternion()))
            for name, matrix in attachments.items():
                world(name, matrix)
        for name in arm_frames:
            arm_frames[name] = rig.pose.bones[name].matrix.to_quaternion()
        samples.append({b.name: b.matrix_basis.copy() for b in rig.pose.bones})
    samples[-1] = {name: value.copy() for name, value in run_samples[0].items()}
    clip_name = 'HERO_StowToRun_' + prefixes.get(kind, kind.title())
    action = bpy.data.actions.new(clip_name)
    action.use_fake_user = True
    rig.animation_data_clear()
    rig.animation_data_create()
    rig.animation_data.action = action
    previous = {}
    for frame, values in enumerate(samples, 1):
        for b in rig.pose.bones:
            loc, rot, scale = values[b.name].decompose()
            if b.name in previous and rot.dot(previous[b.name]) < 0:
                rot = -rot
            previous[b.name] = rot.copy()
            b.location, b.rotation_quaternion, b.scale = loc, rot, scale
            for channel in ('location', 'rotation_quaternion', 'scale'):
                b.keyframe_insert(channel, frame=frame, group=b.name)
    for layer in action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for fcurve in bag.fcurves:
                    for point in fcurve.keyframe_points:
                        point.interpolation = 'LINEAR'
    events = [dict(name='movement_start', time_seconds=0.0),
              dict(name='movement_full_speed', time_seconds=MOVE_FULL_SPEED),
              dict(name='weapon_overhead', time_seconds=.44 * duration),
              dict(name='back_insertion_start', time_seconds=.64 * duration),
              dict(name='weapon_back_attach', time_seconds=.78 * duration),
              dict(name='hands_release', time_seconds=.81 * duration),
              dict(name='run_enter', time_seconds=.98 * duration)]
    if one_handed:
        events.append(dict(name='lamp_belt_attach', time_seconds=.25 * duration))
    events.sort(key=lambda event: event['time_seconds'])
    for event in events:
        event['frame'] = 1 + round(event['time_seconds'] * FPS)
        action.pose_markers.new(event['name']).frame = event['frame']
    actions[kind] = action
    clips.append(dict(name=clip_name, weapon_kind=kind, weapon_key=variant['weapon_key'],
        duration_seconds=duration, fps=FPS, start_frame=1, end_frame=steps + 1, loop=False,
        start_pose=start_names[kind], end_pose=run_action.name, next_clip=run_action.name,
        next_clip_time_seconds=0, next_blend_seconds=0, root_translation='in_place',
        root_yaw_degrees=0, events=events, primary_hand=side,
        sliding_grip_offset_m=slide, primary_release_start_seconds=.79 * duration,
        overhead_phase=.44, overhead_grip_rest_blender=list(overhead_point),
        insertion_start_phase=.64, insertion_end_phase=.78,
        insertion_stroke_m=insertion_stroke, insertion_axis_blender_rest=list(insertion_axis),
        overhead_shoulder_elevation_degrees=25,
        primary_hand_grip_rest_blender=list(grip_marker_rest),
        primary_release_end_seconds=.98 * duration,
        lamp_initial_state='held' if one_handed else 'belt',
        locomotion_start_seconds=0.0, locomotion_full_speed_seconds=MOVE_FULL_SPEED,
        locomotion_full_gait_seconds=GAIT_SETTLED, startup_lead_foot=lead_side,
        movement_speed_curve=[dict(time_seconds=second, normalized_run_speed=ease(second / MOVE_FULL_SPEED))
            for second in (0.0, .05, .10, .15, .20, .25, .30)],
        file='equipped/hero_' + kind + '_stow_to_run.glb'))
    metrics[kind] = dict(maximum_authored_reach_excess_m=worst_reach)
    print('BAKED', clip_name, duration, 'reach', worst_reach, flush=True)

def tracks(selected_actions):
    rig.animation_data_clear()
    rig.animation_data_create()
    for a in selected_actions:
        track = rig.animation_data.nla_tracks.new()
        track.name = a.name
        strip = track.strips.new(a.name, 1, a)
        strip.action_slot = a.slots[0]
        strip.extrapolation = 'NOTHING'

def export(file, meshes):
    bpy.ops.object.select_all(action='DESELECT')
    for col in bpy.data.collections:
        col.hide_render = col.hide_viewport = False
    for obj in [rig, *meshes]:
        obj.hide_set(False)
        obj.hide_render = obj.hide_viewport = False
        obj.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(filepath=str(P / file), export_format='GLB', use_selection=True,
        export_animations=True, export_animation_mode='NLA_TRACKS', export_frame_range=False,
        export_force_sampling=True, export_optimize_animation_size=False, export_anim_slide_to_zero=True,
        export_yup=True, export_skins=True, export_morph=True, export_morph_animation=False,
        export_extras=True, export_lights=False)

body = [bpy.data.objects[name] for name in catalog['body_parts']]
for variant, clip in zip(catalog['variants'], clips):
    tracks([actions[variant['weapon_kind']], run_action])
    export(clip['file'], body + [bpy.data.objects[name] for name in variant['weapon_parts']])
tracks([*actions.values(), run_action])
export('hero_stow_to_run_animation_library.glb', [])
library_tools = runpy.run_path(str(P / 'scripts/sync_animation_library.py'))
library_tools['sync'](P, clips, run_action.name)
for a in list(bpy.data.actions):
    if a not in set(actions.values()) | {run_action}:
        bpy.data.actions.remove(a)
for track in rig.animation_data.nla_tracks:
    track.mute = True
rig.animation_data.action = actions['longsword']
rig.animation_data.action_slot = actions['longsword'].slots[0]
scene.frame_start, scene.frame_end = 1, clips[0]['end_frame']
scene.frame_set(round(.55 * clips[0]['end_frame']))
visible = {rig, *body, *(bpy.data.objects[name] for name in catalog['variants'][0]['weapon_parts'])}
for obj in bpy.data.objects:
    obj.hide_set(obj not in visible)
    obj.hide_render = obj not in visible
bpy.ops.wm.save_as_mainfile(filepath=str(P / 'hero_stow_to_run_v1.blend'))
sources = [RUN / catalog['native_file'], RUN / 'animation_catalog.json', source_blend]
sources += [RUN / v['file'] for v in catalog['variants']]
result = dict(schema_version=1, date='2026-11-30', asset_id='HERO_BackCarryStow_v1',
    animation_revision='20261130_running_overhead_stow',
    rig=rig.name, bone_count=33, fps=FPS, library_file='hero_stow_to_run_animation_library.glb',
    native_file='hero_stow_to_run_v1.blend', clips=clips, next_run=catalog['clip'],
    run_source='../HeroBackCarryRun_v1/animation_catalog.json',
    variants=catalog['variants'], body_parts=catalog['body_parts'],
    required_translation_channels=catalog['required_translation_channels'],
    axes=catalog['axes'], matrix_convention=catalog['matrix_convention'],
    integration=dict(game_code_changed=False, start='Use per-clip start_pose: weapon Ready, sword Idle, spear Guard.',
        mesh='Use the same adjusted equipment meshes throughout stow and run. Do not swap to the normal held bind at stow start.',
        next='At clip end continue HERO_RunBackCarry from time zero; complete end poses match.',
        locomotion='One shared run loop; eight weapon-specific transfers, no directional variants.',
        movement='Start actor movement at movement_start and reach running speed at movement_full_speed. hands_release and run_enter describe the upper-body transfer, not the movement gate.',
        scope='Normal hero; corrupted weapon-fused arms are a separate appearance.'),
    authoring_metrics=metrics,
    sources=[dict(path=str(path.relative_to(BASE)), sha256=hashlib.sha256(path.read_bytes()).hexdigest()) for path in sources])
(P / 'animation_catalog.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
print('DELIVERED', len(clips), 'stows and one unchanged run', flush=True)
