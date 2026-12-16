"""Paint coverage atlas for the hotel. Units are metres at 64 texels/m.
Top strip repeats over each pair of bays. The lower panel is the east gate.
The asphalt colour map stores inverse coverage in its unused alpha channel.
"""
import math
import os
import struct
import zlib


def paint_atlas(path):
    import numpy as np
    # Analytic, antialiased strokes. Leave margins between the two islands.
    x,y = np.meshgrid((np.arange(1024,dtype=np.float32)+.5)/64,
                      (np.arange(1024,dtype=np.float32)+.5)/64)
    paint = np.zeros_like(x)
    def line(x0,y0,x1,y1,w=.12):
        dx,dy = x1-x0,y1-y0
        t = np.clip(((x-x0)*dx+(y-y0)*dy)/(dx*dx+dy*dy),0.,1.)
        dist = np.hypot(x-x0-dx*t,y-y0-dy*t)
        np.maximum(paint,np.clip(.5+64*(.5*w-dist),0,1),out=paint)
    line(8,.32,8,3.68)
    line(3,2,13,2)
    # Gate: x = 90..104, z = -5..5. IN on the north side.
    line(12.95,9,12.95,13.94,.30)
    def letter(x0,y0,pts):
        for (u,v),(s,t) in zip(pts,pts[1:]):
            line(x0+u,y0+v,x0+s,y0+t,.17)
    letter(7.28,5.75,[(0,0),(0,1.14)])
    letter(7.88,5.75,[(0,1.14),(0,0),(.86,1.14),(.86,0)])
    letter(6.39,10.92,[(.42+.42*math.cos(i*math.pi/10),.57+.57*math.sin(i*math.pi/10)) for i in range(21)])
    letter(7.6,10.92,[(0,0),(0,.86),(.08,1.04),(.24,1.14),(.56,1.14),(.72,1.04),(.8,.86),(.8,0)])
    letter(8.76,10.92,[(0,0),(.9,0)])
    letter(9.21,10.92,[(0,0),(0,1.14)])
    # Linear coverage, no colour management or vertical flip on export.
    def chunk(tag, data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
    scan = b''.join(b'\0'+row.tobytes() for row in np.rint(255*paint).astype(np.uint8))
    with open(path,'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',1024,1024,8,0,0,0,0)))
        f.write(chunk(b'IDAT',zlib.compress(scan,9))+chunk(b'IEND',b''))


def parking_uv(vertices):
    # Tag the top face with a whole number of 3 m asphalt repeats.
    for i,(p,n,uv) in enumerate(vertices):
        if n.z>.99:
            vertices[i] = p,n,(1536.+p.x,-p.y)
