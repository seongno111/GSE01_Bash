"""Check exact mesh/bind reuse, held weapon alignment and the unchanged following run."""
import hashlib
import json
import sys
from pathlib import Path
import numpy as np

P = Path(__file__).resolve().parents[1]
BASE = P.parent
sys.path.insert(0, str(BASE.parent / 'doc/tools'))
from inspect_modeling_assets import accessor, load_glb, node_matrix

catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
reference, reference_bin, _ = load_glb(BASE / 'Hero_v1/hero_rigged.glb')
bone_names = [reference['nodes'][i]['name'] for i in reference['skins'][0]['joints']]
reference_bind = accessor(reference, reference_bin, reference['skins'][0]['inverseBindMatrices'])
checks = {}
files = {}
assert all(row['maximum_authored_reach_excess_m'] < .001 for row in catalog['authoring_metrics'].values())

def channels(doc, binary, name):
    action = next(a for a in doc['animations'] if a['name'] == name)
    result = {}
    for channel in action['channels']:
        target = channel['target']
        sampler = action['samplers'][channel['sampler']]
        result[(doc['nodes'][target['node']]['name'], target['path'])] = (
            accessor(doc, binary, sampler['input']), accessor(doc, binary, sampler['output']),
            sampler.get('interpolation', 'LINEAR'))
    return result

def first_pose(doc, binary, action_name):
    nodes = [dict(node) for node in doc['nodes']]
    index_by_name = {node['name']: i for i, node in enumerate(nodes)}
    for (name, path), (_, values, _) in channels(doc, binary, action_name).items():
        nodes[index_by_name[name]][path] = values[0].tolist()
    parents = {child: i for i, node in enumerate(nodes) for child in node.get('children', [])}
    worlds = {}
    def world(i):
        if i not in worlds:
            matrix = node_matrix(nodes[i])
            worlds[i] = world(parents[i]) @ matrix if i in parents else matrix
        return worlds[i]
    return {name: world(index_by_name[name]) for name in bone_names}

for clip, variant in zip(catalog['clips'], catalog['variants']):
    kind = clip['weapon_kind']
    doc, binary, _ = load_glb(P / clip['file'])
    old, old_bin, _ = load_glb(BASE / 'HeroBackCarryRun_v1' / variant['file'])
    assert {a['name'] for a in doc['animations']} == {clip['name'], catalog['next_run']['name']}
    skin = doc['skins'][0]
    assert [doc['nodes'][i]['name'] for i in skin['joints']] == bone_names
    assert np.max(abs(accessor(doc, binary, skin['inverseBindMatrices']) - reference_bind)) < 1e-6
    meshes = {node['name']: doc['meshes'][node['mesh']] for node in doc['nodes'] if 'mesh' in node}
    old_meshes = {node['name']: old['meshes'][node['mesh']] for node in old['nodes'] if 'mesh' in node}
    assert meshes.keys() == old_meshes.keys()
    triangles = 0
    for name, mesh in meshes.items():
        assert len(mesh['primitives']) == len(old_meshes[name]['primitives'])
        for primitive, before in zip(mesh['primitives'], old_meshes[name]['primitives']):
            for attribute in ('POSITION', 'NORMAL', 'JOINTS_0', 'WEIGHTS_0'):
                values = accessor(doc, binary, primitive['attributes'][attribute])
                assert np.array_equal(values, accessor(old, old_bin, before['attributes'][attribute])), (kind, name, attribute)
            weights = accessor(doc, binary, primitive['attributes']['WEIGHTS_0'])
            assert np.max(abs(weights.sum(axis=1) - 1)) < .0001
            triangles += doc['accessors'][primitive['indices']]['count'] // 3
    new_run = channels(doc, binary, catalog['next_run']['name'])
    old_run = channels(old, old_bin, catalog['next_run']['name'])
    stow = channels(doc, binary, clip['name'])
    assert new_run.keys() == old_run.keys() == stow.keys()
    for key in new_run:
        for new_value, old_value in zip(new_run[key][:2], old_run[key][:2]):
            assert np.array_equal(new_value, old_value), (kind, key, 'run was changed')
        times, values, interpolation = stow[key]
        assert len(times) == clip['end_frame'] and interpolation == 'LINEAR'
        assert abs(times[0].item()) < 1e-6 and abs(times[-1].item() - clip['duration_seconds']) < 1e-6
        assert (np.diff(times[:, 0]) > 0).all()
        first = new_run[key][1][0]
        assert min(np.max(abs(values[-1] - first)), np.max(abs(values[-1] + first)) if key[1] == 'rotation' else 100) < 1e-5
    # At stow start, corrected-bind weapon vertices must still occupy their normal held position.
    source, source_bin, _ = load_glb(BASE / 'HeroBackCarryRun_v1' / variant['source_file'])
    source_pose = first_pose(source, source_bin, clip['start_pose'])
    pose = first_pose(doc, binary, clip['name'])
    bone = variant['weapon_bone']
    index = bone_names.index(bone)
    bind = reference_bind[index].reshape(4, 4).T
    correction = np.array(variant['mesh_bind_adjustment_gltf'])
    initial_error = float(np.max(abs(pose[bone] @ bind @ correction - source_pose[bone] @ bind)))
    assert initial_error < .00002, (kind, 'initial held weapon', initial_error)
    excluded = {bone, 'lamp_pivot', 'lamp_body'}
    body_error = max(float(np.max(abs(pose[name] - source_pose[name]))) for name in bone_names if name not in excluded)
    assert body_error < .0001, (kind, 'initial body pose', body_error,
        sorted(((name, float(np.max(abs(pose[name] - source_pose[name])))) for name in bone_names if name not in excluded),
               key=lambda row: row[1], reverse=True)[:5])
    assert all(0 <= event['time_seconds'] < clip['duration_seconds'] for event in clip['events'])
    assert {event['name']: event['time_seconds'] for event in clip['events']}['movement_start'] == 0
    assert clip['locomotion_full_speed_seconds'] <= .30
    files[clip['file']] = dict(meshes=len(meshes), triangles=triangles, bones=33,
        stow=clip['name'], unchanged_run=catalog['next_run']['name'],
        initial_held_weapon_skin_matrix_error=initial_error, initial_body_matrix_error=body_error)

doc, binary, _ = load_glb(P / catalog['library_file'])
assert {a['name'] for a in doc['animations']} == {c['name'] for c in catalog['clips']} | {catalog['next_run']['name']}
for clip in catalog['clips']:
    equipped, equipped_bin, _ = load_glb(P / clip['file'])
    current = channels(doc, binary, clip['name'])
    before = channels(equipped, equipped_bin, clip['name'])
    for key in before:
        assert all(np.array_equal(a, b) for a, b in zip(current[key][:2], before[key][:2])), (
            clip['weapon_kind'], key, [float(np.max(abs(a - b))) for a, b in zip(current[key][:2], before[key][:2])])
for source_file in catalog['sources']:
    assert hashlib.sha256((BASE / source_file['path']).read_bytes()).hexdigest() == source_file['sha256']
checks.update(eight_transfers_and_one_unchanged_shared_run=True, all_mesh_geometry_shared_with_back_run=True,
    all_33_bone_binds_and_weights_valid=True, held_weapon_alignment_matches_start_pose=True,
    all_complete_end_poses_match_run_start=True, library_and_equipped_transfers_identical=True,
    source_files_unchanged=True)
report = dict(date=catalog['date'], all_checks_passed=True, checks=checks, files=files)
(P / 'validation.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps(report, ensure_ascii=False, indent=2))
