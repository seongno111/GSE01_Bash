"""Render the actual reimported delivery GLBs, including their special poses."""
import bpy, json, math, sys
from pathlib import Path
from mathutils import Vector

P=Path(__file__).resolve().parents[1]
OUT=P/'previews';OUT.mkdir(exist_ok=True)
CAT=json.loads((P/'boss_catalog.json').read_text('utf-8'))
only=next((a.split('=',1)[1] for a in sys.argv if a.startswith('only=')),None)

def activate(rig,label):
    ad=rig.animation_data;ad.action=None
    for track in ad.nla_tracks:track.mute=True
    track=next(t for t in ad.nla_tracks if t.name.endswith('_'+label))
    ad.action=track.strips[0].action;ad.action_slot=track.strips[0].action_slot

for e in CAT['monsters']:
    key=e['modelKey']
    if only and only!=key:continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s=bpy.context.scene;s.render.fps=60
    bpy.ops.import_scene.gltf(filepath=str(P/e['file']))
    r=next(o for o in s.objects if o.type=='ARMATURE')
    objects=[o for o in s.objects if o.type=='MESH' and o.name.startswith('BOSS_')]
    activate(r,'Idle');s.frame_set(0)
    deps=bpy.context.evaluated_depsgraph_get()
    pts=[o.matrix_world@v.co for o in objects for v in o.evaluated_get(deps).data.vertices]
    low=Vector([min(p[i] for p in pts) for i in range(3)]);high=Vector([max(p[i] for p in pts) for i in range(3)])
    target=(low+high)*.5
    s.render.engine='CYCLES';s.cycles.samples=16;s.cycles.use_denoising=True
    s.render.resolution_x=540;s.render.resolution_y=620;s.render.resolution_percentage=100
    s.render.image_settings.file_format='PNG'
    s.world=bpy.data.worlds.new('AshenBossStudio');s.world.use_nodes=True
    s.world.node_tree.nodes['Background'].inputs['Color'].default_value=(.075,.098,.13,1)
    s.world.node_tree.nodes['Background'].inputs['Strength'].default_value=.6
    s.view_settings.view_transform='AgX';s.view_settings.look='AgX - Medium High Contrast';s.view_settings.exposure=.75
    def light(pos,power,color,size):
        d=bpy.data.lights.new('Softbox','AREA');o=bpy.data.objects.new('Softbox',d);s.collection.objects.link(o)
        o.location=pos;d.energy=power;d.color=color;d.shape='DISK';d.size=size
        o.rotation_euler=(target-o.location).to_track_quat('-Z','Y').to_euler()
    light((-4,-5,7),1050,(1,.83,.65),5)
    light((4,-2,5),750,(.62,.76,1),4)
    light((1,4,6),1250,(1,.52,.28),4)
    mat=bpy.data.materials.new('BasaltFloor');mat.use_nodes=True
    bs=mat.node_tree.nodes['Principled BSDF'];bs.inputs['Base Color'].default_value=(.025,.032,.038,1);bs.inputs['Roughness'].default_value=.94
    bpy.ops.mesh.primitive_plane_add(size=200,location=(0,0,-.014));bpy.context.object.data.materials.append(mat)
    cam=bpy.data.cameras.new('BossInspection');co=bpy.data.objects.new('BossInspection',cam);s.collection.objects.link(co);s.camera=co;cam.type='ORTHO'
    def camera(direction,points=pts,center=target):
        co.location=center+Vector(direction)*5
        co.rotation_euler=(center-co.location).to_track_quat('-Z','Y').to_euler()
        q=co.rotation_euler.to_quaternion();right=q@Vector((1,0,0));up=q@Vector((0,1,0))
        xs=[p.dot(right) for p in points];ys=[p.dot(up) for p in points]
        cam.ortho_scale=max((max(ys)-min(ys))*1.16,(max(xs)-min(xs))*1.16/(s.render.resolution_x/s.render.resolution_y))
    for name,d in [('front',(-1.4,-2.5,.90)),('side',(-2.8,-.35,.6)),('rear',(1.5,2.5,.8))]:
        camera(d);s.render.filepath=str(OUT/(key+'_'+name+'.png'));bpy.ops.render.render(write_still=True)
    special=e['special']['prepare'].split(key+'_',1)[1]
    activate(r,special);s.frame_set(round(e['special']['activation_seconds']*60*.85))
    bpy.context.view_layer.update();deps=bpy.context.evaluated_depsgraph_get()
    pts2=[o.matrix_world@v.co for o in objects for v in o.evaluated_get(deps).data.vertices]
    low=Vector([min(p[i] for p in pts2) for i in range(3)]);high=Vector([max(p[i] for p in pts2) for i in range(3)])
    camera((-1.5,-2.6,.8),pts2,(low+high)*.5)
    s.render.filepath=str(OUT/(key+'_special.png'));bpy.ops.render.render(write_still=True)
    if key=='ThornCrown':
        activate(r,'Death');s.frame_set(78)
        deps=bpy.context.evaluated_depsgraph_get()
        pts3=[o.matrix_world@v.co for o in objects for v in o.evaluated_get(deps).data.vertices]
        low=Vector([min(p[i] for p in pts3) for i in range(3)]);high=Vector([max(p[i] for p in pts3) for i in range(3)])
        camera((-1.2,-2.6,1.4),pts3,(low+high)*.5)
        s.render.filepath=str(OUT/(key+'_death.png'));bpy.ops.render.render(write_still=True)
    print('PREVIEW',key,flush=True)
