"""Record equipment transforms and checksums for the reviewed back carry run."""
import hashlib
import json
from pathlib import Path
import numpy as np
from PIL import Image

P = Path(__file__).resolve().parents[1]
catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
conversion = np.array(((1, 0, 0, 0), (0, 0, 1, 0), (0, -1, 0, 0), (0, 0, 0, 1)))
for variant in catalog['variants']:
    variant['mesh_bind_adjustment_gltf'] = (conversion @ np.array(variant['mesh_bind_adjustment_blender']) @ conversion.T).tolist()
catalog['matrix_convention'] = 'Row-major storage; column-vector multiplication; apply mesh bind adjustment before skinning.'
(P / 'animation_catalog.json').write_text(json.dumps(catalog, ensure_ascii=False, indent=2), encoding='utf-8')
for name in ('validation.json', 'playback_validation.json'):
    assert json.loads((P / name).read_text('utf-8'))['all_checks_passed'], name
for kind in ('longsword', 'warhammer', 'bow'):
    image = Image.open(P / 'previews' / (kind + '_back_run.gif'))
    assert image.n_frames == 24
    duration = 0
    for i in range(image.n_frames):
        image.seek(i)
        duration += image.info['duration']
    assert abs(duration / 1000 - catalog['clip']['duration_seconds']) < .01
files = sorted(path for path in P.rglob('*') if path.is_file()
    and path.suffix in ('.blend', '.glb', '.json', '.md', '.py', '.jpg', '.png', '.gif')
    and path.name != 'delivery_files.json' and not path.name.startswith('playback_validation_')
    and not any(part in ('_frames', '__pycache__') for part in path.parts))
manifest = dict(date='2026-11-26', files=[dict(path=path.relative_to(P).as_posix(), bytes=path.stat().st_size,
    sha256=hashlib.sha256(path.read_bytes()).hexdigest()) for path in files])
(P / 'delivery_files.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
assert all(hashlib.sha256((P / row['path']).read_bytes()).hexdigest() == row['sha256'] for row in manifest['files'])
print('Verified', len(files), 'delivery files; one shared run, eight weapon configurations')
