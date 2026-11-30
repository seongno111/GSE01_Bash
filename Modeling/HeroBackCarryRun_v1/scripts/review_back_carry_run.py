"""Reimport exported equipped runs, inspect attachment/contact and render review views."""
import bpy
import json
import math
import sys
from pathlib import Path
from mathutils import Vector
from mathutils.bvhtree import BVHTree

P = Path(__file__).resolve().parents[1]
catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
render = 'render' in sys.argv
frames = 'frames' in sys.argv
wanted = next((a.split('=', 1)[1] for a in sys.argv if a.startswith('kind=')), None)
results = {}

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
    scene.cycles.samples = 10
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 520
    scene.render.resolution_y = 620
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.world = bpy.data.worlds.new('RunPreviewWorld')
    scene.world.use_nodes = True
    scene.world.node_tree.nodes['Background'].inputs['Color'].default_value = (.10, .12, .16, 1)
    scene.world.node_tree.nodes['Background'].inputs['Strength'].default_value = .55
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast'
    scene.view_settings.exposure = .7
    target = Vector((0, .10, 1.15))
    for name, location, power, color in [('Key', (-3, 4, 5), 900, (1, .78, .60)),
            ('Fill', (4, 0, 3), 650, (.55, .68, 1)), ('Rim', (0, -4, 4), 1000, (.75, .40, .28))]:
        light = bpy.data.lights.new(name, 'AREA')
        obj = bpy.data.objects.new(name, light)
        scene.collection.objects.link(obj)
        obj.location = location
        light.energy, light.color, light.size = power, color, 4
        obj.rotation_euler = (target - obj.location).to_track_quat('-Z', 'Y').to_euler()
    mat = bpy.data.materials.new('SlateFloor')
    mat.diffuse_color = (.035, .041, .052, 1)
    mat.use_nodes = True
    mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = mat.diffuse_color
    bpy.ops.mesh.primitive_plane_add(size=200, location=(0, 0, -.012))
    bpy.context.object.data.materials.append(mat)
    data = bpy.data.cameras.new('BackCarryCamera')
    camera = bpy.data.objects.new('BackCarryCamera', data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    data.type = 'ORTHO'
    data.ortho_scale = 2.85
    return camera, target

def camera_view(camera, target, location):
    camera.location = location
    camera.rotation_euler = (target - camera.location).to_track_quat('-Z', 'Y').to_euler()

for variant in catalog['variants']:
    kind = variant['weapon_kind']
    if wanted and kind not in wanted.split(','):
        continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = catalog['clip']['fps']
    bpy.ops.import_scene.gltf(filepath=str(P / variant['file']))
    rig = next(o for o in scene.objects if o.type == 'ARMATURE')
    for track in rig.animation_data.nla_tracks:
        track.mute = True
        if track.name == catalog['clip']['name']:
            strip = track.strips[0]
            rig.animation_data.action = strip.action
            rig.animation_data.action_slot = strip.action_slot
    meshes = [o for o in scene.objects if o.type == 'MESH']
    weapons = [o for o in meshes if o.name in variant['weapon_parts'] or
               any(o.data.name.startswith(name) for name in variant['weapon_parts'])]
    assert len(weapons) == len(variant['weapon_parts']), (kind, [o.name for o in weapons])
    body = [o for o in meshes if o.name in catalog['body_parts']]
    cloak = next(o for o in body if o.name.startswith('HERO_CAPE_'))
    collision_body = [o for o in body if o.name.startswith(('HERO_CAPE_', 'HERO_HEAD_', 'HERO_HEADGEAR_', 'HERO_TORSO_'))]
    deps = bpy.context.evaluated_depsgraph_get()
    reference = None
    drift = 0
    angle_drift = 0
    joint_gap = 0
    weapon_floor = 100
    feet_floor = 100
    overlaps = {}
    for i in range(161):
        frame = i / 2
        scene.frame_set(int(frame), subframe=frame % 1)
        relative = rig.pose.bones['chest'].matrix.inverted() @ rig.pose.bones[variant['weapon_bone']].matrix
        if reference is None:
            reference = relative.copy()
        drift = max(drift, (relative.translation - reference.translation).length)
        angle_drift = max(angle_drift, relative.to_quaternion().rotation_difference(reference.to_quaternion()).angle)
        for side in ('l', 'r'):
            for parent, child in [('upper_arm_', 'forearm_'), ('forearm_', 'hand_'), ('thigh_', 'shin_'), ('shin_', 'foot_')]:
                joint_gap = max(joint_gap, (rig.pose.bones[parent + side].tail - rig.pose.bones[child + side].head).length)
        for obj in weapons:
            points, _ = triangles(obj, deps)
            weapon_floor = min(weapon_floor, min(v.z for v in points))
        for obj in body:
            if obj.name.startswith('HERO_FOOT_'):
                points, _ = triangles(obj, deps)
                feet_floor = min(feet_floor, min(v.z for v in points))
        if i % 10 == 0:
            weapon_trees = [BVHTree.FromPolygons(*triangles(o, deps), all_triangles=True) for o in weapons]
            for obj in collision_body:
                tree = BVHTree.FromPolygons(*triangles(obj, deps), all_triangles=True)
                count = sum(len(tree.overlap(other)) for other in weapon_trees)
                if count:
                    overlaps[obj.name] = overlaps.get(obj.name, 0) + count
    results[kind] = dict(samples=161, maximum_chest_relative_mount_drift_m=drift,
        maximum_mount_rotation_drift_radians=angle_drift, maximum_limb_joint_gap_m=joint_gap,
        minimum_weapon_height_m=weapon_floor, minimum_boot_height_m=feet_floor,
        weapon_surface_intersections_at_17_phases=overlaps)
    print('REVIEW', kind, json.dumps(results[kind]), flush=True)
    if render:
        camera, target = stage(scene)
        scene.frame_set(10)
        for name, position in [('back', (3.8, 6, 2.8)), ('front', (-4, -6, 2.8))]:
            camera_view(camera, target, position)
            scene.render.filepath = str(P / 'previews' / (kind + '_' + name + '.png'))
            bpy.ops.render.render(write_still=True)
        if frames and kind in ('longsword', 'warhammer', 'bow'):
            folder = P / 'previews/_frames' / kind
            folder.mkdir(parents=True, exist_ok=True)
            scene.render.resolution_x, scene.render.resolution_y = 360, 420
            scene.cycles.samples = 5
            camera_view(camera, target, (4.8, 6, 2.8))
            for i in range(24):
                frame = 80 * i / 24
                scene.frame_set(int(frame), subframe=frame % 1)
                scene.render.filepath = str(folder / f'{i:03d}.png')
                bpy.ops.render.render(write_still=True)

passed = all(v['maximum_chest_relative_mount_drift_m'] < .0015 and
    v['maximum_mount_rotation_drift_radians'] < .004 and v['maximum_limb_joint_gap_m'] < .001 and
    v['minimum_weapon_height_m'] > .015 and v['minimum_boot_height_m'] > -.003 and
    not v['weapon_surface_intersections_at_17_phases'] for v in results.values())
report = dict(date='2026-11-26', all_checks_passed=passed, variants=results,
    scope='Reimported GLBs; 161 poses per variant; surface intersections sampled at 17 phases. Arbitrary game blends and terrain need integration review.')
(P / ('playback_validation_' + wanted + '.json' if wanted else 'playback_validation.json')).write_text(
    json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print('PLAYBACK_PASSED', passed, flush=True)
