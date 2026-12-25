"""Physical key bindings and end-to-end approach cases for the packaged game.

The same timeline is replayed at four update rates. Time codes below are
30 Hz ticks so even the shortest key press is identical in wall time.
"""

import math
from dataclasses import replace


def cases(hz, Shot, studies):
    if hz not in (30, 60, 120, 240):
        raise ValueError("Expected a 30, 60, 120 or 240 Hz clock")
    out = {}
    scale = hz // 30

    def record(name, shot, keys, duration):
        if name in out:
            raise ValueError(name)
        changes = (p.split(":") for p in keys.split("|"))
        held = "|".join(f"{int(f) * scale}:@{k}" for f, k in changes)
        out[name] = replace(shot, warmup=1, frames=scale * duration - 1, inputs=held)

    # Each case uses the same directional mapping as a real key event.
    clear = Shot(0, 0, 1000, 0, 0, 26, ui=14)
    record("forward", replace(clear, velocity=0), "0:_|75:_Q", 111)
    for key in ("A", "D"):
        record("yaw" + key, clear, "0:_|15:_" + key + "|45:_", 90)
    record("cancel", clear, "0:_WSAD", 93)
    for key in ("W", "S"):
        for name, ticks in (("tap", 1), ("trim", 9), ("hold", 54)):
            record(name + key, clear, f"0:_|15:_{key}|{15 + ticks}:_", 143)
    walk = Shot(z=0.9, ui=27)
    record("ground", walk, "0:|10:W|50:|73:S|113:", 138)
    record("run", walk, "0:|11:WB|113:W|140:", 165)
    record("porch", Shot(ui=13), "0:WB|31:_", 119)
    record("vault", walk, "0:|11:_", 92)
    record("canter", walk, "0:|4:WB|24:_B|59:_", 110)
    for name, speed, height in (("step", 0, 1.24), ("hop", 7, 1.65), ("stride", 10, 1.22)):
        record(name, Shot(z=height, velocity=speed, ui=14), "0:I|40:", 92)
    record("braked", Shot(z=1.82, velocity=26, ui=14), "0:QI|49:|95:_|105:", 159)
    record("drift", Shot(z=1.82, velocity=26, ui=14), "0:_I|40:", 242)
    for name, speed in (("roll", 20), ("spill", 48)):
        record(name, Shot(611, 296, 1.15, 1, -24, speed, ui=14), "0:I|99:", 253)
    out["gather"] = studies(f"recovery{hz}")[0]

    # The same pilot and ground with three different decisions.
    high = Shot(z=65, velocity=63, ui=14)
    record("dive", high, "0:BW|72:", 308)
    record("pull-up", high, "0:BW|29:QS|67:", 143)
    record("shallow", high, "0:BW|20:B", 116)
    course = math.radians(46)
    home = Shot(477 - 107 * math.cos(course), 426 - 107 * math.sin(course), 2.2, 1, 46, 63, ui=14)
    record("building", home, "0:B|73:Q|116:", 318)
    record("stop-short", home, "0:B|27:Q", 116)

    slopes = studies("headwalls")
    for name, index in (("cliff", 0), ("bank", 15), ("shoulder", 10), ("ledge", 53)):
        ridge = replace(slopes[index], ui=14, steer=0, lift=0, delay=0, velocity=63)
        if name == "cliff":
            # Aim at the exposed face, the near rib, then its toe
            # ("outcrop" below). Only the high line clears the rib.
            record("cliff", replace(ridge, z=36), "0:B|93:Q", 317)
            record("rib", replace(ridge, z=6), "0:B|93:Q", 317)
        else:
            record(name, ridge, "0:B|93:Q", 317)
    record("outcrop", replace(slopes[0], ui=14, steer=0, lift=0, delay=0, velocity=63), "0:B|93:Q", 317)
    # Return to the height follower over open water. Include the first
    # whole tick that earns a glide, even on an uneven frame boundary.
    level = Shot(1516, 133, 5.0, 1, 0, 26, ui=14)
    for key in ("W", "S"):
        for tag, scene, ticks in (
            ("trim", level, 3 * scale),
            ("edge", level, math.ceil(0.177 * hz)),
            ("coast", level, 8 * scale),
            ("long", level, 10 * scale),
            ("air", clear, 8 * scale),
        ):
            up = 15 * scale + ticks
            out["release-" + tag + key] = replace(
                scene,
                warmup=1,
                frames=3 * hz - 1,
                inputs=f"0:@_|{15 * scale}:@_{key}|{up}:@_",
            )
    return out
