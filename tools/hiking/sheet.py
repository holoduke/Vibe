# blender -b --python tools/hiking/sheet.py -- <out.png> [<who>@<outfit> ..]: the gear of assets/hiking on the bodies it was laid over, from four sides.
import bpy, sys, struct, numpy as np
from math import radians, sin, cos
from pathlib import Path
from mathutils import Vector
R = Path(__file__).resolve().parents[2]; argv = sys.argv[sys.argv.index('--')+1:]; OUT = argv[0]; WHO = argv[1:] or ['henrik@shirt_rolled','marta@shirt_rolled']
bpy.ops.wm.read_factory_settings(use_empty=True); S = bpy.context.scene
VT = np.dtype([('p','<3f4'),('n','<3f4'),('uv','<2f4'),('b','4u1'),('w','4u1')])
COL = dict(cloth=(.05,.12,.16),cloth2=(.03,.03,.035),web=(.02,.02,.02),mesh_=(.05,.05,.05),buckle=(.01,.01,.01),foam=(.12,.16,.08),foam_d=(.02,.02,.02),pole=(.3,.05,.02),steel=(.5,.5,.5),body=(.45,.4,.34))
def add(name, v, f, dx, c):
    me = bpy.data.meshes.new(name); me.from_pydata([(p[0]+dx,-p[2],p[1]) for p in v],[],f); me.update()
    m = bpy.data.materials.new(name); m.diffuse_color = (*c,1); me.materials.append(m); S.collection.objects.link(bpy.data.objects.new(name,me))
G = {}; g = None
for l in (R/'assets/hiking/gear.mesh').read_text().splitlines():
    w = l.split()
    try: x = [float(a) for a in w]
    except ValueError: x = []
    if len(x) == 8: g.append(x[:3])
    elif len(w) >= 2: g = G.setdefault(next(a for a in w if '.' in a),[])
for k,w in enumerate(WHO):
    who,o = w.split('@'); d = (R/'assets/people_mh'/f"mh_{who}_body{'' if o == 'own' else '_'+o}_lod0.qchar").read_bytes(); _,nb,nv,ni = struct.unpack_from('<4sIII',d,0); q = 16+60*nb
    v = np.frombuffer(d,VT,nv,q)['p'].tolist(); f = np.frombuffer(d,'<u4',ni,q+nv*40).reshape(-1,3).tolist()
    add(w,v,f,k*1.5,COL['body'])
    for n,t in G.items():
        z,m = n.rsplit('.',1)
        if z in (w,'pack','bottle') or z == ('mat' if k%2 == 0 else 'poles'): add(n+str(k),t,[(i,i+1,i+2) for i in range(0,len(t),3)],k*1.5,COL[m])
S.render.engine = 'BLENDER_WORKBENCH'; S.display.shading.light = 'STUDIO'; S.display.shading.color_type = 'MATERIAL'; S.display.shading.show_cavity = True; S.display.shading.show_shadows = True
S.render.resolution_x = 520; S.render.resolution_y = 640; c = bpy.data.cameras.new('c'); c.type = 'ORTHO'; c.ortho_scale = 1.0; co = bpy.data.objects.new('c',c); S.collection.objects.link(co); S.camera = co
pics = []
for k in range(len(WHO)):
    for a in (0,65,125,180):
        t = Vector((k*1.5,0,1.32)); p = t+Vector((sin(radians(a))*3,cos(radians(a))*3,.5)); co.location = p; co.rotation_euler = (t-p).to_track_quat('-Z','Y').to_euler()
        S.render.filepath = OUT+f'_{k}{a}.png'; bpy.ops.render.render(write_still=True); im = bpy.data.images.load(S.render.filepath); pics.append(np.array(im.pixels).reshape(640,520,4)); Path(S.render.filepath).unlink()
n = 4; rows = [np.concatenate(pics[i:i+n],1) for i in range(0,len(pics),n)]; A = np.concatenate(rows[::-1],0)
im = bpy.data.images.new('s',A.shape[1],A.shape[0]); im.pixels = A.ravel(); im.filepath_raw = OUT; im.file_format = 'PNG'; im.save()
