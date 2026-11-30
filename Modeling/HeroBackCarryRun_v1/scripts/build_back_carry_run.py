"""Author one shared back-carried weapon run on the existing five-head hero."""
import bpy
import json
import math
import sys
import hashlib
from pathlib import Path
from mathutils import Matrix, Vector, Quaternion

P = Path(__file__).resolve().parents[1]
BASE = P.parent
P.mkdir(exist_ok=True)
for folder in ('equipped', 'previews'):
    (P / folder).mkdir(exist_ok=True)
SOURCE = BASE / 'HeroWeaponAnimations_v1/hero_weapon_animations_v1.blend'
bpy.ops.wm.open_mainfile(filepath=str(SOURCE))
scene = bpy.context.scene
rig = bpy.data.objects['RIG_HERO_HoodedLantern']
rest = {b.name: b.matrix_local.copy() for b in rig.data.bones}
if 'inventory' in sys.argv:
    for track in rig.animation_data.nla_tracks:
        if track.name == 'HERO_Run':
            print('RUN', track.strips[0].action.name, list(track.strips[0].action.frame_range))
    for name in ('chest', 'hips', 'weapon_r', 'weapon_l', 'hand_r', 'hand_l', 'lamp_pivot', 'lamp_body'):
        bone = rig.data.bones[name]
        print('BONE', name, list(bone.head_local), list(bone.tail_local), list(bone.matrix_local.to_quaternion()))
    for obj in bpy.data.objects:
        if obj.type == 'MESH':
            points = [v.co for v in obj.data.vertices]
            print('MESH', obj.name, 'bounds', [[min(v[i] for v in points) for i in range(3)],
                  [max(v[i] for v in points) for i in range(3)]], 'groups', [g.name for g in obj.vertex_groups])
    sys.exit(0)

CLIP = 'HERO_RunBackCarry'
FPS = 120
STEPS = 80
DURATION = STEPS / FPS
source_catalog = json.loads((BASE / 'HeroWeaponAnimations_v1/animation_catalog.json').read_text('utf-8'))
equipment = {row['weapon_kind']: row for row in source_catalog['equipment']}
hero = [o for o in bpy.data.objects if o.type == 'MESH' and o.name.startswith('HERO_')]
weapon_parts = {'longsword': [o for o in hero if o.name.startswith('HERO_WEAPON_R_')]}
for kind, row in equipment.items():
    weapon_parts[kind] = [bpy.data.objects[name] for name in row['weapon_parts']]
body = [o for o in hero if not o.name.startswith('HERO_WEAPON_R_')]
keep = {rig, *body, *(o for parts in weapon_parts.values() for o in parts)}
for obj in list(bpy.data.objects):
    if obj not in keep:
        bpy.data.objects.remove(obj, do_unlink=True)
for col in bpy.data.collections:
    col.hide_viewport = col.hide_render = False
for obj in keep:
    obj.hide_set(False)
    obj.hide_viewport = obj.hide_render = False
    if obj.type == 'MESH' and obj.data.shape_keys:
        obj.data.shape_keys.animation_data_clear()
        for key in obj.data.shape_keys.key_blocks:
            key.value = 0

def world(name, matrix):
    rig.pose.bones[name].matrix = matrix
    bpy.context.view_layer.update()

def transform(position, rotation):
    mat = rotation.to_matrix().to_4x4()
    mat.translation = position
    return mat

def align(name, start, end):
    bone = rig.data.bones[name]
    rotation = (bone.tail_local - bone.head_local).rotation_difference(end - start)
    world(name, transform(start, rotation @ rest[name].to_quaternion()))

def free_arm(side, phase, chest_delta):
    sign = 1 if side == 'l' else -1
    shoulder = rig.pose.bones['upper_arm_' + side].head.copy()
    frame = chest_delta.to_quaternion()
    swing = sign * math.cos(phase * 2 * math.pi)
    target = shoulder + frame @ Vector((sign * .052, .215 * swing - .035, -.275 + .038 * swing))
    pole = shoulder + frame @ Vector((sign * .14, .25, -.32))
    first = rig.data.bones['upper_arm_' + side].length
    second = rig.data.bones['forearm_' + side].length
    delta = target - shoulder
    distance = min(delta.length, first + second - .003)
    axis = delta.normalized()
    target = shoulder + axis * distance
    bend = pole - shoulder - axis * (pole - shoulder).dot(axis)
    bend.normalize()
    along = (first * first - second * second + distance * distance) / (2 * distance)
    elbow = shoulder + axis * along + bend * math.sqrt(max(0, first * first - along * along))
    align('upper_arm_' + side, shoulder, elbow)
    align('forearm_' + side, elbow, target)
    forearm_delta = rig.pose.bones['forearm_' + side].matrix @ rest['forearm_' + side].inverted()
    hand = forearm_delta @ rest['hand_' + side]
    hand.translation = target
    world('hand_' + side, hand)

# Save the original run before replacing the arms and equipment poses.
run_track = next(t for t in rig.animation_data.nla_tracks if t.name == 'HERO_Run')
run_strip = run_track.strips[0]
for track in rig.animation_data.nla_tracks:
    track.mute = True
rig.animation_data.action = run_strip.action
rig.animation_data.action_slot = run_strip.action_slot
source_samples = []
for i in range(STEPS + 1):
    frame = 1 + i / 2
    scene.frame_set(int(frame), subframe=frame % 1)
    source_samples.append({b.name: b.matrix_basis.copy() for b in rig.pose.bones})
rig.animation_data_clear()
for bone in rig.pose.bones:
    bone.rotation_mode = 'QUATERNION'

# Normalize only this delivery's weapon mesh coordinates around a common back mount.
# Bone rest transforms stay unchanged. No source .blend or .glb is written.
mount_rotation = Quaternion((0, 1, 0), math.radians(22))
mount_center = Vector((0, .36, 1.22))
adjustments = {}
for kind, parts in weapon_parts.items():
    side = 'l' if kind == 'bow' else 'r'
    origin = rest['weapon_' + side].translation
    rotation = Quaternion()
    if kind == 'longsword':
        blade = next(o for o in parts if 'Blade' in o.name)
        tip = min((v.co for v in blade.data.vertices), key=lambda p: p.z)
        rotation = (tip - origin).normalized().rotation_difference(Vector((0, 0, -1)))
    elif kind == 'bow':
        rotation = Quaternion((0, 0, 1), math.pi / 2)
    local_points = [rotation @ (v.co - origin) for obj in parts for v in obj.data.vertices]
    center_z = (min(v.z for v in local_points) + max(v.z for v in local_points)) / 2
    adjustment = Matrix.Translation(origin + Vector((0, 0, -center_z))) @ rotation.to_matrix().to_4x4() @ Matrix.Translation(-origin)
    for obj in parts:
        obj.data.transform(adjustment)
        obj['back_carry_weapon_kind'] = kind
    adjustments[kind] = [list(row) for row in adjustment]

# A compact leather bridge and two loops explain how the weapon is held above the cape.
def material(name, color, metal=0):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1)
    mat.use_nodes = True
    shader = mat.node_tree.nodes['Principled BSDF']
    shader.inputs['Base Color'].default_value = mat.diffuse_color
    shader.inputs['Roughness'].default_value = .8
    shader.inputs['Metallic'].default_value = metal
    return mat

leather = material('MAT_HERO_BackCarry_AshLeather', (.075, .040, .023))
iron = material('MAT_HERO_BackCarry_Iron', (.13, .14, .16), .65)
blocks = []
def block(local_position, scale, mat):
    bpy.ops.mesh.primitive_cube_add(size=1)
    obj = bpy.context.object
    obj.matrix_world = Matrix.Translation(mount_center + mount_rotation @ Vector(local_position)) @ mount_rotation.to_matrix().to_4x4()
    obj.scale = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    obj.data.materials.append(mat)
    blocks.append(obj)
block((0, -.115, 0), (.115, .035, .49), leather)
for z in (-.16, .16):
    block((-.055, -.045, z), (.024, .13, .05), leather)
    block((.055, -.045, z), (.024, .13, .05), leather)
    block((0, .024, z), (.134, .025, .05), leather)
    block((.060, .040, z), (.042, .012, .065), iron)
bpy.ops.object.select_all(action='DESELECT')
for obj in blocks:
    obj.select_set(True)
bpy.context.view_layer.objects.active = blocks[0]
bpy.ops.object.join()
harness = bpy.context.object
harness.name = 'HERO_BACKCARRY_00_LeatherHarness'
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
group = harness.vertex_groups.new(name='chest')
group.add(list(range(len(harness.data.vertices))), 1, 'REPLACE')
harness.modifiers.new('HeroBackCarryBind', 'ARMATURE').object = rig
harness.parent = rig
body.append(harness)

samples = []
for i, original in enumerate(source_samples):
    rig.animation_data_clear()
    for bone in rig.pose.bones:
        bone.matrix_basis = original[bone.name]
    bpy.context.view_layer.update()
    phase = i / STEPS
    chest_delta = rig.pose.bones['chest'].matrix @ rest['chest'].inverted()
    hip_delta = rig.pose.bones['hips'].matrix @ rest['hips'].inverted()
    for side in ('l', 'r'):
        free_arm(side, phase, chest_delta)
    # Existing hand-parented weapon bones are compensated by keyed translation
    # and rotation, so their skinned meshes follow the chest instead of either hand.
    for side in ('r', 'l'):
        anchor = chest_delta @ Matrix.Translation(mount_center) @ mount_rotation.to_matrix().to_4x4() @ rest['weapon_' + side].to_quaternion().to_matrix().to_4x4()
        world('weapon_' + side, anchor)
    lamp_rotation = hip_delta.to_quaternion() @ Quaternion((1, 0, 0), math.radians(6) * math.sin(4 * math.pi * phase))
    lamp = transform(hip_delta @ Vector((.35, .02, .90)), lamp_rotation @ rest['lamp_pivot'].to_quaternion())
    world('lamp_pivot', lamp)
    world('lamp_body', lamp @ rest['lamp_pivot'].inverted() @ rest['lamp_body'])
    samples.append({b.name: b.matrix_basis.copy() for b in rig.pose.bones})
samples[-1] = {name: value.copy() for name, value in samples[0].items()}

for action in list(bpy.data.actions):
    bpy.data.actions.remove(action)
rig.animation_data_create()
action = bpy.data.actions.new(CLIP)
action.use_fake_user = True
rig.animation_data.action = action
previous = {}
for i, sample in enumerate(samples, 1):
    for bone in rig.pose.bones:
        location, rotation, scale = sample[bone.name].decompose()
        if bone.name in previous and rotation.dot(previous[bone.name]) < 0:
            rotation = -rotation
        previous[bone.name] = rotation.copy()
        bone.location, bone.rotation_quaternion, bone.scale = location, rotation, scale
        for channel in ('location', 'rotation_quaternion', 'scale'):
            bone.keyframe_insert(channel, frame=i, group=bone.name)
for layer in action.layers:
    for strip in layer.strips:
        for bag in strip.channelbags:
            for curve in bag.fcurves:
                for key in curve.keyframe_points:
                    key.interpolation = 'LINEAR'
scene.render.fps = FPS
scene.frame_start, scene.frame_end = 1, STEPS + 1
rig.animation_data.action = None
track = rig.animation_data.nla_tracks.new()
track.name = CLIP
strip = track.strips.new(CLIP, 1, action)
strip.action_slot = action.slots[0]
strip.extrapolation = 'NOTHING'
scene.frame_set(1)

def export(path, meshes):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in [rig, *meshes]:
        obj.hide_set(False)
        obj.hide_viewport = obj.hide_render = False
        obj.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(filepath=str(path), export_format='GLB', use_selection=True,
        export_animations=True, export_animation_mode='NLA_TRACKS', export_frame_range=False,
        export_force_sampling=True, export_optimize_animation_size=False, export_anim_slide_to_zero=True,
        export_yup=True, export_skins=True, export_morph=True, export_morph_animation=False,
        export_extras=True, export_lights=False)

variants = []
labels = {'longsword': '장검', 'staff': '지팡이', 'bow': '활', 'mace': '철퇴',
          'axe': '도끼', 'warhammer': '전투 망치', 'spear': '창', 'dagger': '단검'}
for kind in ('longsword', 'staff', 'bow', 'mace', 'axe', 'warhammer', 'spear', 'dagger'):
    meshes = [*body, *weapon_parts[kind]]
    file = 'equipped/hero_' + kind + '_back_run.glb'
    export(P / file, meshes)
    conversion = Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, -1, 0, 0), (0, 0, 0, 1)))
    gltf_adjustment = conversion @ Matrix(adjustments[kind]) @ conversion.inverted()
    variants.append(dict(weapon_kind=kind, name_ko=labels[kind],
        weapon_key='HERO_Longsword' if kind == 'longsword' else equipment[kind]['weapon_key'],
        file=file, weapon_bone='weapon_l' if kind == 'bow' else 'weapon_r',
        weapon_parts=[o.name for o in weapon_parts[kind]],
        mesh_bind_adjustment_blender=adjustments[kind], clip=CLIP,
        mesh_bind_adjustment_gltf=[list(row) for row in gltf_adjustment],
        source_file='../Hero_v1/hero_rigged.glb' if kind == 'longsword' else '../HeroWeaponAnimations_v1/' + equipment[kind]['file']))
    print('EXPORTED', kind, flush=True)

# A clip-only GLB avoids eight redundant animation definitions in the game library.
export(P / 'hero_back_carry_run_animation.glb', [])
visible = {rig, *body, *weapon_parts['longsword']}
for obj in bpy.data.objects:
    obj.hide_set(obj not in visible)
    obj.hide_render = obj not in visible
rig.animation_data.action = action
rig.animation_data.action_slot = action.slots[0]
track.mute = True
scene.frame_set(11)
bpy.ops.wm.save_as_mainfile(filepath=str(P / 'hero_back_carry_run_v1.blend'))
source_files = [SOURCE, BASE / 'Hero_v1/hero_rigged.glb', BASE / 'HeroWeaponAnimations_v1/animation_catalog.json']
source_files += [BASE / 'HeroWeaponAnimations_v1' / e['file'] for e in equipment.values()]
catalog = dict(schema_version=1, date='2026-11-26', asset_id='HERO_BackCarryRun_v1',
    rig=rig.name, bone_count=len(rest), clip=dict(name=CLIP, duration_seconds=DURATION, loop=True,
        fps=FPS, start_frame=1, end_frame=STEPS + 1, source_clip='HERO_Run',
        root_translation='in_place', root_yaw_degrees=0, events=[],
        blend_in_seconds=.12, blend_out_seconds=.12),
    clip_only_file='hero_back_carry_run_animation.glb',
    native_file='hero_back_carry_run_v1.blend', shared_motion_count=1,
    axes=dict(blender='Z up; front -Y', gltf='Y up; front +Z'), variants=variants,
    body_parts=[o.name for o in body], harness=harness.name,
    back_mount_blender_rest=dict(position=list(mount_center), quaternion=list(mount_rotation)),
    lamp_mount_blender_rest=[.35, .02, .90],
    required_translation_channels=['weapon_r', 'weapon_l', 'lamp_pivot', 'lamp_body'],
    integration=dict(equipment_lookup='weapon_key', direction='Actor rotation in game',
        attachment='Use these equipped meshes and the full clip. Weapon and lamp bone translations must be played.',
        scope='Normal hero. Weapon-fused corrupted arms keep their existing appearance and motion.',
        game_code_changed=False),
    sources=[dict(path=str(path.relative_to(BASE)), sha256=hashlib.sha256(path.read_bytes()).hexdigest())
             for path in source_files])
(P / 'animation_catalog.json').write_text(json.dumps(catalog, ensure_ascii=False, indent=2), encoding='utf-8')
print('BUILT', CLIP, 'one loop;', len(variants), 'equipment previews', flush=True)
