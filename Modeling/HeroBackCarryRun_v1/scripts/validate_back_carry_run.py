"""Check the single shared run, source-compatible bind and complete equipment sets."""
import hashlib
import json
import sys
from pathlib import Path
import numpy as np

P = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(P.parents[1] / 'doc/tools'))
from inspect_modeling_assets import load_glb, accessor

catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
source, source_binary, _ = load_glb(P.parent / 'Hero_v1/hero_rigged.glb')
bone_names = [source['nodes'][i]['name'] for i in source['skins'][0]['joints']]
reference_bind = accessor(source, source_binary, source['skins'][0]['inverseBindMatrices'])
clip = catalog['clip']['name']
checks = {}
files = {}
reference_channels = None
all_paths = [P / catalog['clip_only_file']] + [P / v['file'] for v in catalog['variants']]
for path in all_paths:
    doc, binary, _ = load_glb(path)
    assert len(doc.get('animations', [])) == 1 and doc['animations'][0]['name'] == clip
    assert set(bone_names) <= {node['name'] for node in doc['nodes']}
    channels = {}
    for channel in doc['animations'][0]['channels']:
        target = channel['target']
        sampler = doc['animations'][0]['samplers'][channel['sampler']]
        values = accessor(doc, binary, sampler['output'])
        times = accessor(doc, binary, sampler['input'])
        assert np.isfinite(values).all() and np.isfinite(times).all()
        assert abs(times[0].item()) < 1e-6
        assert abs(times[-1].item() - catalog['clip']['duration_seconds']) < 1e-6
        assert len(times) == 81
        assert np.max(abs(values[0] - values[-1])) < 1e-5
        key = (doc['nodes'][target['node']]['name'], target['path'])
        channels[key] = (times, values, sampler.get('interpolation', 'LINEAR'))
    if reference_channels is None:
        reference_channels = channels
    else:
        assert channels.keys() == reference_channels.keys()
        for key, values in channels.items():
            assert all(np.array_equal(a, b) for a, b in zip(values[:2], reference_channels[key][:2]))
            assert values[2] == reference_channels[key][2]
    assert len(channels) == 33 * 3
    for name in catalog['required_translation_channels']:
        assert (name, 'translation') in channels
    triangles = 0
    mesh_names = []
    if 'skins' in doc:
        skin = doc['skins'][0]
        assert [doc['nodes'][i]['name'] for i in skin['joints']] == bone_names
        bind_error = float(np.max(abs(accessor(doc, binary, skin['inverseBindMatrices']) - reference_bind)))
        assert bind_error < .000002
    else:
        bind_error = None
        assert path.name == catalog['clip_only_file']
    for node in doc['nodes']:
        if 'mesh' not in node:
            continue
        mesh_names.append(node['name'])
        for primitive in doc['meshes'][node['mesh']]['primitives']:
            triangles += doc['accessors'][primitive['indices']]['count'] // 3
            weights = accessor(doc, binary, primitive['attributes']['WEIGHTS_0'])
            assert np.max(abs(weights.sum(axis=1) - 1)) < .0002
            assert np.isfinite(accessor(doc, binary, primitive['attributes']['POSITION'])).all()
    variant = next((v for v in catalog['variants'] if P / v['file'] == path), None)
    if variant:
        assert set(mesh_names) == set(catalog['body_parts'] + variant['weapon_parts'])
        assert not any(name.startswith('AMMO_') for name in mesh_names)
    files[path.relative_to(P).as_posix()] = dict(meshes=len(mesh_names), triangles=triangles,
        bone_nodes=33, clips=1, samples_per_channel=81, maximum_inverse_bind_difference=bind_error)

original_run = next(a for a in source['animations'] if a['name'] == 'HERO_Run')
changed = {prefix + side for prefix in ('upper_arm_', 'forearm_', 'hand_', 'weapon_') for side in ('l', 'r')}
changed |= {'lamp_pivot', 'lamp_body'}
for channel in original_run['channels']:
    name = source['nodes'][channel['target']['node']]['name']
    if name in changed:
        continue
    path = channel['target']['path']
    sampler = original_run['samplers'][channel['sampler']]
    before = accessor(source, source_binary, sampler['output'])
    after = reference_channels[(name, path)][1][::2]
    assert before.shape == after.shape
    if path == 'rotation':
        assert np.max(abs(np.abs(np.sum(before * after, axis=1)) - 1)) < .00001, (name, path)
    else:
        assert np.max(abs(before - after)) < .00001, (name, path)
for source_file in catalog['sources']:
    path = P.parent / source_file['path']
    assert hashlib.sha256(path.read_bytes()).hexdigest() == source_file['sha256'], path
checks.update(single_shared_clip_in_all_nine_glbs=True, all_33_bones_and_bind_compatible=True,
    one_complete_120_fps_loop=True, identical_animation_channels_for_eight_equipment_variants=True,
    normalized_weights_and_complete_equipment=True, original_lower_body_torso_and_cape_preserved=True,
    source_files_unchanged=True)
report = dict(date='2026-11-26', all_checks_passed=True, checks=checks, files=files)
(P / 'validation.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps(report, ensure_ascii=False, indent=2))
