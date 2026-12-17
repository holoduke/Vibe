"""Short textured crop for Zuri. Run after rebuilding her cast export.
Use her actual rest space, bone table and the cast's opaque hair material.
"""
from pathlib import Path
from math import sin, cos, pi, sqrt
from struct import unpack_from, pack
import numpy as np

OUT = Path(__file__).resolve().parents[2] / "assets/people_mh"
source = (OUT / "mh_zuri_head_lod0.qchar").read_bytes()
assert source[:4] == b"QCH1"
bones, vertices, _ = unpack_from("<3I", source, 4)
table = source[16:16+60*bones]
names = [table[i*60:i*60+32].split(b"\0")[0] for i in range(bones)]
joint = names.index(b"Head")
head = np.ndarray((vertices, 10), "<f4", source, 16+60*bones)
skin = head[np.floor(head[:, 6]/4)==16, :3].astype(float)
top = np.max(skin[:, 1])
eye = unpack_from("<3f", table, names.index(b"LeftEye")*60+36)[1]
scale = (top-eye) / .113
center = np.array([0., eye+.003*scale, -.015*scale])
axes = np.array([.094, .121, .119]) * scale


def bound(a):
    front = max(0., cos(a))
    back = max(0., -cos(a))
    return 1.48 - .53 * front**.7 + .85 * back**.78 + .09*sin(a*2.0)*front


def make(lod, n, rows):
    # A continuous cap, with a tucked edge under the hairline. Project the
    # scalp samples onto each angular patch to clear the original skin.
    points = [[0., top+.016*scale, center[2]]]
    triangles = []
    normed = (skin-center)/axes
    length = np.linalg.norm(normed,axis=1)
    dirs = normed / length[:,None]
    for j in range(1,rows+2):
        for i in range(n):
            a = 2*pi*i/n
            u = min(j/rows,1.)
            theta = u*bound(a)
            normal = np.array([sin(a)*sin(theta),cos(theta),-cos(a)*sin(theta)])
            close = length[dirs @ normal > .986]
            # Exclude ears and brow overhang from the silhouette.
            size = max(1., min(1.115, np.max(close,initial=0.)+.022))
            q = normal * 41
            rough = (.58*sin(q[0]+sin(q[2]))*cos(q[1])+.42*cos(q[2]*1.3+q[1]*.6))
            canopy = (1.-.82*u**6)*(.09 + .022*sin(7*a+4*theta)*sin(theta)**2)
            radius = size + canopy + (.042,.022,.005)[lod]*rough
            if j>rows:
                radius=.68
            points.append(center+axes*normal*radius)
            b = 1+(j-1)*n+i
            c = 1+(j-1)*n+(i+1)%n
            if j==1:
                triangles.append((0,b,c))
            else:
                triangles.extend(((b-n,b,c),(b-n,c,c-n)))
    p = np.array(points)
    f = np.array(triangles,dtype="<u4")
    def normals():
        a,b,c = p[f].transpose(1,0,2)
        return np.cross(b-a,c-a)
    if normals()[0,1]<0:
        f=f[:,::-1].copy()
    face_n=normals()
    assert np.min(np.linalg.norm(face_n,axis=1))>1.e-10
    v=np.zeros_like(p)
    for k in range(3):
        np.add.at(v,f[:,k],face_n)
    v/=np.linalg.norm(v,axis=1)[:,None]
    assert np.isfinite(v).all() and f.max()<len(p)
    with (OUT/f"mh_zuri_hair_lod{lod}.qchar").open("wb") as file:
        file.write(pack("<4s3I",b"QCH1",bones,len(p),f.size))
        file.write(table)
        for pos,norm in zip(p,v):
            file.write(pack("<8f8B",*pos,*norm,100.00032,.00748,joint,0,0,0,255,0,0,0))
        file.write(f.tobytes())
    print("Zuri",lod,len(p),"vertices",len(f),"triangles")


if __name__ == "__main__":
    for level,(n,rows) in enumerate(((112,38),(56,21),(24,10))):
        make(level,n,rows)
