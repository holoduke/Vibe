# Shared Blender details. Load after tools/beach/beach_lib.py.
def solid(m,a,b):
    box(m,a,b)
    BOX(a,b)

def letters(body,x,y,z,size):
    data=bpy.data.curves.new('type','FONT')
    data.body=body
    data.align_x='CENTER'
    data.align_y='CENTER'
    data.size=size
    data.extrude=.016
    obj=bpy.data.objects.new('type',data)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.update()
    mesh=obj.to_mesh()
    mesh.calc_loop_triangles()
    for t in mesh.loop_triangles:
        verts=[mesh.vertices[i].co for i in t.vertices]
        tri('ivory',*((x+v.x,y-v.z,z+v.y) for v in verts))
    obj.to_mesh_clear()
    bpy.data.objects.remove(obj,do_unlink=True)
