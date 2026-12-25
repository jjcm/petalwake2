"""Offline joint and erosion samples used by the game (Poly Haven, CC0).
Run once after surfaces.py. Index 0 follows Unreal's top-left UV origin.
All three scalar fields wrap. Keep each cell under 1 cm on the paving.
"""
import numpy as np
from pathlib import Path
from PIL import Image

root=Path(__file__).resolve().parents[2]
result=root/"Content/Valley/Court.pwv"

def samples(name):
    with Image.open(root/"Tools"/"Scans"/(name+".jpg")) as src:
        assert src.size==(2048,2048) and src.mode=="L"
        h=np.asarray(src)
    return np.rint(h.reshape(256,8,256,8).mean(axis=(1,3))).astype("u1")

fields=np.stack([samples("CourtDisplacement"),samples("CourtAO"),samples("CobbleDisplacement")],axis=-1)
assert fields.shape==(256,256,3)
result.write_bytes(fields.tobytes())
print(result,fields.nbytes)

# Keep the little banks of loose gravel under both wheels in register
# with the albedo and normal map. One byte per sample, tiled at 2.1 m.
result=root/"Content/Valley/Loam.pwv"
relief=samples("LoamDisplacement")
result.write_bytes(relief.tobytes())
print(result,relief.nbytes,np.percentile(relief,[5,50,95]))
