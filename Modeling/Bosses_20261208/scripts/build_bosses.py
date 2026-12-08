"""Author four outpost boss skins; never change gameplay or source assets.
Blender 5.2: --background --python Modeling/Bosses_20261208/scripts/build_bosses.py
"""
import bpy, bmesh, json, sys, math, copy, hashlib
from pathlib import Path
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree

P=Path(__file__).resolve().parents[1]
ROOT=P.parents[1]
sys.path.insert(0,str(ROOT/'Modeling/CharacterQuality_20261123/scripts'))
from mesh_quality import Mesh, material

SPECS=[
 dict(key='AshCaptain',source='FallenPaladin',kind=9,id='ash_captain',ko='잿더미의 철갑대장',outpost='잿더미 야영지',ability='Ward',scale=1.18,windup=.8,recovery=1.1,special=.75),
 dict(key='ThornCrown',source='ThornStag',kind=10,id='thorn_crown',ko='핏가시 왕관의 사슴',outpost='가시숲 둥지',ability='Charge',scale=1.18,windup=.65,recovery=1.,special=1.05),
 dict(key='QuarryBehemoth',source='BlightBear',kind=11,id='quarry_behemoth',ko='채석장의 균열거수',outpost='오염된 채석장',ability='Slam',scale=1.32,windup=.9,recovery=1.4,special=1.15),
 dict(key='FangAlpha',source='AshWolf',kind=12,id='fang_alpha',ko='붉은 이빨 무리왕',outpost='붉은 이빨 군락',ability='Pounce',scale=1.32,windup=.55,recovery=.85,special=.75),
]
SOURCE=ROOT/'Modeling/Monsters_v1'
source_catalog=json.loads((SOURCE/'monster_catalog.json').read_text('utf-8'))
entries={e['modelKey']:e for e in source_catalog['monsters']}

def tube(m,points,radii,bone,color,sides=7):
    """Closed continuous branch with nonzero local frame for any direction."""
    pts=[Vector(p) for p in points];loops=[]
    for i,p in enumerate(pts):
        axis=(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized()
        ref=Vector((0,1,0)) if abs(axis.y)<.9 else Vector((1,0,0))
        u=axis.cross(ref).normalized();v=axis.cross(u).normalized()
        r=radii[i] if isinstance(radii,(list,tuple)) else radii
        loops.append([p+r*(math.cos(2*math.pi*j/sides)*u+math.sin(2*math.pi*j/sides)*v) for j in range(sides)])
    m.loft(loops,[bone]*len(loops),[color],True)

def torc(m,center,rx,ry,r,bone,color,start=0,end=math.tau,n=22):
    x,y,z=center
    pts=[(x+rx*math.cos(start+(end-start)*i/n),y+ry*math.sin(start+(end-start)*i/n),z) for i in range(n+1)]
    tube(m,pts,r,bone,color,6)

def spike(m,a,b,r,bone,color):
    a,b=Vector(a),Vector(b)
    tube(m,[a,a.lerp(b,.66),b],[r,r*.46,.001],bone,color,7)

def stone(m,center,scale,bone,seed=0,color='rock'):
    """Chipped hewn block, deliberately different from round base cysts."""
    import random
    rng=random.Random(seed);x,y,z=center;rx,ry,rz=scale
    loops=[]
    for h,w in [(-1,.70),(-.6,1),(.45,.91),(1,.56)]:
        loops.append([(x+rx*w*math.cos(math.tau*j/7)*(1+rng.uniform(-.15,.15)),
                       y+ry*w*math.sin(math.tau*j/7)*(1+rng.uniform(-.15,.15)),z+rz*h+rng.uniform(-.23,.23)*rz) for j in range(7)])
    m.loft(loops,[bone]*4,[color,'rock_light',color])

def mats(key):
    vals={
      'iron':((.062,.080,.089),.72,.57),'edge':((.24,.265,.26),.65,.56),
      'gold':((.27,.19,.073),.64,.64),'dark':((.020,.026,.029),0,.95),
      'cloth':((.075,.015,.012),0,.97),'cloth_light':((.135,.038,.025),0,.94),
      'hide':((.080,.087,.080),0,.94),'hide_light':((.155,.16,.133),0,.90),
      'bone':((.28,.245,.175),0,.85),'horn':((.09,.009,.008),.10,.79),
      'tip':((.24,.033,.018),.05,.76),'rock':((.047,.057,.054),0,.97),
      'rock_light':((.105,.12,.102),0,.96),'crack':((.265,.12,.036),.05,.88),
      'eye':((.55,.16,.032),.05,.48),
    }
    if key=='ThornCrown':vals['hide']=((.091,.105,.076),0,.95);vals['hide_light']=((.175,.183,.127),0,.91)
    if key=='QuarryBehemoth':vals['hide']=((.095,.086,.064),0,.98);vals['hide_light']=((.16,.15,.111),0,.94)
    if key=='FangAlpha':vals['hide']=((.033,.037,.04),0,.95);vals['hide_light']=((.060,.055,.051),0,.94)
    out={n:material('BOSS_'+key+'_'+n,c,metal,rough) for n,(c,metal,rough) in vals.items()}
    for n in ('eye',):
        bsdf=out[n].node_tree.nodes.get('Principled BSDF')
        bsdf.inputs['Emission Color'].default_value=(*vals[n][0],1)
        bsdf.inputs['Emission Strength'].default_value=.45
    return out

def recolor(obj,pal,key):
    for i,old in enumerate(obj.data.materials):
        n=old.name.lower()
        name='hide'
        if any(s in n for s in ['shadow','seam','sole']):name='dark'
        elif 'eye' in n:name='eye'
        elif 'horn' in n:name='hide_light' if key=='FangAlpha' else 'bone'
        elif 'bone' in n:name='bone'
        elif any(s in n for s in ['iron','steel']):name='iron' if 'worn' not in n else 'edge'
        elif any(s in n for s in ['gold','brass']):name='gold'
        elif any(s in n for s in ['purple','cloth','fur']):name='cloth' if 'purple' in n else 'hide'
        elif 'light' in n:name='hide_light'
        obj.data.materials[i]=pal[name]

def part(key,role,mesh,rig,col,objects):
    name=f'BOSS_{key}_{role}'
    o=bpy.data.objects.new(name,bpy.data.meshes.new(name+'_GEO'));col.objects.link(o)
    mesh.fit(o);o.parent=rig
    mod=o.modifiers.new('BossSkin','ARMATURE');mod.object=rig
    o['role']=role;o['part_index']=len(objects);o['modelKey']=key
    objects.append(o);return o

def ash(key,rig,col,objects,p):
    # Fully enclosed helm over the retained head, not a floating frontal mask.
    m=Mesh(p)
    m.z_loft([(0,-.013,1.635,.135,.142),(0,-.015,1.72,.177,.177),
              (0,-.015,1.88,.183,.182),(0,-.005,2.01,.123,.142),(0,.0,2.055,.035,.055)],
             ['head']*5,['iron','iron','edge','iron'],12)
    m.plate([(-.164,-.199,1.88),(.164,-.199,1.88),(.145,-.207,1.70),(0,-.239,1.65),(-.145,-.207,1.70)],.02,'head','iron','edge')
    for x in (-.092,.092):
        m.plate([(x-.053,-.220,1.835),(x+.053,-.220,1.835),(x+.05,-.221,1.815),(x-.05,-.221,1.815)],.003,'head','dark','dark')
    for x in (-.064,0,.064):
        tube(m,[(x,-.242,1.745),(x,-.239,1.709)],.007,'head','dark',5)
    crest=[(-.208,1.995),(-.12,2.20),(.05,2.24),(.21,2.10),(.17,1.96)]
    m.loft([[(-.024,y,z) for y,z in crest],[(.024,y,z) for y,z in crest]],['head']*2,['cloth','gold'])
    for y,z in [(-.11,2.13),(-.015,2.17),(.08,2.14)]:
        spike(m,(-.015,y,z),(-.015,y+.04,z+.10),.024,'head','gold')
    part(key,'ClosedCrestHelm',m,rig,col,objects)
    m=Mesh(p)
    m.plate([(-.20,-.198,1.48),(-.12,-.24,1.57),(.12,-.24,1.57),(.20,-.198,1.48),(.16,-.24,1.17),(0,-.27,1.11),(-.16,-.24,1.17)],.035,'chest','iron','edge')
    for s,side in [(-1,'r'),(1,'l')]:
        for k in range(3):
            m.ellipsoid((s*(.278+.025*k),.0,1.52-.067*k),(.18-.02*k,.205-.012*k,.105),'upper_arm_'+side,'iron',10,4)
        for y in [-.11,.0,.10]:
            spike(m,(s*.365,y,1.58),(s*.46,y+.02,1.73),.034,'upper_arm_'+side,'edge')
        # Chest rivets and officer bars.
        for z in (1.28,1.37,1.46):
            tube(m,[(s*.03,-.278,z),(s*.135,-.262,z+.025)],.010,'chest','gold',5)
    part(key,'OfficerPlate',m,rig,col,objects)
    m=Mesh(p)
    for s in (-1,1):
        m.plate([(s*.02,-.26,1.03),(s*.19,-.245,1.03),(s*.235,-.275,.56),(s*.13,-.292,.61),(s*.045,-.284,.52)],.012,'skirt_front','cloth','cloth_light')
    m.plate([(-.27,.23,1.50),(.27,.23,1.50),(.32,.27,.96),(.19,.29,1.01),(.08,.31,.91),(-.04,.31,.99),(-.20,.29,.92),(-.32,.27,1.06)],.018,'chest','cloth','cloth_light')
    part(key,'ScorchedOfficerCloth',m,rig,col,objects)
    # A tall shield with clipped corners, radial seal, heavy edge and a scar.
    m=Mesh(p)
    outline=[(.045,-.205,1.37),(.17,-.205,1.55),(.57,-.205,1.55),(.74,-.205,1.34),(.69,-.205,.64),(.37,-.205,.37),(.06,-.205,.64)]
    m.plate(outline,.09,'weapon_l','iron','edge')
    m.ellipsoid((.37,-.285,1.02),(.13,.062,.15),'weapon_l','gold',10,4)
    for j in range(5):
        a=math.tau*j/5+math.pi/2
        tube(m,[(.37+.14*math.cos(a),-.282,1.02+.14*math.sin(a)),(.37+.26*math.cos(a),-.252,1.02+.26*math.sin(a))],.014,'weapon_l','gold',5)
    for x,z in [(.16,1.37),(.57,1.37),(.15,.73),(.59,.73)]:
        m.ellipsoid((x,-.246,z),(.025,.017,.025),'weapon_l','gold',7,3)
    tube(m,[(.14,-.26,1.32),(.28,-.29,1.16),(.22,-.28,1.10)],.01,'weapon_l','dark',5)
    part(key,'AshTowerShield',m,rig,col,objects)
    m=Mesh(p);x=-.358
    m.z_loft([(x,0,.83,.066,.025),(x,0,.67,.069,.023),(x,0,.23,.052,.019),(x,0,.14,.002,.002)],['weapon_r']*4,['edge','iron','edge'],4)
    tube(m,[(x-.17,0,.84),(x-.09,-.01,.88),(x+.09,-.01,.88),(x+.17,0,.84)],[.025,.023,.023,.025],'weapon_r','gold',7)
    tube(m,[(x,0,.88),(x,0,1.035)],.027,'weapon_r','dark',8)
    m.ellipsoid((x,0,1.05),(.042,.032,.039),'weapon_r','gold',8,4)
    part(key,'ExecutionSword',m,rig,col,objects)

def stag(key,rig,col,objects,p):
    m=Mesh(p)
    # Two asymmetric branching trunks form a much wider crown than the normal stag.
    for s in (-1,1):
        pts=[(s*.12,-.60,1.86),(s*.23,-.57,2.10),(s*.48,-.56,2.32),
             (s*.74,-.53,2.48),(s*.89,-.49,2.75),(s*.95,-.45,2.91 if s==1 else 2.82)]
        tube(m,pts,[.074,.066,.051,.035,.020,.0015],'head','horn',9)
        for a,b,c,r in [((s*.27,-.57,2.12),(s*.34,-.76,2.44),(s*.30,-.78,2.64),.044),
                        ((s*.48,-.56,2.32),(s*.58,-.36,2.63),(s*.53,-.31,2.86),.038),
                        ((s*.72,-.53,2.47),(s*.98,-.68,2.59),(s*1.12,-.66,2.73),.032),
                        ((s*.20,-.57,2.06),(s*.11,-.41,2.38),(s*.04,-.39,2.61),.036)]:
            tube(m,[a,b,c],[r,r*.57,.0015],'head','horn',7)
        for i in range(1,5):
            v=Vector(pts[i]);spike(m,v,v+Vector((s*.11,-.10,.12)),.023,'head','tip')
    torc(m,(0,-.59,1.94),.21,.12,.023,'head','iron',n=16)
    part(key,'BloodthornCrown',m,rig,col,objects)
    m=Mesh(p)
    # A tapered bone brow follows the sloping head, avoiding deer eyes/muzzle.
    m.plate([(-.14,-.80,1.91),(.14,-.80,1.91),(.11,-1.01,1.82),(0,-1.10,1.79),(-.11,-1.01,1.82)],.016,'head','bone','horn')
    for s in (-1,1):
        tube(m,[(s*.17,-.69,1.88),(s*.145,-.90,1.82),(s*.08,-1.08,1.76)],[.027,.021,.013],'head','horn',6)
    part(key,'CrownFaceRelic',m,rig,col,objects)
    m=Mesh(p)
    for s in (-1,1):
        for i in range(3):
            stone(m,(s*(.24+.014*i),-.30+.17*i,1.26),(.105,.16,.14),'chest' if i<2 else 'spine',41+i+int(s),color='hide')
        for j in range(4):
            y=-.34+j*.21;bone='chest' if j<2 else 'spine'
            tube(m,[(s*.15,y,1.40),(s*.29,y-.03,1.26),(s*.30,y+.015,1.04)],[.029,.035,.016],bone,'horn',6)
            spike(m,(s*.27,y,1.34),(s*.43,y+.05,1.55),.033,bone,'horn')
    part(key,'BarkShoulderRoots',m,rig,col,objects)
    m=Mesh(p)
    for side,s in [('l',1),('r',-1)]:
        for prefix in ('front','hind'):
            b=rig.data.bones[f'{prefix}_{side}_lower'];v=b.head_local.lerp(b.tail_local,.65)
            torc(m,(v.x,v.y,v.z),.055,.057,.014,b.name,'horn',n=10)
            spike(m,(v.x+s*.035,v.y,v.z),(v.x+s*.14,v.y+.04,v.z+.18),.023,b.name,'horn')
    part(key,'ThornLegBindings',m,rig,col,objects)

def quarry(key,rig,col,objects,p):
    m=Mesh(p)
    for i,(x,y,z,rx,ry,rz,b) in enumerate([
      (-.31,-.34,1.43,.27,.35,.34,'chest'),(.27,-.33,1.44,.25,.31,.30,'chest'),
      (-.26,.12,1.42,.26,.30,.31,'spine'),(.27,.13,1.40,.23,.29,.26,'spine'),
      (-.13,.48,1.36,.25,.25,.22,'hips'),(.25,.46,1.30,.18,.24,.19,'hips')]):
        stone(m,(x,y,z),(rx,ry,rz),b,100+i)
    # Broken slate ridges interrupt the rounded bear silhouette asymmetrically.
    for a,b,r,bone in [((-.32,-.42,1.52),(-.41,-.54,1.99),.155,'chest'),
                      ((-.18,-.31,1.60),(-.10,-.29,1.93),.13,'chest'),
                      ((.30,-.10,1.55),(.39,-.02,1.87),.125,'spine'),
                      ((-.23,.22,1.50),(-.33,.33,1.83),.13,'spine')]:
        spike(m,a,b,r,bone,'rock')
    carapace=part(key,'SplitQuarryCarapace',m,rig,col,objects)
    m=Mesh(p)
    # Project narrow branching mineral fissures onto the actual faceted stone surface.
    # Do not string floating tubes across the gaps between separate slabs.
    bvh=BVHTree.FromPolygons([v.co for v in carapace.data.vertices],[list(f.vertices) for f in carapace.data.polygons])
    def crack(points,bone,side='front'):
        projected=[]
        for u,z in points:
            start,direction=((u,-2,z),(0,1,0)) if side=='front' else (((-2,u,z),(1,0,0)) if side=='left' else ((u,2,z),(0,-1,0)))
            hit,normal,_,_=bvh.ray_cast(Vector(start),Vector(direction))
            if hit is not None:projected.append(hit+normal*.003)
        if len(projected)>1:
            tube(m,projected,.011,bone,'dark',5)
            tube(m,[v+Vector((0,-.003 if side=='front' else .003,0)) for v in projected],.0037,bone,'crack',5)
    crack([(-.44,1.64),(-.35,1.56),(-.39,1.50),(-.29,1.38),(-.31,1.23)],'chest')
    crack([(-.35,1.56),(-.25,1.58),(-.18,1.52)],'chest')
    crack([(.31,1.65),(.24,1.55),(.29,1.49),(.21,1.34)],'chest')
    crack([(-.40,1.68),(-.37,1.56),(-.25,1.53),(-.29,1.41)],'chest','left')
    crack([(-.21,1.55),(-.14,1.44),(-.22,1.38),(-.18,1.23)],'hips','rear')
    crack([(.24,1.44),(.29,1.37),(.22,1.27)],'hips','rear')
    part(key,'ExposedFissures',m,rig,col,objects)
    m=Mesh(p)
    for s,side in [(-1,'r'),(1,'l')]:
        upper=rig.data.bones['front_'+side+'_upper'];lower=rig.data.bones['front_'+side+'_lower']
        c=upper.head_local.lerp(upper.tail_local,.52)
        stone(m,c+Vector((s*.045,0,.025)),(.20,.24,.22),upper.name,122+int(s))
        c=lower.head_local.lerp(lower.tail_local,.66)
        stone(m,c+Vector((s*.04,-.035,.015)),(.17,.18,.16),lower.name,132+int(s))
        for j in range(3):
            spike(m,(c.x+s*.10,c.y+(j-1)*.085,c.z+.07),(c.x+s*.24,c.y+(j-1)*.10,c.z+.20),.046,lower.name,'rock_light')
    part(key,'QuarryBreakerBracers',m,rig,col,objects)
    m=Mesh(p)
    stone(m,(0,-.82,1.23),(.23,.22,.13),'head',151)
    for s in (-1,1):
        stone(m,(s*.21,-.91,1.08),(.095,.19,.14),'head',155+int(s))
        tube(m,[(s*.23,-1.04,1.18),(s*.25,-.93,1.23),(s*.21,-.82,1.25)],.011,'head','crack',5)
    part(key,'FracturedBrow',m,rig,col,objects)

def fang(key,rig,col,objects,p):
    m=Mesh(p)
    # Swept layered fur, head and neck segments follow their own articulated bones.
    for row,(y,z,rx,rz,b) in enumerate([(-.67,.96,.24,.20,'head'),(-.52,.97,.29,.25,'neck'),
      (-.34,.92,.34,.29,'chest'),(-.13,.85,.32,.27,'chest'),(.08,.80,.25,.22,'spine')]):
        m.ellipsoid((0,y,z-.09),(rx,.15,rz),b,'hide',10,4)
        for j in range(7):
            a=math.pi*j/6
            base=Vector((rx*.88*math.cos(a),y,z-.08+rz*.82*math.sin(a)))
            tip=base+Vector((.12*math.cos(a),.18,.10+.18*math.sin(a)))
            spike(m,base,tip,.067 if j not in (0,6) else .05,b,'cloth' if (row+j)%3==0 else 'hide_light')
    part(key,'Bloodmane',m,rig,col,objects)
    m=Mesh(p)
    # Upper and lower teeth are independent skins, so Bite/Pounce open correctly.
    for s in (-1,1):
        tube(m,[(s*.125,-1.07,.85),(s*.15,-1.12,.75),(s*.13,-1.15,.65)],[.035,.027,.002],'head','horn',8)
        tube(m,[(s*.11,-1.06,.71),(s*.14,-1.13,.80),(s*.135,-1.16,.89)],[.030,.020,.001],'jaw','tip',8)
        for j in range(3):
            y=-.87-j*.057
            spike(m,(s*.145,y,.79),(s*.145,y-.008,.735),.016,'head','bone')
    part(key,'RedFangs',m,rig,col,objects)
    m=Mesh(p)
    torc(m,(0,-.48,.83),.29,.17,.038,'neck','iron',start=-.3,end=math.pi*1.9,n=18)
    # Short broken links and old trophies hang off the lower neck, not the legs.
    for s in (-1,1):
        tube(m,[(s*.24,-.55,.79),(s*.28,-.59,.67),(s*.26,-.60,.61)],.022,'neck','gold',7)
        spike(m,(s*.25,-.60,.65),(s*.28,-.62,.51),.035,'neck','bone')
    part(key,'BrokenPackCollar',m,rig,col,objects)
    m=Mesh(p)
    for s in (-1,1):
        for j in range(3):
            tube(m,[(s*.195,-.79-j*.055,.94),(s*.212,-.84-j*.055,.89),(s*.19,-.90-j*.055,.85)],.010,'head','cloth_light',5)
        m.ellipsoid((s*.155,-.85,.91),(.065,.07,.024),'head','hide',8,3)
    part(key,'ScarredBrow',m,rig,col,objects)

def curves(action):
    for layer in action.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                yield from bag.fcurves

def time_map(meta,src,spec):
    label=meta['label'];dur=meta['duration_seconds'];attack=src['basic_attack'];special=src['special']
    if meta['name']==attack['clip']:
        a,b=attack['windup_seconds'],spec['windup'];oldend=dur;newend=b+spec['recovery']
        return lambda t: t*b/a if t<=a else b+(t-a)*(newend-b)/(oldend-a)
    if meta['name']==special['prepare'] or label=='SlashPrepare':
        new=spec['special'] if meta['name']==special['prepare'] else spec['windup']
        return lambda t:t*new/dur
    if label=='Slam':
        a,b=special['activation_seconds'],spec['special']
        return lambda t:t*b/a if t<=a else b+(t-a)*spec['recovery']/(dur-a)
    if label in ['SlamRecover','ChargeStop','PounceLand','SlashRecover']:
        return lambda t:t*spec['recovery']/dur
    if label=='WardEnd':return lambda t:t*.25/dur
    return lambda t:t

def animate(rig,src,spec):
    ad=rig.animation_data;originals={t.name:t.strips[0].action for t in ad.nla_tracks}
    ad.action=None
    for t in list(ad.nla_tracks):ad.nla_tracks.remove(t)
    out=[];aliases={}
    for meta in src['clips']:
        old=originals[meta['name']];act=old.copy();newname=spec['key']+'_'+meta['label'];act.name=newname
        tm=time_map(meta,src,spec)
        for fc in curves(act):
            isloc=fc.data_path.endswith('.location')
            for pt in fc.keyframe_points:
                for xy in (pt.co,pt.handle_left,pt.handle_right):
                    xy.x=1+tm((xy.x-1)/60)*60
                    if isloc:xy.y*=spec['scale']
            fc.update()
        for marker in act.pose_markers:marker.frame=round(1+tm((marker.frame-1)/60)*60)
        duration=tm(meta['duration_seconds'])
        act.use_frame_range=True;act.frame_start=1;act.frame_end=1+duration*60
        track=ad.nla_tracks.new();track.name=newname
        strip=track.strips.new(newname,1,act);strip.action_slot=act.slots[0]
        strip.action_frame_start=1;strip.action_frame_end=1+duration*60;strip.frame_start=1;strip.frame_end=1+duration*60
        strip.extrapolation='NOTHING';track.mute=True
        row=copy.deepcopy(meta);row.update(modelKey=spec['key'],name=newname,duration_seconds=duration,end_frame=round(1+duration*60),source_clip=meta['name'])
        for ev in row['events']:ev['time_seconds']=tm(ev['time_seconds']);ev['frame']=round(1+ev['time_seconds']*60)
        out.append(row);aliases[meta['name']]=newname
    for b in rig.pose.bones:b.matrix_basis.identity()
    return out,aliases

def rename_values(value,aliases):
    if isinstance(value,dict):return {k:rename_values(v,aliases) for k,v in value.items()}
    if isinstance(value,list):return [rename_values(v,aliases) for v in value]
    return aliases.get(value,value) if isinstance(value,str) else value

def fit_fallen_crown(rig,objects):
    """Counter-tilt the fallen stag's head so its wider rigid crown rests on the floor.
    Keep torso/hoof contact intact rather than lifting the whole corpse by its antlers.
    """
    crown=next(o for o in objects if o['role']=='BloodthornCrown')
    head=rig.pose.bones['head'];scene=bpy.context.scene;ad=rig.animation_data
    adjusted=0;maximum=0.
    for track in ad.nla_tracks:
        if not track.name.endswith(('_Death','_DeadHold')):continue
        ad.action=track.strips[0].action;ad.action_slot=track.strips[0].action_slot
        last=None
        for f in range(1,round(track.strips[0].action_frame_end)+1):
            scene.frame_set(f);base=head.rotation_quaternion.copy()
            def z_at(angle):
                head.rotation_quaternion=base@Quaternion((0,1,0),angle)
                bpy.context.view_layer.update()
                data=crown.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
                return min(v.co.z for v in data.vertices)
            angle=0.
            if z_at(0)<.001:
                candidates=[]
                for sign in (-1,1):
                    lo=0.;hi=None
                    for degrees in range(5,66,5):
                        trial=math.radians(degrees)
                        if z_at(sign*trial)>=.002:hi=trial;break
                        lo=trial
                    if hi is not None:
                        for _ in range(12):
                            mid=(lo+hi)/2
                            if z_at(sign*mid)>=.002:hi=mid
                            else:lo=mid
                        candidates.append(sign*hi)
                if not candidates:raise RuntimeError('Crown cannot reach floor without excessive head twist')
                angle=min(candidates,key=abs);adjusted+=1;maximum=max(maximum,abs(angle))
            z_at(angle)
            if last is not None and last.dot(head.rotation_quaternion)<0:head.rotation_quaternion=-head.rotation_quaternion
            last=head.rotation_quaternion.copy()
            head.keyframe_insert('rotation_quaternion',frame=f,group='head')
    ad.action=None
    for b in rig.pose.bones:b.matrix_basis.identity()
    print('CROWN_FLOOR_FIT',adjusted,'keys','max_countertilt_degrees',math.degrees(maximum),flush=True)

def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    requested=[n for spec in SPECS for n in [entries[spec['source']]['rig'],*entries[spec['source']]['meshes']]]
    with bpy.data.libraries.load(str(SOURCE/'monsters_v1.blend'),link=False) as (available,dst):dst.objects=requested
    for o in dst.objects:bpy.context.scene.collection.objects.link(o)
    s=bpy.context.scene;s.render.fps=60;s.frame_start=1;s.frame_end=145
    catalog={k:copy.deepcopy(v) for k,v in source_catalog.items() if k!='monsters'}
    catalog.update(authored='2026-12-08',pack='Bosses_20261208',source_definitions='SimpleGame/MonsterDefinitions.cpp',monsters=[])
    hashes={str(f.relative_to(ROOT)):hashlib.sha256(f.read_bytes()).hexdigest() for f in [SOURCE/'monsters_v1.blend',SOURCE/'monster_catalog.json',ROOT/'SimpleGame/MonsterDefinitions.cpp',ROOT/'SimpleGame/MonsterDefinitions.h']}
    for spec in SPECS:
        key=spec['key'];src=entries[spec['source']];rig=bpy.data.objects[src['rig']]
        col=bpy.data.collections.new(key);s.collection.children.link(col)
        for c in list(rig.users_collection):c.objects.unlink(rig)
        col.objects.link(rig);rig.name='RIG_'+key;rig.data=rig.data.copy();rig.data.name=rig.name+'_Skeleton'
        ad=rig.animation_data;ad.action=None
        for t in ad.nla_tracks:t.mute=True
        for b in rig.pose.bones:b.matrix_basis.identity()
        p=mats(key);objects=[]
        for i,name in enumerate(src['meshes']):
            obj=bpy.data.objects[name]
            # Replace generic weapons/crown/cysts with dedicated silhouette parts.
            if i>0:bpy.data.objects.remove(obj,do_unlink=True);continue
            for c in list(obj.users_collection):c.objects.unlink(obj)
            col.objects.link(obj);obj.name='BOSS_'+key+'_Body';obj.data=obj.data.copy();obj.data.name=obj.name+'_GEO'
            obj.parent=rig;obj.matrix_world=Matrix.Identity(4);recolor(obj,p,key)
            # Degenerate inherited decorative strips are removed only in this derived pack.
            bm=bmesh.new();bm.from_mesh(obj.data)
            bmesh.ops.triangulate(bm,faces=list(bm.faces))
            bad=[f for f in bm.faces if f.calc_area()<1e-8]
            if bad:bmesh.ops.delete(bm,geom=bad,context='FACES_ONLY')
            loose=[v for v in bm.verts if not v.link_faces]
            if loose:bmesh.ops.delete(bm,geom=loose,context='VERTS')
            bm.to_mesh(obj.data);bm.free()
            obj['part_index']=0;obj['role']='Body';obj['modelKey']=key;objects.append(obj)
            for mod in obj.modifiers:
                if mod.type=='ARMATURE':mod.object=rig
        {'AshCaptain':ash,'ThornCrown':stag,'QuarryBehemoth':quarry,'FangAlpha':fang}[key](key,rig,col,objects,p)
        # Apply scale to mesh/rest data and translations, keeping identity object transforms.
        scale=Matrix.Scale(spec['scale'],4);rig.data.transform(scale)
        for obj in objects:obj.data.transform(scale)
        clips,aliases=animate(rig,src,spec)
        if key=='ThornCrown':fit_fallen_crown(rig,objects)
        rig['modelKey']=key;rig['speciesId']=spec['id'];rig['monster_kind']=spec['kind'];rig['source_archetype']=spec['source']
        bpy.context.view_layer.update()
        bpy.ops.object.select_all(action='DESELECT')
        for obj in [rig,*objects]:obj.hide_set(False);obj.select_set(True)
        bpy.context.view_layer.objects.active=rig
        # Unmuted export tracks are merged into separate named NLA clips by the exporter.
        for t in rig.animation_data.nla_tracks:t.mute=False
        bpy.ops.export_scene.gltf(filepath=str(P/(key+'.glb')),export_format='GLB',use_selection=True,
            export_animations=True,export_animation_mode='NLA_TRACKS',export_force_sampling=True,
            export_frame_range=False,export_anim_slide_to_zero=True,export_skins=True,export_extras=True,
            export_yup=True,export_lights=False,export_optimize_animation_size=False)
        for t in rig.animation_data.nla_tracks:t.mute=True
        for b in rig.pose.bones:b.matrix_basis.identity()
        e=rename_values(copy.deepcopy(src),aliases)
        e.update(monster_kind=spec['kind'],modelKey=key,speciesId=spec['id'],name_ko=spec['ko'],rig=rig.name,file=key+'.glb',
          meshes=[o.name for o in objects],clips=clips,boss=True,outpost=spec['outpost'],ability=spec['ability'],
          source_archetype=spec['source'],current_game_modelKey=spec['source'],uniform_scale_from_source=spec['scale'])
        e['basic_attack']['windup_seconds']=spec['windup'];e['basic_attack']['recovery_seconds']=spec['recovery'];e['special']['activation_seconds']=spec['special']
        e['bones']=[dict(name=b.name,parent=b.parent.name if b.parent else None) for b in rig.data.bones]
        e['bone_bind_schema']=[dict(name=b.name,parent=b.parent.name if b.parent else None,head_blender_z_up=list(b.head_local),tail_blender_z_up=list(b.tail_local)) for b in rig.data.bones]
        pts=[v.co for o in objects for v in o.data.vertices]
        low=[min(v[i] for v in pts) for i in range(3)];high=[max(v[i] for v in pts) for i in range(3)]
        e['dimensions_m']=[high[i]-low[i] for i in range(3)];e['bind_bounds_blender']=[low,high];e['height_m']=high[2]-low[2]
        e['parts']=[dict(part_index=o['part_index'],name=o.name,role=o['role'],bones=[g.name for g in o.vertex_groups],vertices=len(o.data.vertices),triangles=sum(len(f.vertices)-2 for f in o.data.polygons)) for o in objects]
        e['triangle_count']=sum(p['triangles'] for p in e['parts']);e['vertex_count']=sum(p['vertices'] for p in e['parts'])
        e['bind_revision']='2026-12-08 dedicated boss geometry; inherited anatomical chains uniformly scaled'
        e['design_basis']='Name, source species, outpost and ability in current definitions; new visual details are art interpretation, not additional story canon.'
        catalog['monsters'].append(e)
        print('BUILT',key,'meshes',len(objects),'triangles',sum(p['triangles'] for p in e['parts']),'clips',len(clips),flush=True)
    for col in list(bpy.data.collections):
        if col.name not in [s['key'] for s in SPECS] and not col.objects and not col.children:bpy.data.collections.remove(col)
    # Show one assembled boss by default; collections can be toggled to inspect each.
    for spec in SPECS:
        for o in bpy.data.collections[spec['key']].objects:o.hide_set(spec['key']!='AshCaptain')
    catalog['integration_note']='Asset-only pack. Change modelKey for kinds 9..12 and merge these entries into the runtime catalog in the game integration chat. Do not replace the existing six species catalog with this four-boss subset.'
    (P/'boss_catalog.json').write_text(json.dumps(catalog,ensure_ascii=False,indent=2)+'\n','utf-8')
    (P/'source_hashes.json').write_text(json.dumps(hashes,indent=2)+'\n','utf-8')
    bpy.ops.wm.save_as_mainfile(filepath=str(P/'bosses_20261208.blend'))

if __name__=='__main__':build()
