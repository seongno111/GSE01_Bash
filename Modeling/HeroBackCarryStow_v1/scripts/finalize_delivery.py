"""Verify reviewed transfer assets and write a delivery checksum manifest."""
import hashlib
import json
from pathlib import Path
from PIL import Image

P = Path(__file__).resolve().parents[1]
for name in ('validation.json', 'playback_validation.json', 'arm_quality_validation.json', 'native_validation.json'):
    assert json.loads((P / name).read_text('utf-8'))['all_checks_passed'], name
catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
assert len(catalog['clips']) == 8
for kind in ('longsword', 'warhammer', 'bow', 'spear'):
    assert Image.open(P / 'previews' / (kind + '_stow_to_run.gif')).n_frames == 49
for clip in catalog['clips']:
    assert (P / 'previews' / (clip['weapon_kind'] + '_sequence.jpg')).is_file()
for source in catalog['sources']:
    assert hashlib.sha256((P.parent / source['path']).read_bytes()).hexdigest() == source['sha256']
files = sorted(path for path in P.rglob('*') if path.is_file()
    and path.suffix in ('.blend', '.glb', '.json', '.md', '.py', '.png', '.jpg', '.gif')
    and path.name != 'delivery_files.json' and not path.name.startswith('playback_validation_')
    and not any(part in ('_frames', '_frames_front', '__pycache__', 'revisions') for part in path.parts))
manifest = dict(date=catalog['date'], files=[dict(path=path.relative_to(P).as_posix(), bytes=path.stat().st_size,
    sha256=hashlib.sha256(path.read_bytes()).hexdigest()) for path in files])
(P / 'delivery_files.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding='utf-8')
assert all(hashlib.sha256((P / row['path']).read_bytes()).hexdigest() == row['sha256'] for row in manifest['files'])
print('Verified', len(files), 'delivery files: eight transfers and one shared run')
