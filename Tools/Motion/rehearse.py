"""Extra training samples for the joint reader.

AnyMove's broad uniform joint distribution is useful for generalization, but very few
such poses have both shoe soles on the floor, or the hindquarters of a bracing cat low.
Mix in near-bind, compressed and weight-bearing samples. These rotations are synthetic
image augmentation only. The game's animation curves come from the filmed sequences.
"""
import math
from pathlib import Path

import numpy as np


def biased(sample, bounds, rng):
    p = sample(rng)
    cat = "tarsal_L" in p
    kind = rng.random()
    if kind < .34:
        return p
    for k in p:
        p[k] *= rng.uniform(.05,.36)

    def add(k, a=0, b=0, c=0):
        p[k] = np.clip(p[k]+np.deg2rad([a,b,c]), bounds[k][:,0], bounds[k][:,1])

    u = rng.uniform
    if cat:
        strength = u(0,1)
        pitch = u(-9,15)
        add("pelvis", pitch, u(-5,5), u(-8,8))
        add("spine", u(-5,12)-pitch*.6)
        add("cervical", u(-36,27))
        add("nape", u(-24,24))
        add("skull",u(-32,26),u(-9,9),u(-43,43))
        add("tail1",u(-31,70),0,u(-45,45))
        for j in range(2,6):
            add("tail"+str(j),u(-22,21),0,u(-22,22))
        for s,sign in [("_L",1),("_R",-1)]:
            delta = sign*u(-13,13)
            f = strength*u(.6,1.3)
            add("upperarm"+s,f*47+delta)
            add("forearm"+s,-85*f)
            add("carpal"+s,23*f+u(-16,16))
            add("thigh"+s,-f*45-delta)
            add("shin"+s,f*61)
            add("tarsal"+s,-46*f)
    else:
        lean = u(-6,18)
        add("pelvis",lean*.35,u(-12,12),u(-8,8))
        add("spine",lean*.35,u(-11,11),u(-8,8))
        add("torso",lean*.3,u(-16,16),u(-6,6))
        add("nape",u(-15,12))
        add("skull",u(-19,27),u(-26,26),u(-12,12))
        bend = u(0,17)
        spread = u(-32,59)
        reach = u(-71,-4)
        for s,sign in [("_L",1),("_R",-1)]:
            if kind < .78:
                # Planted, with bent elbows or arms hanging down.
                add("thigh"+s,-bend+u(-4,4)-lean*.35,0,u(-4,4))
                add("shin"+s,2*bend)
                add("hpaw"+s,-bend)
                f = u(-55,18) if kind < .57 else reach+u(-12,12)
                add("upperarm"+s,f,sign*u(-31,42),sign*u(-22,10))
                add("forearm"+s,u(-118,-5) if kind < .57 else u(-75,0))
            else:
                # Long and short strides, on both sides of neutral.
                add("thigh"+s,-22+spread*sign,u(-7,7),u(-6,6))
                add("shin"+s,u(1,96))
                add("hpaw"+s,u(-20,33))
                add("upperarm"+s, -spread*sign, sign*u(-14,36),sign*u(-9,8))
                add("forearm"+s,u(-102,-8))
            add("hand"+s,u(-29,28),u(-34,32),u(-22,21))
    return p


# Run the pinned upstream renderer with its own camera calibration and pose labels.
# Keep the source checkout unchanged. Stop on a version with a different sampler.
source = Path("blender/render_dataset.py").resolve()
text = source.read_text()
assert text.count("pose = sample_pose(rng)") == 1 and "common.studio(scene, samples=16)" in text
text = text.replace("pose = sample_pose(rng)", "pose = biased(sample_pose, lim, rng)")
text = text.replace("common.studio(scene, samples=16)",
                    "common.studio(scene, samples=8)\nscene.render.use_persistent_data = True\nscene.cycles.use_denoising = False")
text = text.replace("rng.uniform(-0.25, 0.25)", "rng.uniform(-0.12, 0.12)")
text = text.replace("rng.uniform(0.05, 0.45)", "rng.uniform(0.02, 0.18)")
exec(compile(text, str(source), "exec"), {"__file__":str(source), "biased":biased})
