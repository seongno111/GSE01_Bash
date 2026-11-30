"""Assemble the clip library from the exact reviewed equipped GLB channels."""
import copy
import json
import struct
from pathlib import Path

def read(path):
    raw = path.read_bytes()
    size = struct.unpack_from('<I', raw, 12)[0]
    return json.loads(raw[20:20 + size]), raw[28 + size:]

def sync(package, clips, run_name, filename='hero_stow_to_run_animation_library.glb'):
    path = package / filename
    doc, original = read(path)
    old = copy.deepcopy(doc)
    assert not doc.get('meshes')
    doc['accessors'], doc['bufferViews'], doc['animations'] = [], [], []
    binary = bytearray()
    names = {node['name']: i for i, node in enumerate(doc['nodes']) if 'name' in node}

    def copier(source, data):
        views, accessors = {}, {}
        def transfer(index):
            if index in accessors:
                return accessors[index]
            value = copy.deepcopy(source['accessors'][index])
            assert 'sparse' not in value
            view_id = value['bufferView']
            if view_id not in views:
                view = copy.deepcopy(source['bufferViews'][view_id])
                start = view.get('byteOffset', 0)
                binary.extend(b'\0' * (-len(binary) % 4))
                view['buffer'], view['byteOffset'] = 0, len(binary)
                binary.extend(data[start:start + view['byteLength']])
                views[view_id] = len(doc['bufferViews'])
                doc['bufferViews'].append(view)
            value['bufferView'] = views[view_id]
            accessors[index] = len(doc['accessors'])
            doc['accessors'].append(value)
            return accessors[index]
        return transfer

    bind = copier(old, original)
    for skin in doc.get('skins', []):
        skin['inverseBindMatrices'] = bind(skin['inverseBindMatrices'])
    added = set()
    for clip in clips:
        source, data = read(package / clip['file'])
        transfer = copier(source, data)
        for original_action in source['animations']:
            if original_action['name'] not in (clip['name'], run_name) or original_action['name'] in added:
                continue
            action = copy.deepcopy(original_action)
            for sampler in action['samplers']:
                sampler['input'] = transfer(sampler['input'])
                sampler['output'] = transfer(sampler['output'])
            for channel in action['channels']:
                name = source['nodes'][channel['target']['node']]['name']
                channel['target']['node'] = names[name]
            doc['animations'].append(action)
            added.add(action['name'])
    assert len(added) == len(clips) + 1
    binary.extend(b'\0' * (-len(binary) % 4))
    doc['buffers'] = [dict(byteLength=len(binary))]
    doc.setdefault('extras', {})['animation_source'] = 'Exact channels copied from the reviewed equipped GLBs; no resampling.'
    header = json.dumps(doc, ensure_ascii=False, separators=(',', ':')).encode()
    header += b' ' * (-len(header) % 4)
    path.write_bytes(struct.pack('<4sIII4s', b'glTF', 2, 28 + len(header) + len(binary), len(header), b'JSON') +
        header + struct.pack('<I4s', len(binary), b'BIN\0') + binary)
    print('Synchronized', len(added), 'library clips without resampling', flush=True)

if __name__ == '__main__':
    package = Path(__file__).resolve().parents[1]
    catalog = json.loads((package / 'animation_catalog.json').read_text('utf-8'))
    sync(package, catalog['clips'], catalog['next_run']['name'], catalog['library_file'])
