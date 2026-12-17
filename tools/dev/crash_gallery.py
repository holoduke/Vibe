# Blender 5.3 background tool. Run from the repository root after setting
# HIT_MESH_DIR on the fleetmesh test. Pass the same folder after -- .
# Diagnostic body shells only. No paint shaders, suspension, or loose pieces.
import bpy, sys, pathlib, numpy as np
from mathutils import Vector
from html import escape
folder=pathlib.Path(sys.argv[sys.argv.index('--')+1]).resolve()
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene
sc.render.engine='BLENDER_WORKBENCH'
sc.display.render_aa='8'
s=sc.display.shading
s.light='STUDIO'
if 'paint.sl' in [item.name for item in bpy.context.preferences.studio_lights]: s.studio_light='paint.sl'
s.color_type='MATERIAL'
s.show_cavity=True
s.cavity_type='WORLD'
s.show_specular_highlight=True
s.background_type='WORLD'
sc.world=bpy.data.worlds.new('Studio')
sc.world.color=(.027,.034,.046)
sc.view_settings.view_transform='Standard'
sc.render.resolution_percentage=100
sc.render.resolution_x=1440
sc.render.resolution_y=1180
sc.render.image_settings.file_format='PNG'
cam=bpy.data.cameras.new('Review')
cam.type='ORTHO'
cam.ortho_scale=11
ob=bpy.data.objects.new('Camera',cam)
sc.collection.objects.link(ob)
sc.camera=ob
ob.location=(0,0,20)
colors=[(.035,.05,.07),(.07,.34,.56),(.035,.13,.20),(.31,.36,.38),(.76,.14,.05),(.39,.54,.59)]
mats=[]
for i,c in enumerate(colors):
    mat=bpy.data.materials.new(str(i))
    mat.diffuse_color=(*c,1)
    mats.append(mat)
def label(value,x,y,size=.18):
    text=bpy.data.curves.new('Caption','FONT')
    text.body=value
    text.size=size
    obj=bpy.data.objects.new('Label',text)
    obj.location=(x,y,1)
    sc.collection.objects.link(obj)
    return obj
label('100 km/u    /    Frontale botsing tegen een vaste wand',-5.2,4.1,.22)
label('VOOR',-5.18,3.68,.14)
label('NA',.23,3.68,.14)
label('VIBE      /      CARROSSERIE                                 Zonder wielen, losse onderdelen en lakschade',-5.18,-4.28,.13)
def mesh(name,vs,mi):
    data=bpy.data.meshes.new(name)
    n=len(vs)
    data.vertices.add(n)
    data.vertices.foreach_set('co',np.ascontiguousarray(vs,dtype='f').ravel())
    data.loops.add(n)
    data.loops.foreach_set('vertex_index',np.arange(n,dtype='i'))
    data.polygons.add(n//3)
    data.polygons.foreach_set('loop_start',np.arange(0,n,3,dtype='i'))
    for mat in mats: data.materials.append(mat)
    data.polygons.foreach_set('material_index',mi)
    data.update()
    obj=bpy.data.objects.new(name,data)
    sc.collection.objects.link(obj)
    return obj
def body(path):
    parts=[]; indices=[]
    model,_,kit=path.stem.partition('_')
    paths=['assets/'+model+'/body.mesh']
    if kit: paths.append('assets/fleet/'+kit+'.mesh')
    for mesh_path in paths:
      with open(mesh_path) as f:
        for header in f:
            if not header.strip(): continue
            _,key,count=header.split()
            n=int(count)
            col=1 if key.endswith('_paint') else 2 if 'paint_dark' in key else 5 if 'glass' in key else 4 if 'light' in key else 3 if 'metal' in key or 'steel' in key else 0
            indices.append(np.full(n,col,dtype='i'))
            parts.append(np.loadtxt(f,dtype='f',usecols=(0,1,2),max_rows=n*3))
    return np.vstack(parts),np.concatenate(indices)
files=sorted(folder.glob('*.xyz'))
def draw(prefix,direction):
    for page in range(0,len(files),3):
        objs=[]
        for row,path in enumerate(files[page:page+3]):
            rest,mi=body(path)
            bent=np.fromfile(path,dtype='<f4').reshape(-1,3)
            assert bent.shape==rest.shape
            y=2.28-row*2.65
            objs.append(label(path.stem.replace('_',' ').upper(),-5.18,y-1.10))
            look=Vector(direction).normalized()
            right=Vector((0,1,0)).cross(look).normalized()
            rot=np.array([right,look.cross(right),look],dtype='f')
            a=rest@rot.T
            low,high=a.min(axis=0),a.max(axis=0)
            scale=min(4.95/(high[0]-low[0]),2.02/(high[1]-low[1]))
            for points,x in [(a,-2.66),(bent@rot.T,2.66)]:
                obj=mesh(path.stem,(points-.5*(low+high))*scale,mi)
                obj.location=(x,y+.12,0)
                objs.append(obj)
        sc.render.filepath=str(folder/(prefix+'_%02d.png'%(page//3+1)))
        bpy.ops.render.render(write_still=True)
        for obj in objs:
            data=obj.data
            bpy.data.objects.remove(obj,do_unlink=True)
            if isinstance(data,bpy.types.Mesh): bpy.data.meshes.remove(data)

draw("fleet",(.56,.36,-1))
draw("side",(1,.07,-.09))
pages=[]
nav=[]
for page in range(0,len(files),3):
    number=page//3+1
    names=escape(" · ".join(path.stem.replace('_',' ').title() for path in files[page:page+3]))
    nav.append(f'<a href="#p{number}">{names}</a>')
    pages.append(f'<article id="p{number}"><h2>{names}</h2><img class="front" alt="{names} schuin van voren" src="fleet_{number:02d}.png"><img class="side" alt="{names} opzij" src="side_{number:02d}.png"></article>')
report="""<!doctype html><html lang="nl"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Vibe · Botsproef</title><style>
body{background:#121820;color:#eef6ff;font:16px/1.6 system-ui;margin:auto;max-width:1220px;padding:4vw}
h1{font-size:clamp(28px,5vw,56px);line-height:1.04;margin:16px 0}p{max-width:75ch;color:#bacbdb}
a{color:#86dccc;padding:.4em 0;display:block}nav{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:.3em}
header{position:sticky;top:0;background:#121820;padding:18px 0;border-bottom:1px solid #53677c}
label{cursor:pointer;display:inline-block;margin-right:12px;padding:6px 15px;border-radius:20px;background:#354352}
input{position:absolute;opacity:0}input:checked+label{background:#86dccc;color:#121820}input:focus-visible+label{outline:2px solid white}
article{scroll-margin:90px}img{width:100%;border-radius:8px}.side,body:has(#side:checked) .front{display:none}body:has(#side:checked) .side{display:block}
small{letter-spacing:.16em;color:#86dccc}</style>
<small>VIBE &nbsp; / &nbsp; TECHNISCHE BEELDCONTROLE</small><h1>De carrosserie na de klap</h1>
<p>Elke auto rijdt met 100 km/u recht tegen dezelfde vaste wand. Links zie je de oorspronkelijke carrosserie. Rechts zie je de vervorming na 80 simulatiestappen. De schaal blijft per auto gelijk.</p>
<p>De referentiekleuren maken de vormen vergelijkbaar. Dit zijn afzonderlijke Blender-weergaven van de carrosserie. Wielen, afzonderlijke accessoires, losgeraakte delen, lokale schade-effecten en gamebelichting ontbreken.</p>
<nav>"""+''.join(nav)+"""</nav><header><input type="radio" name="view" id="front" checked><label for="front">Schuin van voren</label><input type="radio" name="view" id="side"><label for="side">Zijaanzicht</label></header>"""+''.join(pages)+'</html>'
(folder/'index.html').write_text(report,encoding='utf-8')
