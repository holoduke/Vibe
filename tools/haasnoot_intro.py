# Blender 5.3, background mode. Camera faces the dial along -Z.
import bpy, math, random, sys
from pathlib import Path
from mathutils import Vector
from math import sin,cos,pi
out=Path('build/haasnoot')
out.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
s=bpy.context.scene
s.render.engine='CYCLES'
s.cycles.samples=16
s.cycles.use_denoising=True
s.cycles.max_bounces=2
s.cycles.diffuse_bounces=0
s.cycles.use_adaptive_sampling=False
s.render.use_persistent_data=True
s.render.resolution_x,s.render.resolution_y=1536,640
s.render.resolution_percentage=100
s.render.fps=24
s.render.image_settings.file_format='JPEG'
s.render.image_settings.quality=94
s.render.threads_mode='FIXED'
s.render.threads=14
s.world=bpy.data.worlds.new('Midnight')
s.world.color=(.002,.005,.012)
s.view_settings.view_transform='AgX'
s.view_settings.look='AgX - Medium High Contrast'
def put(ob):
    s.collection.objects.link(ob)
    return ob
def empty(name):
    return put(bpy.data.objects.new(name,None))
def metal(name,color,glow=0,rough=.25):
    m=bpy.data.materials.new(name)
    m.use_nodes=True
    p=m.node_tree.nodes.get('Principled BSDF').inputs
    for key,v in [('Base Color',(*color,1)),('Metallic',.87),('Roughness',rough),('Emission Color',(*color,1)),('Emission Strength',glow)]:p[key].default_value=v
    return m
gold=metal('Champagne',(.96,.54,.19),.17)
silver=metal('Electrum',(1,.8,.49),.72)
light=metal('Corona',(1,.59,.22),5)
blue=metal('Sapphire',(.015,.18,.28),.32)
star=metal('Ice',(.35,.76,1),2)
def torus(parent,r,t,z,m):
    bpy.ops.mesh.primitive_torus_add(major_radius=r,minor_radius=t,major_segments=192,minor_segments=12)
    ob=bpy.context.object
    ob.parent=parent
    ob.location.z=z
    ob.data.materials.append(m)
    for f in ob.data.polygons:f.use_smooth=True
    return ob
rings=[empty('Orbit '+str(i)) for i in range(3)]
for i,r in enumerate(rings):
    torus(r,1.08+i*.129,.018 if i!=1 else .027,0,gold)
    torus(r,1.035+i*.129,.004,0,silver if i!=1 else light)
for k in range(72):
    t=k*pi/36
    bpy.ops.mesh.primitive_cube_add(size=1)
    o=bpy.context.object
    o.parent=rings[2]
    o.location=(1.385*cos(t),1.385*sin(t),0)
    o.scale=(.108 if k%6==0 else .039,.012 if k%6 else .021,.022)
    o.rotation_euler.z=t
    o.data.materials.append(silver if k%6 else gold)
for k in range(3):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=.046,segments=32,ring_count=16)
    o=bpy.context.object
    o.parent=rings[k]
    t=[.94,3.8,2.38][k]
    o.location=((1.08+.129*k)*cos(t),(1.08+.129*k)*sin(t),0)
    o.data.materials.append(light)
def title(text,width,spacing,z,m):
    font=bpy.data.curves.new('Engraved '+text,'FONT')
    font.body=text
    font.align_x='CENTER'
    font.align_y='CENTER'
    font.space_character=spacing
    font.font=bpy.data.fonts.load('C:/Windows/Fonts/times.ttf',check_existing=True)
    font.bevel_depth=.006
    font.bevel_resolution=4
    font.extrude=.023
    font.resolution_u=16
    ob=put(bpy.data.objects.new(text,font))
    ob.data.materials.append(m)
    bpy.context.view_layer.update()
    ob.scale=(width/ob.dimensions.x,)*3
    ob.location.z=z
    return ob
mark=title('GH',1.64,.94,.18,gold)
name=title('GILLIS HAASNOOT',6.55,1.32,.08,silver)
# Soft falloff behind the instrument, unaffected by the key lights.
bpy.ops.mesh.primitive_plane_add(size=25,location=(0,0,-3))
plane=bpy.context.object
m=metal('Falloff',(0,0,0))
n=m.node_tree.nodes
l=m.node_tree.links
uv=n.new('ShaderNodeTexCoord')
dist=n.new('ShaderNodeVectorMath')
dist.operation='DISTANCE'
dist.inputs[1].default_value=(.5,.51,0)
l.new(uv.outputs['UV'],dist.inputs[0])
ramp=n.new('ShaderNodeValToRGB')
ramp.color_ramp.elements[0].color=(.011,.089,.147,1)
ramp.color_ramp.elements[1].position=.29
ramp.color_ramp.elements[1].color=(.0005,.001,.004,1)
ramp.color_ramp.elements.new(.15).color=(.002,.013,.028,1)
l.new(dist.outputs['Value'],ramp.inputs[0])
em=n.new('ShaderNodeEmission')
l.new(ramp.outputs[0],em.inputs[0])
l.new(em.outputs[0],n.get('Material Output').inputs[0])
plane.data.materials.append(m)
dust=empty('Dust')
rand=random.Random(44)
for i in range(305):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1,radius=.002+.011*rand.random()**4)
    o=bpy.context.object
    o.parent=dust
    o.location=(rand.uniform(-8,8),rand.uniform(-4,4),rand.uniform(-2.8,-1.47))
    o.data.materials.append(star if i%4 else light)
def area(col,watts,xyz):
    a=bpy.data.lights.new('Softbox','AREA')
    a.energy=watts
    a.shape='RECTANGLE'
    a.size=5
    a.size_y=.7
    a.color=col
    o=put(bpy.data.objects.new('Softbox',a))
    o.location=xyz
    o.rotation_euler=(-o.location).to_track_quat('-Z','Y').to_euler()
    return o
key=area((1,.81,.56),430,(-3,2,4))
area((.24,.63,1),550,(2,1,-1.9))
area((1,.6,.34),150,(2,-2.8,4))
cam=put(bpy.data.objects.new('Camera',bpy.data.cameras.new('Camera')))
s.camera=cam
cam.data.lens=55
def ease(t):
    x=max(0,min(1,t))
    return x*x*(3-2*x)
def draw(i):
    t=i/24
    q=1-ease(t/3.62)
    cam.location=(.32*q,-.18*q,16.9-12.31*q+.12*t)
    cam.rotation_euler.z=-.42*q
    key.location.x=4.4*sin(1.34*t+1)
    key.location.y=1.2+.67*cos(t*1.7)
    key.rotation_euler=(-key.location).to_track_quat('-Z','Y').to_euler()
    for j,r in enumerate(rings):
        f=1-ease((t-.18*j)/3.2)
        r.rotation_euler=(f*[1.45,-2.2,2.7][j],f*[3.55,1.29,-1.12][j],f*(j+1)*1.61+(j*.11))
        r.location.y=.435*(1-q)
    mark.rotation_euler.y=1.57*(1-ease((t-.92)/2.37))
    mark.location.y=.456*(1-q)
    name.location.y=-1.52-.26*(1-ease((t-2.46)/1.44))
    name.rotation_euler.x=-1.57*(1-ease((t-2.53)/1.3))
    name.hide_render=t<2.53
    for ob in (mark,name): ob.hide_render=t<(.82 if ob==mark else 2.53)
    dust.rotation_euler.z=.037*t
    s.render.filepath=str((out/('%03d.jpg'%i)).resolve())
    bpy.ops.render.render(write_still=True)
frames=range(132) if 'movie' in sys.argv else [98,36]
for i in frames:draw(i)

