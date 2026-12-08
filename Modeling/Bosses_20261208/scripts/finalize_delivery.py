"""Generate review sheets, handoff mapping and final file checksums."""
import json,re,hashlib
from pathlib import Path
from PIL import Image,ImageDraw,ImageFont
P=Path(__file__).resolve().parents[1];PRE=P/'previews'
cat=json.loads((P/'boss_catalog.json').read_text('utf-8'))
font=Path('C:/Windows/Fonts/malgun.ttf')
def f(size):return ImageFont.truetype(str(font),size)
bg=(20,25,31);fg=(218,213,197);muted=(156,165,170)
out=Image.new('RGB',(1080,1430),bg);d=ImageDraw.Draw(out)
d.text((22,12),'신규 전초기지 보스 4종',font=f(28),fill=fg)
d.text((24,51),'전용 외형 · 리깅 · 파트 인덱스  |  개별 프레이밍, 크기 비율 비교 아님',font=f(16),fill=muted)
for i,e in enumerate(cat['monsters']):
    x=(i%2)*540;y=86+(i//2)*670
    img=Image.open(PRE/(e['modelKey']+'_front.png')).convert('RGB')
    out.paste(img,(x,y+37))
    d.text((x+15,y+4),e['name_ko'],font=f(23),fill=fg)
    d.text((x+15,y+636),e['outpost']+'  /  '+e['ability'],font=f(17),fill=muted)
out.save(PRE/'boss_lineup.jpg',quality=94)

sheet=Image.new('RGB',(1440,1840),bg);d=ImageDraw.Draw(sheet)
labels=['front','side','rear','special']
for row,e in enumerate(cat['monsters']):
    for col,label in enumerate(labels):
        x=col*360;y=row*460
        image=Image.open(PRE/(e['modelKey']+'_'+label+'.png')).convert('RGB');image=image.resize((360,413),Image.Resampling.LANCZOS)
        sheet.paste(image,(x,y+43))
        d.text((x+10,y+5),e['name_ko']+' · '+label,font=f(17),fill=fg)
sheet.save(PRE/'inspection_sheet.jpg',quality=93)
mapping=dict(schema_version=1,authored='2026-12-08',scope='Asset-only handoff. Gameplay changes and build are outside this chat.',
    source_catalog='boss_catalog.json',legacy_runtime_catalog='../Monsters_v1/monster_catalog.json',
    operation='Preserve existing six species. Add these four GLBs/catalog entries to the runtime loading path and replace only the four new boss modelKey values. Preserve MonsterKind numeric values.',
    bosses=[dict(monster_kind=e['monster_kind'],speciesId=e['speciesId'],name_ko=e['name_ko'],current_modelKey=e['current_game_modelKey'],new_modelKey=e['modelKey'],file=e['file'],meshes=e['meshes'],parts=[dict(part_index=p['part_index'],mesh=p['name'],role=p['role']) for p in e['parts']],basic_attack=e['basic_attack'],special=e['special']) for e in cat['monsters']])
(P/'integration_manifest.json').write_text(json.dumps(mapping,ensure_ascii=False,indent=2)+'\n','utf-8')

readme=(P/'README.md').read_text('utf-8')
for e in cat['monsters']:
    k=e['modelKey'];pattern=r'(\| '+k+r' \| \d+ \| \d+ \| \d+ \| )[\d,]+'
    readme=re.sub(pattern,lambda m:m[1]+format(e['triangle_count'],','),readme)
(P/'README.md').write_text(readme,'utf-8')
checks={}
for file in ['validation.json','pose_validation.json']:
    data=json.loads((P/file).read_text('utf-8'));assert all(data['checks'].values()),file
    checks[file]=data['checks']
files={str(p.relative_to(P)).replace('\\','/'):dict(bytes=p.stat().st_size,sha256=hashlib.sha256(p.read_bytes()).hexdigest())
       for p in sorted(P.rglob('*')) if p.is_file() and p.suffix not in ('.log','.blend1','.pyc') and p.name!='delivery_checksums.json' and '__pycache__' not in p.parts}
(P/'delivery_checksums.json').write_text(json.dumps(dict(schema_version=1,checks=checks,files=files),indent=2)+'\n','utf-8')
print('DELIVERY',len(cat['monsters']),'bosses',sum(len(e['meshes']) for e in cat['monsters']),'meshes',sum(len(e['clips']) for e in cat['monsters']),'clips',len(files),'checksummed files')
