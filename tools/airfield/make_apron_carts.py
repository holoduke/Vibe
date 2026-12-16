# Blender -b --python tools/airfield/make_apron_carts.py
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
import make_motor_pool as pool
from make_motor_pool import box, cyl, rod, plate, grip, Y, M, save

bounds = []
for i in range(3):
    x, y = -24.0 + 3.8*i, 56.0
    pool.pose = M.Translation((x, y, .04))
    bounds.append((x-1.42,.04,-y-.79,x+1.42,1.98,-y+.79))
    box('mp_steel',(0,0,.49),(2.8,1.56,.14))
    box('mp_yellow',(0,0,.58),(2.84,1.59,.055))
    for sign in (-1,1):
        for end in (-1,1):
            cyl('mp_rubber',(end*.94,sign*.67,.235),.235,.20,Y,24)
            cyl('mp_hub',(end*.94,sign*.67,.235),.137,.22,Y,20)
            cyl('mp_black',(end*.94,sign*.67,.235),.051,.235,Y,12)
            box('mp_steel',(end*1.35,sign*.73,1.27),(.055,.055,1.39))
            box('mp_red',(end*1.41,sign*.62,.5),(.03,.16,.07))
            rod('mp_hub',(end*1.35,-.73,1.24),(end*1.35,.73,1.24))
        rod('mp_steel',(1.37,sign*.47,.39),(2.41,0,.39),.035)
        for k in range(5):
            box('mp_white',(k*.54-1.08,sign*.785,.49),(.24,.014,.07))
    plate('mp_white',[(0,0,1.94,1.45,.82,.07),(0,0,2.01,1.45,.82,.07),(0,0,2.08,1.38,.73,.11)])
    for k in range(3):
        for row in range(2):
            for level in range(1+(k+row+i)%3):
                a, b, z = (k-1)*.84, (row-.5)*.64, .62+level*.38
                material = ('mp_canvas','mp_lens','mp_sage','mp_red','mp_black')[(k+row+i+level)%5]
                plate(material,[(a,b,z,.35,.245,.045),(a,b,z+.03,.38,.27,.055),
                                (a,b,z+.24,.38,.27,.055),(a,b,z+.27,.35,.245,.055)])
                grip((a,b,z+.27))
                box('mp_white',(a+.22,b,z+.135),(.048,.548,.278))
save('airfield','apron_carts',bounds)
