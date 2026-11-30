"""Keyframe held-to-back transfers ending on the existing back carry run phase zero."""
import bpy
import hashlib
import json
import math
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

def arm(side, desired_hand, pole):
    shoulder = rig.pose.bones['upper_arm_' + side].head.copy()
    target = desired_hand.translation
    axis = target - shoulder
    length = axis.length
    first = rig.data.bones['upper_arm_' + side].length
    second = rig.data.bones['forearm_' + side].length
    limit = first + second - .0001
    error = max(0, length - limit)
    distance = min(length, limit)
    axis.normalize()
    bend = pole - shoulder - axis * (pole - shoulder).dot(axis)
    if bend.length < .0001:
        bend = Vector((1 if side == 'l' else -1, 0, 0))
    bend.normalize()
    along = (first * first - second * second + distance * distance) / (2 * distance)
    elbow = shoulder + axis * along + bend * math.sqrt(max(0, first * first - along * along))
    align('upper_arm_' + side, shoulder, elbow)
    align('forearm_' + side, elbow, target)
    world('hand_' + side, desired_hand)
    return error

def curve(keys, phase):
    for (ta, a), (tb, b) in zip(keys, keys[1:]):
        if phase <= tb:
            return blend_matrix(a, b, ease((phase - ta) / (tb - ta)))
    return keys[-1][1].copy()

durations = dict(longsword=1.10, staff=1.20, bow=1.10, mace=1.15,
                 axe=1.15, warhammer=1.30, spear=1.30, dagger=1.00)
slides = dict(staff=.34, spear=.40)
clips = []
actions = {}
metrics = {}

def legs(start_world, run_world, phase):
    targets = {}
    for side, begin, finish in [('l', .48, .85), ('r', .61, .92)]:
        weight = ease((phase - begin) / (finish - begin))
        foot = blend_matrix(start_world['foot_' + side], run_world['foot_' + side], weight)
        foot.translation.z += .075 * math.sin(math.pi * weight)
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
    width = .53 if kind == 'bow' else .48
    keys = [(0, start_local), (.10, start_local),
        (.24, transform(Vector((sign * width, -.24, 1.24)), start_q.slerp(side_q, .65))),
        (.40, transform(Vector((sign * width, -.10, 1.49)), side_q)),
        (.57, transform(Vector((sign * .43, .39, 1.48)), side_q)),
        (.65, transform(Vector((sign * .33, .46, 1.42)), end_q)),
        (.76, end_grip), (1, end_grip)]
    support_relative = start_s.inverted() @ initial['hand_' + opposite]
    primary_relative = start_s.inverted() @ initial['hand_' + side]
    grip_marker_rest = rest['hand_' + side] @ primary_relative.inverted().translation
    lamp_hand_relative = initial['lamp_pivot'].inverted() @ initial['hand_l']
    initial_lamp_local = start_chest.inverted() @ initial['lamp_pivot']
    one_handed = kind not in ('bow', 'warhammer', 'spear')
    samples = []
    worst_reach = 0
    for i in range(steps + 1):
        u = i / steps
        t = i / FPS
        running = run_pose(t - duration)
        pose_basis(running)
        run_world = {b.name: b.matrix.copy() for b in rig.pose.bones}
        if u >= .94:
            samples.append({b.name: b.matrix_basis.copy() for b in rig.pose.bones})
            continue
        weight = ease((u - .50) / .36)
        values = {name: blend_matrix(starts[kind][name], running[name], weight) for name in rest}
        pose_basis(values)
        hips = rig.pose.bones['hips'].matrix.copy()
        hips.translation.z -= .025 * math.sin(math.pi * u) ** 2 * (1 - ease((u - .76) / .12))
        world('hips', hips)
        legs(initial, run_world, u)
        chest = rig.pose.bones['chest'].matrix @ rest['chest'].inverted()
        hip = rig.pose.bones['hips'].matrix @ rest['hips'].inverted()
        run_chest = run_world['chest'] @ rest['chest'].inverted()
        neutral_weight = ease((u - .53) / .28)
        run_free = {}
        run_poles = {}
        for arm_side in ('l', 'r'):
            hand_local = blend_matrix(end_chest.inverted() @ end_world['hand_' + arm_side],
                run_chest.inverted() @ run_world['hand_' + arm_side], neutral_weight)
            run_free[arm_side] = chest @ hand_local
            neutral_elbow = end_chest.inverted() @ end_world['forearm_' + arm_side].translation
            moving_elbow = run_chest.inverted() @ run_world['forearm_' + arm_side].translation
            run_poles[arm_side] = chest @ neutral_elbow.lerp(moving_elbow, neutral_weight)
        amount = slide * ease((u - .10) / .30)
        grip_frame = chest @ curve(keys, u)
        s = grip_frame @ Matrix.Translation((0, 0, -amount))
        main_hand = s @ Matrix.Translation((0, 0, amount)) @ primary_relative
        release = ease((u - .77) / .15)
        main_hand = blend_matrix(main_hand, run_free[side], release)
        start_pole_local = start_chest.inverted() @ initial['forearm_' + side].translation
        outer_pole = Vector((sign * .61, .21, 1.24))
        pole = chest @ start_pole_local.lerp(outer_pole, ease(u / .18))
        pole = pole.lerp(run_poles[side], release)
        worst_reach = max(worst_reach, arm(side, main_hand, pole))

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
        worst_reach = max(worst_reach, arm(opposite, support, support_pole))
        world(bone, s @ Matrix.Translation(-origin) @ adjustment.inverted() @ rest[bone])
        # Empty weapon socket on the free side converges with the next run, too.
        other = 'weapon_' + opposite
        target_other = chest @ run_chest.inverted() @ run_world[other]
        world(other, blend_matrix(initial[other], target_other, ease(u / .7)))
        lamp_run = chest @ run_chest.inverted() @ run_world['lamp_pivot']
        lamp = blend_matrix(lamp, lamp_run, ease((u - .76) / .16))
        world('lamp_pivot', lamp)
        world('lamp_body', lamp @ rest['lamp_pivot'].inverted() @ rest['lamp_body'])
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
    events = [dict(name='weapon_back_attach', time_seconds=.76 * duration),
              dict(name='hands_release', time_seconds=.80 * duration),
              dict(name='run_enter', time_seconds=.94 * duration)]
    if one_handed:
        events.insert(0, dict(name='lamp_belt_attach', time_seconds=.25 * duration))
    for event in events:
        event['frame'] = 1 + round(event['time_seconds'] * FPS)
        action.pose_markers.new(event['name']).frame = event['frame']
    actions[kind] = action
    clips.append(dict(name=clip_name, weapon_kind=kind, weapon_key=variant['weapon_key'],
        duration_seconds=duration, fps=FPS, start_frame=1, end_frame=steps + 1, loop=False,
        start_pose=start_names[kind], end_pose=run_action.name, next_clip=run_action.name,
        next_clip_time_seconds=0, next_blend_seconds=0, root_translation='in_place',
        root_yaw_degrees=0, events=events, primary_hand=side,
        sliding_grip_offset_m=slide, primary_release_start_seconds=.77 * duration,
        primary_hand_grip_rest_blender=list(grip_marker_rest),
        primary_release_end_seconds=.92 * duration,
        lamp_initial_state='held' if one_handed else 'belt',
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
result = dict(schema_version=1, date='2026-11-26', asset_id='HERO_BackCarryStow_v1',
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
        scope='Normal hero; corrupted weapon-fused arms are a separate appearance.'),
    authoring_metrics=metrics,
    sources=[dict(path=str(path.relative_to(BASE)), sha256=hashlib.sha256(path.read_bytes()).hexdigest()) for path in sources])
(P / 'animation_catalog.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
print('DELIVERED', len(clips), 'stows and one unchanged run', flush=True)
