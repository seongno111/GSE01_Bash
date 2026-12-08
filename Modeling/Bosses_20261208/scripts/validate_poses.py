"""Compare native and delivered skinning, and inspect every third animation frame."""
import bpy,json,math
import numpy as np
from pathlib import Path
P=Path(__file__).resolve().parents[1]
cat=json.loads((P/'boss_catalog.json').read_text('utf-8'))

def activate(rig,name):
    ad=rig.animation_data;ad.action=None
    for t in ad.nla_tracks:t.mute=True
    track=next(t for t in ad.nla_tracks if t.name==name)
    strip=track.strips[0];ad.action=strip.action;ad.action_slot=strip.action_slot

def bounds(objects):
    deps=bpy.context.evaluated_depsgraph_get();out={}
    for o in objects:
        data=o.evaluated_get(deps).data;v=np.empty(len(data.vertices)*3,dtype=np.float32)
        data.vertices.foreach_get('co',v);v=v.reshape(-1,3)
        mat=np.array(o.matrix_world);v=v@mat[:3,:3].T+mat[:3,3]
        assert np.isfinite(v).all(),o.name
        out[o.name.split('.')[0]]=np.concatenate([v.min(axis=0),v.max(axis=0)]).tolist()
    return out

native={}
bpy.ops.wm.open_mainfile(filepath=str(P/'bosses_20261208.blend'))
s=bpy.context.scene;s.render.fps=60
for e in cat['monsters']:
    rig=bpy.data.objects[e['rig']];objects=[bpy.data.objects[n] for n in e['meshes']]
    for o in [rig,*objects]:o.hide_set(False)
    data={}
    for a in e['clips']:
        activate(rig,a['name']);samples={}
        frames=sorted(set([0,round(a['duration_seconds']*60*.5),round(a['duration_seconds']*60),*[round(ev['time_seconds']*60) for ev in a['events']]]))
        for f in frames:
            s.frame_set(f+1);samples[str(f)]=bounds(objects)
        data[a['name']]=samples
    rig.animation_data.action=None
    native[e['modelKey']]=data

report={'method':'Native versus reimported GLB animated bounds at endpoints, midpoints and contact events; every third GLB frame sampled for finite skinning and floor penetration.','checks':{},'bosses':[]}
for e in cat['monsters']:
    bpy.ops.wm.read_factory_settings(use_empty=True);s=bpy.context.scene;s.render.fps=60
    bpy.ops.import_scene.gltf(filepath=str(P/e['file']))
    rig=next(o for o in s.objects if o.type=='ARMATURE');objects=[o for o in s.objects if o.type=='MESH' and o.name.startswith('BOSS_')]
    error=0.;minimum=0.;minimum_pose=None;part_min={};samples=0
    for a in e['clips']:
        activate(rig,a['name']);end=round(a['duration_seconds']*60)
        sampleframes=sorted(set([*range(0,end+1,3),end,*[int(k) for k in native[e['modelKey']][a['name']]]]))
        for f in sampleframes:
            s.frame_set(f);b=bounds(objects);samples+=1
            for name,vals in b.items():
                part_min[name]=min(part_min.get(name,0),vals[2])
                if vals[2]<minimum:minimum=vals[2];minimum_pose={'clip':a['name'],'time':f/60,'mesh':name}
            expected=native[e['modelKey']][a['name']].get(str(f))
            if expected:
                for name,vals in b.items():error=max(error,float(np.max(np.abs(np.array(vals)-expected[name]))))
    report['bosses'].append(dict(modelKey=e['modelKey'],sampled_frames=samples,maximum_native_glb_bounds_error_m=error,minimum_floor_z_m=minimum,lowest_pose=minimum_pose,part_floor_minima=part_min))
    report['checks'][e['modelKey']+'_native_glb_skinning_parity']=error<.003
    report['checks'][e['modelKey']+'_finite_animated_skinning']=True
    report['checks'][e['modelKey']+'_sampled_floor_contact']=minimum>=-.003
    print('POSE_QA',e['modelKey'],'error',error,'minZ',minimum,minimum_pose,flush=True)
(P/'pose_validation.json').write_text(json.dumps(report,indent=2)+'\n','utf-8')
assert all(report['checks'].values()),report['checks']
