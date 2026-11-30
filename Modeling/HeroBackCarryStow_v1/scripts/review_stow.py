"""Reimport each transfer, check grip/clearance, then render transfer plus continuous run."""
import bpy
import json
import math
import sys
from pathlib import Path
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

P = Path(__file__).resolve().parents[1]
catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
wanted = next((a.split('=', 1)[1] for a in sys.argv if a.startswith('kind=')), None)
withdraw_only = 'withdraw-only' in sys.argv
render = 'render' in sys.argv or withdraw_only
frames = 'frames' in sys.argv
reports = {}

def activate(rig, name):
    rig.animation_data.action = None
    for track in rig.animation_data.nla_tracks:
        track.mute = True
        if track.name == name:
            strip = track.strips[0]
            rig.animation_data.action = strip.action
            rig.animation_data.action_slot = strip.action_slot

def sample(scene, frame):
    scene.frame_set(int(frame), subframe=frame % 1)

def triangles(obj, deps):
    evaluated = obj.evaluated_get(deps)
    mesh = evaluated.to_mesh()
    mesh.calc_loop_triangles()
    points = [evaluated.matrix_world @ v.co for v in mesh.vertices]
    faces = [tuple(t.vertices) for t in mesh.loop_triangles]
    evaluated.to_mesh_clear()
    return points, faces

def stage(scene):
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 8
    scene.cycles.use_denoising = True
    scene.render.resolution_x, scene.render.resolution_y = 440, 520
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.world = bpy.data.worlds.new('StowWorld')
    scene.world.use_nodes = True
    scene.world.node_tree.nodes['Background'].inputs['Color'].default_value = (.10, .12, .16, 1)
    scene.world.node_tree.nodes['Background'].inputs['Strength'].default_value = .55
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast'
    scene.view_settings.exposure = .7
    target = Vector((0, .05, 1.23))
    for name, location, power, color in [('Key', (-4, 3, 5), 900, (1, .78, .60)),
        ('Fill', (4, -2, 3), 650, (.55, .68, 1)), ('Rim', (0, -4, 4), 1000, (.75, .40, .28))]:
        data = bpy.data.lights.new(name, 'AREA')
        obj = bpy.data.objects.new(name, data)
        scene.collection.objects.link(obj)
        obj.location = location
        data.energy, data.color, data.size = power, color, 4
        obj.rotation_euler = (target - obj.location).to_track_quat('-Z', 'Y').to_euler()
    mat = bpy.data.materials.new('Slate')
    mat.diffuse_color = (.035, .041, .052, 1)
    mat.use_nodes = True
    mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = mat.diffuse_color
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, -.012))
    bpy.context.object.data.materials.append(mat)
    data = bpy.data.cameras.new('StowCamera')
    camera = bpy.data.objects.new('StowCamera', data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    data.type = 'ORTHO'
    data.ortho_scale = 3.2
    return camera, target

def view(camera, target, side):
    camera.location = (-5, 4.2, 2.8) if side == 'r' else (5, 4.2, 2.8)
    camera.rotation_euler = (target - camera.location).to_track_quat('-Z', 'Y').to_euler()

for clip, variant in zip(catalog['clips'], catalog['variants']):
    kind = clip['weapon_kind']
    if wanted and kind not in wanted.split(','):
        continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = catalog['fps']
    bpy.ops.import_scene.gltf(filepath=str(P / clip['file']))
    rig = next(o for o in scene.objects if o.type == 'ARMATURE')
    rest = {b.name: b.matrix_local.copy() for b in rig.data.bones}
    meshes = [o for o in scene.objects if o.type == 'MESH']
    weapons = [o for o in meshes if o.name in variant['weapon_parts'] or
               any(o.data.name.startswith(name) for name in variant['weapon_parts'])]
    assert len(weapons) == len(variant['weapon_parts'])
    body = [o for o in meshes if o.name.startswith(('HERO_HEAD_', 'HERO_HEADGEAR_', 'HERO_TORSO_', 'HERO_CAPE_'))]
    arm_meshes = [o for o in meshes if o.name.startswith(('HERO_FOREARM_', 'HERO_HAND_'))]
    boots = [o for o in meshes if o.name.startswith('HERO_FOOT_')]
    deps = bpy.context.evaluated_depsgraph_get()
    primary = clip['primary_hand']
    bone = variant['weapon_bone']
    origin = rest[bone].translation
    # Imported bone matrices use Blender coordinates; bind adjustment is also Blender Z-up.
    adjustment = Matrix(variant['mesh_bind_adjustment_blender'])
    activate(rig, clip['name'])
    count = clip['end_frame'] - 1
    maximum_grip = 0
    maximum_joint = 0
    minimum_foot = 100
    minimum_weapon = 100
    intersections = {}
    arm_intersections = {}
    for i in range(241):
        u = i / 240
        sample(scene, count * u)
        if u <= clip['primary_release_start_seconds'] / clip['duration_seconds']:
            value = min(1, max(0, (u - .10) / .30))
            amount = clip['sliding_grip_offset_m'] * value * value * (3 - 2 * value)
            contact = rig.pose.bones[bone].matrix @ rest[bone].inverted() @ adjustment @ (origin + Vector((0, 0, amount)))
            hand = rig.pose.bones['hand_' + primary].matrix @ rest['hand_' + primary].inverted() @ Vector(clip['primary_hand_grip_rest_blender'])
            maximum_grip = max(maximum_grip, (contact - hand).length)
        for side in ('l', 'r'):
            for parent, child in [('upper_arm_', 'forearm_'), ('forearm_', 'hand_'), ('thigh_', 'shin_'), ('shin_', 'foot_')]:
                maximum_joint = max(maximum_joint, (rig.pose.bones[parent + side].tail - rig.pose.bones[child + side].head).length)
        for obj in boots:
            minimum_foot = min(minimum_foot, min(v.z for v in triangles(obj, deps)[0]))
        for obj in weapons:
            minimum_weapon = min(minimum_weapon, min(v.z for v in triangles(obj, deps)[0]))
        if i % 4 == 0:
            weapon_trees = [BVHTree.FromPolygons(*triangles(o, deps), all_triangles=True) for o in weapons]
            arm_trees = [(o.name, BVHTree.FromPolygons(*triangles(o, deps), all_triangles=True)) for o in arm_meshes] if .22 <= u <= .98 else []
            for obj in body:
                tree = BVHTree.FromPolygons(*triangles(obj, deps), all_triangles=True)
                overlap = sum(len(tree.overlap(other)) for other in weapon_trees)
                if overlap:
                    intersections.setdefault(obj.name, []).append(dict(phase=round(u, 5), triangle_pairs=overlap))
                if not obj.name.startswith('HERO_CAPE_'):
                    hits = {name: len(tree.overlap(other)) for name, other in arm_trees}
                    arm_overlap = sum(hits.values())
                    if arm_overlap:
                        arm_intersections.setdefault(obj.name, []).append(dict(phase=round(u, 5), triangle_pairs=arm_overlap,
                            arm_meshes={name: count for name, count in hits.items() if count}))
    sample(scene, count)
    ending = {b.name: b.matrix.copy() for b in rig.pose.bones}
    sample(scene, count - 1)
    before = {b.name: b.matrix.copy() for b in rig.pose.bones}
    activate(rig, catalog['next_run']['name'])
    sample(scene, 0)
    endpoint = max(max(abs(ending[b.name][row][column] - b.matrix[row][column]) for row in range(4) for column in range(4)) for b in rig.pose.bones)
    sample(scene, 79)
    velocity = max(max(abs(before[b.name][row][column] - b.matrix[row][column]) for row in range(4) for column in range(4)) for b in rig.pose.bones)
    activate(rig, clip['name'])
    sample(scene, 0)
    first_feet = {side: rig.pose.bones['foot_' + side].head.copy() for side in ('l', 'r')}
    early_motion = {}
    for time in (.05, .10, .20):
        sample(scene, time * catalog['fps'])
        early_motion[str(time)] = max((rig.pose.bones['foot_' + side].head - first_feet[side]).length for side in ('l', 'r'))
    lower_bones = ['hips'] + [prefix + side for prefix in ('thigh_', 'shin_', 'foot_', 'toe_') for side in ('l', 'r')]
    gait_error = 0
    for time in (.35, .55):
        activate(rig, clip['name'])
        sample(scene, time * catalog['fps'])
        moving = {name: rig.pose.bones[name].matrix.copy() for name in lower_bones}
        activate(rig, catalog['next_run']['name'])
        sample(scene, ((time - clip['duration_seconds']) * catalog['fps']) % 80)
        gait_error = max(gait_error, max(max(abs(moving[name][r][c] - rig.pose.bones[name].matrix[r][c]) for r in range(4) for c in range(4)) for name in lower_bones))
    activate(rig, clip['name'])
    sample(scene, count * clip['overhead_phase'])
    hood = next(o for o in meshes if o.name.startswith('HERO_HEADGEAR_'))
    glove = next(o for o in meshes if o.name.startswith('HERO_HAND_' + primary.upper()))
    hood_top = max(p.z for p in triangles(hood, deps)[0])
    glove_top = max(p.z for p in triangles(glove, deps)[0])
    elbow_rise = rig.pose.bones['forearm_' + primary].head.z - rig.pose.bones['upper_arm_' + primary].head.z
    socket_points = []
    for phase in (clip['insertion_start_phase'], clip['insertion_end_phase']):
        sample(scene, count * phase)
        contact = rig.pose.bones[bone].matrix @ rest[bone].inverted() @ adjustment @ (origin + Vector((0, 0, clip['sliding_grip_offset_m'])))
        chest = rig.pose.bones['chest'].matrix @ rig.data.bones['chest'].matrix_local.inverted()
        socket_points.append(chest.inverted() @ contact)
    press = socket_points[0] - socket_points[1]
    axis = Vector(clip['insertion_axis_blender_rest'])
    insertion_distance = press.dot(axis)
    insertion_sideways = (press - insertion_distance * axis).length
    report = dict(samples=241, maximum_primary_grip_gap_m=maximum_grip,
        maximum_limb_joint_gap_m=maximum_joint, minimum_boot_height_m=minimum_foot,
        minimum_weapon_height_m=minimum_weapon, next_run_endpoint_matrix_error=endpoint,
        next_run_previous_frame_matrix_error=velocity,
        weapon_body_surface_intersections_at_61_phases=intersections,
        forearm_hand_head_torso_surface_intersections=arm_intersections,
        overhead_glove_above_hood_m=glove_top - hood_top, overhead_elbow_rise_m=elbow_rise,
        downward_insertion_travel_m=insertion_distance, insertion_sideways_error_m=insertion_sideways,
        authored_insertion_stroke_m=clip['insertion_stroke_m'],
        startup_foot_displacement_m=early_motion, early_running_lower_body_matrix_error=gait_error)
    reports[kind] = report
    print('REVIEW', kind, json.dumps(report), flush=True)
    if render:
        camera, target = stage(scene)
        if kind in ('staff', 'spear'):
            target.z = 1.45
            camera.data.ortho_scale = 3.9
        view(camera, target, primary)
        activate(rig, clip['name'])
        poses = [('withdraw', .88)] if withdraw_only else [('held', 0), ('start', .10 / clip['duration_seconds']), ('raise', clip['overhead_phase']), ('behind', .56), ('insert', clip['insertion_start_phase']), ('mounted', clip['insertion_end_phase']), ('withdraw', .88), ('run', 1)]
        for label, phase in poses:
            sample(scene, count * phase)
            scene.render.filepath = str(P / 'previews' / (kind + '_' + label + '.png'))
            bpy.ops.render.render(write_still=True)
        if frames and kind in ('longsword', 'warhammer', 'bow', 'spear'):
            folder = P / 'previews/_frames' / kind
            folder.mkdir(parents=True, exist_ok=True)
            scene.render.resolution_x, scene.render.resolution_y = 340, 400
            scene.cycles.samples = 5
            total = clip['duration_seconds'] + catalog['next_run']['duration_seconds']
            for i in range(49):
                time = total * i / 48
                if time <= clip['duration_seconds']:
                    activate(rig, clip['name'])
                    sample(scene, time * catalog['fps'])
                else:
                    activate(rig, catalog['next_run']['name'])
                    sample(scene, (time - clip['duration_seconds']) * catalog['fps'])
                scene.render.filepath = str(folder / f'{i:03d}.png')
                bpy.ops.render.render(write_still=True)
                if kind == 'longsword' and 'dual' in sys.argv:
                    front = P / 'previews/_frames_front' / kind
                    front.mkdir(parents=True, exist_ok=True)
                    original_camera = camera.matrix_world.copy()
                    camera.location = (-5, -4.2, 2.8)
                    camera.rotation_euler = (target - camera.location).to_track_quat('-Z', 'Y').to_euler()
                    scene.render.filepath = str(front / f'{i:03d}.png')
                    bpy.ops.render.render(write_still=True)
                    camera.matrix_world = original_camera

passed = all(r['maximum_primary_grip_gap_m'] < .003 and r['maximum_limb_joint_gap_m'] < .001 and
    r['minimum_boot_height_m'] > -.003 and r['minimum_weapon_height_m'] > .015 and
    r['next_run_endpoint_matrix_error'] < .00002 and r['next_run_previous_frame_matrix_error'] < .00002 and
    r['overhead_glove_above_hood_m'] > .015 and r['overhead_elbow_rise_m'] > .12 and
    r['downward_insertion_travel_m'] > .9 * r['authored_insertion_stroke_m'] and r['insertion_sideways_error_m'] < .004 and
    r['startup_foot_displacement_m']['0.1'] > .02 and r['startup_foot_displacement_m']['0.2'] > .06 and
    r['early_running_lower_body_matrix_error'] < .00015 and
    not r['weapon_body_surface_intersections_at_61_phases'] and
    not r['forearm_hand_head_torso_surface_intersections'] for r in reports.values())
output = dict(date=catalog['date'], all_checks_passed=passed, variants=reports,
    scope='241 poses per GLB, grip before release, joints, ground, next-run phase and velocity; weapon/body surface intersections at 61 phases.')
name = 'playback_validation.json' if not wanted else 'playback_validation_' + wanted + '.json'
(P / name).write_text(json.dumps(output, ensure_ascii=False, indent=2), encoding='utf-8')
print('PLAYBACK_PASSED', passed, flush=True)
