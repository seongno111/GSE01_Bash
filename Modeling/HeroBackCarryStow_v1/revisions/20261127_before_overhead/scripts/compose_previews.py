"""Compose exported stow poses and the continuous stow-to-run preview."""
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

P = Path(__file__).resolve().parents[1]
V = P / 'previews'
catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
font = lambda size: ImageFont.truetype('C:/Windows/Fonts/malgun.ttf', size)
labels = [('held', '파지'), ('raise', '들어 올리기'), ('behind', '어깨 뒤로'), ('mounted', '등에 고정'), ('withdraw', '팔 회수'), ('run', '달리기')]
overview = Image.new('RGB', (1200, 800), (23, 25, 32))
draw = ImageDraw.Draw(overview)
for i, (clip, variant) in enumerate(zip(catalog['clips'], catalog['variants'])):
    kind = clip['weapon_kind']
    x, y = (i % 4) * 300, (i // 4) * 400
    overview.paste(Image.open(V / (kind + '_behind.png')).convert('RGB').resize((300, 355), Image.Resampling.LANCZOS), (x, y + 45))
    draw.text((x + 12, y + 9), variant['name_ko'] + ' · 등에 메기', font=font(20), fill=(236, 226, 214))
    sheet = Image.new('RGB', (1320, 303), (23, 25, 32))
    sheet_draw = ImageDraw.Draw(sheet)
    for j, (phase, label) in enumerate(labels):
        sheet.paste(Image.open(V / (kind + '_' + phase + '.png')).convert('RGB').resize((220, 260), Image.Resampling.LANCZOS), (j * 220, 43))
        sheet_draw.text((j * 220 + 12, 10), label, font=font(19), fill=(236, 226, 214))
    sheet.save(V / (kind + '_sequence.jpg'), quality=93)
overview.save(V / 'stow_overview.jpg', quality=94)
for kind in ('longsword', 'warhammer', 'bow', 'spear'):
    clip = next(c for c in catalog['clips'] if c['weapon_kind'] == kind)
    total = clip['duration_seconds'] + catalog['next_run']['duration_seconds']
    paths = sorted((V / '_frames' / kind).glob('*.png'))
    assert len(paths) == 37
    images = []
    for i, path in enumerate(paths):
        frame = Image.new('RGB', (340, 434), (23, 25, 32))
        frame.paste(Image.open(path).convert('RGB'), (0, 34))
        label = '무기를 등에 메기' if total * i / 36 <= clip['duration_seconds'] else 'HERO_RunBackCarry'
        ImageDraw.Draw(frame).text((12, 7), label, font=font(18), fill=(236, 226, 214))
        images.append(frame)
    ticks = round(total * 100)
    durations = [(round((i + 1) * ticks / 36) - round(i * ticks / 36)) * 10 for i in range(36)] + [300]
    durations[0] += 200
    images[0].save(V / (kind + '_stow_to_run.gif'), save_all=True, append_images=images[1:],
        duration=durations, loop=0, optimize=False)
    revision = catalog['date'].replace('-', '')
    (V / (kind + '_stow_to_run_' + revision + '.gif')).write_bytes((V / (kind + '_stow_to_run.gif')).read_bytes())
print('Composed eight transfer sequences and four continuous stow-to-run previews')
