"""Blender background script for the west anchor store windows at Kestrel Court."""
from pathlib import Path
src=Path(__file__).parents[1]/'airfield'/'make_airfield.py'
exec(compile(src.read_text(encoding="utf8").split('\nrunway()\n')[0],str(src),'exec'))
for y,title,rows in [(31.65,'DAILY',('07:00','22:00')),(38.35,'LOCAL',('FARM','FRESH'))]:
    box('bronze_p',(-43.98,y-.93,1.20),(-43.89,y+.93,3.04))
    box('panel_k',(-43.89,y-.88,1.25),(-43.86,y+.88,2.99))
    text('sign_y_d',title,.29,(-43.84,y,2.56),'E',depth=.005)
    for k,line in enumerate(rows):
        text('sign_w_d',line,.45,(-43.84,y,2.04-.49*k),'E',depth=.006)
    for z in (2.43,1.39): box('bronze_p',(-43.86,y-.63,z),(-43.84,y+.63,z+.02))
    # Orchard crates behind the glass. Stagger fruit instead of repeating a solid top.
    for j in range(3):
        m=y+(j-1)*.63
        h=.65+.11*j
        for n in range(4):
            box('bronze_p',(-44.71,m-.3,.2+n*(h-.2)/4),(-44.15,m+.3,.2+(n+1)*(h-.2)/4-.012))
        for dx in (-44.69,-44.18):
            for dy in (m-.27,m+.27): box('green',(dx-.02,dy-.02,.2),(dx+.02,dy+.02,h))
        box('green',(-44.66,m-.27,h),(-44.18,m+.27,h+.015))
        for a in range(4):
            for b in range(4):
                x=-44.61+a*.125
                yy=m+(b-1.5)*.136
                ball('fruit'+str(j),(x,yy,h+.064+RNG.random()*.018),.061,sz=.96,seg=10,rings=6)
                cyl('green',(x,yy,h+.118),(x+.012,yy,h+.152),.004,5)
for y in (32.78,37.22):
    box('bronze_p',(-44.10,y-.045,.2),(-43.9,y+.045,4.2))
    box('steel_w',(-43.9,y-.015,.2),(-43.89,y+.015,4.2))
with (Path(OUT).parent/'mall'/'bigbarn.mesh').open('w',newline='\n') as f:
    for name,vertices in G.items():
        f.write('mesh iW.%s %d\n'%(name,len(vertices)//3))
        for p,n,uv in vertices:
            f.write('%.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f\n'%(p.x,p.z,-p.y,n.x,n.z,-n.y,*uv))
