"""Structural delivery validation; no game build or game execution."""
import json,sys,hashlib
from pathlib import Path
import numpy as np
P=Path(__file__).resolve().parents[1];ROOT=P.parents[1]
sys.path.insert(0,str(ROOT/'doc/tools'))
from inspect_modeling_assets import inspect,load_glb,accessor

cat=json.loads((P/'boss_catalog.json').read_text('utf-8'))
checks={};reports=[]
for e in cat['monsters']:
    key=e['modelKey'];doc,rep=inspect(P/e['file'],{a['name']:a for a in e['clips']})
    _,binary,_=load_glb(P/e['file'])
    nodes={n['name']:n for n in doc['nodes']}
    assert {n['name'] for n in doc['nodes'] if 'mesh' in n}==set(e['meshes'])
    assert [p['part_index'] for p in e['parts']]==list(range(len(e['parts'])))
    for p in e['parts']:
        n=nodes[p['name']];assert n['extras']['part_index']==p['part_index']
        assert 'skin' in n and n['skin']<len(doc['skins'])
        assert set(p['bones'])<={b['name'] for b in e['bones']}
    rep['minimum_triangle_area']=1e20;rep['degenerate_triangles']=0
    for mesh in doc['meshes']:
        for prim in mesh['primitives']:
            pos=accessor(doc,binary,prim['attributes']['POSITION'])
            idx=accessor(doc,binary,prim['indices']).astype(int).reshape(-1,3)
            tri=pos[idx];area=np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)*.5
            rep['minimum_triangle_area']=min(rep['minimum_triangle_area'],float(area.min()))
            rep['degenerate_triangles']+=int((area<1e-11).sum())
            normals=accessor(doc,binary,prim['attributes']['NORMAL'])
            assert np.max(np.abs(np.linalg.norm(normals,axis=1)-1))<1e-4
    assert rep['degenerate_triangles']==0,(key,rep['degenerate_triangles'])
    assert rep['triangles']==e['triangle_count']
    assert {a['name'] for a in doc['animations']}=={a['name'] for a in e['clips']}
    assert sum(a['label']=='Walk' for a in e['clips'])==sum(a['label']=='Run' for a in e['clips'])==1
    attack=next(a for a in e['clips'] if a['name']==e['basic_attack']['clip'])
    assert abs(attack['duration_seconds']-e['basic_attack']['windup_seconds']-e['basic_attack']['recovery_seconds'])<1e-6
    assert abs(attack['events'][0]['time_seconds']-e['basic_attack']['windup_seconds'])<1e-6
    prep=next(a for a in e['clips'] if a['name']==e['special']['prepare'])
    assert abs(prep['duration_seconds']-e['special']['activation_seconds'])<1e-6
    if e['rig_family']=='quadruped':
        bone={b['name']:b for b in e['bones']}
        for side in ('l','r'):
            assert bone['hind_'+side+'_metatarsal']['parent']=='hind_'+side+'_lower'
            assert bone['hind_'+side+'_paw']['parent']=='hind_'+side+'_metatarsal'
    checks[key+'_structure_skin_animation_and_timing']=True
    reports.append(rep)
hashes=json.loads((P/'source_hashes.json').read_text('utf-8'))
for f,h in hashes.items():
    if f.startswith('Modeling/'):
        assert hashlib.sha256((ROOT/f).read_bytes()).hexdigest()==h,f
checks['original_monster_sources_unchanged']=True
report=dict(schema_version=1,method='Python GLB inspection: every accessor, primitive, skin, inverse bind, clip/channel, loop seam and event. No game code or build.',checks=checks,files=reports)
(P/'validation.json').write_text(json.dumps(report,indent=2)+'\n','utf-8')
print(json.dumps(dict(checks=checks,models=[dict(file=r['file'],meshes=r['meshes'],triangles=r['triangles'],clips=r['clips']) for r in reports]),ensure_ascii=False,indent=2))
