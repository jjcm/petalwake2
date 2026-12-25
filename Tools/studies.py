"""Generate camera cuts for the optional, offscreen -Study pass.
The first 20 frames of each cut allow state & temporal history to settle.
Each cut then runs the same controls, motion, lens and simulation as the game.
"""

from pathlib import Path
from dataclasses import dataclass, astuple, fields, replace
import math
import random
import sys
import csv


# Indices in the full-power ridge study, including the shore lip,
# a narrow shelf for Pip and the runout above a steep drop.
NARROW_APPROACHES = (152, 37, 183, 49, 129, 44, 153, 173)


@dataclass
class Shot:
    x: float = -680
    y: float = -280
    z: float = 2.2
    agl: int = 1
    direction: float = 15.54
    velocity: float = 0
    zoom: float = 1
    steer: float = 0
    lift: float = 0
    rush: int = 0
    delay: int = 0
    bearing: float = 0
    tilt: float = -7
    distance: float = 0
    height: float = 0.3
    lens: float = 61
    swing: float = 0
    ui: int = 0
    warmup: int = 20
    frames: int = 1
    target: int = 0
    layers: int = 7
    # Optional held controls at named frames. Prefix each group with @ for
    # physical WASD, _ Space, Q brake. B = Shift, I = interact. Without @
    # the old action script remains stable (W forward, S brake, U climb
    # or mount, Q dive). Mouse drags can carry two deltas per frame.
    inputs: str = ""
    omit: int = 0
    fixed_heading: int = 0


def walking_route(path):
    """Preserve the footprint of a route designed for the original 2.28 m/s walk."""
    t = 0
    result = [path[0]]
    for (a, controls), (b, new) in zip(path, path[1:]):
        pace = 2.28 / 1.2 if "B" not in controls and set(controls) & set("WASD") else 1.
        t += round((b-a)*pace)
        result.append((t, new))
    return result


ARCH_BEARING = 5.0
ARCH_CENTER = (1110.0, -29.0)


def channel(u, v, h):
    angle = math.radians(ARCH_BEARING)
    a, b = math.cos(angle), math.sin(angle)
    return ARCH_CENTER[0] + a * v - b * u, ARCH_CENTER[1] + b * v + a * u, h


if __package__:
    from .Motion.stage import STUDIES, sequence as cast_sequence
else:
    from Motion.stage import STUDIES, sequence as cast_sequence


# Walk up to the fallen broom from either end on three distinct banks.
# The return passes include a long pause alongside the shaft, where
# the rider and Pip may settle on opposite sides.
PICKUPS = ((5, 278), (9, 325), (13, 293), (5, 742), (9, 829), (13, 757))


def pickups(rate):
    if rate not in (30, 60, 120, 240):
        raise ValueError("Unsupported recovery clock")
    field = studies("settle120")
    scale = rate // 30
    result = []
    for index, when in PICKUPS:
        events = [(24, "_I"), (154, "W"), (336, ""), (720, "W"), (804, ""),
                  (when, "_"), (when + 8, "")]
        keys = "|".join(f"{t * scale}:@{k}" for t, k in sorted(events) if t <= when + 8)
        result.append(replace(field[index], inputs=keys, frames=scale * (when + 58) - 1))
    return result


def running_steps(rate):
    """Physical keys. Timings in sixtieths, including several different stopping phases."""
    out = []
    balcony = Shot(ui=13)
    meadow = Shot(143, 240, .9, 1, -19, ui=27)

    def take(spot, length, *changes):
        def tick(frame):
            return round(frame * rate / 60)

        keys = "|".join(f"{tick(frame)}:@{key}" for frame, key in ((0, ""), *changes))
        out.append(replace(spot, warmup=1, frames=tick(length) - 1, inputs=keys))

    take(balcony, 137, (9, "WB"), (93, ""))
    take(meadow, 420, (9, "WB"), (369, ""))
    take(meadow, 372, (6, "W"), (79, "WB"), (233, "W"), (324, ""))
    take(meadow, 236, (16, "WB"), (66, "WBD"), (90, "BD"), (122, "BSD"), (156, "BW"), (192, ""))
    for frame in (71, 78, 85, 92):
        take(meadow, 139, (9, "WB"), (frame, ""))
    # Reverse the long downhill run, then break up the start, last step and turns.
    take(replace(meadow, x=170.076, y=230.677, direction=161), 420, (9, "WB"), (369, ""))
    take(meadow, 172, (10, "WB"), (12, ""), (34, "WB"), (39, ""),
         (68, "WB"), (77, ""), (112, "WB"), (126, ""))
    take(meadow, 216, (12, "WB"), (48, ""), (56, "WB"), (102, ""),
         (108, "WB"), (120, "W"), (142, "WB"), (170, ""))
    take(meadow, 227, (12, "SB"), (47, "SAB"), (58, "AB"), (75, ""),
         (110, "DB"), (148, "WB"), (174, ""))
    return out


def studies(subject):
    if subject in ("strides30", "strides60", "strides120", "strides240"):
        return running_steps(int(subject[7:]))
    if subject.startswith("narrows"):
        # Between display rates, the swept saddle must still be able
        # to skim a low rock with a much steeper cliff behind it.
        if __package__:
            from .Motion.stage import retime
        else:
            from Motion.stage import retime
        shots = studies("ridges30")
        return [retime(shots[j], int(subject[7:])) for j in NARROW_APPROACHES]
    if subject in ("ridges30", "ridges60", "ridges120", "ridges240"):
        if __package__:
            from .Motion.stage import retime
        else:
            from Motion.stage import retime
        # Use the normal game inputs and keep following Lark after
        # impact. "headwalls" also serves a flight-only camera test.
        hz = int(subject[6:])
        return [retime(replace(s, ui=14, steer=0, lift=0, delay=0, velocity=63,
                               inputs="0:@B|93:@Q", rush=1, warmup=1, frames=393), hz)
                for s in studies("headwalls")]
    if subject.startswith("pickup"):
        return pickups(int(subject[6:]))
    if subject.startswith("arrivals"):
        if __package__:
            from .arrivals import cases
        else:
            from arrivals import cases
        return list(cases(int(subject[8:]), Shot, studies).values())
    if subject in ("canopyfilm", "canopyspeeds") or subject.startswith(("treetops", "lenssurvey")):
        if __package__:
            from .treetops import runs
        else:
            from treetops import runs
        return runs(subject, Shot)
    if subject == "firstlight":
        if __package__:
            from .Motion.morning import tour
            from .Motion.stage import retime
        else:
            from Motion.morning import tour
            from Motion.stage import retime
        return tour(studies, retime)
    if subject == "stonebanks":
        return studies("rills")[:22] + studies("shorecasts")[:12] + studies("snow")[4:9]
    if subject.startswith("understory"):
        if __package__:
            from .Understory.stage import sequence
        else:
            from Understory.stage import sequence
        return sequence(subject, Shot)
    if subject in STUDIES:
        return cast_sequence(subject, Shot, studies)
    if subject in ("pillion", "padcheck", "fourpaws", "pawsidle", "trot"):
        # The same push into a headwind, double bank and hard brake from
        # each flank. The balcony shots check the hand and the petting arc.
        controls="0:S|35:W|63:B|105:BD|136:BA|165:B|180:S"
        seat = [
            Shot(-626,-309,156,1,19,0,ui=14, warmup=14,frames=222, inputs=controls,
                 distance=d, bearing=az, height=h, tilt=angle, lens=52)
            for az,d,h,angle in [(65,2.78,.294,-6),(-65,2.73,.237,-12)]]
        balcony = [
            Shot(ui=13, warmup=8, frames=95, distance=2.21, height=-.397, tilt=-8,
                 bearing=91, lens=55, inputs="18:K|19:|89:W"),
            Shot(ui=13, warmup=23, frames=77, distance=2.64, height=-.281, tilt=-13,
                 bearing=68, lens=63, inputs="29:W|87:"),
            replace(studies("ensemble")[3], warmup=185, frames=89,
                    distance=2.52, bearing=71, tilt=-14,height=.147),
        ]
        if subject=="pillion":
            return seat
        if subject=="trot":
            return balcony
        if subject=="pawsidle":
            return studies("pip")+studies("whiskers")
        if subject=="padcheck":
            return [replace(shot, warmup=t, frames=1) for shot in seat
                    for t in (18, 56, 82, 113, 149, 175, 199, 230)] + [
                        replace(shot, warmup=shot.warmup+j,frames=1) for shot in balcony
                        for j in (3,19,28,36,51,65)
                    ]
        return seat+balcony
    if subject == "couture":
        # From a walk on the balcony to a bank over the fjord. The first
        # shot uses the actual greeting camera, including the courtyard.
        return [
            Shot(ui=15, target=5, inputs="0:I|1:", warmup=32, frames=83),
            Shot(ui=13, warmup=16, frames=80, distance=2.53, height=.192,
                 bearing=-84, swing=32, tilt=-7, lens=53, inputs="27:W|80:"),
            Shot(-620,-312,107,1,14,0,bearing=-101,distance=2.61,height=.222,
                 tilt=-8,warmup=19,frames=115,swing=33,lens=58,
                 inputs="0:S|31:B|83:BA|114:B"),
            Shot(-628,-310,159,1,23,31, bearing=35,distance=2.83,height=.177,
                 tilt=-13,warmup=21,frames=146,swing=-53,lens=56,
                 inputs="0:B|38:BD|73:BA|99:B|119:S"),
            Shot(-628,-310,154,1,23,0,bearing=116,distance=2.114,height=.277,
                 tilt=-8,warmup=29,frames=125,swing=-39,lens=58,
                 inputs="0:S|38:B|81:BD|111:B|124:S"),
            Shot(-620,-312,98,1,17,38,bearing=-60,distance=2.54,height=.288,
                 tilt=-9,warmup=26,frames=107,swing=-22,lens=53,
                 inputs="0:B|53:S"),
        ]
    if subject in ("players", "voices", "salon"):
        actors = [6,0,2,4,1,3,5]
        shots = []
        for i in actors:
            home = i == 6
            start = 114 if home else 10
            move = "0:W|103:|" if home else ""
            hold = move+f"{start}:I|{start+1}:"
            base = Shot(ui=19, target=i, warmup=start, frames=154, inputs=hold,
                        bearing=-18 if home else -9, swing=22,
                        height=-.105, tilt=-4, distance=1.72, lens=60)
            if subject == "players":
                shots += [replace(base,frames=1,warmup=start+f,swing=0)
                          for f in (2,22,46,73,95,122,149)]
            elif subject == "salon":
                shots += [replace(base, distance=0., frames=139, ui=19)]
            else:
                shots.append(base)
        return shots
    if subject in ("passing","palms"):
        shots = []
        for target in (0,1,3,5):
            home = target == 0
            start = 184 if home else 86
            move = "0:W|105:|115:I|116:" if home else "10:I|11:"
            base = Shot(ui=13 if home else 15, target=target, warmup=start-19,
                        frames=70, inputs=move+f"|{start}:I|{start+1}:",
                        distance=2.81 if home else 2.72, bearing=63,
                        lens=66, tilt=-7, height=.25)
            if subject == "palms":
                shots += [replace(base, warmup=start+t, frames=1) for t in (-2,3,6,9,12,15,18,21,25,34)]
            else:
                shots.append(base)
        return shots
    if subject == "hemlines":
        flight = studies("millinery")[2]
        tests = []
        for t in (14, 60, 102, 137):
            for az, height, tilt in ((-117,.047,-12),(-61,.095,-9),(17,.19,-28),(125,.13,-12)):
                tests.append(replace(flight, warmup=t, frames=1, distance=1.9,
                                     height=height, tilt=tilt, bearing=az, lens=58))
        for t,az in ((13,-89),(61,-42),(65,158),(110,-56)):
            tests.append(Shot(ui=13,warmup=t,distance=2.17,height=-.14,bearing=az,
                              tilt=-19,lens=51,inputs="32:W|86:"))
        spill=studies("recovery30")[0]
        for t,az in ((27,-92),(42,-51),(57,97),(75,-93),(85,-56),(94,-105)):
            tests.append(replace(spill,warmup=t,frames=1,distance=2.12,height=-.313,
                                 bearing=az,tilt=-26,lens=61))
        return tests
    if subject.startswith("weavelab"):
        # Replay the same entrances, takeoffs, gusts and hard stops at
        # different clock rates. -WeaveProbe records every solver sample.
        rate = int(subject[len("weavelab"):] or 30)
        def scale(t):
            return round(float(t)*rate/30)
        def retime(shot):
            # The close side lens skims a rising ridge in the brake test.
            # Raise the eye for the geometry study without moving the rider.
            if shot.ui == 14 and shot.distance:
                shot = replace(shot, tilt=min(shot.tilt,-15))
            pulses = []
            for pulse in shot.inputs.split("|"):
                if pulse:
                    t, value = pulse.split(":",1)
                    pulses.append(str(scale(t))+":"+value)
            return replace(shot, warmup=scale(shot.warmup), frames=scale(shot.frames),
                           delay=scale(shot.delay), inputs="|".join(pulses))
        return [retime(s) for key in ("millinery","silk","ensemble","recovery")
                for s in studies(key)]
    if subject == "silklab":
        # Check every solver step but write only one image per camera.
        return studies("fitting")+[replace(s,warmup=s.frames+s.warmup-1,frames=1)
                                   for s in studies("silk")]
    if subject == "millinery":
        return [
            Shot(ui=15,target=5,inputs="0:I|1:",warmup=27,frames=97),
            Shot(ui=13,warmup=25,distance=1.68,height=.469,bearing=-120,tilt=-4,
                 swing=62,lens=51,frames=103),
            Shot(-620,-312,107,1,14,0,bearing=-91,distance=2.21,height=.252,tilt=-5,
                 warmup=18,frames=159,inputs="0:S|23:B|70:BA|93:BD|119:S"),
            Shot(-628,-310,168,1,19,7,bearing=43,distance=2.63,height=.334,tilt=-6,
                 warmup=21,frames=167,inputs="0:S|10:B|64:BD|87:BA|110:B|123:S")
        ]
    if subject == "fitting":
        return [studies("saltwind")[0],studies("saltwind")[1]] + [
            Shot(ui=13,warmup=t,distance=d,height=h,bearing=b,tilt=tilt,lens=lens)
            for t,d,h,b,tilt,lens in (
                (63,1.57,.494,-52,-4,49),(68,1.11,.374,-81,4,46),
                (75,1.49,.513,15,-13,48),(84,1.78,.41,131,-6,49),
                (39,2.967,.027,179,-4,57),(88,1.51,.617,213,1,46),
                (78,1.47,.449,-23,-7,48),(32,1.44,.578,64,2,51),
            )]+studies("packdetail")[3:]+[
                Shot(ui=13,warmup=t,inputs="0:W|28:BW",distance=1.686,height=.453,
                     bearing=b,tilt=-8,lens=49)
                for t,b in ((17,-45),(22,-97),(44,-72))
            ]
    if subject == "workshop":
        # Cold-start packet, the five other hand-offs, the satchel and the
        # new frontages. Keep the first frame of each toss in the check.
        return (studies("postbag")[::3]+studies("saltwind")+studies("packdetail")[1::3]+
                studies("woodwork")[:5]+studies("doorways")[::2]+studies("carving")[1::3])
    if subject == "bakery":
        return studies("saltwind")+studies("carving")+studies("doorways")+studies("packdetail")
    # 3 starts on the balcony, 4 on a flight with the next item already
    # collected, 5 at a sender's feet. Add ten to hide the overlay.
    # I is interact, E Escape, U mount or climb, < and > turn the walking camera.
    if subject in ("saltwind", "woodwork", "doorways", "villagewalk", "spokes", "carving", "orchard", "wheelruts", "tracks"):
        # Same approach as the first delivery film, then inspections from
        # outside the conversation camera. Bake no backgrounds into a shot.
        sites = [(-360,-191,15.54,-5.63,1.21),(126,245,41.9,-6.081,-2),
                 (477,426,27,-3.6,1.4),(826,308,-18,-4.04,5.698),
                 (1226,-213,-53,-2.101,-6.878),(-684,-876,-160,-5.474,0)]
        def view(i, dx, dy, z, angle, distance, lens=52, tilt=-7, **more):
            x,y,yaw,_,_ = sites[i]
            c,s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            return Shot(x+dx*c-dy*s, y+dx*s+dy*c,z,1,yaw+angle,
                        height=0, distance=distance, lens=lens, tilt=tilt,
                        ui=-4 if subject in ("carving","orchard","wheelruts","tracks") else -1, target=i, **more)
        if subject == "wheelruts":
            return [studies("saltwind")[2]] + [
                view(4,-6.092,-10.175,.215,-73,2.683,52,-19),
                view(4,-7.16,-10.1,.267,-35,4.26,56,-18),
                view(4,-7.42,-10.31,.084,9,2.951,57,-13),
                view(4,-8.84,-9.34,.11,2,7.92,61,-66),
                view(4,-7.427,-10.91,.083,-87,6.53,56,-41),
                view(4,-6.7,-10.94,.143,77,5.435,56,-31),
                view(4,-8.17,-10.91,.115,-54,2.476,50,-17),
                view(4,-3.37,-5.24,.256,-47,2.461,56,-13),
                view(4,-3.76,-5.8,.635,-19,4.235,50,-21),
                view(4,-6.355,-8.45,1.123,-25,11.,51,-24),
                view(0,-7.311,8.347,.721,64,5.516,56,-12),
                view(0,-8.563,7.379,.123,78,8.56,64,-59),
                view(0,-6.731,7.812,.204,64,2.363,51,-15),
                studies("saltwind")[0],
            ]
        if subject == "tracks":
            return [view(4,-6.61,-10.281,.392,-99,3.26,54,-17,swing=77,frames=142),
                    view(4,-7.723,-10.191,.151,14,5.335,56,-39,swing=-69,frames=104),
                    view(4,-3.415,-5.704,.431,-53,3.54,58,-17,swing=56,frames=89)]
        if subject == "carving":
            return [
                view(4,-3.358,-5.242,.444,b,1.389,54,-8) for b in (-15,55,117,-87)
            ]+[
                view(0,-5.97,.552,1.442,-22,1.287,51,-3),
                view(0,-6.,1.211,2.848,6,1.81,57,2),
                view(4,-2.433,-9.225,1.929,1,2.595,51,3),
                view(4,-2.426,-10.015,2.182,-24,1.199,49,0),
                view(4,-2.406,-8.583,1.41,14,1.341,49,-8),
            ]
        if subject == "orchard":
            return [view(4,-10.9,-11.831,3.3,b,12.13,59,-6) for b in (-15,-73,22)] + [
                view(4,-8.459,-9.179,3.434,-35,4.23,55,12),
                view(0,-9.67,9.71,3.211,34,9.67,58,-5),
            ]
        if subject == "saltwind":
            return [
                Shot(ui=5,target=5,inputs="12:I|13:",warmup=49),
                Shot(ui=15,target=5,inputs="12:I|13:",warmup=82),
                view(4,-6.1,-10.94,1.11,-69,5.1,55,-11),
                view(4,-2.91,-6.878,1.691,-8,7.18,53,-5),
                view(4,-5.5,-5.71,.23,-23,3.69,59,-18),
                view(4,-7.89,-9.68,.82,-36,12.81,60,-5),
            ]
        if subject == "spokes":
            return [
                view(4,-6.52,-10.94,.974,b,5.37,51,-9) for b in (-102,-66,-28,31,73,127,181)
            ] + [view(4,-6.11,-10.11,.751,-84,2.017,51,-6)]
        if subject == "doorways":
            return [view(i,x-.784,y,z,b,d,l,t) for i,(*_,x,y) in enumerate(sites)
                    for z,b,d,l,t in [(1.623,-12,7.37,53,-6),(2.891,23,16.57,60,-9)]]
        if subject == "villagewalk":
            return [
                Shot(ui=5,target=5,inputs="12:I|13:|146:I|147:",warmup=24,frames=159),
                view(4,-6.58,-10.94,1.113,-110,5.491,55,-8,swing=85,frames=135),
                view(4,-3.25,-6.878,1.458,-26,7.088,52,-7,swing=52,frames=120),
                view(4,-5.186,-5.817,.237,-24,3.971,54,-11,swing=35,frames=80),
            ]
        return [view(4,x,y,z,b,d,l,t) for x,y,z,b,d,l,t in [
            (-2.52,-6.896,1.635,6,4.9,55,-4),(-3.327,-6.926,.237,-26,2.308,59,-13),
            (-2.4,-9.206,1.756,20,3.119,64,-6),(-2.49,-6.881,3.478,-27,5.223,52,18),
            (-8.456,-4.64,.23,-14,2.79,58,-21),(-10.81,-1.726,1.62,-5,3.167,48,-7),
            (-9.1,-14.7,.74,-31,3.117,59,-4),(-6.736,-10.26,1.284,-52,2.476,51,-6),
        ]]
    if subject == "packdetail":
        return [Shot(ui=13,warmup=29,distance=1.343,height=.297,
                     bearing=b,tilt=-11,lens=49) for b in (-37,0,51)]+[
            Shot(ui=14, target=4, velocity=s, warmup=30, distance=d, height=.246,
                 bearing=b,tilt=tilt,lens=48,inputs="0:B" if s>31 else "")
            for b,tilt,d,s in [(18,-19,1.911,8),(-43,-12,1.862,26),(2,-18,2.084,35),
                               (63,-9,2.416,53),(-68,-12,2.22,54)]]
    if subject in ("ensemble", "ensemblemotion"):
        # Fixed takes for comparing the gait, exchange, take-off and wind
        # response between builds. Use identical movement, lens and timing.
        exchange = "0:W|108:|117:I|118:|213:I|214:|250:U|251:|282:W|323:B"
        shots = [
            Shot(ui=13, warmup=12, frames=87, inputs="23:W|77:", distance=3.66,
                 height=.04, bearing=86, tilt=-5, lens=58),
            Shot(ui=13, warmup=112, frames=138, inputs=exchange),
            Shot(ui=15, target=1, warmup=14, frames=133, inputs="23:I|24:|111:I|112:",
                 distance=2.68, bearing=65, tilt=-5, height=.257, lens=66),
            Shot(ui=13, warmup=238, frames=137, inputs=exchange),
            Shot(ui=14, warmup=25, frames=160, distance=2.374, height=.237,
                 bearing=64, tilt=-3, lens=57, inputs="46:W|68:B|117:BD|139:B|157:S"),
            Shot(ui=14, warmup=26, frames=140, distance=2.84, height=.216,
                 bearing=-76, tilt=-8, lens=53, inputs="24:B|68:BA|97:B|128:S"),
        ]
        if subject == "ensemble":
            return shots
        return [replace(shot, warmup=shot.warmup+i, frames=1) for shot in shots
                for i in (3,shot.frames//4,shot.frames//2,shot.frames*3//4,shot.frames-3)]
    if subject.startswith("hearthlab"):
        rate = int(subject[9:] or 30)
        # Timings in thirtieths. Walk in, visit alcoves, turn all the
        # way round by the walls and come back to the porch with Pip.
        enter = [(0,"W"), (32,"X"), (58,"W")]
        paths = [
            enter + [(138,""), (159,"K"), (160,""), (234,"Z"), (286,"W"), (381,"")],
            enter + [(153,"A"), (192,"W"), (221,"X"), (337,"")],
            enter + [(129,"D"), (165,"W"), (197,"Z"), (316,"")],
            enter + [(130,"A"), (205,""), (221,"X"), (333,"")],
            enter + [(120,"D"), (187,""), (196,"Z"), (308,"")],
            enter + [(167,"X"), (276,"")],
            enter + [(105,"WB"), (124,"WA"), (149,"Z"), (263,"")],
            enter + [(87,"X"), (196,"")],
            enter + [(93,"Z"), (204,"")],
            [(0,"W"),(32,"DB"),(64,""),(73,"AB"),(113,"")],
            [(0,"W"),(32,"DB"),(65,"SB"),(90,"W"),(141,"A"),(251,"")],
            [(0,"W"),(29,"D"),(122,""),(133,"K"),(134,""),(211,"A"),(300,"")],
        ]
        # Keep distances fixed after adopting the recorded walking pace.
        # Turn rates, Shift runs and all interaction times are unchanged.
        paths = [walking_route(path) for path in paths]
        return [Shot(ui=13, warmup=1, frames=(path[-1][0]+46)*rate//30-1,
                     inputs="|".join(f"{f*rate//30}:{keys}" for f,keys in path)) for path in paths]
    if subject == "hearth":
        laps = studies("hearthlab30")
        return [
            replace(laps[i], warmup=frame, frames=1)
            for i, frame in ((0,1),(0,89),(0,136),(0,161),(0,182),(0,235),(0,284),(0,351),(0,380),
                             (0,433),(0,471),(0,507),(1,336),(2,299),(3,364),(4,340),(5,312),(8,187))
        ]
    if subject == "hearthwalk":
        return [replace(studies("hearthlab30")[0], warmup=15, frames=572)]
    if subject == "folklore":
        # A view of the bedroom, kitchen and mementos on the shelf
        # before work and on returning home. Same inputs in each cut.
        return [
            Shot(ui=21, warmup=236, target=goal, frames=1, distance=range_m, height=height,
                 bearing=b, tilt=tilt, lens=lens, inputs="0:W|61:X|87:W|229:")
            for goal, range_m, height, b, tilt, lens in (
                (0, 3.09,.347,0,-9,77),(6,3.09,.347,0,-9,77),
                (6,3.69,.229,63,-14,63),(6,2.86,.319,-57,-7,67),
                (6,3.66,.489,119,-8,63),(6,4.142,.391,-121,-9,62),
            )
        ]
    if subject == "tight":
        laps = studies("hearthlab30")
        return [
            replace(laps[i], warmup=start, frames=length)
            for i, start, length in ((4,238,123),(5,239,136),(9,51,116),(11,303,186))
        ]
    if subject == "cottage":
        return [
            Shot(ui=13, warmup=21),
            Shot(ui=13, warmup=27, distance=13.2, bearing=81, tilt=-9, height=1.176, lens=52),
            Shot(ui=13, warmup=21, distance=3.3, bearing=148, tilt=-6, height=.06, lens=47),
            Shot(ui=13, warmup=27, distance=2.3, bearing=102, tilt=-11, height=-.541, lens=46),
            Shot(ui=13, warmup=37, distance=6.9, bearing=-6, tilt=-14, lens=63),
            Shot(ui=13, warmup=24, distance=8., bearing=144, tilt=-21, lens=58),
            Shot(ui=13, warmup=103, inputs="0:W|97:"),
            Shot(ui=13, warmup=139, inputs="0:W|97:|106:I|107:"),
            Shot(ui=13, warmup=161, inputs="0:W|97:|106:I|107:|147:I|148:"),
            *[Shot(ui=15, target=i, inputs="16:I|17:", warmup=44) for i in (1, 3, 5)],
        ]
    if subject == "contact":
        return [
            Shot(ui=3, warmup=28),
            Shot(ui=3, warmup=102, inputs="0:W|99:"),
            Shot(ui=13, warmup=62, distance=2.83, bearing=133, height=-.321, tilt=-16, lens=52),
            Shot(ui=13, warmup=99, distance=2.9, bearing=144, height=-.21, tilt=-11, lens=48),
            Shot(611, 296, 1.09, 1, -24, 58, ui=14, inputs="0:B|6:BI|52:|135:W", warmup=26, frames=117),
            Shot(611, 296, 1.09, 1, -24, 58, ui=14, distance=4.92, tilt=-19, bearing=-57, height=-.11,
                 inputs="0:B|6:BI|52:", warmup=34, frames=60),
        ]
    if subject == "balcony":
        return [Shot(ui=3, warmup=26, frames=330,
                     inputs="38:W|148:|159:I|160:|205:I|206:|240:U|242:|273:W")]
    if subject == "firstpost":
        return [Shot(ui=3, warmup=1, frames=470,
                     inputs="51:K|52:|141:W|247:|259:I|260:|320:I|321:|359:U|360:|393:W|427:B")]
    if subject in ("footsteps", "quietsteps"):
        # Give the remount bell time to fade and record a full
        # second of quiet flight after the longer recovery.
        recovery = [replace(s, frames=s.frames + 66) for s in studies("recovery30")]
        return studies("firstpost") + recovery + studies("land")[:1]
    if subject == "theshop":
        return [
            Shot(ui=3, warmup=warm, inputs="7:W|106:|111:I|112:|149:I|150:")
            for warm in (143,155,159,163,167,170,173)
        ] + [
            Shot(ui=5, target=t, inputs="12:I|13:|50:I|51:", warmup=warm)
            for t in (1,3,5) for warm in (42,56,60,64,68,72)
        ]
    if subject in ("portraits", "greetings"):
        return [
            Shot(ui=19, target=i, warmup=warm, frames=65 if subject == "portraits" else 110,
                 distance=.79 if subject == "portraits" else 0, height=.061, bearing=4, tilt=0,
                 lens=47, inputs=control)
            for i, warm, control in [(6, 134, "0:W|103:|109:I|110:")] + [
                (j, 38, "12:I|13:") for j in [0, 2, 4, 1, 3, 5]
            ]
        ]
    if subject == "cast":
        # The contact sheet uses single frames before the broader gestures
        # reach the lens. Keep the full acting and blink tests intact.
        pip, _, lark = studies("whiskers")
        tilda, briony, oren, rosa, anja, nils, kit = studies("portraits")

        def portrait(speaker, frame, height, bearing, lens=36):
            return replace(speaker, distance=1.146, lens=lens, tilt=-3, height=height,
                           bearing=bearing, warmup=frame, frames=1)

        # The order preserves the timing of Pip’s blink and Kit’s breath.
        return [
            portrait(tilda, 120, .078, 1),
            portrait(briony, 25, .071, 1),
            portrait(oren, 25, .070, -4),
            portrait(rosa, 23, .073, -1, 37),
            portrait(anja, 24, .079, -7),
            portrait(nils, 22, .073, 0),
            portrait(kit, 28, .068, 1),
            replace(pip, distance=.58, height=.30, bearing=0, tilt=-13, warmup=61, frames=1),
            replace(lark, distance=.712, height=.596, bearing=179, tilt=-2, warmup=69, frames=1),
        ]
    if subject == "slowblink":
        return [
            Shot(ui=20, warmup=14, frames=42, distance=.515, height=.38, bearing=b, tilt=-12, lens=46)
            for b in (-10, 24, -55)
        ]
    if subject == "whiskers":
        return [
            Shot(ui=20, warmup=33, frames=54, distance=.565, height=.34, bearing=-12, tilt=-17, lens=55),
            Shot(ui=20, warmup=21, frames=82, distance=.587, height=.369, bearing=-74, tilt=-17,
                 lens=54, inputs="33:K|34:"),
            Shot(ui=13, warmup=12, frames=135, distance=.639, height=.616, bearing=179, tilt=0, lens=53),
        ]
    if subject == "pip":
        return [
            Shot(ui=3, warmup=21, frames=136, inputs="40:K|41:|127:W"),
            Shot(ui=13, warmup=52, distance=1.85, bearing=105, tilt=-9, height=-.309, lens=53, inputs="15:K|16:"),
            Shot(ui=13, warmup=52, distance=1.94, bearing=-81, tilt=-11, height=-.382, lens=52, inputs="15:K|16:"),
            Shot(ui=13, warmup=24, frames=36, inputs="21:K|22:|42:W"),
            Shot(ui=14, warmup=41, distance=1.86, height=.243, bearing=117, lens=58),
            Shot(ui=14, warmup=41, distance=1.918, height=.235, bearing=73, tilt=-4, lens=54),
            Shot(ui=14, warmup=41, distance=2.61, height=.317, bearing=-35, tilt=-15, lens=56),
        ]
    if subject == "errands":
        # Interrupt an exchange, try passing a house empty-handed, pick
        # up the same manifest twice, and try to skip a broom recovery.
        farm = studies("deliver")[0]
        return [
            Shot(ui=3, warmup=149, inputs="0:W|101:|108:I"),
            Shot(ui=3, warmup=159, inputs="0:W|101:|108:I|109:|143:E|144:"),
            Shot(ui=3, warmup=143, inputs="0:W|101:|108:I|109:WUPR|114:|118:I|119:U|121:"),
            replace(farm, ui=7, warmup=83),
            replace(farm, ui=4, warmup=83),
            *[Shot(ui=5, target=t, inputs="10:I|11:|19:E|20:|25:I|26:|58:I|59:|94:I|95:|118:I|119:",
                   warmup=129) for t in (1, 3, 5)],
            Shot(ui=3, warmup=202, inputs="0:W|101:|108:I|109:|124:I|125:|159:P|167:4|171:|180:P|189:R|190:"),
            # Exercise shortcuts during the rise and again from a fully
            # standing pose, with the broom still beyond her reach.
            Shot(611, 296, 1.09, 1, -24, 58, ui=4, warmup=231,
                 inputs="0:B|6:BI|52:|104:JUR|105:|109:P|115:3|116:|122:P|128:R|129:|135:U|136:|201:R|202:|214:U|215:"),
            Shot(ui=5, target=3, warmup=108, inputs="9:I|10:|45:I|46:|84:R|85:"),
            Shot(1405, -26, 1.28, 1, 172, ui=4, inputs="3:I", warmup=45),
            Shot(ui=4, z=1.12, warmup=61, inputs="7:I|16:|21:I|29:"),
            Shot(ui=4, z=1.12, warmup=75, inputs="6:I|15:IU|41:"),
            Shot(ui=5, target=1, warmup=38, inputs="6:I|7:|11:RAWUP|21:"),
            Shot(ui=7, target=6, warmup=39, inputs="12:J|13:"),
        ]
    if subject == "dispatch":
        # Fixed, legible stages for the HUD checks at each aspect ratio.
        return [
            Shot(ui=3, warmup=23),
            Shot(ui=3, warmup=24, inputs="4:T|5:"),
            Shot(ui=3, warmup=108, inputs="0:W|103:"),
            Shot(ui=3, warmup=140, inputs="0:W|103:|109:I|110:"),
            Shot(ui=3, warmup=172, inputs="0:W|103:|109:I|110:|130:I|131:"),
            *[Shot(ui=5, target=t, inputs="12:I|13:", warmup=49) for t in (1, 3, 5)],
            Shot(z=1.1, ui=4, inputs="3:I", warmup=12),
            Shot(611, 296, 1.09, 1, -24, 58, ui=4, inputs="0:B|6:BI", warmup=15),
            # The marker belongs to the walking HUD. Wait through the
            # ground transfer, filmed rise and return of the loose hat.
            Shot(611, 296, 1.09, 1, -24, 58, ui=4, inputs="0:B|6:BI|52:", warmup=196),
            Shot(ui=3, inputs="6:P", warmup=23),
            Shot(ui=3, inputs="5:H", warmup=27),
        ]
    if subject.startswith("roundlab"):
        rate = int(subject[8:] or 30)
        return studies(f"postrun{rate}") + studies(f"recovery{rate}") + studies(f"touchmatrix{rate}")
    if subject.startswith("postrun"):
        rate = int(subject[7:] or 30)
        return [Shot(ui=6, warmup=1, frames=rate * 185 - 1)]
    if subject == "postflight":
        # Allow the pilot to level out on the approach to the last ridge.
        return [Shot(ui=6, warmup=1, frames=30 * 143 - 1)]
    if subject.startswith("recovery"):
        rate = int(subject[8:] or 30)
        return [Shot(611, 296, 1.09, 1, -24, 58, ui=8, warmup=1, frames=rate * 14 - 1)]
    if subject.startswith("touchmatrix"):
        rate = int(subject[11:])
        trials = []
        for x, y, direction in ((611, 296, -24), (-690, -282, 15.4), (-398, -201, 15)):
            for speed, z, lead, approach in (
                (0, 1.09, "", "I"), (26, 1.09, "W", "SI"), (26, 1.09, "W", "WI"),
                (58, 1.09, "B", "BI"), (26, 1.49, "W", "I"), (9, 1.1, "", "DI"),
                (4, 6.7, "", "IQ"), (8, 9.8, "S", "I"), (12, 1.1, "W", "SI"),
                (26, 1.1, "W", "WDI"), (22, 1.1, "W", "SDI"), (0, 1.1, "", ""),
            ):
                # Keep recording through the one-handed hat catch and set-down.
                trials.append(Shot(x, y, z, 1, direction, speed, ui=14, warmup=1, frames=rate * 8 - 1,
                                   inputs=f"0:{lead}|{rate//5}:{approach}|{rate*2}:"))
        return trials
    if subject == "restfilm":
        # The first studio footage ended in an idle. The gameplay test
        # adds a walk on second six to probe the transition into motion.
        return [replace(t, inputs="|".join(t.inputs.split("|")[:2])) for t in studies("settle60")]
    if subject.startswith("bankreach"):
        bank = studies("crossfall" + subject[9:])
        return [bank[55]]
    if subject.startswith("silkpin"):
        # The scarf can be drawn between the collar and a raised arm,
        # snag on the heel or fold underneath itself as the rider rises.
        hz = subject[7:]
        bank = studies("landingfields" + hz)
        outside = studies("crossfall" + hz)
        return [bank[107], bank[34], studies("settle" + hz)[0], outside[55], outside[19], outside[34]]
    if subject.startswith("slopefit"):
        # Follow the wrist, side seam and satchel where the bank lifts
        # a tucked shoulder or the high side of the skirt during a roll.
        hz = subject[8:]
        bank = studies("landingfields" + hz)
        outside = studies("crossfall" + hz)
        return [bank[i] for i in (4, 16, 39, 136, 110, 98)] + [outside[i] for i in (388, 55, 34, 19)]
    if subject.startswith("tailorfall"):
        # Two deep dives where a rolled shoulder meets the satchel, a
        # folded glove at the scarf and a fast sweep of the far sleeve.
        bank = studies("landingfields" + subject[10:])
        return [bank[i] for i in (4, 16, 39, 136)]
    if subject.startswith("wallreturn"):
        # Dive towards the revetment, then check the wall rebound both
        # against the rider's path and through the end of the recovery.
        bank = studies("landingfields" + subject[10:])
        return [bank[i] for i in (40, 4, 16, 28, 52, 64, 76, 88, 100, 112, 124, 136)]
    if subject.startswith("silkcatch"):
        bank = studies("landingfields" + subject[9:])
        return [bank[i] for i in (107, 34, 94, 118, 110, 106, 82)]
    if subject.startswith("risecheck"):
        rate = int(subject[9:])
        bank = studies("landingfields" + str(rate))
        side = studies("crossfall" + str(rate))
        return [bank[110], bank[39], bank[106], bank[82], bank[94], side[373]]
    if subject.startswith("rebounds"):
        # A second tumble on a shelf after the initial launch. Check the
        # leg bend during the rebound as well as both final supports.
        bank = studies("crossfall" + subject[8:])
        return [bank[i] for i in (365, 119, 141, 269, 388, 77, 19, 459, 35, 381, 363, 368, 34, 373, 477, 469)]
    if subject.startswith("liptest"):
        bank = studies("crossfall" + subject[7:])
        return [bank[i] for i in (388, 373, 363, 477, 469)]
    if subject.startswith("bankfit"):
        # Rolled shoulders, a very high folded thigh and a late transfer
        # to the lead boot. Exercise both the pose and the outer clothing.
        hz = subject[7:]
        bank = studies("landingfields" + hz)
        outside = studies("crossfall" + hz)
        return ([bank[i] for i in (39, 106, 110)] + [outside[i] for i in (146, 388, 477, 373, 363, 478)]
                + [bank[i] for i in (118, 82, 34, 94)])
    if subject.startswith("sidefalls"):
        # The downhill forearm can be pinned to the satchel when the
        # second shoulder hits a bank. Preserve the wind phase and order
        # for the hat and the two edges of the belt.
        hz = subject[9:]
        bank = studies("landingfields" + hz)
        outside = studies("crossfall" + hz)
        return [bank[39], bank[40]] + [
            outside[i] for i in (361, 363, 368, 458, 460, 35, 141, 147, 178, 196)
        ]
    if subject.startswith("ledgefall"):
        bank = studies("crossfall" + subject[9:])
        return [bank[i] for i in (362, 388, 469, 477, 361, 365, 381, 146, 119, 34)]
    if subject.startswith("latecontact"):
        # Opposite banks, high sink rates and crests at the ends of the
        # long rolls in the cross-country survey, plus short-roll controls.
        bank = studies("crossfall" + subject[11:])
        return [bank[i] for i in (19, 34, 77, 119, 141, 269, 333, 361, 365, 381, 463,
                                   24, 29, 55, 64, 65, 135, 231, 52, 122, 138, 162,
                                   335, 363, 474, 2, 25, 82, 146, 173, 225)]
    if subject.startswith("crossfall"):
        # Opposite turns on approach from the same point. Sample slopes
        # independently of the curated landing and wardrobe rehearsals.
        value, _, block = subject[9:].partition("-")
        rate = int(value)
        source = studies(f"landingfields{rate}")
        rng = random.Random(84219)
        approaches = []
        for site in range(12):
            for k in range(20):
                start = source[12 * site + k % 12]
                bearing = rng.uniform(0., 360.)
                speed = rng.uniform(15., 54.)
                x = start.x + rng.uniform(-15., 15.)
                y = start.y + rng.uniform(-15., 15.)
                height = rng.uniform(1.13, 3.04)
                drive = ("W", "", "Q", "B", "WQ")[k % 5]
                delay = rate * (1 + k % 4) // 10
                for side in ("A", "D"):
                    controls = f"0:{side}{drive}|{delay}:{side}{drive}I|{rate*3}:"
                    approaches.append(replace(start, x=x, y=y, z=height, direction=bearing,
                        velocity=speed, inputs=controls, frames=rate*8 - 1))
        if block:
            # A full wardrobe capture of all 480 could exceed the size
            # limit of a single mesh stream. Write three sites per run.
            first = int(block) * 120
            if first not in (0, 120, 240, 360):
                raise ValueError("Expected block 0 through 3")
            return approaches[first:first + 120]
        return approaches
    if subject.startswith("landingfields"):
        # Probe the same controls on irregular ground around all six
        # addresses, the departure gate and a selection of open slopes.
        # A blocked approach is allowed to stay in flight.
        rate = int(subject[13:] or 30)
        trials = []
        centres = [
            (-360,-191), (126,245), (477,426), (826,308), (1226,-213), (-684,-876),
            (-730,-293), (-677,-279), (623,292), (-182,-890), (310,118), (902,366),
        ]
        tests = [
            (1.17, .0, "I"), (2.35, 22., "SI"), (1.35, 25., "WI"), (1.1, 56., "BI"),
            (9.76, 13., "QI"), (1.73, 17., "SDI"), (2.57, 45., "AI"), (5.48, .0, "I"),
            (1.28, 14., "SI"), (3.724, 53., "BSI"), (1.33, 26., "WDI"), (1.22, 36., "BI"),
        ]
        noise = random.Random(572)
        for i, (cx, cy) in enumerate(centres):
            for j, (z, speed, keys) in enumerate(tests):
                around = j * 137.5 + noise.uniform(-8., 8.)
                a = math.radians(around)
                radius = noise.uniform(8.4, 38.3) + speed * .483
                direction = around + 180. + noise.uniform(-17., 17.)
                trials.append(Shot(cx + radius * math.cos(a), cy + radius * math.sin(a), z, 1,
                    direction % 360., speed, zoom=2.18 if (i+j) % 3 == 0 else 1,
                    ui=14, warmup=1, frames=rate * 8 - 1,
                    # Release and stop on boundaries shared by every
                    # tested rate. A 25 ms longer hold changes pass 78.
                    inputs=f"{rate//5}:{keys}|{rate*28//10}:|{rate*6}:W|{rate*67//10}:"))
        return trials
    if subject == "corners":
        laps = studies("walkabout30")
        return [
            replace(laps[i], warmup=start, frames=length)
            for i, start, length in ((3, 57, 130), (9, 111, 114), (12, 46, 102))
        ]
    if subject.startswith("walkabout"):
        rate = int(subject[9:] or 30)
        runs = []
        for path in (
            [(0, "X"), (38, "")],
            [(0, "Z"), (38, "")],
            [(0, "W"), (11, "D"), (22, "Z"), (61, "")],
            [(0, "W"), (11, "D"), (22, "X"), (61, "")],
            [(0, "WA"), (16, "X"), (55, "")],
            [(0, "S"), (13, "A"), (26, "Z"), (65, "")],
            [(0, "WD"), (15, "D"), (21, "<"), (59, "")],
            [(0, "WB"), (21, "A"), (32, ">"), (70, "")],
            [(0, "D"), (10, "X"), (28, "WB"), (41, "Z"), (78, "")],
            [(0, "W"), (19, "X"), (45, "I"), (46, ""), (63, "E"), (64, "")],
            [(0, "W"), (19, "Z"), (30, "I"), (31, ""), (50, "I"), (51, "")],
            [(0, "W"), (19, "Z"), (30, "K"), (31, ""), (55, "X"), (78, "")],
        ):
            runs.append(Shot(ui=13, warmup=1, frames=rate*9-1,
                inputs="|".join(f"{time*rate//10}:{keys}" for time, keys in path)))
        for address in (1, 3, 5):
            for gesture in ("X", "Z", "W", "S", "A", "D"):
                # Take the same 91 cm step that used to take 0.4 s. Backing
                # away should leave conversation range but retain the broom.
                end = 14*rate//10 if gesture in ("X", "Z") else round(.912 * rate / 1.2)
                runs.append(Shot(ui=15, target=address, warmup=1, frames=rate*7-1, inputs=
                    f"0:{gesture}|{end}:|{17*rate//10}:I|{18*rate//10}:|{35*rate//10}:E|{36*rate//10}:X|{61*rate//10}:"))
        return runs
    if subject in ("land", "coldstart"):
        return [
            Shot(z=1.17, velocity=26, ui=14 if subject == "coldstart" else 4,
                 inputs="0:W|29:SI|56:|102:U|104:|140:W", warmup=15, frames=167),
            Shot(611, 296, 1.09, 1, -24, 58, ui=14 if subject == "coldstart" else 4,
                 inputs="0:B|6:BI|52:|135:W", warmup=2, frames=181),
        ]
    if subject == "trimflight":
        # A 100 ms left tap at 1 s, then a straight run over the cape
        # with the camera pitched down to show the whole transition.
        # Finish in the chase camera with a sustained turn and release.
        return [
            Shot(603, 268, 12, 1, 5, 26, inputs="0:W|60:WA|63:W", warmup=30, frames=120),
            Shot(
                616,
                309,
                20,
                1,
                -18,
                26,
                distance=0.2,
                height=0,
                tilt=-29,
                lens=82,
                ui=-1,
                warmup=36,
                frames=150,
            ),
            Shot(
                -736,
                -302,
                2.3,
                1,
                19,
                26,
                inputs="0:W|59:WA|78:W|110:WD|124:W",
                warmup=36,
                frames=150,
            ),
        ]
    if subject in ("petalrange", "baregrass"):
        # Same camera, clock and wind in two processes. Measure coverage
        # over one small piece of ground as the pilot climbs out of it.
        # The 1 bit keeps the grass, the 2 bit adds flower heads. Omit
        # their shadows in both passes to isolate silhouette changes.
        return [
            Shot(
                x,
                y,
                height - 0.2,
                1,
                0,
                distance=0.2,
                height=0,
                tilt=-89.9,
                lens=72,
                ui=-1,
                warmup=36 if height == 24 else 10,
                layers=3 if subject == "petalrange" else 1,
            )
            for x, y in [(695, 276), (-680, -280), (-186, -891)]
            for height in range(24, 137, 4)
        ]
    if subject == "flowerline":
        # The same bank from the broom, looking along it, and from
        # overhead. Warm up on each plot before judging the far field.
        shots = [
            Shot(-680, -280, 2.2, 1, 15.54),
            Shot(-690, -283, 12, 1, 16),
            Shot(-700, -283, 28, 1, 16),
            Shot(611, 296, 1.11, 1, -24),
            Shot(661, 281, 9, 1, -14),
            Shot(685, 285, 24, 1, -12),
            Shot(-186, -891, 2.56, 1, 96),
            Shot(-61, -1073, 3.11, 1, -119),
            Shot(-683, -282, 1.6, direction=14, distance=2.2, height=-0.969, tilt=-21, ui=-1),
        ]
        for x, y, angle in [(-680, -280, 12), (695, 276, -18), (-186, -891, 96)]:
            for height, tilt, lens in [(8, -17, 67), (23, -31, 84), (48, -61, 99)]:
                shots.append(
                    Shot(x, y, height, 1, angle, distance=0.2, height=0, tilt=tilt, lens=lens, ui=-1)
                )
        return [replace(t, warmup=38) for t in shots]
    if subject == "applause":
        # One fixed listener for each pair of gloves, with time at
        # both ends to count leading and trailing sound transients.
        return [replace(studies("receipts")[i], bearing=4., tilt=-4.1, distance=2.69,
                        height=-.291, warmup=11, frames=153) for i in (5, 1)]
    if subject in ("applause60", "applauseprofile60"):
        # The parcel cue sits on tick 21. Leave the lead-in unchanged
        # and record the whole reaction twice from independent cameras.
        profile = subject == "applauseprofile60"
        return [replace(t, bearing=56. if profile else -1., distance=2.36,
                        tilt=-4.7, height=-.245, frames=306) for t in studies("applause")]
    if subject in ("snowthanks", "snowcoat", "snowgloves"):
        # Watch the applause straight on, then turn to check that the
        # wrists stay in front of the coat and clear the collar.
        original = studies("receipts")[5]
        front = replace(original, bearing=1., tilt=-3.6, distance=3.19, height=-.341,
                        warmup=11, frames=153)
        if subject == "snowcoat":
            return [front]
        if subject == "snowgloves":
            return [replace(front, bearing=a, distance=1.69, height=-.171, tilt=-8.) for a in (-4, 69)]
        return [front, replace(front, bearing=61., tilt=-4.1, height=-.204, distance=2.752)]
    if subject == "hatbow":
        # A fixed camera and a still shutter behind Briony's moving
        # hands make it easier to spot displaced temporal history.
        return [replace(studies("receipts")[0], distance=1.94, height=-.282,
                        bearing=1., tilt=-2., warmup=8, frames=93)]
    if subject == "liftfilm":
        # Film two identical 100 ms taps in open air, away from hills.
        # 30 Hz control study, same pilot view and input as normal flight.
        return [
            Shot(-61, -1073, 17.2, 1, -119, 26, warmup=34, frames=90,
                 inputs=f"0:W|58:W{key}|61:W")
            for key in ("U", "Q")
        ]
    if subject.startswith("vertical"):
        hz = int(subject[8:])
        if hz not in (30, 60, 120, 240):
            raise ValueError("Expected 30, 60, 120 or 240 Hz")
        # Start in clear air. Speed is carried into each take, and the
        # first second gives the chase view time to settle. U is climb.
        result = []
        for speed, drive in ((0, ""), (26, "W"), (63, "B")):
            for key in ("U", "Q"):
                for ticks in (1, 2, 3, 5, 9, 15, 30, 60):
                    end = hz + ticks * hz // 30
                    result.append(Shot(
                        0, 0, 1000, 0, 0, speed, warmup=hz, frames=end + hz,
                        inputs=f"0:{drive}|{hz}:{drive}{key}|{end}:{drive}",
                    ))
        for key, other in (("U", "Q"), ("Q", "U")):
            for sequence in (
                [(0, key), (3, ""), (9, key), (12, ""), (18, key), (21, "")],
                [(0, key), (30, other), (60, "")],
                [(0, key), (30, ""), (35, key), (38, "")],
            ):
                buttons = "|".join(f"{hz + t * hz // 30}:W{held}" for t, held in sequence)
                result.append(Shot(0, 0, 1000, 0, 0, 26, warmup=hz, frames=4 * hz, inputs=buttons))
        # Stay inside terrain-follow range over level water. Hover, carry
        # full speed, and check both sides of the automatic pull-up band.
        for speed, drive in ((0, ""), (26, "W"), (63, "B")):
            for height in (1.85, 6.1):
                for key in ("U", "Q"):
                    result.append(Shot(
                        1516, 133, height, 1, 0, speed, warmup=hz, frames=2*hz,
                        inputs=f"0:{drive}|{hz}:{drive}{key}|{hz + hz//10}:{drive}",
                    ))
        return result
    if subject.startswith("steering"):
        hz = int(subject[8:])
        if not 30 <= hz <= 240 or hz % 30:
            raise ValueError("Use a multiple of 30 from 30 to 240 Hz")
        # Same press durations at every rate. Fly clear of terrain and
        # steering assists. Include short pulses and a full bank.
        result = []
        for speed, drive in [(0, ""), (26, "W"), (63, "B")]:
            for key in ("A", "D"):
                for length in (1, 2, 3, 5, 9, 15, 30, 60):
                    end = hz + length * hz // 30
                    result.append(
                        Shot(
                            0,
                            0,
                            690,
                            0,
                            0,
                            speed,
                            warmup=hz,
                            frames=end + hz,
                            inputs=f"0:{drive}|{hz}:{drive}{key}|{end}:{drive}",
                        )
                    )
        # Repeated taps, a direct reversal and a tap following a held
        # turn. One sixth of a second between changes in the latter.
        for key in ("A", "D"):
            other = "D" if key == "A" else "A"
            for sequence in [
                [(0, key), (3, ""), (9, key), (12, ""), (18, key), (21, "")],
                [(0, key), (30, other), (60, "")],
                [(0, key), (30, ""), (35, key), (38, "")],
            ]:
                buttons = "|".join(f"{hz + t * hz // 30}:W{held}" for t, held in sequence)
                result.append(Shot(0, 0, 690, 0, 0, 26, warmup=hz, frames=4 * hz, inputs=buttons))
        return result
    if subject == "longarm":
        # Stress readability in the full wake. A slow pass in the same
        # lane is a separate negative control for the pollen overlay.
        tracking = studies("tracking")
        meadow = replace(tracking[0], zoom=2.18, warmup=16, frames=52)
        return [
            studies("motion")[11],
            replace(meadow, velocity=42, rush=1),
            *(replace(tracking[i], zoom=2.18, warmup=16, frames=52) for i in (2, 6, 12)),
            replace(meadow, velocity=7.15, warmup=9, frames=23),
        ]
    if subject == "finale":
        paths = [
            (-211, 1103, 1370, -58, "0:B|36:BD|51:B|93:BQ|109:B"),
            (-1443, 806, 1350, -47, "0:B|41:BA|53:B|75:BQ|99:B"),
            (-1602, 874, 1404, -38, "0:B|36:BA|50:B|87:BQ|114:B"),
            (-1133, 553, 1321, -61, "0:B|33:BD|45:B|83:BQ|103:B"),
            (-348, 1601, 1410, -51, "0:B|38:BD|46:B|72:BQ|96:B"),
            (224, -1004, 1391, -43, "0:B|24:BA|39:B|69:BQ|102:B"),
            (47, 180, 1261, -54, "0:B|14:BD|33:B|78:BQ|96:B"),
            (119, 681, 1216, -49, "0:B|13:BA|30:B|57:BQ|76:B"),
        ]
        return [
            Shot(x, y, z, 0, d, 62, inputs=plan, warmup=t, target=5)
            for x, y, z, d, plan in paths
            for t in (15, 43, 66, 87, 108, 134)
        ]
    if subject == "upperair":
        return [shot for shot in studies("preview")[75:]] + [
            replace(studies("reel")[-1], warmup=10, frames=104),
            replace(studies("reel")[-2], warmup=10, frames=124),
        ]
    if subject == "brink":
        # A nearly vertical stop at a gorge edge. Move both sides of
        # the point where the camera used to bottom out against a tree.
        return [
            Shot(
                -185 + offset,
                491,
                1.01,
                1,
                -76 + arc,
                speed,
                warmup=3,
                frames=104,
                inputs=f"0:Q|{brake}:QS|49:QW|74:S",
            )
            for brake in (16, 17, 18)
            for speed in (59, 62, 65)
            for arc in (-2, 0, 2)
            for offset in (-1.0, -0.4, 0.0, 0.4, 1.0)
        ]
    if subject == "aretes":
        # View the compacted snow and exposed bedrock on both sides
        # of the pass. Include two lowland controls and the chalet.
        stations = [
            (-1141, -1306, 2),
            (-1068, -1303, 2),
            (-885, -1104, 33),
            (-819, -1061, 33),
            (-712, -985, 36),
            (-648, -939, 36),
            (-973, -1011, 15),
            (-896, -991, 15),
            (-771, -969, 44),
            (-718, -918, 44),
            (-1286, -1181, 127),
            (-1333, -1119, 127),
            (-1002, -994, 109),
            (-1270, -1264, 104),
            (-846, -1323, 4),
            (-763, -1284, -10),
            (-694, -874, 22),
            (-689, -879, 178),
            (-680, -280, 15.54),
            (611, 296, -24),
        ]
        return [
            Shot(x, y, z, 1, yaw, ui=-1, distance=0.94, tilt=tilt, height=0.0, lens=lens, warmup=13)
            for x, y, yaw in stations
            for z, tilt, lens in [(1.81, -24, 65), (45, -29, 65)]
        ] + [
            Shot(-718, -931, 47, 1, -154),
            Shot(-965, -1100, 96, 1, 87),
            Shot(-993, -1042, 231, 1, -1),
            Shot(-904, -1353, 168, 1, 55),
            Shot(-599, -728, 157, 1, -113),
            Shot(-391, -741, 96, 1, -140),
        ]
    if subject == "scatter":
        # Colour and density along the same low passes, including
        # banking, braking, a higher ridge and a clear water control.
        dry = [
            Shot(-696, -286, 1.09, 1, 17, 23),
            Shot(-695, -284, 1.19, 1, 9, 46, rush=1, steer=-1, delay=42),
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42),
            Shot(-186, -891, 1.21, 1, 96, 31, inputs="9:B"),
            Shot(-694, -286, 1.11, 1, 17, 54, inputs="0:B|21:S"),
            Shot(
                -693,
                -286,
                1.08,
                1,
                17,
                56,
                inputs="0:B|27:S",
                distance=5.8,
                height=-0.11,
                tilt=-17,
                bearing=108,
            ),
            Shot(619, 292, 1.09, 1, -21, 54, rush=1, tilt=-12, bearing=76, distance=5.7),
            Shot(-401, -211, 6.1, 1, 8, 33, inputs="18:B"),
            Shot(1342, -51, 0.92, 1, -41, 57, rush=1),
        ]
        return [replace(s, warmup=f) for s in dry for f in (11, 23, 36, 43, 58, 74)]
    if subject == "framing":
        # Rehearse every frame but export only one image per pass.
        return [replace(s, warmup=s.warmup + s.frames - 1, frames=1) for s in studies("motion")]
    if subject.startswith("plunge"):
        # Change the entry line, heading or dive cue while the ridge
        # stays put. A late dive used to put a boot through the lip.
        hz = int(subject[6:])
        route = studies(f"rhythm{hz}")
        ridge, cape = route[6], route[2]

        def dive(shift):
            pulses = ridge.inputs.split("|")
            at, key = pulses[1].split(":")
            pulses[1] = f"{int(at) + shift * hz // 6}:{key}"
            return replace(ridge, inputs="|".join(pulses))

        return [
            ridge, replace(ridge, x=ridge.x+2.5), replace(ridge, x=ridge.x-2.5),
            replace(ridge, direction=ridge.direction+1), replace(ridge, direction=ridge.direction-1),
            dive(-1), dive(1),
            cape, replace(cape, direction=cape.direction+2), replace(cape, direction=cape.direction-2),
        ]
    if subject.startswith("rhythm"):
        hz = int(subject[6:])
        if not 30 <= hz <= 240 or hz % 6:
            raise ValueError("Choose a multiple of six from 30 to 240 Hz")

        # The same input at exactly the same time on every clock.
        # Frame times in this list are in sixths of a second.
        def play(s, keys):
            text = "|".join(f"{at * hz // 6}:{buttons}" for at, buttons in keys)
            return replace(s, warmup=hz, frames=5 * hz, inputs=text)

        return [
            play(Shot(), [(0, "W"), (9, "B"), (17, "BA"), (22, "BD"), (28, "S")]),
            play(Shot(611, 296, 1.12, 1, -24), [(0, "B"), (10, "BD"), (19, "B"), (25, "BQ"), (29, "S")]),
            play(Shot(805, 349, 6.95, 1, 6.8, 58), [(0, "B"), (14, "BQ"), (31, "BU")]),
            play(Shot(1339, -8, 1.25, 1, -175), [(0, "B"), (26, "BA"), (30, "S")]),
            play(Shot(-71, -1096, 1.32, 1, -141), [(0, "W"), (6, "BA"), (11, "B"), (16, "BD"), (24, "BU")]),
            play(Shot(-1320, -119, 1158, 0, -46), [(0, "B"), (9, "BU"), (16, "B"), (22, "BA"), (26, "BQ")]),
            play(Shot(-186, -891, 2.56, 1, 96), [(0, "B"), (12, "BQ"), (21, "B"), (25, "BU")]),
            play(Shot(1531, 78, 1.5, 1, 178, 53), [(0, "BD"), (7, "BA"), (17, "B"), (24, "S"), (32, "W")]),
            play(
                Shot(29, 122, 1383, 0, -42, 62),
                [(0, "B"), (7, "BU"), (11, "B"), (19, "BX"), (27, "BD"), (31, "B")],
            ),
            play(
                Shot(-488, -220, 14, 1, 15.54, 27), [(0, "W"), (14, "WS"), (17, "W"), (23, "WU"), (28, "W")]
            ),
        ]
    if subject == "glory":
        # Look down the sun's direction from just above the bank.
        # Offset the optical axis to uncover the anti-solar point.
        return [
            Shot(x, y, z, 0, angle, 29, warmup=22, tilt=-18, distance=6.2, lens=77)
            for x, y, z in [
                (-966, 397, 1389),
                (-272, 1693, 1433),
                (-85, 249, 1259),
                (1026, -1229, 1433),
                (-768, -1203, 1439),
                (-382, -105, 952),
                (-502, 741, 834),
                (-1278, 867, 1432),
                (-126, 207, 1155),
                (-587, 281, 1138),
                (843, -1340, 1428),
                (-392, -46, 893),
            ]
            for angle in (106.0, 136.0)
        ]
    if subject == "endphrase":
        # Start a second before the last bar rings out with -EndPhrase.
        return [Shot(warmup=14, frames=92, ui=0)]
    if subject == "sunward":
        ridges = [
            (-1320, -119, 1158, -46),
            (-1041, 893, 1321, -57),
            (-211, 1103, 1370, -61),
            (-275, 92, 1223, -66),
            (-44, 163, 1192, -57),
            (32, 181, 1380, -56),
            (-97, -87, 1264, -58),
            (466, -729, 1361, -60),
            (412, 378, 1149, -57),
            (-973, -688, 1115, -59),
            (84, -877, 1279, -54),
            (-538, 383, 1303, -36),
        ]
        views = [Shot(x, y, z, 0, a, 61, rush=1, warmup=n) for x, y, z, a in ridges for n in (11, 56, 100)]
        views.extend(
            [
                Shot(-1320, -119, 1158, 0, -46, inputs="0:B|46:BU|83:B|113:BA|131:B", warmup=i)
                for i in (24, 47, 62, 75, 85, 103, 113, 122, 133, 140, 169, 190)
            ]
        )
        return views
    if subject == "outcrop":
        start = [
            Shot(805, 349, 6.95, 1, 6.8, 58, rush=1, lift=-1, delay=71),
            Shot(902, 366, 3.1, 1, 9.1, inputs="0:B|62:BQ"),
            Shot(611, 296, 1.12, 1, -24, inputs="0:B|41:BD|84:B|125:BA|176:B"),
            Shot(-694, -285, 1.26, 1, 16, inputs="0:B|42:BA|77:B|84:BD|141:B"),
            Shot(-186, -891, 2.56, 1, 96, inputs="0:B|56:BQ|107:B|129:BU"),
            Shot(1339, -8, 1.25, 1, -175, inputs="0:B|126:BA|157:B|166:BD"),
        ]
        times = [
            (17, 47, 65, 72, 78, 84, 92, 103, 118, 135, 145, 164),
            (12, 31, 43, 51, 59, 71, 87, 104, 129, 157),
            (32, 58, 79, 99, 121, 137, 161, 178),
            (18, 31, 51, 63, 78, 87, 99, 108, 127, 142, 159),
            (22, 49, 61, 72, 92, 101, 112, 135, 148, 161),
            (42, 68, 98, 126, 137, 148, 165, 183, 194, 211),
        ]
        return [replace(shot, warmup=f) for shot, span in zip(start, times) for f in span]
    if subject in ("score", "ambience"):
        # A/B held music input, paper ducking, speed, ascent, surf
        # and a cut during a sustained note. Only the music differs.
        keys = "0:T|76:T|101:N|185:N|278:P|332:P|351:B|395:BU"
        if subject == "ambience":
            keys = keys.replace(":N", ":-")
        return [
            Shot(inputs=keys, warmup=14, frames=432, ui=1),
            Shot(1351, 89, 1.34, 1, -48, 42, rush=1, warmup=20, frames=123),
        ]
    if subject == "honey":
        # The same tied bunch of rushes, from directly behind, across
        # the light, after a bank and during an ocean skim.
        outfits = studies("wardrobe")
        base = [outfits[i] for i in (0, 1, 2, 7, 16, 17, 18, 23)]
        bank = [
            Shot(
                -680,
                -280,
                34,
                1,
                17,
                51,
                rush=1,
                steer=0.83,
                delay=14,
                bearing=a,
                distance=4.97,
                tilt=-11,
                height=0.28,
                warmup=h,
            )
            for a in (0, 87)
            for h in (11, 27, 38, 51, 65)
        ]
        crest = Shot(805, 349, 6.95, 1, 6.8, 58, rush=1, lift=-1, delay=71)
        return (
            base
            + bank
            + [replace(crest, warmup=f) for f in (32, 66, 75, 81, 86, 92, 99, 103, 112, 123, 135)]
            + [studies("seaglass")[i] for i in (1, 3, 7, 9, 12, 18, 40)]
        )
    if subject == "daybeams":
        look = [
            (-680, -280, 2.0, 1, 15.54),
            (-562, -191, 7, 1, -29),
            (-325, -139, 17, 1, -55),
            (317, 357, 218, 1, -63),
            (611, 296, 1.12, 1, -24),
            (617, 354, 4.0, 1, -54),
            (832, 322, 166, 1, -26),
            (1378, -207, 2.0, 1, -54),
            (1267, 73, 32.0, 1, -51),
            (1278, -117, 35.0, 1, 159),
            (1041, -24, 1.59, 1, -3),
            (1074, -31, 4.21, 1, -44),
            (-523, -344, 336.0, 0, -19),
            (-211, 606, 612.0, 0, -42),
            (-334, 641, 347.0, 0, -84),
            (-1275, 374, 760.0, 0, -34),
            (-700, 519, 828.0, 0, -51),
            (-1297, 667, 937.0, 0, -48),
            (-71, -1096, 1.32, 1, -141),
            (-156, -936, 635.0, 0, 81),
            (-182, -942, 816.0, 0, -57),
            (-189, 275, 771.0, 0, -42),
            (-273, 337, 984.0, 0, -41),
            (106, 84, 1143.0, 0, -61),
            (313, 557, 1454.0, 0, -39),
            (-1315, -132, 1167.0, 0, -46),
            (1373, -385, 419.0, 0, -49),
        ]
        return [Shot(x, y, z, agl, a, warmup=22) for x, y, z, agl, a in look] + [
            Shot(x, y, z, 0, a, 49, rush=1, warmup=f)
            for x, y, z, a in [(-1106, 174, 529, -50), (135, 274, 963, -58)]
            for f in (23, 46, 65)
        ]
    if subject == "seaglass":
        water = studies("waterglass")
        bank = [Shot(1450, 8, 0.97, 1, 170, 57, rush=1, steer=s, delay=16) for s in (-0.77, 0.72)]
        bank.extend(
            [
                Shot(1177, 298, 1.25, 1, -54, 58, rush=1, steer=-0.283, delay=25),
                Shot(1110, -29, 1.23, 1, 6, 43, rush=1),
                Shot(1480, -373, 1.2, 1, 134, 26),
                Shot(1339, -8, 1.25, 1, -175, 52, rush=1, zoom=1.93),
            ]
        )
        return (
            water[53:63]
            + [replace(s, warmup=f) for s in bank for f in (18, 37, 51, 69, 85)]
            + studies("wake")[:4]
        )
    if subject == "breakers":
        # View an exposed stack, the protected opening of the arch
        # and an inlet swept by two trains. Fixed cameras show at least
        # one complete cycle of both incident waves.
        return [
            Shot(x, y, 1.4, 0, a, distance=d, tilt=t, height=-0.4, lens=60, ui=-1, warmup=13, frames=126)
            for x, y, a, d, t in [
                (1337, -209, -156, 29, -14),
                (1128, -2, 110, 31, -14),
                (1196, 275, 97, 44, -26),
            ]
        ] + [Shot(1339, -8, 1.25, 1, -175, 43, inputs="0:B|29:P|30:-|66:P|67:B", warmup=11, frames=90)]
    if subject == "spray":
        # Development views at the waterline, from above and on approach.
        return [
            Shot(x, y, 1.42, 0, a, distance=d, tilt=t, height=-0.67, lens=57, ui=-1, warmup=h)
            for x, y, a, d, t in [
                (1337, -209, -156, 29, -14),
                (1132, -98, 159, 25, -18),
                (1128, -2, 110, 31, -14),
                (1196, 275, 97, 44, -26),
                (990, 591, -114, 31, -19),
                (1262, 870, -155, 38, -6),
                (1207, -311, 52, 50, -37),
                (1310, -246, 97, 147, -64),
                (1121, -37, 135, 105, -33),
                (1240, 234, 46, 33, -7),
            ]
            for h in (11, 32, 56, 74, 99)
        ]
    if subject == "powder":
        # Development stills from normal and side-on chase positions.
        shots = [
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42),
            Shot(-696, -286, 1.09, 1, 17, 23),
            Shot(-695, -284, 1.18, 1, 9, 46, rush=1, steer=-1, delay=42),
            Shot(-186, -891, 1.21, 1, 96, 31, inputs="9:B"),
            Shot(-71, -1096, 1.22, 1, -141, 32, inputs="0:B"),
            Shot(1339, -8, 1.25, 1, -175, 55, rush=1),
            Shot(805, 349, 6.95, 1, 6.8, 58, rush=1, lift=-1, delay=71),
        ]
        result = [replace(s, warmup=t) for s in shots for t in (11, 27, 37, 49, 57, 72)]
        result += [
            replace(s, warmup=t, distance=6.9, tilt=-13, bearing=75, height=-0.11)
            for s in shots
            for t in (32, 57)
        ]
        result += [replace(shots[-1], warmup=t) for t in (81, 104, 119, 133, 145, 167)]
        return result
    if subject == "breezes":
        # Alternate drive and brake in a steady cadence. The broom covers
        # the same line at 33–40 km/h, at cruise, then under full thrust.
        def skim(speed, sequence):
            return Shot(611, 296, 1.095, 1, -24, speed, distance=10.7, tilt=-19.,
                        bearing=-23, height=.16, lens=67, warmup=5, frames=60, inputs=sequence)
        slow = "|".join(f"{i}:W|{i+2}:S" for i in range(0,66,3))
        return [
            skim(9.2, slow), skim(26, "0:W"), skim(26, "0:W|12:B"),
            skim(59, "0:B|8:S"), skim(31.6, "0:W"),
        ]
    if subject == "recut":
        # -3 retains the field memory between takes. The exact same
        # input crosses it at once, then after a 19-second excursion.
        rush = Shot(611, 296, 1.09, 1, -24, 58, rush=1, warmup=26)
        again = replace(rush, ui=-3)
        return [
            rush, again, Shot(-510, -340, 331., 1, 21, 0, ui=-3, warmup=570), again,
        ]
    if subject in ("harvest", "regrowth"):
        # Registered passes. Take four independent photographs of the
        # same marked strip plus the stationary and bare-grass controls.
        def field(frame, layers=3, controls="0:S|26:B|69:S"):
            return Shot(
                611, 296, 1.11, 1, -24, distance=11.7, tilt=-67, bearing=0,
                height=.37, lens=65, ui=-2, warmup=frame, frames=1, layers=layers, inputs=controls,
            )
        if subject == "regrowth":
            return [field(25), field(101), field(251), field(460), field(598), field(25, 1)]
        return [
            Shot(611, 296, 1.11, 1, -24, 57, rush=1, steer=1, delay=42, warmup=6, frames=84),
            Shot(-696, -286, 1.08, 1, 17, 58, rush=1, bearing=-147, distance=11.49,
                 height=.28, tilt=-15, lens=76, warmup=8, frames=61),
            Shot(611, 296, 1.09, 1, -24, 58, rush=1, bearing=-29, distance=15.3,
                 height=.12, tilt=-21, lens=74, warmup=5, frames=74),
            replace(field(17, 7), frames=92),
            Shot(611, 296, 1.12, 1, -24, 56, rush=1, bearing=103, distance=14.,
                 height=.31, tilt=-17, warmup=10, frames=54),
        ]
    if subject == "dust":
        return [
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42, warmup=9, frames=81),
            Shot(
                -696,
                -286,
                1.09,
                1,
                17,
                58,
                inputs="0:B|28:S",
                distance=7.6,
                height=-0.21,
                tilt=-16,
                bearing=104,
                warmup=13,
                frames=131,
            ),
            Shot(1339, -8, 1.22, 1, -175, 57, rush=1, warmup=9, frames=133),
            Shot(-71, -1096, 1.32, 1, -141, 40, inputs="0:B|37:BU", warmup=9, frames=105),
            Shot(-672, -856, 54, 1, -26, 48, rush=1, warmup=17, frames=41),
            Shot(-690, -280, 1.46, 1, 16, warmup=18, frames=11),
        ]
    if subject == "mirrors":
        # Look through the arch and from both shores of each inland
        # lake. The final frame is a dry control in the flower meadow.
        water = studies("waterglass")
        return (
            [water[i] for i in (0, 6, 24, 26, 63, 65)]
            + [Shot(-325, 697, 1.31, 1, a, warmup=22) for a in (74, 181)]
            + [Shot(warmup=22)]
        )
    if subject == "watercost":
        return [
            Shot(310, 118, 1.26, 1, 165, warmup=127),
            Shot(310, 118, 1.26, 1, 165, inputs="6:B", warmup=118),
            Shot(123, 123, 1.03, 1, -42, inputs="23:Z|62:-", warmup=118),
            Shot(266, 101, 1.17, 1, 119, 31, steer=-1, delay=50, warmup=109),
            Shot(1339, -8, 1.25, 1, -175, warmup=123),
            Shot(1339, -8, 1.25, 1, -175, 55, rush=1, warmup=141),
            Shot(1026, 381, 1.1, 1, -135, 40, warmup=120),
            studies("pacing")[6],
            studies("pacing")[5],
        ]
    if subject == "waterglass":
        lake = [
            (310, 118, 165),
            (273, 135, 172),
            (204, 125, 154),
            (196, 64, 97),
            (126, 67, 56),
            (121, 132, 6),
            (97, 94, 36),
            (124, 128, -85),
            (160, 103, 101),
            (205, 77, -39),
            (213, 124, -143),
            (104, 113, -48),
        ]
        king = [Shot(x, y, h, 1, a, warmup=22) for x, y, a in lake for h in (1.2, 18.0)]
        coast = [
            (1339, -8, -175),
            (1277, -6, -171),
            (1169, -22, -173),
            (1082, -29, 4),
            (1054, -33, 6),
            (1290, 71, -152),
            (1096, 231, -156),
            (1019, 358, -154),
            (1250, -109, -102),
            (1305, -228, 178),
            (1474, -413, 114),
            (1347, -334, -56),
        ]
        sound = [Shot(x, y, h, 1, a, warmup=19) for x, y, a in coast for h in (1.14, 22.0)]
        moving = [
            Shot(x, y, 1.03, 1, a, 53, warmup=t, inputs="0:B")
            for x, y, a in [(310, 118, 165), (1339, -8, -175), (1001, -37, 5)]
            for t in (12, 35, 66, 84, 101)
        ]
        return king + sound + moving + [studies("tarn")[i] for i in (0, 4, 8, 16, 22, 24, 30, 32)]
    if subject == "tarncost":
        return [
            Shot(-71, -1096, 1.32, 1, -141, warmup=121),
            Shot(-71, -1096, 1.32, 1, -141, inputs="24:B", warmup=112),
            Shot(-163, -1186, 1.03, 1, 31, inputs="11:W", warmup=126),
            Shot(-84, -1170, 1.26, 1, 145, warmup=127),
            Shot(-149, -1147, 1.1, 1, -51, warmup=113),
            Shot(-71, -1096, 1.32, 1, -141, inputs="10:W|45:WX|79:W", warmup=106),
            Shot(-186, -891, 2.56, 1, 96, warmup=103),
            Shot(-132, -1178, 222, 1, 45, warmup=105),
        ]
    if subject == "tarnflight":
        return [
            Shot(-71, -1096, 1.32, 1, -141, inputs="25:B|115:BU|127:BA", warmup=13, frames=151),
            Shot(-184, -1192, 1.22, 1, 42, inputs="8:B|54:BX|76:B|87:BD|117:BU", warmup=15, frames=125),
            Shot(-61, -1073, 1.21, 1, -119, inputs="6:W|32:WA|56:W|64:WB|85:WBU", warmup=9, frames=131),
            Shot(-119, -1137, 117, 1, -147, inputs="0:BQ|53:B|65:BD|93:BU", warmup=17, frames=115),
        ]
    if subject == "tarn":
        # The two hollows on the high moraine join through a narrow
        # channel. Frame both sides of the lip, then skim the length.
        places = [
            (-184, -1192, 42),
            (-144, -1155, 25),
            (-110, -1134, 21),
            (-70, -1104, 205),
            (-41, -1096, 204),
            (-119, -1134, 143),
            (-147, -1161, -50),
            (-94, -1118, -164),
        ]
        diff = [Shot(x, y, h, 1, a, warmup=24) for x, y, a in places for h in (1.25, 16.0)]
        uphill = [
            (-84, -1170, 161),
            (-84, -1170, 121),
            (-97, -1157, 144),
            (-124, -1187, 92),
            (-61, -1073, -119),
            (-34, -1119, 171),
            (-109, -1087, -127),
            (-209, -1198, 28),
        ]
        views = [Shot(x, y, h, 1, a, warmup=20) for x, y, a in uphill for h in (1.21, 37.0)]
        view = [
            Shot(-117, -1137, 525.46, 0, a, distance=1.0, height=0.21, tilt=-6.0, ui=-1, lens=54, warmup=22)
            for a in range(0, 360, 36)
        ]
        action = [
            Shot(x, y, 1.1, 1, a, 32, warmup=n, inputs="21:B")
            for x, y, a in [(-189, -1187, 30), (-38, -1096, 211)]
            for n in (18, 33, 53, 67, 79, 93)
        ]
        return diff + views + view + action + [studies("thaw")[i] for i in (32, 33, 34, 36, 37, 48, 49, 50)]
    if subject == "stonepines":
        # Centres and heights from -GroveSurvey at the edge of the snow.
        groups = [
            (8.552, -1200.001, 520.768, 5.509),
            (-110.358, -847.663, 520.052, 6.063),
            (-107.773, -1172.887, 524.986, 5.312),
            (-211.719, -802.136, 462.069, 4.323),
            (-91.435, -1150.596, 526.920, 3.229),
            (-134.417, -863.754, 530.126, 2.936),
            (-141.040, -1202.460, 527.425, 2.693),
            (-149.642, -832.036, 516.003, 3.031),
        ]
        shots = [
            Shot(
                x,
                y,
                z + scale * 0.54,
                0,
                angle,
                distance=scale * d,
                height=scale * h,
                tilt=tilt,
                ui=-1,
                lens=57,
                warmup=17,
            )
            for x, y, z, scale in groups
            for angle, d, h, tilt in [(143, 1.03, 0.091, 0), (65, 2.5, 0, -18), (245, 4.41, 0, -8)]
        ]
        return (
            shots
            + [studies("snowgarden")[i] for i in (42, 43, 44, 45)]
            + [studies("slopes")[i] for i in (0, 1, 12, 13, 14, 25, 28, 30, 31, 41, 48, 51)]
        )
    if subject == "firth":
        views = [
            (-190, -904, 1.65, 36),
            (-84, -1170, 47, 12),
            (-186, -891, 2.56, 96),
            (-696, -286, 1.14, 17),
            (596, 312, 16, -13),
            (703, 324, 193, 41),
            (922, 386, 4, 9),
            (937, 376, 51, 33),
            (901, 292, 97, -30),
            (1222, -218, 53, -8),
            (1390, -97, 107, 32),
            (1398, 213, 42, -27),
            (1869, -557, 161, 34),
            (1973, 592, 292, -39),
            (1976, 1274, 117, 1),
            (1542, -436, 1.4, 33),
            (1180, -38, 17, -35),
            (1083, 43, 41, 53),
            (1872, -1068, 13, -32),
            (1629, 676, 653, 27),
            (1231, 702, 242, 80),
            (-366, -169, 210, 28),
            (-889, 5, 361, -9),
            (-664, -875, 174, 27),
        ]
        return [
            Shot(
                x,
                y,
                h,
                1,
                a,
                warmup=18,
                ui=-1 if width == 43 else 0,
                lens=width,
                distance=5.1 if width == 43 else 0,
                height=0.87,
                tilt=-5.0,
            )
            for x, y, h, a in views
            for width in (80, 43)
        ]
    if subject == "highturns":
        # Long-arm banking above narrow spurs, including reversals as
        # the camera slides round the end of a rock and away again.
        rng = random.Random(127639)
        ridges = [
            (61.0, -1690.0, 145.0),
            (-221.0, -956.0, 51.0),
            (-273.0, -1194.0, 143.0),
            (-164.0, -973.0, 224.0),
            (-208.0, 790.0, 15.0),
            (328.0, 801.0, 151.0),
            (-411.0, 967.0, 182.0),
            (-717.0, -953.0, 43.0),
            (135.0, -936.0, 267.0),
            (-411.0, -772.0, 132.0),
            (462.0, -1037.0, 41.0),
            (-888.0, 759.0, 317.0),
        ]
        varied = []
        for x, y, angle in ridges:
            for k in range(21):

                def take(low, high):
                    return rng.uniform(low, high)

                side = "A" if k % 2 else "D"
                out = "D" if k % 2 else "A"
                turn = "X" if k % 3 == 2 else ""
                aim = "Q" if k % 3 else ""
                control = f"0:B{aim}{side}|39:BQ{out}{turn}|81:W{side}|112:B{turn}{out}|135:BU|159:S"
                varied.append(
                    Shot(
                        x + take(-33.0, 32.0),
                        y + take(-21.0, 24.0),
                        take(1.1, 39.7),
                        1,
                        angle + take(-83.0, 83.0),
                        take(17.0, 67.0),
                        2.18 if k % 5 else 1.0,
                        warmup=13,
                        frames=176,
                        inputs=control,
                    )
                )
        return [studies("labset")[71]] + varied
    if subject == "slopes":
        # Aim back uphill from eight boundaries between grass and talus.
        # Points are selected in pairs across the fall line.
        contacts = [
            (-192, -842, -132),
            (626, 988, -88),
            (228, -1224, 108),
            (454, -1046, 22),
            (-296, -1212, 22),
            (126, -1016, -96),
            (-502, 1130, -74),
            (-930, 1268, -107),
        ]
        shots = [
            Shot(x, y, 1.21, 1, a + offset, distance=d, height=h, tilt=t, lens=46, ui=-1, warmup=19)
            for x, y, a in contacts
            for offset, d, h, t in [(192, 4.72, -0.57, -6), (137, 24.4, 0.93, -6), (160, 86.1, 6.1, -8)]
        ]
        cliffs = [
            (528, 926, -25),
            (612, -1268, -29),
            (132, 770, 29),
            (-304, 930, -128),
            (-126, 684, 36),
            (-992, -716, 180),
            (-1010, 1200, -49),
            (-544, -694, 87),
        ]
        shots += [
            Shot(x, y, 8.7, 1, a + offset, distance=d, height=3.1, tilt=t, lens=52, ui=-1, warmup=19)
            for x, y, a in cliffs
            for offset, d, t in [(162, 51.1, 6), (211, 231, -9)]
        ]
        return shots + [studies("thaw")[i] for i in (32, 33, 34, 35, 36, 37, 38, 48, 51, 53, 57, 59)]
    if subject == "snowgarden":
        points = [
            (-84, -1170, 186),
            (-84, -1170, 114),
            (-190, -904, 36),
            (-186, -891, 96),
            (-183, -892, 139),
            (8, 1252, 125),
            (154, -1264, -45),
            (-260, -1314, 162),
            (-408, 1250, -50),
            (388, -1306, 88),
            (-516, -1196, 50),
            (-334, -928, -28),
            (-82, -1020, 17),
            (70, -1040, 11),
        ]
        # Across the slope at plant, eye and gliding height. The last
        # pictures are lowland controls sharing the same texture atlas.
        close = [
            Shot(x, y, 1.18, 1, a + b, distance=d, height=h, tilt=t, lens=44, ui=-1, warmup=21)
            for x, y, a in points
            for b, d, h, t in [(0, 0.96, -0.951, -17), (110, 1.8, -0.897, -12), (180, 6.24, -0.71, -11)]
        ]
        return (
            close
            + [studies("thaw")[i] for i in (32, 33, 34, 36, 38, 48, 49, 50)]
            + [studies("petals")[j] for j in (0, 1, 8, 10, 11, 13, 14, 15)]
        )
    if subject == "ridgecost":
        return [
            Shot(-186, -891, 1.21, 1, 96, warmup=133),
            Shot(-199, -1033, 1.32, 1, 97, 22, warmup=119),
            Shot(-129, -1084, 2.1, 1, 193, 33, rush=1, warmup=126),
            Shot(61, -1158, 7.3, 1, 122, 37, rush=1, warmup=128),
            Shot(-84, -1170, 46, 1, 186, warmup=107),
            Shot(-186, -891, 2.56, 1, 96, inputs="12:B", warmup=129),
        ]
    if subject == "sunpath":
        # Two sides of the same skyline, including low flying in the
        # shadow of the peaks and above the sea at both entrances.
        points = [
            (-84, -1170, 46, 186),
            (-190, -904, 1.64, 36),
            (-186, -891, 16, 96),
            (-689, -876, 29, 67),
            (-690, -282, 2, 17),
            (-683, -286, 215, 29),
            (-1400, -210, 432, -114),
            (-1032, 593, 310, -22),
            (-622, 606, 124, 71),
            (-450, 342, 68, 94),
            (-298, 176, 163, 98),
            (-281, 165, 27, 86),
            (115, 92, 67, 107),
            (237, 293, 24, 137),
            (246, -307, 67, 203),
            (330, -473, 69, 219),
            (539, -251, 302, 40),
            (612, 297, 2, -24),
            (907, 370, 6, 18),
            (986, 562, 66, 194),
            (1429, 375, 33, 234),
            (1376, 123, 104, 34),
            (1532, -185, 186, -26),
            (1204, 104, 3, -165),
            (1114, 5, 84, -18),
            (1169, -988, 179, 26),
            (623, 853, 148, -175),
            (-71, 699, 124, 211),
        ]
        return [
            Shot(
                x,
                y,
                h,
                1,
                a,
                warmup=17,
                ui=-1 if width == 51 else 0,
                lens=width,
                distance=5.1 if width == 51 else 0,
                height=1.0,
                tilt=-7,
            )
            for x, y, h, a in points
            for width in (51, 80)
        ]
    if subject == "thaw":
        # Fly at the edge of the remaining snow. Use exactly the same
        # places, camera distances and season when the habitat changes.
        points = [
            (-84, -1170, 186),
            (-84, -1170, 114),
            (-190, -904, 36),
            (-186, -891, 96),
            (-183, -892, 139),
            (-171, -940, 143),
            (-160, -921, 79),
            (-246, -1017, 79),
            (70, -1040, 11),
            (-689, -879, 3),
            (-748, -820, 12),
            (-670, -925, 64),
            (-1004, -468, 81),
            (-406, -776, 75),
            (-781, -729, 28),
            (-837, -808, 64),
        ]
        plants = [
            Shot(x, y, 1.2, 1, a, distance=d, height=h, tilt=t, lens=47, ui=-1, warmup=23)
            for x, y, a in points
            for d, h, t in [(1.74, -0.86, -17), (5.89, -0.81, -8)]
        ]
        rides = [Shot(x, y, h, 1, a, warmup=24) for x, y, a in points[::2] for h in (1.65, 47)]
        return (
            plants
            + rides
            + [
                Shot(-186, -891, 2.56, 1, 96, warmup=n, inputs="27:B")
                for n in [26, 39, 53, 60, 74, 84, 103, 129]
            ]
            + [Shot(-694, -880, 32, 1, a, warmup=22, target=5) for a in (0, 55, 100, 156)]
        )
    if subject.startswith("maphover"):
        hz = int(subject.removeprefix("maphover"))
        if hz not in (30, 60, 120, 240):
            raise ValueError("Unexpected map clock")
        # Launch with Shift still held, then leave the controls untouched
        # for five seconds. Exercise both free flight and an active round.
        return [
            replace(
                approach,
                ui=ui,
                inputs=f"0:W|{hz//2}:P|{hz}:{number}B|{hz+1}:-",
                warmup=1, frames=6 * hz - 1,
            )
            for ui in (0, 14)
            for number, approach in enumerate(studies("mapflight")[2:11], 1)
        ]
    if subject == "mapflight":
        # Hold inputs against an open map in a bank. Compare with a flight
        # in which the paused frames were simply cut out of the recording.
        route = Shot(
            -424,
            121,
            110,
            direction=23,
            velocity=39,
            inputs="0:B|19:BD|37:|38:B|62:S",
            warmup=11,
            frames=75,
            target=3,
        )
        pauses = [
            route,
            replace(route, inputs="0:B|19:BD|37:P|39:BXTCSV|45:GUH|73:E|74:B|98:S", frames=111),
        ]
        launches = []
        for j in range(9):
            # Press the digit outside the map first. The second time
            # it is deliberate. Then start again from a hover.
            plan = f"0:W|7:{j + 1}|17:P|27:WHGT|38:{j + 1}B|39:-|55:B"
            if j == 4:
                plan += "|78:BQ"
            if j == 5:
                plan += "|189:BU"
            if j == 7:
                plan += "|92:P|108:R"
            launches.append(
                Shot(
                    -510,
                    -421,
                    74,
                    1,
                    73,
                    23,
                    inputs=plan,
                    target=(j + 2) % 7,
                    warmup=11,
                    frames=202 if j == 5 else 121,
                )
            )
        # Stop time between parcel release and landing at the first
        # mailbox. Dismiss the map, finish the wave and resume flight.
        delivery = Shot(-401, -201, 3.87, 1, 15.54, 23, inputs="21:P|48:P", warmup=10, frames=117)
        return pauses + launches + [delivery]
    if subject == "charts":
        # Open the map at rest, with different addresses on the bag,
        # on a heading change and with all six letters delivered.
        return [
            Shot(x, y, h, agl=agl, direction=a, target=j, inputs="12:P", warmup=31)
            for j, (x, y, h, agl, a) in enumerate(
                [
                    (-680, -280, 2.2, 1, 15.54),
                    (-356, -216, 41, 1, -75),
                    (310, 118, 1.26, 1, 165),
                    (-187, 373, 8.8, 1, 102),
                    (611, 296, 1.12, 1, -24),
                    (1339, -8, 1.25, 1, -175),
                    (-1320, -119, 1158, 0, -46),
                ]
            )
        ]
    if subject == "gloves":
        shots = [
            Shot(-665, -261, 22, direction=d, bearing=a, height=h, distance=r, tilt=t, lens=l, warmup=21)
            for d, a, h, r, t, l in [
                (23, 174, 0.116, 1.32, 7, 48),
                (31, 152, 0.159, 1.3, -18, 55),
                (20, 194, 0.118, 1.48, -15, 44),
                (21, 153, 0.065, 1.46, 20, 48),
                (-138, 170, 0.137, 1.29, 4, 56),
                (-114, 181, 0.235, 1.42, 0, 62),
                (-90, 132, 0.15, 1.71, 12, 46),
                (-90, 201, 0.184, 1.52, 18, 41),
            ]
        ]
        shots += [
            Shot(
                -401,
                -201,
                3.87,
                1,
                15.54,
                23,
                distance=2.12,
                bearing=a,
                height=0.373,
                tilt=5,
                warmup=17,
                frames=58,
                lens=51,
            )
            for a in (162, 223)
        ]
        return shots
    if subject == "expression":
        # In the slope's shade, in direct sun and under the brim at speed.
        faces = [
            (11, 158, 0.724, 1.39, -2),
            (11, 202, 0.754, 1.37, 0),
            (154, 151, 0.711, 1.5, -3),
            (161, 186, 0.79, 1.89, -6),
            (-38, 221, 0.715, 1.38, 9),
            (-10, 232, 0.682, 1.41, 0),
            (-54, 168, 0.691, 1.51, 12),
            (141, 166, 0.67, 1.48, 19),
        ]
        result = [
            Shot(-634, -234, 18, direction=d, bearing=a, height=h, distance=r, tilt=t, lens=49, warmup=30)
            for d, a, h, r, t in faces
        ]
        result += [
            Shot(
                -452,
                -194,
                38,
                direction=24,
                bearing=a,
                height=0.491,
                distance=r,
                tilt=t,
                lens=46,
                velocity=56,
                rush=1,
                warmup=39,
            )
            for a, r, t in [(8, 2.48, 0), (132, 1.81, 13), (185, 1.94, 16), (225, 1.98, 12)]
        ]
        # The letter is released when the farm comes into range. Include
        # the gaze shift, blink and wave, and a return to both hands on deck.
        return result + [
            Shot(
                -401,
                -201,
                3.87,
                1,
                15.54,
                23,
                distance=2.79,
                bearing=152,
                height=0.526,
                tilt=2,
                warmup=12,
                frames=74,
            )
        ]
    if subject == "footwork":
        # Exercise the heels at hover, across water and on a turn just
        # after a steep dive. Include cases where either boot is uphill.
        verify = studies("maneuvers") + studies("archlab")
        for x, y, h, direction in [
            (1428, 57, 0.69, 165),
            (608, 274, 0.89, -16),
            (-652, -296, 0.87, 12),
            (-185, 491, 1.01, -76),
            (-688, -822, 0.98, -92),
            (-242, 181, 2.1, 41),
        ]:
            for speed in (0, 8, 25, 62):
                for inputs in [
                    "0:Q|17:QS|49:QW|74:S",
                    "0:WQ|36:S|56:BQA|97:DU",
                    "0:DQ|34:AQ|57:DS|73:BQ|117:S",
                    "0:U|18:BQ|68:QS|99:S",
                ]:
                    verify.append(Shot(x, y, h, 1, direction, speed, warmup=3, frames=147, inputs=inputs))
        return verify
    if subject == "tailoring":
        return studies("wardrobe") + studies("gestures")
    if subject == "atelier":
        # Cover both shoulder joints, the skirt opening, the waist and
        # the underside of the hem. Keep the lens and time consistent.
        cuts = studies("wardrobe")
        return [cuts[i] for i in (0, 2, 3, 4, 6, 9, 11, 13, 16, 17, 18, 20, 21, 24, 26, 29)]
    if subject == "silk":
        # Load up the cloth in a headwind, change banks and brake.
        # Look along the folds as the gust passes from belt to hem.
        return [
            Shot(
                -628, -310, 159, 1, 23, 0, bearing=a, distance=d, height=h, tilt=t,
                warmup=24, frames=208, inputs="0:S|29:B|81:BD|109:BA|135:B|149:S"
            )
            for a, d, h, t in [(29, 2.61, .167, -4), (-82, 2.48, .154, -9)]
        ]
    if subject == "wardrobe":
        # Identical lighting, lens and flight phase from several angles.
        # A near-horizontal look at the boots shows the heel on the far side.
        cuts = []
        for fast in (False, True):
            main = Shot(
                -680,
                -277,
                64,
                direction=19,
                velocity=61 if fast else 0,
                rush=int(fast),
                distance=3.76,
                height=0.148,
                tilt=-4,
                warmup=35,
            )
            cuts += [replace(main, bearing=a) for a in (0, 58, 91, 132, 183, 229, 273, 315)]
            for bearing, height, distance, tilt in [
                (-8, 0.266, 2.21, -5),
                (117, 0.614, 1.76, 5),
                (167, 0.724, 1.49, -8),
                (89, 0.175, 1.74, -6),
                (51, -0.25, 1.92, 8),
                (-15, -0.28, 2.72, 7),
                (31, 0.884, 1.5, -11),
                (167, 0.216, 2.15, -5),
            ]:
                cuts.append(replace(main, bearing=bearing, height=height, distance=distance, tilt=tilt))
        return cuts + studies("hair")
    if subject == "gestures":
        # Watch the rider through braking, acceleration, a bank reversal,
        # a delivery and the transition from a powered dive to a sea skim.
        return [
            Shot(
                -545,
                -289,
                82,
                1,
                39,
                18,
                inputs="0:BU|32:BD|57:B|58:BA|86:S",
                distance=4.21,
                bearing=-62,
                height=0.096,
                tilt=-4,
                warmup=8,
                frames=115,
            ),
            Shot(
                -642,
                -358,
                74,
                1,
                23,
                49,
                inputs="0:BW|17:S|47:W|59:BQ|76:BU",
                distance=4.74,
                bearing=89,
                height=0.106,
                tilt=-7,
                warmup=10,
                frames=98,
            ),
            Shot(
                -401,
                -201,
                3.87,
                1,
                15.54,
                23,
                distance=3.92,
                bearing=133,
                height=0.32,
                tilt=-4,
                warmup=9,
                frames=86,
            ),
            Shot(805, 349, 6.95, 1, 6.8, 58, rush=1, lift=-1, delay=71, warmup=26, frames=147),
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42, warmup=9, frames=80),
            Shot(-686, -279, 2.1, direction=16, inputs="15:W|37:B", warmup=14, frames=78),
        ]
    if subject == "drawcost":
        # Repeat after reversing treatment order to reduce the impact of
        # differences in GPU frequency across a run. See Tools/pacing.py.
        routes = [studies("pacing")[i] for i in (0, 4, 6)]
        return [
            replace(shot, omit=omission, warmup=81)
            for begin in (False, True)
            for shot in routes
            for omission in (range(10) if begin else reversed(range(10)))
        ]
    if subject == "petals":
        # Look closely at the simulated plants and compare them with the
        # same colonies from a regular chase view and from above.
        close = [
            (-690, -284, 174, -0.81, -7, 1.17),
            (-689, -286, 24, -0.79, -16, 1.26),
            (-671, -277, 88, -0.71, -21, 1.07),
            (-671, -279, 217, -0.93, -17, 1.34),
            (-695, -280, 43, -0.77, -16, 1.41),
            (-697, -282, 121, -0.68, -23, 1.21),
            (-659, -288, 97, -0.81, -11, 1.68),
            (-666, -286, 156, -0.83, -9, 1.31),
            (604, 296, 175, -0.69, -13, 7.35),
            (604, 296, 175, -0.82, -21, 2.1),
            (611, 295, 19, -0.64, -19, 1.64),
            (622, 291, -6, -0.72, -16, 1.36),
            (630, 296, 126, -0.62, -24, 1.12),
            (659, 288, 71, -0.84, -13, 1.25),
            (632, 275, 189, -0.67, -15, 1.32),
            (691, 298, -66, -0.77, -18, 1.08),
            (70, -1040, 11, -0.986, -17, 1.93),
            (-84, -1170, 186, -0.856, -17, 1.62),
            (-190, -904, 36, -0.86, -14, 2.51),
            (-84, -1170, 114, -0.86, -17, 1.42),
        ]
        return (
            [
                Shot(x, y, 1.2, 1, a, distance=d, height=h, tilt=t, lens=47, ui=-1, warmup=24)
                for x, y, a, h, t, d in close
            ]
            + studies("flora")
            + [studies("pasture")[i] for i in (2, 5, 9, 15, 16, 20, 24, 26, 30, 44, 46, 47, 49)]
        )
    if subject == "downwash":
        # Fixed cameras look straight up a lane of flowers. First a quiet
        # control, then a cruise and a fast pass in exactly the same lane.
        return [
            Shot(
                -691,
                -284,
                1.15,
                1,
                16,
                0,
                distance=11.44,
                tilt=-21.0,
                bearing=180.0,
                height=-0.65,
                lens=54.0,
                ui=-1,
                warmup=19,
                frames=71,
                inputs=keys,
            )
            for keys in ("0:S", "0:S|26:W|55:S", "0:S|26:B|43:S")
        ] + [
            Shot(
                622,
                296,
                1.12,
                1,
                -24,
                0,
                distance=14.3,
                tilt=-11.0,
                bearing=173.0,
                height=-0.64,
                lens=43.0,
                ui=-1,
                warmup=19,
                frames=86,
                inputs="0:S|28:B|46:S",
            ),
            Shot(
                604,
                296,
                1.12,
                1,
                -21,
                0,
                distance=7.35,
                tilt=-13.0,
                bearing=196.0,
                height=-0.61,
                lens=50.0,
                ui=-1,
                warmup=19,
                frames=68,
                inputs="0:S|26:W",
            ),
        ]
    if subject == "windrow":
        # The first two cameras look down the trail with the broom held
        # just out of the way. Repeat at a typical pace, full speed, in a
        # climbing turn and during a hard stop with a look back.
        return [
            Shot(
                -696,
                -286,
                1.09,
                1,
                18,
                21,
                distance=9.6,
                tilt=-42,
                bearing=174.0,
                height=-0.73,
                lens=79.0,
                ui=-1,
                warmup=23,
                frames=46,
            ),
            Shot(
                611,
                296,
                1.12,
                1,
                -24,
                47,
                rush=1,
                steer=1,
                delay=34,
                distance=8.33,
                tilt=-37,
                bearing=-138.0,
                height=-0.67,
                lens=84.0,
                ui=-1,
                warmup=23,
                frames=56,
            ),
            Shot(-696, -286, 1.12, 1, 18, 21, warmup=17, frames=68),
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42, warmup=13, frames=65),
            Shot(599, 263, 1.13, 1, 4, 35, inputs="0:B|23:BD|54:BDU|64:BX|88:S", warmup=11, frames=91),
            Shot(-696, -286, 1.03, 1, 16, 28, inputs="0:W|32:WM:31:-6|49:SM|108:S", warmup=17, frames=132),
        ]
    if subject == "crosswind":
        return [
            replace(t, warmup=t.warmup + n, frames=1)
            for t in studies("windrow")
            for n in range(0, t.frames, 12)
        ]
    if subject == "nesting":
        views = [
            (2, 5, 67.0, 79, -45, 64),
            (-38, 3, 53.4, 2, -36, 66),
            (-44, 7, 49.5, 153, -23, 74),
            (-3, 3, 54.6, 90.0, -22, 71),
            (3, 6, 54.1, -72.0, -14, 73),
            (31, 10, 63.0, 122, -28, 71),
            (47, -8, 62.0, -64, -18, 56),
            (11, 11, 54.5, -32, -16, 57),
            (21, 12, 60.0, 89, -20, 73),
            (56, 5, 48.2, 34.0, -23.0, 64),
            (-21, -2, 46.9, 96, -13, 77),
            (-18, -2, 45.89, 0, -4, 69),
        ]
        return [
            Shot(
                *channel(4, 0, 1.2),
                0,
                95.0,
                distance=10.0,
                height=3.61,
                lens=43.0,
                tilt=-1.0,
                ui=-1,
                warmup=27,
                frames=84,
            )
        ] + [
            Shot(
                *channel(u, v, h),
                0,
                a + ARCH_BEARING,
                distance=0.92,
                height=0.0,
                tilt=t,
                lens=lens,
                ui=-1,
                warmup=15,
            )
            for u, v, h, a, t, lens in views
        ]
    if subject == "prism":
        # The reflected opening should have the same silhouette as the
        # directly visible one, including water lit through the low gap.
        return (
            studies("arch")[:19]
            + [
                Shot(
                    *channel(u, v, h),
                    0,
                    a + ARCH_BEARING,
                    distance=1.8,
                    height=0.0,
                    tilt=t,
                    lens=73.0,
                    ui=-1,
                    warmup=21,
                )
                for u, v, h, a, t in [
                    (0, -214, 18, 0, -7),
                    (-1, -120, 23, 0, -9),
                    (0, -95, 7.1, 0, -5),
                    (-4, -69, 4, 0, -13),
                    (0, -27, 4, 0, -18),
                    (-7, -24, 4, 18, -19),
                    (0, 0, 8, 0, -22),
                    (0, 9, 7, 180, -22),
                    (17, 4, 6, 84, -33),
                    (0, 25, 4, 180, -6),
                    (0, 56, 8, 180, -13),
                    (17, 87, 1, 183, -4),
                    (0, 137, 4, 180, -6),
                    (15, 176, 13, 186, -9),
                ]
            ]
            + studies("arch")[25:37]
        )
    if subject == "archlab":
        result = []
        for sign in (1, -1):
            face = ARCH_BEARING + (0 if sign == 1 else 180)
            for u in (-10.0, 0.0, 11.0):
                for h in (1.05, 8.0, 18.0, 23.0, 79.0):
                    result.append(
                        Shot(*channel(u, -112 * sign, h), 0, face, 61.0, rush=1, warmup=9, frames=108)
                    )
        rng = random.Random(51194)
        tactics = [
            "0:B",
            "0:BQ",
            "0:BU|54:B|66:BQ|97:B",
            "0:B|37:BU|65:BQ|95:B",
            "0:B|43:BX|62:BDX|101:BS|133:W",
            "0:BZ|31:BAZ|57:BDU|85:BD|108:BU|114:BAQ",
            "0:BX|28:BAQ|64:BDX|73:BX|92:S|132:B",
            "0:BM:26:-2|30:BM|48:BDM:-19:3|81:BAU|108:B",
            "0:B|44:BU|57:BUX|91:BX|124:S|146:W",
            "0:B|28:BQ|43:BA|62:BU|89:B|127:BZ",
            "0:W|51:U|97:D|122:BU",
            "0:BC|22:BM:-32:6|49:BM|88:BD|107:BUQ",
        ]
        for i in range(288):
            sign = rng.choice((1, -1))
            x = rng.uniform(-83.0, 83.0)
            y = -sign * rng.uniform(48.0, 138.0)
            h = rng.choice([0.89, 1.03, 4.0, 12.0, rng.uniform(18.0, 43.0), rng.uniform(34.0, 95.0)])
            offset = rng.uniform(-23.0, 23.0) if i % 2 else rng.uniform(-56.0, 56.0)
            face = ARCH_BEARING + math.degrees(math.atan2(offset - x, -y))
            result.append(
                Shot(
                    *channel(x, y, h),
                    0,
                    face,
                    rng.uniform(17.0, 73.0),
                    zoom=rng.choice((1.0, 1.0, 2.18)),
                    inputs=tactics[i % len(tactics)],
                    warmup=8,
                    frames=167,
                )
            )
        return result
    if subject == "passage":
        return [
            Shot(
                *channel(offset, -149 * sign, h),
                0,
                ARCH_BEARING + (0 if sign == 1 else 180),
                57.0,
                warmup=9,
                frames=133,
                inputs=controls,
            )
            for offset, sign, h, controls in [
                (-3, 1, 1.13, "0:B"),
                (1, -1, 2.85, "0:B|89:BU|116:B"),
                (12, 1, 13.0, "0:B|38:BX|67:B|94:BQ|115:B"),
                (-8, -1, 1.12, "0:B|43:BU|87:B|111:BD"),
                (-4, 1, 78.0, "0:B|22:BQ|82:B|103:BA"),
                (44, -1, 4.1, "0:B|52:BX|80:B|121:S"),
            ]
        ]
    if subject == "arch":
        # Photograph the silhouette, then traverse the opening from both
        # sides at tide level, at mid height and above the cap.
        views = [
            (0, -220, 2, 0, 7, 76),
            (8, -184, 5, 0, 8, 60),
            (-15, -155, 19, 4, 3, 65),
            (6, -116, 5, -4, 10, 77),
            (4, -88, 1, 0, 13, 84),
            (0, -35, 1, 0, 15, 99),
            (0, -9, 5, 0, 18, 93),
            (0, 8, 8, 0, 6, 88),
            (0, 34, 14, 180, 14, 90),
            (0, 89, 1, 180, 13, 91),
            (0, 111, 1, 180, 10, 86),
            (-16, 137, 23, 174, 4, 72),
            (-83, 111, 14, 139, 9, 68),
            (-131, 27, 54, 98, -12, 83),
            (-58, -141, 68, 18, -13, 72),
            (82, -123, 92, -38, -21, 76),
            (83, 36, 97, -118, -35, 91),
            (0, -49, 118, 0, -56, 91),
            (0, 0, 142, 0, -81, 86),
            (12, 0, 4, 80, 15, 81),
            (-11, -1, 3, -83, 6, 81),
            (10, -15, 3, -72, 11, 83),
            (2, -12, 9, 0, 64, 92),
            (33, 53, 11, 174, 19, 84),
            (39, -46, 18, 185, 0, 71),
        ]
        result = [
            Shot(
                *channel(u, v, h),
                0,
                a + ARCH_BEARING,
                distance=1.9,
                height=0.0,
                tilt=t,
                lens=fov,
                ui=-1,
                warmup=19,
            )
            for u, v, h, a, t, fov in views
        ]
        for sign in (1, -1):
            for offset, h in ((0.0, 1.04), (12.0, 12.0), (-5.0, 78.0)):
                take = Shot(
                    *channel(offset, -125 * sign, h),
                    0,
                    ARCH_BEARING + (0 if sign == 1 else 180),
                    60.0,
                    rush=1,
                )
                result += [
                    replace(take, warmup=frame)
                    for frame in (16, 27, 38, 45, 51, 57, 60, 63, 66, 69, 77, 87)
                ]
        return result
    if subject == "startup":
        return [Shot(warmup=24, ui=1)]
    if subject == "orbit":
        # Pairs differ only in their view control. Their entire flight paths
        # should coincide, including throughout a bank into a dive.
        result = []
        for t, steer, look in [
            (Shot(-717, -268, 2.61, 1, 13, 0), "0:.", "0:.|19:Z|54:.|82:X|115:."),
            (
                Shot(611, 296, 1.11, 1, -24, 42),
                "0:B|42:BD|75:B|105:BU|114:B",
                "0:B|23:BX|42:BDX|63:BD|75:B|105:BU|114:B",
            ),
            (
                Shot(1370, 131, 1.21, 1, 169, 54),
                "0:B|49:BA|93:B|131:.",
                "0:B|16:BM:-18:-1|38:BM|49:BAM|71:BA|93:B|131:.",
            ),
            (
                Shot(-491, -272, 1281, 0, -54, 57),
                "0:B|81:BQ|106:B|140:S",
                "0:B|17:BM:25:-2|47:BM|69:B|81:BQ|106:B|140:S",
            ),
        ]:
            result += [replace(t, inputs=control, warmup=11, frames=148) for control in (steer, look)]
        return result
    if subject == "maneuvers":
        # Quick reversals, mid-curve braking, lifting and diving at the
        # saddle and repeated travel to and from both sides of the rider.
        turns = [
            "0:B|42:BA|73:BD|116:BA|156:B|179:S|206:W|260:.",
            "0:BX|35:BQX|59:BZ|94:BD|127:BUZ|178:B|191:SA|217:WX|268:.",
            "0:B|24:BM:-25:-4|53:BDM|89:BDM:33:5|122:BA|173:BX|197:B|231:S",
            "0:W|23:U|55:BQ|72:BDQ|112:BAQ|142:B|172:BU|196:BAU|226:BC|238:BX|253:B|284:S",
            "0:WA|29:SD|68:WDA|89:WX|110:WA|172:BUZ|193:BQZ|233:BD|258:BA|281:S",
            "0:S|23:U|84:BD|121:BQX|168:B|205:WAM:21:-6|237:WAM|265:S",
        ]
        seeds = studies("tracking") + studies("headwalls")[::9]
        return [
            replace(t, inputs=turns[(i + k) % len(turns)], warmup=15, frames=303)
            for i, t in enumerate(seeds)
            for k in range(4)
        ]
    if subject == "tracking":
        # The regular chase camera only, with a low pass, a turn, a
        # cliff, a skim and an upper-air shot in both directions.
        return [
            Shot(-696, -286, 1.12, 1, 18, 21),
            Shot(-695, -284, 1.41, 1, 8, 46, rush=1, steer=-1, delay=39),
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42),
            Shot(805, 349, 6.95, 1, 6.8, 58, rush=1, lift=-1, delay=71),
            Shot(778, -496, 3.46, 1, -8.0, 57, rush=1, lift=-1, delay=48),
            Shot(1575, 142, 1.3, 1, 174, 49, rush=1, steer=1, delay=38),
            Shot(1342, -51, 0.92, 1, -41, 57, rush=1, steer=-1, delay=48),
            Shot(-682, -165, 1327, 0, -49, 56, rush=1, steer=1, delay=39),
            Shot(-327, -633, 1121, 0, 20, 54, rush=1, steer=-1, delay=42),
            Shot(19, 112, 1383, 0, -29, 61, rush=1),
            Shot(-105, -417, 1135, 0, -8, 48, rush=1, lift=-1, delay=34),
            Shot(-699, -287, 1.2, 1, 14, 49, 2.18, steer=-1, delay=42, rush=1),
            Shot(-684, -876, 18.0, 1, 26, 38, steer=1, delay=59, rush=1, target=5),
            Shot(-455, -218, 5.0, 1, 15.54, 26, ui=1),
            Shot(-680, -280, 2.2, 1, 15.54, 0, ui=1),
        ]
    if subject == "chase":
        return [
            replace(t, warmup=f, frames=1)
            for k, t in enumerate(studies("tracking"))
            for f in ((22, 48, 71, 90, 109, 134, 156) if k in (3, 4) else (12, 25, 39, 49, 59, 69, 88))
        ]
    if subject == "motion":
        # Record continuous turns to catch single-frame jumps between stills.
        return [
            replace(t, warmup=12, frames=150 if k in (3, 4) else 82)
            for k, t in enumerate(studies("tracking"))
        ]
    if subject == "couloirs":
        return (
            [studies("geology")[i] for i in (23, 24, 25, 26, 27, 28, 29, 32, 35, 19, 13, 38)]
            + [
                Shot(x, y, h, 0, a, distance=1.0, height=0, tilt=t, lens=f, ui=-1, warmup=17)
                for x, y, h, a, t, f in [
                    (-613, -808, 738, -134, 6, 29),
                    (-611, -816, 742, -116, 14, 29),
                    (-716, -919, 764, -71, 16, 37),
                    (-696, -930, 775, -115, 11, 38),
                    (-696, -950, 791, -112, 13, 48),
                    (-712, -971, 803, -112, 13, 48),
                    (-752, -953, 816, -54, -12, 61),
                    (-738, -990, 836, 31, -42, 53),
                    (-774, -837, 722, -142, 14, 41),
                    (-814, -825, 722, -94, 14, 42),
                    (-881, -913, 696, -118, 24, 80),
                    (-724, -848, 746, -58, 9, 68),
                    (-723, -914, 722, -80, 8, 64),
                    (-698, -853, 686, -106, 27, 76),
                ]
            ]
            + studies("snow")
        )
    if subject == "geology":
        # Compare geological silhouettes, pastures, the saddle and the
        # sea-to-glacier transition under exactly the same light.
        return (
            [studies("daylight")[i] for i in (28, 54, 58, 59, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71)]
            + [
                Shot(x, y, z, 0, a, distance=2.0, height=0, tilt=t, ui=-1, lens=f, warmup=23)
                for x, y, z, a, t, f in [
                    (1120, 138, 229, 127, 14, 49),
                    (1120, 138, 229, 127, 16, 26),
                    (376, 75, 213, 86, 16, 76),
                    (-65, -18, 235, 75, 11, 46),
                    (234, 242, 349, 63, 15, 66),
                    (168, 512, 307, 81, 21, 66),
                    (-119, 315, 347, 121, 9, 49),
                    (-205, 591, 382, 101, 11, 53),
                    (-368, 661, 391, 64, 11, 56),
                    (-724, 287, 397, -74, 12, 63),
                    (-637, -421, 359, -96, 21, 68),
                    (-375, -611, 506, -131, 17, 60),
                    (-551, -722, 596, -111, 15, 61),
                    (-645, -804, 732, -132, 8, 62),
                    (-738, -912, 791, -75, 6, 47),
                    (-673, -888, 818, -67, -16, 71),
                    (-676, -704, 855, 96, -34, 64),
                    (-808, -117, 372, -66, 23, 72),
                    (-1098, 206, 681, 223, -7, 56),
                    (-1322, 91, 531, -6, -13, 66),
                    (-137, 275, 673, 161, -17, 74),
                    (799, 1226, 710, 211, -14, 72),
                    (1316, -1546, 726, 125, -15, 75),
                    (-980, -583, 982, -167, -6, 86),
                    (1321, -235, 489, -28, 1, 53),
                    (871, 373, 199, -19, -3, 48),
                    (1559, 529, 497, 44, -5, 77),
                    (596, -183, 1001, -29, -14, 45),
                    (1244, -411, 724, 14, -17, 92),
                    (1417, -683, 381, 116, -6, 52),
                ]
            ]
            + [
                Shot(x, y, h, 1, a, v, rush=1, warmup=f)
                for x, y, h, a, v in [
                    (-699, -878, 9.0, -151, 34),
                    (-750, -818, 8.0, -117, 57),
                    (-139, 516, 37.0, 42, 53),
                    (692, 428, 43.0, 136, 58),
                    (-1175, 208, 96.0, 121, 42),
                ]
                for f in (9, 24, 49, 71)
            ]
        )
    if subject == "daylight":
        return (
            studies("panorama")
            + [
                Shot(x, y, z, 0, a, distance=2, height=0, tilt=t, ui=-1, lens=86, warmup=29)
                for x, y, z, a, t in [
                    (-472, 249, 1437, -54, -13),
                    (-72, -119, 1297, -51, -4),
                    (377, -127, 1363, -37, -7),
                    (-551, 242, 1247, -50, -12),
                    (-453, -284, 1398, -34, -36),
                    (1312, -721, 1217, -76, -6),
                    (201, 311, 954, -112, 21),
                    (1377, -192, 861, 66, 11),
                    (1282, -501, 1193, 133, -15),
                    (1738, -480, 414, 178, -16),
                    (630, 258, 691, -123, -28),
                    (-613, -426, 418, 22, -14),
                    (-228, -47, 527, 82, -23),
                    (275, -402, 508, -136, -27),
                    (660, 16, 398, 128, -27),
                    (-140, -210, 370, 12, 7),
                    (476, -433, 281, 114, 16),
                    (1301, -21, 264, 135, 5),
                ]
            ]
            + [
                replace(t, frames=1, warmup=f)
                for t in studies("throughcloud")
                for f in (28, 69, 92, 142, 181)
            ]
        )
    if subject == "throughcloud":
        # Four transects through the baked density field. The fifth
        # repeats the first path in clear air above the bank.
        return [
            Shot(x, y, z, 0, a, 61, rush=1, warmup=17, frames=198)
            for x, y, z, a in [
                (47, 305, 926, -50),
                (-671, -2, 1031, 60),
                (-163, -406, 1002, -30),
                (1348, 391, 838, 10),
                (47, 305, 1417, -50),
            ]
        ]
    if subject == "mists":
        return [
            replace(t, warmup=f, frames=1)
            for t in studies("throughcloud")
            for f in (23, 46, 58, 67, 76, 84, 96, 107, 129, 163)
        ] + [
            replace(t, warmup=f, frames=1, distance=9.8, tilt=-9, lens=53, bearing=129)
            for t in studies("throughcloud")[:4]
            for f in (58, 67, 73, 85)
        ]
    if subject == "aerial":
        # Camera rings centred on the same populations from low to high.
        view = studies("sward")
        return (
            [
                view[i]
                for i in (0, 2, 6, 7, 13, 14, 15, 19, 22, 26, 32, 34, 36, 43, 46, 48, 49, 50, 51, 52, 53)
            ]
            + [
                Shot(x, y, 1.1, direction=a, distance=d, tilt=-49, ui=-1, height=-0.76, lens=62)
                for x, y, a in [(-687, -288, 15), (712, 307, -10), (-365, -208, 8), (-1024, -57, 286)]
                for d in (37, 53, 64, 91, 117, 162, 260, 458)
            ]
            + [
                Shot(-686, -291, 4.81, direction=22, velocity=48, lift=1, rush=1, warmup=f)
                for f in (16, 28, 41, 49, 57, 68, 79, 92, 113, 135)
            ]
        )
    if subject == "panorama":
        # Record the entire horizon from three elevations. Successive
        # frames overlap across the longitude seam and include the sun.
        result = studies("clouds")
        for elevation in (492, 975, 1410):
            result.extend(
                Shot(
                    235,
                    -165,
                    elevation,
                    0,
                    azimuth,
                    distance=0.5,
                    height=0,
                    tilt=16 if elevation < 1000 else 9,
                    lens=82,
                    ui=-1,
                    warmup=26,
                )
                for azimuth in (-55, 4, 64, 124, 184, 244)
            )
        return result + [
            Shot(x, y, z, 0, a, 56, rush=1, steer=bank, delay=8, warmup=f)
            for x, y, z, a, bank in [
                (-682, -165, 1327, -49, 1),
                (-327, -633, 1121, 20, -1),
                (191, -567, 1239, 70, 1),
                (578, 509, 1170, 202, -1),
            ]
            for f in (6, 15, 25, 35, 46)
        ]
    if subject == "grasscost":
        # Several runs in opposite orders to limit the influence of
        # frequency changes. Only the submitted meadow passes change.
        routes = [studies("pacing")[i] for i in (0, 1, 4)]
        return [
            replace(t, layers=i, warmup=120)
            for order in ((7, 3, 1, 0, 2, 6), (6, 2, 0, 1, 3, 7))
            for t in routes
            for i in order
        ]
    if subject == "sward":
        # Revisit the same wildflower runs while changing the groundcover.
        # The final group approaches at a shallow angle from both sides
        # of a tile boundary and from above the canopy.
        return (
            studies("flora")
            + [studies("pasture")[i] for i in (1, 2, 7, 9, 12, 17, 18, 21, 25, 30, 32, 42, 44, 46, 47, 48)]
            + [
                Shot(-679, -279, 1.3, direction=15.54, velocity=v, warmup=f)
                for v, f in [(0, 63), (18, 18), (18, 27), (38, 26), (38, 59), (56, 15), (56, 41)]
            ]
            + [
                Shot(x, y, h, direction=a, distance=d, tilt=t, ui=-1, height=offset, lens=62)
                for x, y, h, a, d, t, offset in [
                    (-680, -280, 1.1, 15, 1.6, -12, -0.91),
                    (-680, -280, 1.1, -166, 1.6, -12, -0.81),
                    (-698, -284, 1.1, 63, 2.32, -16, -0.75),
                    (-688, -279, 1.1, 72, 2.6, -26, -0.76),
                    (-682, -278, 1.1, -25, 3.26, -17, -0.6),
                    (-649, -270, 1.1, 28, 4.69, -13, -0.73),
                    (-683, -282, 1.1, 15, 19, -62, -0.67),
                    (-680, -280, 1.1, 15, 31, -47, -0.3),
                    (-680, -280, 1.1, 15, 63, -46, -0.84),
                    (-680, -280, 1.1, 15, 107, -42, -0.71),
                    (-680, -280, 1.1, 15, 192, -53, -0.71),
                    (-680, -280, 1.1, 15, 337, -44, -0.71),
                ]
            ]
            + [Shot(-737, -820, 1.4, direction=-92, velocity=34, warmup=f) for f in (24, 39, 55, 63)]
        )
    if subject == "willow":
        return (
            studies("hair")
            + studies("crest")
            + [studies("sills")[i] for i in (9, 36, 39, 71, 72, 73, 74, 75)]
            + studies("spray")
            + [
                Shot(
                    1519,
                    22,
                    77,
                    0,
                    169,
                    50,
                    rush=1,
                    steer=-1,
                    delay=24,
                    distance=3.82,
                    bearing=56,
                    tilt=-11,
                    height=-0.16,
                    lens=51,
                    warmup=f,
                )
                for f in (5, 22, 28, 32, 37, 44, 54, 61)
            ]
            + [
                Shot(
                    0,
                    440,
                    1292,
                    0,
                    -39,
                    61,
                    rush=1,
                    warmup=f,
                    distance=2.14,
                    height=0.374,
                    bearing=-27,
                    tilt=2,
                )
                for f in (3, 11, 19, 26, 33, 41, 56, 67)
            ]
            + [
                Shot(
                    1531,
                    42,
                    11,
                    1,
                    165,
                    51,
                    rush=1,
                    lift=-1,
                    delay=4,
                    distance=3.64,
                    bearing=21,
                    tilt=-4,
                    height=0.15,
                    lens=55,
                    warmup=12,
                    frames=66,
                )
            ]
        )
    if subject == "postbag":
        # A negative radius tracks the real package trajectory for inspection.
        result = []
        approaches = studies("deliver")
        for i, t in enumerate(approaches):
            a = math.radians(t.direction)
            x = t.x + 30 * math.cos(a)
            y = t.y + 30 * math.sin(a)
            for frame, turn, d, lens in [(5, -4, -2.54, 23), (8, 43, -2.46, 27), (19, 22, -3.78, 25)]:
                result.append(
                    Shot(
                        x,
                        y,
                        9.3,
                        direction=t.direction,
                        warmup=frame,
                        target=i,
                        distance=d,
                        height=0.014,
                        tilt=-8,
                        bearing=turn,
                        lens=lens,
                    )
                )
        return result
    if subject == "letters":
        result = studies("postbag")
        for t in studies("deliver"):
            result.extend(
                replace(t, ui=0, zoom=1, warmup=f, frames=1) for f in (29, 31, 33, 36, 41, 47, 56, 63)
            )
        return result + [
            Shot(-309, -169, 1.75, 1, 177, 28, lift=-1, warmup=43, frames=42),
            replace(studies("deliver")[0], warmup=23, zoom=1, ui=0, frames=46),
            replace(studies("deliver")[4], warmup=22, zoom=1, ui=0, frames=44),
            replace(studies("deliver")[5], warmup=22, zoom=1, ui=0, frames=41),
        ]
    if subject == "branches":
        return studies("boughs") + studies("orchard")
    if subject == "orchardrun":
        return studies("grovewind") + [
            studies("boughs")[i] for i in (0, 1, 2, 3, 6, 10, 11, 13, 16, 21, 26, 32, 34)
        ]
    if subject == "grovewind":
        # Reuse the original flight lines. Start at full lift so the broom
        # meets each crown while it is still moving fast enough to shed leaves.
        lines = [
            Shot(-418, -224, 5.2, direction=2, velocity=28, warmup=12, frames=82),
            Shot(147, 190, 46, 0, 80, 21, lift=-1, warmup=11, frames=58),
            Shot(154, 211, 49.5, 0, 111, 0, warmup=80, frames=70),
            Shot(-394, -218, 137.2, 0, -57, 0, warmup=81, frames=72),
            Shot(-421, -144, 3.3, direction=-13, velocity=24, warmup=14, frames=68),
            Shot(-309, -169, 1.75, 1, 177, 28, lift=-1, warmup=15, frames=68),
            Shot(170, 180, 4.8, direction=134, velocity=25, warmup=10, frames=70),
        ]
        return [
            replace(t, velocity=42, rush=1, warmup=4) if t.velocity else t for t in lines
        ] + [replace(lines[0], velocity=8, warmup=1, frames=26)]
    if subject == "pollen":
        field = studies("grovewind")
        return (
            [replace(t, warmup=t.warmup + f, frames=1) for t in field for f in (2, 14, 23, 31, 38, 46, 53)]
            + [
                replace(
                    t,
                    warmup=t.warmup + f,
                    frames=1,
                    bearing=bear,
                    distance=5.5,
                    tilt=-7,
                    height=0.23,
                    lens=67,
                )
                for t in [field[i] for i in [0, 1, 4, 5, 6]]
                for bear in [69, -21, 148]
                for f in (29, 51)
            ]
            + [replace(field[0], warmup=45, frames=32), replace(field[4], warmup=40, frames=28)]
        )
    if subject == "boughs":
        # Planted positions at Bellflower and Kingfisher read from the
        # optional -GroveSurvey. Aim at the same crown from a ring of
        # distances spanning the silhouette LODs, from shade into sunlight.
        shapes = [
            (-394.34, -217.32, 129.32, 8.13, 17),
            (-382.41, -159.62, 121.69, 9.73, 32),
            (151.89, 213.61, 39.55, 9.77, -163),
            (166.97, 204.60, 39.11, 10.69, 107),
            (-358.0, -219.97, 117.42, 5.99, 148),
            (-369.26, -172.87, 117.06, 9.02, -63),
        ]
        poses = [
            (1.67, 0.53, -4, 0, 45),
            (0.61, 0.75, -3, 70, 47),
            (0.56, 0.81, -14, -130, 43),
            (1.16, 0.34, 11, -30, 53),
            (4.82, 0.48, -11, 5, 28),
        ]
        shots = [
            Shot(x, y, z + h * f, 0, heading + turn, tilt=t, distance=d * h, height=0, ui=-1, lens=lens)
            for x, y, z, h, heading in shapes
            for d, f, t, turn, lens in poses
        ]
        return shots + studies("woodland")[:6]
    if subject == "sills":
        return studies("gorge") + [
            Shot(x, y, z, 0, direction=a, tilt=t, distance=d, height=0, ui=-1, lens=54)
            for x, y, z, a, d, t in [
                (-209, 434, 134, 87, 31, 7),
                (-208, 434, 134, 77, 37, -34),
                (-214, 504, 213, 144, 42, -24),
                (-240, 492, 213, 33, 32, -5),
                (-240, 495, 215, 23, 89, -47),
                (-319, 665, 312, 103, 61, -3),
                (-332, 674, 316, 146, 104, -19),
                (-73, 267, 77, 129, 40, -26),
                (-72, 285, 86, 29, 19, 4),
                (-72, 295, 98.9, 72, 17, 9),
                (-71, 293, 97.8, 93, 37, -10),
                (-76, 289, 100, 121, 33, -24),
                (-77, 289, 96, 119, 7, 24),
                (-72, 276, 78, 82, 14, 8),
                (-73, 288, 96, 13, 21, -3),
                (-72, 289, 97, 77, 35, -11),
                (-75, 283, 82, 159, 39, 14),
                (-197, 445, 136, 94, 24, 28),
                (-198, 446, 169, 104, 125, 4),
                (-205, 456, 192, 96, 74, -21),
            ]
        ]
    if subject == "gorge":
        ledges = [
            (-76, 282, 88.1, 92, 49, 8),
            (-77, 286, 93.7, 74, 37, 5.6),
            (-76, 281, 82.1, 96, 17, 4),
            (-78, 295, 102.1, 113, 23, 11),
            (-78, 297, 102.9, 24, 12, 2),
            (-76, 286, 89.4, 151, 15, -12),
            (-74, 278, 81.4, 51, 14, -18),
            (-78, 298, 108.2, 88, 54, -71),
            (-77, 276, 85.4, 34, 34, -6),
            (-76, 282, 88.2, 92, 18, 15),
            (-197, 447, 145, 127, 37, 8),
            (-197, 448, 137.9, 53, 20, 2),
            (-200, 453, 162.1, 143, 53, -6),
            (-202, 455, 178, 81, 86, 1),
            (-202, 453, 173, 29, 81, -1),
            (-206, 458, 201.8, 57, 34, -24),
            (-207, 461, 206.4, 109, 13, -17),
            (-200, 449, 151.5, 58, 48, -37),
            (-208, 449, 144.6, 84, 47, 22),
            (-199, 450, 169, 83, 47, -9),
        ]
        shots = [
            Shot(x, y, z, 0, direction=azimuth, distance=d, height=0.1, tilt=t, ui=-1, lens=55)
            for x, y, z, azimuth, d, t in ledges
        ]
        return (
            studies("falls")
            + shots
            + studies("rills")[22:28]
            + [
                Shot(-211, 493, 4.32, 1, -66, 32, lift=-1, rush=1, delay=27, warmup=t)
                for t in [14, 19, 25, 29, 35, 41, 47, 53, 58, 65, 72, 77]
            ]
            + [
                Shot(-77, 324, 2.1, 1, -87, 23, lift=-1, delay=32, warmup=t)
                for t in [18, 34, 40, 46, 52, 58, 64, 73, 81, 93, 107, 117]
            ]
        )
    if subject == "pacing":
        # Render the whole flight but read the framebuffer just once per
        # pass, after the timing samples. No camera changes mid-interval.
        return [
            Shot(-686, -279, 2.1, direction=16, warmup=120),
            Shot(-699, -285, 1.27, direction=16, velocity=27, warmup=164),
            Shot(-434, -206, 5.4, direction=32, velocity=23, warmup=129),
            Shot(-72, 156, 3.7, direction=93, velocity=26, warmup=132),
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42, warmup=112),
            Shot(835, 351, 7.2, 1, 11, 55, rush=1, lift=-1, delay=37, warmup=145),
            Shot(1521, -63, 0.98, 1, 171, 57, rush=1, warmup=148),
            Shot(-232, -507, 971, 0, -141, 50, rush=1, warmup=140),
            Shot(-670, -856, 6.7, direction=-97, velocity=25, warmup=115),
            Shot(-198, 386, 31, 1, 98, 21, warmup=106),
        ]
    if subject == "orchard":
        # First revisit the earlier capture points. Walk around the windbreak
        # at Bellflower and then ride through the same crowns at flight speed.
        close = [
            (-392, -221, 6.8, 22, 13, -3),
            (-389, -224, 6.4, 147, 12, -2),
            (-379, -230, 5.1, 218, 17, -0.7),
            (-370, -215, 6, 167, 14, -3),
            (-348, -215, 6.1, 263, 16, -3),
            (-338, -220, 5.4, 7, 16, -1),
            (-359, -161, 6.1, 28, 12, -2),
            (-382, -158, 5.6, 212, 16, -2.3),
            (-388, -149, 5.6, 87, 8.2, -1.1),
            (-359, -149, 5.7, 197, 17, -1.6),
            (153, 190, 5.7, 165, 15, -1.2),
            (153, 190, 5.7, 55, 9, -1.2),
            (174, 216, 4.7, 190, 13, -0.6),
            (-78, 135, 9.0, 211, 12, -1.4),
        ]
        places = [
            Shot(
                x,
                y,
                h,
                direction=azimuth,
                distance=d,
                height=level,
                tilt=4 if level < -1.5 else -3,
                ui=-1,
                lens=47,
            )
            for x, y, h, azimuth, d, level in close
        ]
        passes = [
            Shot(-418, -224, 5.2, direction=2, velocity=28),
            Shot(-421, -144, 3.3, direction=-13, velocity=24),
            Shot(-321, -161, 6.4, direction=193, velocity=28),
            Shot(170, 180, 4.8, direction=134, velocity=25),
            Shot(139, 176, 9.7, direction=49, velocity=24),
        ]
        return (
            studies("woodland")
            + places
            + [replace(t, warmup=f) for t in passes for f in (23, 34, 45, 61, 77)]
        )
    if subject == "waterfront":
        return (
            studies("gardens")[:11]
            + studies("porch")
            + [studies("snow")[2]]
            + studies("rills")
            + studies("spray")
        )
    if subject == "stones":
        return studies("rills") + studies("reefs")[21:33] + studies("spray")[:8] + studies("coast")[:10]
    if subject == "shorecasts":
        source = studies("reefs")
        result = source[21:33]
        for n in (22, 23, 24, 26, 29):
            shot = source[n]
            result.extend(
                replace(shot, distance=distance, tilt=tilt, direction=shot.direction + turn)
                for distance, tilt, turn in ((6, -21, 27), (12, -2, -41), (24, -44, -16))
            )
        return result + studies("coast") + studies("snow")[4:9] + studies("rills")[13:23]
    if subject == "spray":
        impact = studies("impact")
        return [
            replace(impact[k], warmup=impact[k].warmup + n, frames=1)
            for k, frames in enumerate(
                [[9, 14, 20, 37], [13, 16, 19, 24], [12, 15, 19, 26, 36], [21, 24, 27, 32, 43]]
            )
            for n in frames
        ] + studies("wake")[:3]
    if subject == "rills":
        # The first set looks across the actual waterline from different
        # sides. Later views test the banks during low, moving passes.
        views = [
            (-404, -71, 87.1, -91, 5.3),
            (-273, -127, 64.6, 82, 7.0),
            (-683, -38, 124.6, -72, 9),
            (-839, 37, 138.3, 106, 14),
            (-179, -169, 52.6, -136, 13),
            (-59, -21, 43.7, 122, 9.2),
            (93, 6, 40.0, -56, 23),
            (137, 202, 38.9, 64, 19),
            (207, 188, 37.2, 91, 9),
            (300, 14, 35.0, -107, 9.0),
            (414, 55, 27.4, -68, 8),
            (472, 97, 18.7, 47, 14),
            (602, 20, 13.1, -44, 12),
            (-82, 151, 60.7, 172, 6.3),
            (-77, 192, 66.6, 11, 6.1),
            (-87, 254, 74.5, 153, 8),
            (-88, 318, 110.0, 104, 14),
            (-140, 382, 121.6, 189, 7.6),
            (-150, 407, 127.3, 38, 9),
            (-232, 502, 214.5, 152, 9),
            (-235, 558, 228.2, 136, 9),
            (-275, 682, 312.5, 49, 11),
        ]
        return (
            [
                Shot(
                    x,
                    y,
                    z + 0.69,
                    0,
                    yaw,
                    tilt=-14 if j % 4 else -5,
                    height=0.035,
                    distance=radius,
                    ui=-1,
                    lens=61,
                )
                for j, (x, y, z, yaw, radius) in enumerate(views)
            ]
            + [
                studies("woodland")[11],
                studies("woodland")[12],
                studies("woodland")[2],
                Shot(-65, 66, 3.9, direction=83, zoom=1.3),
                Shot(-83, 176, 5, direction=92, zoom=1.3),
                Shot(-86, 254, 3.45, direction=-88, zoom=1.0),
            ]
            + studies("falls")[:4]
            + studies("falls")[7:12]
            + studies("river")[1:9]
            + [
                Shot(x, y, 1.26, 1, yaw, 28, 1.13, warmup=n)
                for x, y, yaw in [
                    (-414, -44, -25),
                    (-238, -139, 7),
                    (117, 165, 22),
                    (-67, 137, 111),
                    (-93, 318, 107),
                    (-148, 399, 126),
                ]
                for n in (12, 27)
            ]
        )
    if subject == "gardens":

        def farm(dx, dy, h, radius, yaw, tilt, lens=49):
            a = math.radians(15.54)
            c, s = math.cos(a), math.sin(a)
            return Shot(
                -360 + dx * c - dy * s,
                -191 + dy * c + dx * s,
                115.8 + h,
                0,
                15.54 + yaw,
                distance=radius,
                height=0,
                tilt=tilt,
                lens=lens,
                ui=-1,
            )

        return (
            [
                farm(-6.046, -1.82, 1.21, 2.43, -16, -7, 34),
                farm(-6.11, 4.202, 1.19, 2.48, 17, -14, 39),
                farm(-7.2, 1.19, 4.41, 3.95, 18, 3),
                farm(-7.22, 4.13, 4.39, 1.78, -12, -6),
                farm(-6.9, 8.57, 1.74, 4.42, -26, -19),
                farm(-6.72, 8.79, 1.91, 2.97, -9, -9, 35),
                farm(-6.0, 1.17, 3.2, 12, 11, -7),
                farm(-7.24, 4.13, 4.33, 16, -24, -6, 41),
                farm(-7.0, 4.0, 4.14, 40, -11, -7, 46),
            ]
            + studies("residents")[:15]
            + studies("porch")[:5]
            + studies("deliver")[:5]
        )
    if subject == "impact":
        return [
            Shot(1405, -26, 14, 0, 147, lift=-1, delay=3, warmup=21, frames=84),
            Shot(
                1405,
                -26,
                14,
                0,
                147,
                lift=-1,
                delay=3,
                warmup=20,
                frames=61,
                bearing=79,
                tilt=-22,
                distance=5.6,
                height=-0.031,
            ),
            Shot(1423, -43, 39, 0, 169, 27, lift=-1, delay=6, warmup=27, frames=48),
            Shot(805, 349, 6.95, 1, 6.8, 58, rush=1, lift=-1, delay=71, warmup=104, frames=60),
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42, warmup=13, frames=53),
            # Same lane from the chase and side cameras at full pressure.
            Shot(-696, -286, 1.12, 1, 18, 42, rush=1, warmup=17, frames=48),
            Shot(-696, -286, 1.12, 1, 18, 42, rush=1, warmup=17, frames=31, distance=5.12, tilt=-13, bearing=76),
            # Quiet and brisk controls pass through the same flowers below 100 km/h.
            Shot(-696, -286, 1.12, 1, 18, 6.3, warmup=1, frames=26),
            Shot(-696, -286, 1.12, 1, 18, 21, warmup=1, frames=25, distance=5.12, tilt=-13, bearing=76),
        ]
    if subject == "snowruns":
        trials = [
            (-461, -825, 105),
            (-813, -898, 128),
            (-964, -1103, 109),
            (-1253, -1328, 104),
            (-1208, -1308, 2),
            (-941, -1140, 33),
            (-976, -1332, 4),
            (-762, -1021, 36),
            (-1025, -1025, 15),
            (-820, -1016, 44),
            (-1249, -1230, 127),
            (-905, -1259, -10),
        ]
        high = [Shot(x, y, 4.0, 1, angle, 50, inputs="0:BQ|63:B|117:BU") for x, y, angle in trials]
        coast = [
            Shot(1377, -282, 1, 1, -38, 57, inputs="0:B|23:BA|61:B|76:BD"),
            Shot(1203, -687, 1.4, 1, -39, 57, inputs="0:B|43:BA|69:B|79:BD"),
            Shot(1575, 142, 1.3, 1, 174, 49, inputs="0:B|46:BA|82:B"),
            Shot(1342, -51, 0.92, 1, -41, 57, inputs="0:B|48:BA|84:B"),
        ]
        return [replace(s, warmup=i) for s in high + coast for i in [12, 39, 69, 98, 126]]
    if subject == "reel":
        # Flight controls and the stereo game mix throughout. The camera
        # comes round to see a wave and the light along the broom.
        # Two seconds per bar of First Post. Cut on the notes at 30 Hz.
        return [
            # 0–12 s. Through the flowers to Bellflower Farm.
            Shot(-690, -283, 1.67, 1, 16, inputs="31:W|88:B", warmup=17, frames=120),
            Shot(-704, -286, 1.12, 1, 16, 51, inputs="0:B|27:BA|46:B|73:BD", warmup=12, frames=75),
            Shot(-445, -213, 5.21, 1, 16, 23, inputs="0:W|71:S", ui=1, warmup=14, frames=105),
            # Pass to one side of the roof to keep chimney smoke out of the lens.
            Shot(
                -401,
                -196.3,
                3.87,
                1,
                15.54,
                23,
                distance=2.98,
                bearing=151,
                height=0.48,
                tilt=1,
                warmup=12,
                frames=60,
            ),
            # 12–25 s. Lake, gorge and the two arms of the tarn.
            Shot(310, 118, 1.26, 1, 165, inputs="0:W|48:B|79:BA", warmup=12, frames=90, target=1),
            Shot(-187, 373, 8.8, 1, 102, inputs="11:W|58:BU", warmup=14, frames=105, target=2),
            Shot(
                -61,
                -1073,
                1.21,
                1,
                -119,
                inputs="23:W|49:WA|73:W|81:WB|102:WBU",
                warmup=9,
                frames=105,
                target=3,
            ),
            Shot(
                -184,
                -1192,
                1.22,
                1,
                42,
                inputs="8:B|54:BX|76:B|87:BD|117:BU",
                warmup=17,
                frames=90,
                target=3,
            ),
            # 25–40 s. A gust along the cape, a dive and the arch.
            Shot(611, 296, 1.11, 1, -24, 42, rush=1, steer=1, delay=42, warmup=9, frames=90, target=3),
            Shot(
                703,
                235,
                1.15,
                1,
                19,
                52,
                rush=1,
                steer=-1,
                delay=46,
                warmup=16,
                frames=60,
                bearing=78,
                distance=6.05,
                height=0.48,
                lens=71,
                tilt=-19,
                swing=33,
                target=3,
            ),
            Shot(805, 349, 6.95, 1, 6.8, 58, rush=1, lift=-1, delay=71, warmup=15, frames=135, target=4),
            Shot(1342, -51, 0.92, 1, -41, 57, inputs="0:B|48:BA|84:B", warmup=11, frames=75, target=4),
            replace(studies("passage")[1], inputs="0:B|104:BU", warmup=6, frames=90, target=5),
            # 40–52 s. Snowmelt and the two sides of the arête.
            Shot(-186, -891, 2.56, 1, 96, inputs="8:B|56:BQ|99:BU", warmup=10, frames=120, target=5),
            Shot(-762, -1021, 4.0, 1, 36, 50, inputs="0:BQ|63:B|117:BU", warmup=9, frames=120, target=5),
            Shot(
                -781, -958, 881.0, 0, 84, 52, inputs="0:B|18:BA|56:B|84:BU", warmup=11, frames=120, target=5
            ),
            # 52–64 s. Leave the ridges in a bank of cumulus.
            Shot(47, 305, 926, 0, -50, 61, inputs="0:B|51:BU|103:B", warmup=21, frames=120, target=5),
            Shot(
                -1320,
                -119,
                1158,
                0,
                -46,
                inputs="0:B|46:BU|83:B|113:BA|131:B",
                warmup=31,
                frames=120,
                target=5,
            ),
            Shot(
                119,
                681,
                1216,
                0,
                -49,
                62,
                inputs="0:B|13:BA|30:B|57:BQ|76:B",
                warmup=15,
                frames=120,
                target=5,
            ),
        ]
    if subject in ("postcards", "companions"):
        preview = studies("preview")
        # Match the solo reel cameras, or ride with Pip in the actual mail round.
        prints = [preview[i] for i in (0, 2, 17, 25, 30, 32, 41, 43, 47, 52, 56, 60, 72, 77, 85, 90, 93)]
        return [replace(p, ui=14) for p in prints] if subject == "companions" else prints
    if subject == "preview":
        result = []
        for shot in studies("reel"):
            for j in range(5):
                frame = round((shot.frames - 1) * j / 4.0)
                result.append(replace(shot, warmup=shot.warmup + frame, frames=1))
        return result
    if subject == "pasture":
        # Long low runs in different directions across the cape. The
        # pale anemones on the ridge should persist into the next shot.
        views = [
            (723, 235, 17),
            (682, 276, -19),
            (678, 249, -53),
            (643, 311, -40),
            (853, 374, -14),
            (928, 354, 7),
            (924, 368, -29),
            (736, 256, -67),
            (664, 183, 24),
            (615, 234, -13),
            (617, 343, -35),
            (856, 226, 137),
            (915, 331, 29),
            (920, 353, 162),
            (817, 367, -138),
            (937, 314, -14),
            (365, 406, -21),
            (-694, -284, 34),
            (-1370, -88, 6),
            (-677, 387, -12),
        ]
        result = [Shot(x, y, 1.9, direction=yaw, zoom=1.2, warmup=29) for x, y, yaw in views]
        for x, y, yaw in [
            (611, 296, -24),
            (659, 248, 14),
            (837, 345, 5),
            (859, 367, -12),
            (707, 218, -32),
            (651, 312, -37),
            (745, 299, -59),
            (766, 308, -63),
        ]:
            result += [
                Shot(x, y, 1.11, 1, yaw, 42, rush=1, steer=1 if yaw < -20 else -1, delay=42, warmup=n)
                for n in (23, 41, 56)
            ]
        result += [
            Shot(818, 316, 97, direction=13, zoom=1.66),
            Shot(767, 298, 48, direction=-17, zoom=1.61),
            Shot(697, 231, 1.2, direction=-24, distance=2.3, tilt=-16, height=-0.817, ui=-1),
            Shot(862, 359, 1.3, direction=17, distance=3.6, tilt=-12, height=-0.79, ui=-1),
            Shot(718, 297, 1.54, direction=-28, distance=7.8, tilt=-13, height=-1.13, ui=-1),
            Shot(720, 264, 315, 0, 43, distance=79, tilt=-65, height=-108, ui=-1),
        ]
        return result
    if subject == "blossom":
        return studies("pasture") + studies("flora") + studies("crest")[:8] + studies("residents")[:3]
    if subject == "coastal":
        rocks = studies("reefs")
        return (
            studies("pasture")
            + rocks[21:33]
            + rocks[42:50]
            + studies("hair")[9:12]
            + [replace(rocks[23], warmup=i) for i in range(17, 111, 10)]
            + [replace(rocks[25], warmup=i) for i in range(11, 82, 10)]
        )
    if subject == "flora":
        return [
            Shot(warmup=59),
            Shot(-683, -282, 1.6, direction=14, distance=2.2, height=-0.969, tilt=-21, ui=-1),
            Shot(-688, -273, 1.4, direction=17, distance=1.82, height=-0.94, tilt=-27, ui=-1),
            Shot(-670, -272, 1.65, direction=-150, distance=2.12, height=-1.24, tilt=-15, ui=-1),
            Shot(-678, -266, 1.41, direction=-67, distance=2.67, height=-1.011, tilt=-16, ui=-1),
            Shot(-664, -265, 1.24, direction=-14, distance=1.67, height=-0.81, tilt=-18, ui=-1),
            Shot(-651, -274, 1.26, direction=22, distance=2.07, height=-0.916, tilt=-24, ui=-1),
            Shot(-687, -289, 1.32, direction=91, distance=2.16, height=-0.83, tilt=-11, ui=-1),
            Shot(-701, -271, 1.61, direction=165, distance=1.86, height=-1.18, tilt=-35, ui=-1),
            Shot(-663, -259, 2.44, direction=11, distance=4.47, height=-1.942, tilt=-21, ui=-1),
            Shot(-645, -286, 2.34, direction=-31, distance=5.24, height=-1.615, tilt=-9, ui=-1),
            Shot(z=1.25, velocity=26, steer=1, delay=17, warmup=31),
            Shot(z=0.92, velocity=34, rush=1, warmup=39),
            Shot(-586, -278, 1.42, direction=-17, velocity=32, steer=1, delay=12, warmup=28),
            Shot(-558, -230, 7, direction=16, zoom=1.72),
            Shot(-683, -251, 41, direction=113, zoom=1.82),
            Shot(-418, -171, 2.2, direction=7, distance=5, height=-1.69, tilt=-13, ui=-1),
            Shot(-721, -863, 1.56, direction=-21, distance=6, height=-0.92, tilt=-17, ui=-1),
            Shot(-697, -868, 2.1, direction=-53, zoom=1.3),
        ]
    if subject == "falls":
        return [
            Shot(-195, 418, 49, direction=97, zoom=1.5),
            Shot(-198, 450, 173, 0, 135, distance=68, height=0.3, tilt=2, ui=-1),
            Shot(-185, 404, 28, 1, 104, distance=27, height=-1.8, tilt=4, ui=-1),
            Shot(-196, 444, 14, 1, 126, distance=16, height=2, tilt=28, ui=-1),
            Shot(-212, 486, 5.4, direction=-75, velocity=33, rush=1, warmup=26),
            Shot(-212, 486, 5.4, direction=-75, velocity=33, rush=1, lift=-1, warmup=47),
            Shot(-201, 444, 72, direction=-37, zoom=1.67, lift=-1, velocity=26, warmup=24),
            Shot(-73, 220, 8, direction=93, zoom=1.82),
            Shot(-75, 268, 7.4, direction=95, distance=16, height=3.6, tilt=18, ui=-1),
            Shot(-72, 295, 2.8, direction=107, distance=12, height=-1.6, tilt=19, ui=-1),
            Shot(-171, 375, 79, direction=-37, zoom=1.71),
            Shot(-224, 533, 17, direction=-65, zoom=1.43),
            Shot(-228, 488, 7, direction=-74, zoom=1.44),
            Shot(-261, 647, 12, direction=-65, zoom=1.71),
            Shot(-284, 679, 18, direction=134, zoom=1.52),
            Shot(-315, 706, 37, direction=-43, zoom=1.64),
            Shot(62, 216, 245, direction=136, zoom=1.91),
            Shot(-206, 460, 207.8, 0, -60, distance=13, height=0.8, tilt=-26, ui=-1),
            Shot(-206, 460, 207, 0, 105, distance=21, height=-3, tilt=-15, ui=-1),
            Shot(-199, 449, 153, 0, 35, distance=25, height=-3, tilt=13, ui=-1),
            Shot(-205, 455, 28, 1, -36, distance=79, height=-4, tilt=-39, ui=-1),
        ]
    if subject == "ambient":
        return [
            Shot(-195, 414, 14, direction=106, zoom=1.42, velocity=9, warmup=11, frames=116),
            Shot(1187, -192, 14, direction=-32, zoom=1.6, frames=143),
            Shot(411, 396, 13, direction=26, velocity=22, zoom=1.25, frames=134, target=2),
            Shot(1568, -45, 1.3, 1, 165, 41, 1.42, rush=1, warmup=8, frames=170),
            Shot(-680, -280, 2.2, direction=16, velocity=26, steer=-1, delay=78, warmup=9, frames=108),
        ]
    if subject == "snow":

        def hut(x, y, z, angle, distance, tilt=-12, lens=52):
            c, s = math.cos(math.radians(-160)), math.sin(math.radians(-160))
            return Shot(
                -684 + x * c - y * s,
                -876 + y * c + x * s,
                670.45 + z,
                0,
                -160 + angle,
                height=0,
                tilt=tilt,
                lens=lens,
                distance=distance,
                ui=-1,
                target=5,
            )

        return [
            studies("stops")[10],
            studies("stops")[11],
            studies("porch")[5],
            studies("deliver")[5],
            hut(-7.45, -1.774, 1.2, 32, 9.48, -11, 54),
            hut(-6.42, 3.15, 1.21, -17, 5.77, -2),
            hut(2.0, -2.65, 8.7, 31, 14, -24),
            hut(-1.78, -5.73, 5.8, 69, 8.1, -6),
            hut(0.0, 0.0, 4.9, 153, 42, -21, 51),
            hut(0.0, 0.0, 3.2, 62, 74, -57),
            hut(-17.0, 2.31, 1.4, -11.0, 23.1, 8),
            hut(0.0, 0.0, 4.7, -39, 68, -18),
            hut(0.0, 0.0, 3.0, 11, 169, -24),
            Shot(-563, -823, 712, 0, -156, 48, 1.46, rush=1, warmup=21, target=5),
            Shot(-713, -888, 27, direction=22, velocity=32, zoom=1.61, warmup=32, target=5),
            Shot(-669, -865, 2.81, direction=-141, velocity=15, zoom=1.34, warmup=11, target=5),
            Shot(-681, -846, 25, direction=-84, zoom=1.5, target=5),
            Shot(-609, -741, 117, direction=-127, zoom=1.58, target=5),
        ]
    if subject == "woodland":
        return [
            Shot(-407, -171, 8.6, direction=9, distance=17, height=-3, tilt=6, ui=-1),
            Shot(-427, -187, 10, direction=55, distance=9, height=-3, tilt=-17, ui=-1),
            Shot(-431, -144, 6, direction=101, distance=11, height=-2, tilt=-8, ui=-1),
            Shot(-388, -230, 2, direction=15, distance=13, height=4, tilt=6, ui=-1),
            Shot(-321, -167, 10, direction=-107, distance=13, height=-3, tilt=-17, ui=-1),
            Shot(-693, -199, 11, direction=22, distance=19, height=-1, tilt=-8, ui=-1),
            Shot(-697, -193, 42, direction=24, zoom=1.8),
            Shot(-620, -113, 22, direction=-4, zoom=1.57),
            Shot(-469, -95, 55, direction=6, zoom=1.34),
            Shot(-382, -76, 53, direction=-23, velocity=37, zoom=1.26),
            Shot(-156, 47, 9, direction=60, zoom=1.56),
            Shot(-68, 162, 6, direction=102, distance=12, height=3, tilt=-4, ui=-1),
            Shot(153, 201, 3, direction=128, distance=16, height=2, tilt=5, ui=-1),
            Shot(303, 416, 12, direction=-16, distance=11, height=-3, tilt=0, ui=-1),
            Shot(499, 362, 17, direction=72, distance=16, height=-3, tilt=-3, ui=-1),
            Shot(-34, -303, 72, direction=54, zoom=1.3),
            Shot(-64, -412, 122, direction=24, zoom=1.3),
            Shot(-513, -91, 2, direction=21, velocity=52, rush=1, warmup=43),
            Shot(-472, -300, 4, direction=15, velocity=43, rush=1, warmup=39),
            Shot(-411, -197, 68, direction=103, zoom=1.89),
            Shot(-179, 44, 110, direction=-81, zoom=1.63),
        ]
    if subject == "visits":
        return studies("stops") + studies("porch") + studies("deliver")
    if subject == "portrait":
        return studies("residents") + studies("hair") + studies("crest")[:8]
    if subject == "contact":
        return (
            studies("snow") + studies("stops") + studies("porch")[:5] + studies("hair") + studies("crest")
        )
    if subject == "hair":
        return studies("courier") + [
            Shot(0, 440, 1292, 0, -19, 61, rush=1, warmup=25),
            Shot(
                0,
                440,
                1292,
                0,
                -39,
                61,
                rush=1,
                warmup=42,
                distance=2.14,
                height=0.374,
                bearing=-27,
                tilt=2,
            ),
            Shot(
                0,
                440,
                1292,
                0,
                -72,
                53,
                rush=1,
                warmup=38,
                distance=2.04,
                height=0.511,
                bearing=126,
                tilt=-5,
            ),
            Shot(
                -561,
                -182,
                58,
                direction=16,
                velocity=36,
                rush=1,
                warmup=29,
                distance=1.94,
                height=0.463,
                bearing=51,
                tilt=-4,
            ),
            Shot(
                -561,
                -182,
                58,
                direction=16,
                velocity=26,
                steer=-1,
                delay=9,
                warmup=36,
                distance=2.68,
                height=0.415,
                bearing=23,
                tilt=-14,
            ),
            Shot(
                -561,
                -182,
                58,
                direction=16,
                velocity=26,
                steer=1,
                delay=9,
                warmup=32,
                distance=3.94,
                height=0.415,
                bearing=-17,
                tilt=-14,
            ),
        ]
    if subject == "ridge":
        return studies("woodland") + studies("crest")
    if subject == "flightlab":
        return studies("stress") + studies("explore") + studies("crest")
    if subject == "labset":
        return studies("flightlab") + studies("ridgelab") + studies("headwalls")
    if subject == "headwalls":
        # Diagonal approaches to the steeper outcrops, rock faces and trees.
        # Start on both sides of the broom's turning circle.
        rng = random.Random(446291)
        tests = []
        for x, y in [
            (-1071, -1056),
            (-721, -985),
            (-1070, 856),
            (-224, 468),
            (-152, 319),
            (-651, 44),
            (-425, -213),
            (-260, 51),
            (809, 373),
            (814, -521),
            (1163, -91),
            (552, 736),
            (61, 198),
            (-118, -1318),
            (94, 720),
            (-871, 231),
        ]:
            for i in range(16):
                a = (i * 22.5 + rng.uniform(-10, 10)) * math.pi / 180.0
                d = rng.uniform(18, 143)
                tests.append(
                    Shot(
                        x - d * math.cos(a),
                        y - d * math.sin(a),
                        rng.choice([0.91, 5.0, 19.0, 61.0]),
                        direction=a * 180 / math.pi,
                        velocity=rng.choice([21, 52, 61]),
                        zoom=rng.choice([1, 2.18]),
                        steer=rng.choice([-1, 1, 0]),
                        lift=rng.choice([-1, -1, -1, 0]),
                        rush=int(rng.random() < 0.85),
                        delay=rng.randint(9, 66),
                        frames=213,
                    )
                )
        return tests
    if subject == "ridgelab":
        # Cross each of the four tile transitions in both directions.
        # The long oblique cuts also traverse the steep sides of the pass.
        shots = []
        for edge in range(4):
            a = edge * math.pi * 0.5
            c, s = math.cos(a), math.sin(a)
            for k in range(9):
                for reverse in (-1, 1):
                    outward = 256.0 - 19 * reverse
                    tangent = 61.6 * (k - 4)
                    shots.append(
                        Shot(
                            -640 + c * outward - s * tangent,
                            -896 + s * outward + c * tangent,
                            1.21 if k % 2 else 21.0,
                            direction=edge * 90 + (180 if reverse < 0 else 0) + (-12 + 3 * k),
                            velocity=56,
                            zoom=1 if k % 3 else 2.18,
                            rush=1,
                            lift=-1,
                            delay=k + 3,
                            frames=182,
                        )
                    )
        for x, y, a in [
            (-694, -943, -113),
            (-792, -1061, 76),
            (-737, -854, -119),
            (-853, -706, 4),
            (-468, -937, 151),
            (-829, -733, -54),
            (-712, -770, -72),
            (-656, -899, 21),
        ]:
            for turn in (-1, 0, 1):
                shots.append(
                    Shot(
                        x,
                        y,
                        2.2,
                        direction=a,
                        velocity=56,
                        zoom=2.18 if turn else 1,
                        rush=1,
                        lift=-1,
                        delay=31,
                        steer=turn,
                        frames=300,
                    )
                )
        return shots
    if subject == "crest":
        sequences = [
            (
                Shot(805, 349, 6.95, 1, 6.8, 58, rush=1, lift=-1, delay=71),
                [24, 49, 63, 76, 87, 104, 130, 149],
            ),
            (
                Shot(778, -496, 3.46, 1, -8.0, 57, rush=1, lift=-1, delay=48),
                [10, 23, 35, 46, 59, 79, 111, 134],
            ),
            (Shot(830, 516, 5.8, 1, -9, 50, rush=1, lift=-1, delay=53), [14, 30, 46, 54, 79, 100, 123]),
            (Shot(817, 305, 14.51, 1, -18, 44, rush=1, lift=-1, delay=63), [17, 32, 53, 75, 109]),
            (Shot(884, 412, 4.35, 1, 9, 29, 1.0, lift=-1, delay=87), [36, 75, 91, 112]),
            (Shot(1203, -154, 4.45, 1, -104, 32, rush=1, lift=-1, delay=35), [9, 23, 35, 58, 71]),
            (Shot(-686, -294, 1.1, 1, 7, 47, rush=1, steer=-1, delay=14), [29, 48]),
            (Shot(1575, 142, 1.3, 1, 174, 49, rush=1, steer=1, delay=38), [23, 57]),
        ]
        return [replace(shot, warmup=f) for shot, frames in sequences for f in frames]
    if subject == "shoreline":
        return studies("coast") + [
            Shot(1564, 72, 1, 1, -17, 54, 1.0, -1, rush=1, delay=18, warmup=24),
            Shot(1500, -66, 800, 0, -24, 31, 1.53, warmup=21),
            Shot(1640, 634, 207, 0, 13, 26, 1.42),
            Shot(1312, -715, 512, 0, -29, 28, 1.3),
            Shot(1921, 140, 142, 0, 0, 0, 1.6),
            Shot(1758, 412, 18, 0, -29, 40, 1.2),
            Shot(79, -814, 513, 0, 136, 24, 1.8),
            Shot(826, 314, 60, direction=6, zoom=2.1),
            Shot(-201, 417, 47, direction=93, zoom=1.41),
            Shot(1405, -26, 0.82, 1, 172, 61, 1.0, 0.0, rush=1, warmup=43),
        ]
    if subject == "tide":
        return (
            studies("shoreline")
            + studies("wake")
            + [
                Shot(1362, 14, 1.18, 0, -52, 41, rush=1, steer=1, delay=21, warmup=25),
                Shot(1362, 14, 2.48, 0, -52, 47, steer=-1, delay=19, warmup=40),
                Shot(1192, 76, 2.1, 0, -147, 35, 1, delay=17, warmup=18),
                Shot(1188, 65, 1.03, 0, -99, 22, 1, distance=5.74, height=-0.14, bearing=29, tilt=-7),
                Shot(1371, -312, 1.03, 0, -104, 57, 1, rush=1, steer=1, delay=17, warmup=43),
                Shot(1465, 296, 5.61, 0, -91, 25, 1.4, steer=-1, lift=-1, delay=17, warmup=34),
                Shot(
                    1445,
                    -37,
                    1.47,
                    0,
                    185,
                    28,
                    1.0,
                    distance=7.76,
                    height=0.22,
                    bearing=134,
                    tilt=1,
                    warmup=29,
                ),
                Shot(1191, 116, 4.12, 0, 167, distance=22, height=-0.12, tilt=-26, ui=-1),
                Shot(1059, 322, 8, 0, -24, distance=36, height=1.2, tilt=-17, ui=-1),
                Shot(1052, 112, 8.6, 0, 165, distance=9, height=0.12, tilt=-78, ui=-1),
                Shot(854, 26, 2.62, 0, 153, distance=12, height=0.14, tilt=-22, ui=-1),
                Shot(-201, 416, 29, 1, 65, distance=24, height=-4, tilt=4, ui=-1),
                Shot(155, -43, 5.72, 1, 49, 26, 1.0, lift=-1, delay=20, warmup=29),
                Shot(74, 111, 2.72, 1, 12, 52, 1.0, steer=-1, delay=21, rush=1, warmup=26),
                Shot(142, 171, 1.72, 1, 46, 29, 1.27, steer=1, delay=32, warmup=44),
            ]
        )
    if subject == "headland":
        # Sea level and overhead views of the same cuts. The last group
        # follows the film's approach to the lip in the in-game camera.
        return (
            studies("coast")
            + [
                Shot(x, y, h, 0, a, distance=2.3, height=0.0, tilt=t, lens=fov, ui=-1, warmup=18)
                for x, y, h, a, t, fov in [
                    (1075, 374, 3.0, 92.0, 6.0, 26.0),
                    (1017, 1600, 53, 97, 10, 52),
                    (1372, 1875, 238, 170, 0, 79),
                    (1485, -1812, 129, 180, 7, 69),
                    (1928, -584, 359, -142, -13, 75),
                    (1580, 1610, 485, 175, -28, 89),
                    (1245, 644, 2.0, 169, 7.0, 69.0),
                    (1260, 610, 37.0, 168, 9.0, 43.0),
                    (1034, 521, 28.0, 120.0, 4.0, 64.0),
                    (995, 504, 109.0, 205.0, -7.0, 66.0),
                    (1297, 77, 41.0, -163.0, 3.0, 74.0),
                    (1132, 350, 95, 171, -7, 72),
                    (1120, 458, 5.0, 178, 19.0, 81.0),
                    (1186, -476, 1.0, -157.0, 8.0, 77.0),
                    (1336, -632, 37.0, 168.0, 6.0, 76.0),
                    (996, -212, 61.0, 172.0, 11.0, 64.0),
                    (1093, 114, 2.0, 31.0, 14.0, 66.0),
                    (1133, 14, 1.7, 79.0, 9.0, 65.0),
                    (1241, 215, 14.0, 149.0, 10.0, 81.0),
                    (1215, 211, 128.0, 169.0, -47.0, 82.0),
                    (1145, 490, 1.6, -55.0, 5.0, 71.0),
                    (1340, 556, 35.0, -117.0, -1.0, 76.0),
                    (1237, 29, 2.0, -86.0, 6.0, 69.0),
                    (1221, -80, 6.0, -99.0, 11.0, 71.0),
                    (1398, 396, 1.0, 7.0, 6.0, 69.0),
                    (1301, -512, 7.0, 149.0, 12.0, 67.0),
                    (1503, 264, 315.0, -166.0, -24.0, 90.0),
                    (1076, 326, 217.0, 169.0, -42.0, 82.0),
                    (1516, 133, 0.93, -53.4, 3.0, 78.0),
                    (1516, 133, 11.0, -53.4, 7.0, 33.0),
                    (1833, -1207, 70.0, -36.0, 3.0, 68.0),
                    (1687, 1074, 182.0, 24.0, -6.0, 83.0),
                    (1811, -261, 3.0, 68.0, 9.0, 68.0),
                    (1631, -491, 312.0, -2.0, -13.0, 82.0),
                ]
            ]
            + [replace(studies("tracking")[3], warmup=f) for f in range(22, 149, 7)]
        )
    if subject == "swash":
        surf = studies("surf")
        return [surf[k] for k in (0, 3, 6, 10, 16, 22, 32, 33, 34, 39, 42)] + surf[45:70]
    if subject == "surf":
        # Match the water at grazing, glint and survey angles in the open
        # and under a headland. The last two passes show an actual entry.
        result = [
            Shot(
                1516.0,
                133.0,
                height,
                0,
                heading,
                distance=2.3,
                height=0.0,
                tilt=angle,
                lens=78.0,
                ui=-1,
                warmup=19,
            )
            for heading in (-53.4, -33.0, 87.0, 166.0, -107.0)
            for height, angle in ((0.83, -6.0), (4.74, -21.0), (16.8, -52.0))
        ]
        result += studies("reefs")[21:33]
        result += [
            Shot(x, y, h, 0, a, distance=1.4, height=0.0, tilt=tilt, ui=-1, lens=71)
            for x, y, h, a, tilt in [
                (957.0, -331.0, 3.0, -79.0, -61.0),
                (1032, 330, 4.0, 188.0, -75.0),
                (1208.0, 134.0, 1.2, 163.0, -47.0),
                (1193.0, 107.0, 6.3, -16.0, -47.0),
                (1053.0, 91.0, 0.93, -119.0, -37.0),
                (1049.0, 80.0, 25.0, 113.0, -32.0),
            ]
        ]
        result += studies("coast")[:12]
        result += [replace(studies("tracking")[k], warmup=f) for k in (5, 6) for f in (26, 49, 63, 74, 82)]
        result += [
            Shot(
                1467.0,
                31.0,
                1.02,
                0,
                176.0,
                27.0,
                distance=8.2,
                tilt=t,
                bearing=b,
                warmup=54,
                height=-0.39,
                lens=73.0,
            )
            for t, b in [(-61, 0), (-22, 42), (-21, 117), (-11, 156)]
        ]
        result += [
            Shot(
                1471.0,
                23.0,
                1.06,
                0,
                -54.0,
                58.0,
                rush=1,
                distance=7.8,
                tilt=t,
                bearing=b,
                warmup=43,
                height=-0.21,
                lens=76.0,
            )
            for t, b in [(-61, 0), (-22, 42), (-21, 117), (-11, 156)]
        ]
        result += [replace(studies("tracking")[3], warmup=f) for f in (95, 105, 115, 120, 126, 135, 144)]
        result += studies("river")[1:5]
        return result
    if subject == "reefs":
        return (
            studies("coast")
            + [
                Shot(1022, 353, 2.01, 0, 192, distance=17, tilt=-8, ui=-1),
                Shot(1023, 368, 0.91, 0, 203, distance=10, tilt=-13, ui=-1),
                Shot(1017, 410, 2.71, 0, 138, distance=15, tilt=-17, ui=-1),
                Shot(965, 484, 3.21, 0, 218, distance=33, tilt=-13, ui=-1),
                Shot(1071, 301, 13.1, 0, 145, distance=19, tilt=-16, ui=-1),
                Shot(960, -340, 0.79, 0, 138, distance=23, tilt=-12, ui=-1),
                Shot(959, -336, 0.86, 0, 197, distance=7, tilt=-11, ui=-1),
                Shot(956, -312, 1.3, 0, 188, distance=18, tilt=-6, ui=-1),
                Shot(1189, 103, 0.86, 0, 161, distance=9, tilt=-15, ui=-1),
                Shot(1194, 101, 6, 0, 194, distance=37, tilt=-12, ui=-1),
                Shot(1115, 130, 1.36, 0, 12, distance=15, tilt=-11, ui=-1),
                Shot(1161, 359, 3.41, 0, 36, distance=24, tilt=-16, ui=-1),
            ]
            + studies("tide")[39:48]
            + studies("crest")[:8]
            + studies("snow")[10:16]
        )
    if subject == "coast":
        # Low passage, glancing light at the snout of a headland, exposed
        # strata from above, then a dive and its recovery to sea level.
        return [
            Shot(1044, 101, 1.05, 0, 53, 40, 1.26, rush=1, warmup=22),
            Shot(1079, 313, 1.11, 0, 93, 59, rush=1, warmup=33),
            Shot(1041, 454, 1.11, 0, -117, 26, 1.1, warmup=23),
            Shot(1048, 379, 46, 0, -121, 0, 1.65),
            Shot(1063, 565, 54, 0, -149, 0, 1.42),
            Shot(1483, 21, 3, 0, 166, 49, 1.3, rush=1, warmup=35),
            Shot(1238, 103, 16, 0, 147, 15, 1.5),
            Shot(1066, -120, 5.3, 0, -42, 26, 1.38),
            Shot(947, -374, 28, 0, -117, 40, 1.12, warmup=25),
            Shot(1012, -570, 1.22, 0, -79, 61, 1.15, rush=1, warmup=27),
            Shot(1062, -576, 62, 0, 1, 0, 1.6),
            Shot(1075, 389, 157, 0, 252, 32, 1.67),
            Shot(1104, 288, 11, 1, 54, 0, 1.29),
            Shot(990, 414, 4, 1, 51, 53, 1.1, lift=-1, rush=1, warmup=40),
            Shot(990, 414, 4, 1, 51, 53, 1.1, lift=-1, rush=1, warmup=87),
            Shot(990, 414, 4, 1, 51, 53, 1.1, lift=-1, rush=1, warmup=120),
            Shot(1113, 43, 24, 0, 74, 0, distance=9, tilt=6, ui=-1),
            Shot(965, -338, 33, 0, 181, 0, distance=10, tilt=14, ui=-1),
            Shot(1033, 352, 22, 0, 198, 0, distance=7, tilt=17, ui=-1),
            Shot(1024, 371, 13, 0, 219, 0, distance=2, tilt=16, ui=-1),
            Shot(1193, 16, 0.94, 0, 48, 0, distance=7, tilt=4, ui=-1),
        ]
    if subject == "light":
        return studies("clouds") + [
            Shot(-691, -177, 1170, 0, -33, 60, 1, rush=1, warmup=37),
            Shot(-343, -209, 1258, 0, -30, 62, 1, rush=1, warmup=31),
            Shot(-120, 288, 1183, 0, -73, 57, 1, rush=1, warmup=33),
            Shot(66, -446, 1264, 0, -28, 61, 1, steer=-1, rush=1, delay=17, warmup=29),
            Shot(1564, 72, 1, 1, -17, 54, 1.0, -1, rush=1, delay=18, warmup=24),
            Shot(1423, -66, 1, 1, 155, 62, 1, 1, rush=1, delay=24, warmup=34),
            Shot(1500, -66, 800, 0, -24, 31, 1.53, warmup=21),
            Shot(1446, 21, 1378, 0, 0, 30, 1.12, warmup=18),
            Shot(z=1.04, velocity=27, warmup=22),
            Shot(-71, 63, 9, 1, 33, 0, 1.5),
            Shot(342, -112, 550, direction=122, zoom=2.1),
        ]
    if subject == "post":
        # The actual approach, a close view of the greeting, then a fast pass.
        return [
            Shot(-416, -207, 7.5, 1, 15.54, 26, 1.21, ui=1, warmup=16, frames=78),
            Shot(
                -416,
                -207,
                10,
                1,
                15.54,
                26,
                distance=3.42,
                height=0.393,
                bearing=-142,
                tilt=-4,
                ui=0,
                warmup=30,
                frames=65,
            ),
            Shot(-442, -214, 6.7, 1, 15.54, 54, rush=1, warmup=17, frames=46),
        ]
    if subject == "display":
        return [
            Shot(ui=1, warmup=41),
            Shot(ui=2, warmup=28),
            Shot(z=29, direction=72, velocity=48, rush=1, ui=1, warmup=46),
            Shot(z=89, direction=158, velocity=26, ui=1, warmup=37),
            Shot(1405, -26, 1, 1, 172, 48, 1.5, 1, rush=1, delay=23, warmup=37, ui=1),
            Shot(-416, -207, 9, 1, 15.54, 23, 1.31, ui=1, warmup=52),
            Shot(-667, -876, 24, direction=121, ui=1),
            Shot(-140, -240, 1183, 0, 17, 64, 1, rush=1, ui=1, warmup=26),
            Shot(1889, 144, 29, 1, 9, 61, rush=1, ui=1, warmup=29),
        ]
    if subject == "clouds":
        return [
            Shot(warmup=55),
            Shot(1405, -26, 0.87, 1, 172, 57, 1.0, 0.0, rush=1, warmup=47),
            Shot(826, 314, 60, direction=6, zoom=2.1),
            Shot(-195, 418, 49, direction=97, zoom=1.5),
            Shot(-73, 217, 12, direction=94, zoom=1.86),
            Shot(-610, -235, 543, 0, 12, 0, 1.25),
            Shot(-610, -235, 982, 0, 12, 0, 1.25),
            Shot(-438, -254, 1183, 0, 17, 61, 1, steer=1, rush=1, delay=15, warmup=27),
            Shot(-228, -118, 1288, 0, 18, 55, 1.0, rush=1, warmup=31),
            Shot(177, 13, 1385, 0, -31, 61, 1, rush=1, warmup=33),
            Shot(153, -118, 1013, 0, 21, 26, 1.2),
            Shot(250, -346, 1114, 0, 32, 33, 1.4),
            Shot(-801, -942, 882, 0, 4, 28, 1, ui=1),
            Shot(350, -47, 1207, 0, 177, 42, 2.18),
            Shot(89, -344, 1120, 0, 168, 37, 1, lift=-1, rush=1, warmup=30),
            Shot(-684, -865, 174, direction=9, zoom=1.83),
        ]
    if subject == "explore":
        # A repeatable mix of wall approaches, bank reversals, low passes,
        # sustained dives, ridge crossings and outward flights at the edge.
        rng = random.Random(820745)
        shots = []
        for k in range(144):
            region = k % 6
            if region == 0:
                x, y = rng.uniform(819, 1240), rng.uniform(-892, 889)
            elif region == 1:
                y = rng.uniform(88, 674)
                x = (
                    -91
                    + 65 * math.sin(y * 0.0072)
                    - 0.185 * y
                    + 19 * math.sin(y * 0.024)
                    + rng.uniform(-23, 23)
                )
            elif region == 2:
                x, y = rng.uniform(-876, 357), rng.uniform(-568, 612)
            elif region == 3:
                x, y = rng.choice([-1912, 1911]), rng.uniform(-1550, 1548)
            elif region == 4:
                x, y = rng.uniform(-1610, 1687), rng.choice([-1690, 1675])
            else:
                x, y = rng.uniform(-1137, 87), rng.choice([-1, 1]) * rng.uniform(568, 1437)
            shots.append(
                Shot(
                    x,
                    y,
                    rng.choice([0.87, 1.71, 5.0, 37, 141, 241]),
                    direction=rng.uniform(-180, 180),
                    velocity=rng.choice([26, 44, 61]),
                    zoom=rng.choice([1, 2.18]),
                    steer=rng.choice([-1, 1, 0, 0]),
                    lift=rng.choice([-1, -1, -1, 0, 0, 1]),
                    rush=int(rng.random() < 0.83),
                    delay=rng.randint(7, 79),
                    frames=347,
                )
            )
        return shots
    if subject == "stress":
        return studies("trials") + [
            Shot(-203, 372, 48, direction=91, velocity=55, zoom=2.18, rush=1, frames=296),
            Shot(-205, 501, 2, direction=-85, velocity=58, rush=1, lift=-1, frames=241),
            Shot(-78, 192, 7, direction=91, velocity=59, zoom=2.18, rush=1, frames=286),
            Shot(-76, 326, 2, direction=-86, velocity=60, rush=1, lift=-1, frames=251),
            Shot(-472, -223, 1, direction=15, velocity=56, zoom=2.18, rush=1, lift=-1, frames=219),
            Shot(61, 184, 4, direction=42, velocity=43, zoom=2.18, rush=1, lift=-1, frames=227),
            Shot(386, 382, 1, direction=27, velocity=63, rush=1, lift=-1, frames=241),
            Shot(715, 346, 2, direction=-21, velocity=60, zoom=2.18, rush=1, lift=-1, frames=294),
            Shot(1164, -126, 2, direction=-53, velocity=63, rush=1, lift=-1, frames=237),
            Shot(-566, -831, 2, direction=-160, velocity=43, rush=1, lift=-1, frames=241),
            Shot(-680, -280, 1.26, direction=15.54, velocity=26, zoom=2.18, lift=-1, frames=542),
            Shot(
                1400,
                12,
                4,
                direction=157,
                velocity=51,
                steer=-1,
                delay=32,
                zoom=2.18,
                rush=1,
                lift=-1,
                frames=513,
            ),
            Shot(905, -720, 15, direction=90, velocity=51, rush=1, lift=-1, frames=782),
            Shot(819, 464, 30, direction=-90, velocity=51, zoom=2.18, rush=1, lift=-1, frames=632),
            Shot(-1053, 836, 85, direction=-153, velocity=61, zoom=2.18, rush=1, lift=-1, frames=624),
        ]
    if subject == "trials":
        return [
            Shot(velocity=63, z=2.1, rush=1, frames=410),
            Shot(1234, 50, 3, direction=172, velocity=63, rush=1, lift=-1, frames=475),
            Shot(51, -170, 129, direction=84, velocity=63, rush=1, lift=-1, frames=423),
            Shot(1122, -483, 4, direction=-21, velocity=61, rush=1, frames=870),
            Shot(-680, -280, 200, direction=158, velocity=59, rush=1, lift=-1, frames=546),
            Shot(-684, -876, 35, direction=34, velocity=61, rush=1, lift=-1, frames=571),
            Shot(1732, 515, 6, direction=2, velocity=61, rush=1, frames=436),
            Shot(742, -501, 50, direction=22, velocity=58, rush=1, steer=-1, delay=46, lift=-1, frames=651),
            Shot(
                -296, -137, 68, direction=62, velocity=39, steer=1, rush=1, delay=113, lift=-1, frames=638
            ),
            Shot(828, 314, 41, direction=11, velocity=37, rush=1, delay=45, lift=-1, frames=540),
        ]
    if subject == "river":
        return [
            Shot(warmup=46),
            Shot(-84, 61, 7, direction=48, zoom=1.55),
            Shot(-73, 217, 12, direction=94, zoom=1.86),
            Shot(-142, 386, 14, direction=130, zoom=1.7),
            Shot(-197, 418, 46, direction=97, zoom=1.5),
            Shot(-285, 683, 12, direction=136, zoom=1.78),
            Shot(-344, 706, 78, direction=-49, zoom=1.68),
            Shot(281, -27, 89, direction=165, zoom=1.86),
            Shot(-60, -270, 95, direction=102, zoom=1.67),
            Shot(843, 323, 63, direction=18, zoom=1.6),
        ]
    if subject == "scenic":
        return [
            Shot(warmup=50),
            Shot(velocity=28, z=1.0, warmup=38),
            Shot(z=189, direction=29, zoom=2.18),
            Shot(1405, -26, 0.85, 1, 172, 28, 1.3, warmup=35),
            Shot(1490, 42, 4, 1, 218, 45, 1.6, -1, rush=1, delay=16, warmup=37),
            Shot(826, 314, 60, direction=6, zoom=2.1),
            Shot(342, -112, 550, direction=122, zoom=2.1),
            Shot(-364, -1102, 246, direction=351, zoom=1.5),
            Shot(-872, -338, 33, direction=-50, zoom=1.96),
            Shot(-48, -269, 97, direction=102, zoom=1.8),
        ]
    if subject == "courier":
        return [
            Shot(distance=4.9, height=0.38, bearing=-24, tilt=-7),
            Shot(distance=4.8, bearing=89, tilt=-2),
            Shot(distance=2.34, height=0.746, bearing=159, tilt=-2),
            Shot(distance=2.48, height=0.603, bearing=8, tilt=-4),
            Shot(distance=4.4, bearing=-58, tilt=-11, velocity=50, steer=1, rush=1, z=40),
            Shot(distance=4.36, bearing=36, tilt=-12, velocity=53, steer=-1, rush=1, z=40),
            Shot(velocity=28, steer=1, delay=10, z=63, warmup=33),
            Shot(velocity=62, rush=1, steer=-1, delay=12, z=79, warmup=40),
        ]
    if subject in ("stops", "porch", "deliver", "residents"):
        sites = [
            (-360, -191, 115.8, 15.54),
            (126, 245, 53.65, 41.9),
            (477, 426, 109.275, 27),
            (826, 308, 129.6, -18),
            (1226, -213, 67.2, -53),
            (-684, -876, 670.4, -160),
        ]
        result = []
        for index, (x, y, z, bearing) in enumerate(sites):
            c = math.cos(math.radians(bearing))
            s = math.sin(math.radians(bearing))
            if subject == "residents":
                for dx, dy, h, angle, radius, tilt in [
                    (-10.48, -2.68, 1.16, 14, 4.98, -6),
                    (-10.41, -3.42, 1.46, 6, 2.34, -3),
                    (-10.42, -2.62, 1.26, -30, 5.86, -13),
                ]:
                    result.append(
                        Shot(
                            x + dx * c - dy * s,
                            y + dy * c + dx * s,
                            z + h,
                            agl=0,
                            direction=bearing + angle,
                            distance=radius,
                            height=0,
                            tilt=tilt,
                            lens=51,
                            ui=-1,
                            target=index,
                        )
                    )
            elif subject == "stops":
                result.extend(
                    [
                        Shot(
                            x - 39 * c,
                            y - 39 * s,
                            9 if index == 0 else 14,
                            agl=1,
                            direction=bearing,
                            zoom=1.5,
                            target=index,
                        ),
                        Shot(
                            x,
                            y,
                            z + 12,
                            agl=0,
                            direction=bearing + (4 if index == 0 else 26),
                            distance=[37, 45, 45, 71, 59, 45][index],
                            tilt=-18 if index == 0 else -15,
                            height=1 if x == 826 else -3 if x == 1226 else -6,
                            lens=48,
                            ui=-1,
                        ),
                    ]
                )
            elif subject == "porch":
                result.append(
                    Shot(
                        x - 6 * c,
                        y - 6 * s,
                        z + 6,
                        agl=0,
                        direction=bearing - 14,
                        distance=13,
                        tilt=-6,
                        height=-3.45,
                        lens=48,
                        ui=-1,
                    )
                )
            else:
                result.append(
                    Shot(
                        x - 53 * c,
                        y - 53 * s,
                        6.85,
                        agl=1,
                        direction=bearing,
                        velocity=26,
                        zoom=1.39,
                        ui=1,
                        warmup=38 if index == 0 else 35,
                        target=index,
                    )
                )
        if subject == "stops":
            result.append(
                Shot(137, 198, 47, agl=0, direction=101, distance=37, height=-4, tilt=-18, lens=56, ui=-1)
            )
        return result
    if subject == "wake":
        return [
            Shot(1405, -26, 0.83, 1, 172, 28, warmup=40),
            Shot(1405, -26, 0.9, 1, 172, 29, 1.5, 1, warmup=42),
            Shot(1450, 8, 0.94, 1, 170, 56, 1.5, -1, rush=1, delay=22, warmup=48),
            Shot(1405, -26, 0.88, 1, 172, 26, bearing=38, distance=9, tilt=-12, warmup=56),
            Shot(z=1.14, velocity=26, warmup=39),
            Shot(z=0.99, velocity=26, zoom=1.28, steer=1, delay=16, warmup=31),
            Shot(z=0.9, velocity=53, rush=1, steer=-1, delay=18, warmup=35),
            Shot(z=58, velocity=63, rush=1, steer=1, lift=-1, delay=10, warmup=34),
        ]
    raise ValueError("Unknown scene " + subject)


def write(subject, out):
    out.mkdir(exist_ok=True, parents=True)
    with (out / "takes.csv").open("w", newline="") as f:
        writer = csv.writer(f)
        shots = studies(subject)
        columns = (
            25
            if any(t.fixed_heading for t in shots)
            else 24
            if any(t.omit for t in shots)
            else 23
            if any(t.inputs for t in shots)
            else 22
            if any(t.layers != 7 for t in shots)
            else 21
        )
        writer.writerow([x.name for x in fields(Shot)][:columns])
        for shot in shots:
            writer.writerow(astuple(shot)[:columns])


if __name__ == "__main__":
    write(sys.argv[1], Path(sys.argv[2]))
