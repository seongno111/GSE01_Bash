"""Compose actual GLB renders into a weapon sheet and timing-correct run GIFs."""
import json
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

P = Path(__file__).resolve().parents[1]
V = P / 'previews'
catalog = json.loads((P / 'animation_catalog.json').read_text('utf-8'))
font = ImageFont.truetype('C:/Windows/Fonts/malgun.ttf', 20)
canvas = Image.new('RGB', (1200, 800), (23, 25, 32))
draw = ImageDraw.Draw(canvas)
for i, variant in enumerate(catalog['variants']):
    x, y = (i % 4) * 300, (i // 4) * 400
    image = Image.open(V / (variant['weapon_kind'] + '_back.png')).convert('RGB')
    canvas.paste(image.resize((300, 358), Image.Resampling.LANCZOS), (x, y + 42))
    draw.text((x + 12, y + 9), variant['name_ko'] + ' · 공통 달리기', fill=(236, 226, 214), font=font)
canvas.save(V / 'back_carry_overview.jpg', quality=94)
ticks = round(catalog['clip']['duration_seconds'] * 100)
for kind in ('longsword', 'warhammer', 'bow'):
    files = sorted((V / '_frames' / kind).glob('*.png'))
    assert len(files) == 24
    images = [Image.open(file).convert('RGB') for file in files]
    durations = [(round((i + 1) * ticks / 24) - round(i * ticks / 24)) * 10 for i in range(24)]
    images[0].save(V / (kind + '_back_run.gif'), save_all=True, append_images=images[1:],
        duration=durations, loop=0, optimize=False)
print('Composed eight equipment views and three previews of the one shared run')
