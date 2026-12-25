"""Print station measurements in each normalized prop's local coordinates."""
import sys
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parent))
import bench
np.set_printoptions(precision=3, suppress=True)
for name in ["FlowerCart","BakersDoor"]:
    objs,meta=bench.asset(Path(__file__).parent, "Hunyuan", name)
    p=np.vstack([bench.verts(o) for o in objs])
    x,y,z=p.T
    if name=="FlowerCart":
        for begin,end in [(-1.5,-1.18), (-1.18,-.8),(-.8,-.56),(-.56,.0),(.0,.56),(.56,.92),(.92,1.5)]:
            q=p[(x>=begin)&(x<end)]
            print("Station",begin,end,q.min(axis=0),q.max(axis=0))
        for side in [-1,1]:
            for subset in [x<-1.,(x>0)&(side*y>.46),(x>0)&(side*y<.42)]:
                q=p[subset&(side*y>0)]
                print("Bottom",q[q[:,2].argmin()],"Top",q[q[:,2].argmax()])
        for height in [.7,.85,1.,1.1,1.18,1.28]:
            q=p[(abs(z-height)<.05)&(abs(y)<.53)]
            if len(q): print("Tray",height,q.min(axis=0),q.max(axis=0))
    else:
        for height in [.06,.39,1.1,1.48,2.06,2.42,2.61]:
            q=p[(abs(z-height)<.03)&(abs(x)<.41)]
            if len(q): print("Panel",height,q.min(axis=0),q.max(axis=0))
