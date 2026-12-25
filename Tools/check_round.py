"""Verify an input-only postal round, physical dismounts and recovery.

Run on a roundlab directory for a complete simulation pass, or on the
rendered postflight and recovery directories to also check the travelling
companion and parcels. The final telemetry row only drains the recorder.
"""

from __future__ import annotations

import csv
import itertools
import math
import sys
from pathlib import Path

FLY, LEAP, RUN, FALL, RISE, WALK, MOUNT = range(7)
REACH = 2.22
KEYS = [
    "frame",
    "t",
    "take",
    "x",
    "y",
    "z",
    "speed",
    "yaw",
    "target",
    "story",
    "travel",
    "phase",
    "deck",
    "hold",
    "entry_speed",
    "sink",
    "incidence",
    "bank",
    "danger",
    "load",
    "stable",
    "separate",
    "broom_x",
    "broom_y",
    "broom_z",
    "broom_gap",
    "broom_speed",
    "walk",
    "gait",
    "spin",
    "contact",
    "kinetic",
    "foot_ok",
    "nearest",
    "speaker",
    "exchange",
    "available",
    "signatures",
    "dismounts",
    "arrival",
    "crashes",
    "precontact",
    "normal_speed",
    "walk_path",
    "spills",
    "mounts",
    "cat_x",
    "cat_y",
    "cat_z",
    "aboard",
    "goal_x",
    "goal_y",
    "goal_z",
    "recovery",
    "hat_rise",
    "riding",
    "aircover",
    "aircam",
    "toe_room",
    "leg_error",
    "grip_error",
    "cam_pitch",
    "cam_yaw",
    "cam_x",
    "cam_y",
    "cam_z",
    "cam_range",
    "cam_clear",
    "hide",
    "chart",
    "launch",
    "petting",
    "glove_to_pip",
    "hop",
    "blink",
    "jaw",
    "smile",
    "brow",
    "lark_blink",
    "pip_blink",
]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def takes(folder):
    # Load one trial at a time, even for the 240 Hz sweep.
    with (folder / "takes.csv").open() as data:
        shots = list(csv.DictReader(data))
    with (folder / "flight.csv").open() as data:
        rows = csv.reader(data)
        columns = next(rows)
        useful = [(key, columns.index(key)) for key in KEYS if key in columns]
        for index, shot in enumerate(shots):
            n = int(shot["warmup"]) + int(shot["frames"])
            group = [{k: float(r[i]) for k, i in useful} for r in itertools.islice(rows, n)]
            require(len(group) == n and all(r["take"] == index for r in group), f"Incomplete take {index}")
            require(all(r["story"] for r in group), f"Story mode was disabled on take {index}")
            require(all(r["foot_ok"] for r in group), f"Walked through an obstacle on take {index}")
            yield group
        require(sum(1 for _ in rows) == 1, "Expected one frame to drain the recorder")


def sequence(group, key):
    return [int(k) for k, _ in itertools.groupby(group, lambda r: r[key])]


def transitions(group, key):
    for a, b in itertools.pairwise(group):
        if a[key] != b[key]:
            yield a, b


def point(row, prefix=""):
    return tuple(row[prefix + k] for k in "xyz")


def continuous(group):
    for a, b in itertools.pairwise(group):
        # Permit the maximum dive speed at 30 Hz. Intentional teleports
        # and map changes belong to separate tests.
        require(math.dist(point(a), point(b)) < 5.6, f"Travel discontinuity on frame {b['frame']:.0f}")
        require(abs(a["cam_pitch"] - b["cam_pitch"]) <= 6, f"Camera jerk on frame {b['frame']:.0f}")
    require(min(r["cam_clear"] for r in group) >= 0.21, "Camera collision")
    require(min(r["toe_room"] for r in group) >= -0.002, "A boot went through the surface")
    require(
        all(r["aircover"] >= 0.36 and r["aircam"] >= 0.21 for r in group if r["travel"] == FLY),
        "Lost flight clearance",
    )
    require(all(not r["chart"] and not r["launch"] for r in group), "Map shortcut on continuous run")


def check_route(group, rendered=False):
    continuous(group)
    require(group[0]["deck"] and group[0]["travel"] == WALK, "Missing balcony start")
    require(sequence(group, "signatures") == [0, 1, 3, 7, 15], "Missing or out-of-order pickup")
    require(sequence(group, "available") == [0, 1, 3, 5, 6], "Wrong number of parcels collected")
    require(sequence(group, "speaker") == [-1, 6, -1, 0, -1, 2, -1, 4, -1], "Unexpected conversation order")
    require(sequence(group, "target") == list(range(7)), "Missing delivery")
    require(
        sequence(group, "travel") == [WALK, MOUNT, FLY] + 3 * [LEAP, RUN, WALK, MOUNT, FLY],
        "Expected three approaches with a hop, runout and remount",
    )
    require(
        all(group[-1][k] == n for k, n in (("spills", 0), ("dismounts", 3), ("mounts", 4))),
        "Unexpected landing count",
    )
    pickups, deliveries = [], []
    for before, after in transitions(group, "available"):
        require(
            before["travel"] == after["travel"] == WALK
            and before["nearest"] == before["speaker"]
            and before["speaker"] >= 0
            and after["speaker"] == -1
            and after["exchange"] < 0.05,
            "Parcel accepted without a conversation within reach",
        )
        pickups.append(after["t"])
    for before, after in transitions(group, "target"):
        require(
            before["available"] >= after["target"] and before["travel"] == after["travel"] == FLY,
            "Invalid fly-by delivery",
        )
        require(math.dist(point(before, "goal_"), point(after)) < 32, "Delivered too far from the address")
        deliveries.append(after["t"])
    for before, after in transitions(group, "travel"):
        if after["travel"] == LEAP:
            require(before["hold"] > 0.34 and after["load"] < 1.0, "Unexpected landing clearance")
        elif after["travel"] == MOUNT:
            require(
                before["broom_gap"] < REACH and before["exchange"] > 1,
                "Mounted during handover or out of reach",
            )
    require(max(r["speed"] for r in group) > 57, "Missing rush flight")
    if rendered:
        require(all(not r["aboard"] for r in group if r["travel"] == WALK), "Pip remained aboard on foot")
        require(
            all(
                r["aboard"] and math.dist(point(r, "cat_"), point(r, "broom_")) < 1.01
                for r in group
                if r["travel"] == FLY
            ),
            "Pip missed the flight",
        )
        require(0.43 < math.dist(point(group[0], "cat_"), point(group[0])) < 2.2, "Missing kitten at home")
    return {
        "pickups_s": pickups,
        "deliveries_s": deliveries,
        "clean_dismounts": 3,
        "mounts": 4,
        "path_metres": round(sum(math.dist(point(a), point(b)) for a, b in itertools.pairwise(group)), 2),
        "min_toe_clearance_m": min(r["toe_room"] for r in group),
        "min_camera_clearance_m": min(r["cam_clear"] for r in group),
        "peak_pitch_step_deg": round(
            max(abs(a["cam_pitch"] - b["cam_pitch"]) for a, b in itertools.pairwise(group)), 3
        ),
    }


def check_recovery(group, rendered=False):
    continuous(group)
    require(
        sequence(group, "travel") == [FLY, LEAP, FALL, RISE, WALK, MOUNT, FLY],
        "Failed to fall, get up, recover and resume flying",
    )
    require(sequence(group, "separate") == [0, 1, 0], "Broom never separated or was never retrieved")
    jump = next(r for r in group if r["travel"] == LEAP)
    require(jump["entry_speed"] > 55 and jump["load"] > 1, "Missing high speed dismount")
    lost = [r for r in group if r["travel"] == WALK]
    require(all(r["separate"] for r in lost), "Recovered by teleportation")
    require(max(r["broom_gap"] for r in group) > 8, "Broom failed to escape")
    require(lost[0]["broom_gap"] > 7 and lost[-1]["broom_gap"] < REACH, "Broom was mounted out of reach")
    distance = sum(math.dist(point(a), point(b)) for a, b in itertools.pairwise(lost))
    require(distance > 6 and max(r["walk"] for r in lost) > 3.6, "Missing recovery on foot")
    require(lost[-1]["spin"] > 2 and lost[-1]["contact"] > 0.08, "Missing rolling contacts")
    require(max(r["hat_rise"] for r in group) > 0.9 and not lost[-1]["hat_rise"], "Hat did not return")
    require(
        group[-1]["spills"] == group[-1]["mounts"] == 1 and group[-1]["speed"] > 12, "Flight did not resume"
    )
    if rendered:
        require(group[0]["aboard"] and not lost[0]["aboard"] and group[-1]["aboard"], "Lost Pip during fall")
    return {
        "max_separation_m": max(r["broom_gap"] for r in group),
        "walked_m": round(distance, 2),
        "recovery_s": round(lost[-1]["t"] - jump["t"], 3),
        "contact_s": lost[0]["contact"],
        "spin_rad": lost[0]["spin"],
    }


def check_matrix(groups):
    # Each field repeats the same twelve inputs. An uphill or obstructed
    # approach can stay airborne for the entire test. Do not force a fall.
    marks = []
    for i, group in enumerate(groups):
        continuous(group)
        end = group[-1]
        landed = end["dismounts"] == 1
        crashed = end["spills"] == 1
        pattern = [FLY] if not landed else [FLY, LEAP] + ([FALL, RISE] if crashed else [RUN]) + [WALK]
        require(sequence(group, "travel") == pattern, f"Unexpected motion on pass {i}")
        require(not (i % 12 == 11 and landed), "Stepped off without holding E")
        if i % 12 in (0, 1, 4, 10):
            require(landed and not crashed, f"Easy approach failed on pass {i}")
        if landed:
            previous, launch = next(transitions(group, "travel"))
            require(previous["hold"] > 0.34 and launch["stable"], f"Failed commitment test on pass {i}")
            require(crashed == (end["load"] > 1) == bool(end["separate"]), f"Inconsistent impact on pass {i}")
            if i % 12 in (2, 3, 9) and launch["entry_speed"] > 20:
                require(crashed, "No consequence for landing at speed")
            if crashed:
                require(
                    end["broom_gap"] > REACH and end["spin"] > 1 and end["contact"] > 0.02,
                    f"Missing tumble on pass {i}",
                )
            else:
                require(end["broom_gap"] < REACH, f"Clean approach lost the broom on pass {i}")
        marks.append("X" if crashed else "o" if landed else "-")
    require(len(marks) == 36, "Incomplete dismount matrix")
    require(
        marks[2:4] == ["X", "X"] and marks[6] == "X" and marks[7] == "o",
        "Expected a bad full-speed landing, steep dive and controlled descent",
    )
    return "".join(marks)


def check_fields(groups):
    """Try a full circle of approaches to each address and six more varied sites."""
    counts = {"held_off": 0, "landed": 0, "tumbled": 0}
    pattern = []
    pitch, reach, toe = 0, math.inf, math.inf
    for i, group in enumerate(groups):
        continuous(group)
        end = group[-1]
        toe = min(toe, min(r["toe_room"] for r in group))
        pitch = max(pitch, max(abs(a["cam_pitch"] - b["cam_pitch"]) for a, b in itertools.pairwise(group)))
        require(not end["mounts"] and not end["signatures"], f"Unrequested interaction on pass {i}")
        motion = sequence(group, "travel")
        if not end["dismounts"]:
            require(motion == [FLY] and not end["spills"], f"Left broom without committing on pass {i}")
            counts["held_off"] += 1
            pattern.append("-")
            continue
        # A launch less than one simulation tick from a steep bank can
        # strike before the first recorder sample. Require the actual
        # contact, speed and complete recovery even in that first tick.
        if group[0].get("crashes", 0):
            launch = group[0]
            require(launch["travel"] == LEAP and launch["phase"] <= .034,
                    f"Missing initial impact on pass {i}")
            motion.insert(0, FLY)
            previous = None
        else:
            previous, launch = next(transitions(group, "travel"))
        # A pilot can plunge into the hillside or a building while still
        # waiting for safe footing. Distinguish the physical strike from
        # permission to step off. Check both modes independently.
        struck = end.get("crashes", 0) > 0
        if struck:
            require(end["crashes"] == end["dismounts"] == end["spills"] == 1, f"Repeated impact {i}")
            require(launch["arrival"] in (5, 6, 7, 8) and launch["sink"] > 23, f"Unexplained impact {i}")
            require(launch["incidence"] > 25.5 and launch["normal_speed"] > 23, f"Glancing impact {i}")
        else:
            require(end["dismounts"] == 1 and previous["hold"] > 0.34 and launch["stable"], f"Bad release {i}")
        crash = end["spills"] == 1
        require(crash == (end["load"] > 1) == bool(end["separate"]), f"Inconsistent impact on pass {i}")
        if crash:
            # On a sharply rising slope a boot can hit the ground in
            # the same recorded frame as release. The subsequent roll,
            # get-up and walk must all happen in order.
            require(motion in ([FLY, LEAP, FALL, RISE, WALK], [FLY, FALL, RISE, WALK]), f"Missed fall {i}")
            awake = next(r for r in group if r["travel"] == WALK)
            require(awake["spin"] > 1 and awake["contact"] > 0.02, f"Missed impact {i}")
            # Measure before the final walking probe moves toward or
            # away from the broom.
            reach = min(reach, awake["broom_gap"])
            require(awake["broom_gap"] > REACH, f"Lost broom in immediate reach on pass {i}")
            counts["tumbled"] += 1
            pattern.append("!" if struck else "X")
        else:
            require(motion == [FLY, LEAP, RUN, WALK], f"Missing hop or run-out {i}")
            require(end["broom_gap"] < REACH, f"Broom failed to follow on pass {i}")
            counts["landed"] += 1
            pattern.append("o")
    require(sum(counts.values()) == 144 and min(counts.values()) >= 20, "Incomplete cross-country coverage")
    return {
        **counts,
        "pitch_step_deg": round(pitch, 4),
        "min_separation_m": reach,
        "toe_clearance_m": toe,
        "outcomes": "".join(pattern),
    }


def cottage_point(row, prefix=""):
    x, y, z = point(row, prefix)
    a = math.radians(15.4)
    c, s = math.cos(a), math.sin(a)
    x += 730
    y += 293
    return x*c+y*s, y*c-x*s, z-row["z"]+.869


def window_clear(row):
    # The lens can be out past the rails or in the room, but the sight
    # line must pass through the real opening, even on a sideways run.
    x, y, _ = cottage_point(row)
    a, b, h = cottage_point(row, "cam_")
    if b > 2.63 and (abs(a) > 5.05 or b > 9.07 or h > 2.79):
        return False
    if abs(y-b) < .0001:
        return abs(y-2.69) > .22 or max(abs(a),abs(x)) < 1.055
    for at in (2.53, 2.69, 2.84):
        u = (at-y) / (b-y)
        if 0 <= u <= 1 and abs(x + u*(a-x)) > 1.052:
            return False
    return True


def check_walks(folder):
    n = 0
    biggest_pitch = biggest_yaw = door = 0
    least = math.inf
    for i, group in enumerate(takes(folder)):
        n += 1
        continuous(group)
        for a, b in itertools.pairwise(group):
            biggest_pitch = max(biggest_pitch, abs(a["cam_pitch"] - b["cam_pitch"]))
            biggest_yaw = max(biggest_yaw, abs((a["cam_yaw"] - b["cam_yaw"] + 180) % 360 - 180))
        least = min(least, min(row["cam_range"] for row in group))
        if i < 12:
            require(all(window_clear(r) for r in group), f"View went through the jamb on lap {i}")
            door += sum(cottage_point(r, "cam_")[1] > 2.69 for r in group)
            require(all(r["deck"] and r["travel"] == WALK for r in group), "Left the balcony on foot")
        elif (i - 12) % 6 == 3:
            require(sequence(group, "travel") == [WALK, MOUNT, FLY], f"Did not leave the counter on lap {i}")
        else:
            require(sequence(group, "speaker") == [-1, (i - 12) // 6 * 2, -1], f"Talk failed on lap {i}")
    require(n == 30, "Missing camera test")
    require(least > 1.12, "Camera inside the courier")
    scale = 30 / int(folder.name[9:])
    require(biggest_pitch <= 4.5 * scale and biggest_yaw <= 7.2 * scale, "Abrupt turn on foot")
    return {
        "walks": n,
        "eye_distance_m": least,
        "pitch_step": round(biggest_pitch, 4),
        "yaw_step": round(biggest_yaw, 4),
        "views_from_cottage": door,
    }


def check_home(folder):
    groups = list(takes(folder))
    require(len(groups) == 12, "Expected twelve walks through the door")
    rate = int(folder.name[9:])
    pitch = yaw = jump = gap = step = 0
    least = math.inf
    for i, group in enumerate(groups):
        continuous(group)
        require(all(r["deck"] and r["travel"] == WALK and not r["target"] for r in group), f"Left home on {i}")
        require(all(window_clear(r) for r in group), f"Wall between camera and Lark on {i}")
        require(all(not r["aboard"] and r["hop"] == 1 for r in group), f"Pip jumped through scenery on {i}")
        for r in group:
            x, y, _ = cottage_point(r)
            a, b, h = cottage_point(r, "cat_")
            gap = max(gap, math.hypot(a-x, b-y))
            least = min(least, r["cam_range"])
            require(abs(h) < .012, "Pip left the floor")
            if 2.4 <= b <= 3.03:
                require(abs(a)<.961, f"Pip went through the jamb on {i}")
        for a,b in itertools.pairwise(group):
            pitch = max(pitch, abs(a["cam_pitch"]-b["cam_pitch"]))
            yaw = max(yaw, abs((a["cam_yaw"]-b["cam_yaw"]+180)%360-180))
            jump = max(jump, math.dist(point(a, "cam_"), point(b, "cam_")))
            step = max(step, math.dist(point(a, "cat_"), point(b, "cat_")))
        if i in (0, 9, 11):
            for prefix in ("", "cat_"):
                track = [cottage_point(r, prefix)[1] for r in group]
                require(max(track) > 3.94 and track[-1] < 1.51, f"Incomplete return on walk {i}")
        if i in (0, 11):
            require(any(r["petting"] > .97 for r in group), f"Failed to pet Pip inside on {i}")
    require(gap < 2.68 and step*rate < 6.5, "Pip lost the courier")
    require(least > 1.10 and pitch*rate < 137 and yaw*rate < 217, "Bad camera in the room")
    require(jump * rate < 17.5, "Camera snapped at the threshold")
    return {"walks": len(groups), "pip_gap_m": round(gap, 3), "closest_eye_m": round(least, 3),
            "camera_step_m": round(jump, 3), "turn_step": round(yaw, 3), "pitch_step": round(pitch, 3)}


def check_faces(folder):
    groups = list(takes(folder))
    if folder.name == "cast":
        with (folder / "takes.csv").open() as data:
            shots = list(csv.DictReader(data))
        require(len(groups) == len(shots) == 9, "Incomplete cast gallery")
        blinks = {19: "blink", 20: "pip_blink", 13: "lark_blink"}
        subjects = []
        for index, (shot, frames) in enumerate(zip(shots, groups)):
            lens, actor = int(shot["ui"]), int(shot["target"])
            require(shot["frames"] == "1" and lens in blinks, f"Wrong portrait take {index}")
            last = frames[-1]
            if lens == 19:
                require(last["speaker"] == actor, f"Wrong speaker for portrait {index}")
            require(last[blinks[lens]] < .1, f"Blink in portrait {index}")
            subjects.append((lens, actor))
        require(subjects == [(19, i) for i in (6, 0, 2, 4, 1, 3, 5)] + [(20, 0), (13, 0)],
                "Cast frames do not match the gallery order")
        return {"portraits": len(subjects), "blinks": 0}
    if folder.name == "whiskers":
        require(len(groups) == 3, "Missing companion close-ups")
        pats = [r for r in groups[1] if r["petting"] >= 0.91 and r["pip_blink"] > 0.9]
        require(len(pats) >= 19, "Missing Pip's response")
        require(max(r["lark_blink"] for r in groups[2]) > 0.91, "Missing Lark blink")
        return {"purr_frames": len(pats), "lark_blink": True}
    require(len(groups) == 7, "Missing village close-ups")
    actors = []
    for i, (group, person) in enumerate(zip(groups, (6, 0, 2, 4, 1, 3, 5))):
        require(sequence(group, "speaker") == [-1, person], f"Wrong speaker on take {i}")
        line = group[-65:]
        require(all(r["speaker"] == person for r in line), "Conversation dropped")
        require(max(r["blink"] for r in line) > 0.97 and line[-1]["blink"] < 0.1, "Missing blink")
        require(max(r["brow"] for r in line) - min(r["brow"] for r in line) > 0.35, "Fixed brow")
        openings = sum(a["jaw"] <= 0.34 < b["jaw"] for a, b in itertools.pairwise(line))
        require(openings >= 3 and max(r["jaw"] for r in line) > 0.75, "Missing jaw motion")
        actors.append({"speaker": person, "openings": openings})
    return actors


def check_errands(folder):
    group = list(takes(folder))
    require(len(group) == 16, "Expected sixteen interaction tests")
    for trial in (0, 1, 3, 14):
        rows = group[trial]
        require(
            len(sequence(rows, "available"))
            == len(sequence(rows, "signatures"))
            == len(sequence(rows, "target"))
            == 1,
            f"Received mail unintentionally in trial {trial}",
        )
    require(group[0][-1]["speaker"] == 6, "Holding E skipped the invitation")
    require(sequence(group[1], "speaker") == [-1, 6, -1], "Esc did not dismiss Tilda")
    require(
        group[2][-1]["exchange"] < 1 and group[2][-1]["travel"] == WALK and group[2][-1]["available"] == 1,
        "Mounted during the exchange",
    )
    require(
        group[3][-1]["target"] == 0 and group[4][-1]["target"] == 1,
        "The same flight with and without a parcel did not distinguish the two",
    )
    for i, sender in enumerate((0, 2, 4)):
        trial = group[5 + i]
        require(sequence(trial, "speaker") == [-1, sender, -1, sender, -1, sender, -1], "Missing conversation")
        require(sequence(trial, "available") == [[1, 3], [3, 5], [5, 6]][i], "Duplicated or missing shipment")
        require(sequence(trial, "signatures") == [[1, 3], [3, 7], [7, 15]][i], "Wrong sender")
    chart = group[8]
    require(
        any(r["launch"] == 4 for r in chart) and chart[-1]["deck"] and chart[-1]["available"] == 1,
        "Map travel or returning home lost the parcel",
    )
    stranded = group[9]
    require(
        sequence(stranded, "chart") == [0, 1, 0, 1, 0] and not max(r["launch"] for r in stranded),
        "Map allowed a lost broom to be skipped",
    )
    require(
        stranded[-1]["travel"] == WALK and stranded[-1]["separate"] and stranded[-1]["broom_gap"] > REACH,
        "Mounted or returned home with the broom out of reach",
    )
    require(
        group[10][-1]["deck"] and group[10][-1]["target"] == 3 and group[10][-1]["available"] == 5,
        "Returning home changed the manifest",
    )
    for i in (11, 12, 13):
        require(
            sequence(group[i], "travel") == [FLY] and max(r["hold"] for r in group[i]) > 0.2,
            f"Water, release or climb did not prevent a landing in trial {i}",
        )
    require(
        group[14][-1]["speaker"] == 0 and not any(r["chart"] for r in group[14]),
        "Walk, map or warp dismissed the conversation",
    )
    require(
        group[15][-1]["deck"] and not group[15][-1]["available"] and sequence(group[15], "target") == [6, 0],
        "Replay did not reset to the balcony",
    )
    return {"interaction_tests": len(group)}


def check_pip(folder):
    group = list(takes(folder))
    require(len(group) == 7, "Need the balcony, boarding and saddle studies")
    first = group[0]
    continuous(first)
    petting = [r for r in first if r["petting"] > 0.995]
    require(len(petting) > 32, "Kneeling gesture missing or too short")
    # glove_to_pip is a fixed offset in the rider frame. It cannot
    # follow the turning wrist as the fingertips part around an ear.
    # Keep it for comparison with older runs and measure both moving
    # skins throughout the same 37 frames of the completed stroke.
    marker = max(r["glove_to_pip"] for r in petting)
    contact = {"contact_frames": len(petting), "max_wrist_marker_gap_m": marker}
    if (folder / "friend.bin").is_file():
        from check_petting import gaps
        from statistics import median
        stroke = gaps(folder, [int(r["frame"]) for r in petting])
        # One contact margin plus the sampling intervals on both skins.
        require(max(stroke) < .00452 + .0085 + .00729, "Glove missed the crown")
        require(median(stroke) < .008, "Hand remained above the ears")
        contact["max_sample_gap_mm"] = round(1000 * max(stroke), 3)
        contact["median_sample_gap_mm"] = round(1000 * median(stroke), 3)
    else:
        require(marker < .088, f"Glove missed Pip by {marker:.3f} m")
        contact["max_palm_gap_m"] = marker
    # The captured walk covers 1.20 m/s. Demand near-full pace AND
    # measurable translation after both the full and interrupted stroke.
    for lap, start in ((first,127),(group[3],42)):
        end=lap[-1]
        distance=math.dist(point(end),point(lap[start]))
        require(end["walk"] > 1.14 and distance > .52, "Cannot walk away from Pip")
    require(first[-1]["petting"] == 0, "Stroke did not finish")
    require(group[3][-1]["petting"] < .15, "Cannot interrupt petting")
    for flight in group[4:]:
        for r in flight:
            require(
                r["aboard"] and 0.84 < math.dist(point(r, "cat_"), point(r, "broom_")) < 0.88,
                "Pip detached from the saddle",
            )
    return contact


def check_tripod(folder):
    """A camera cut must never steer a dismounted player."""
    groups = list(takes(folder))
    require(len(groups) == 3, "Expected the chase lens and two side views")
    reference = groups[0]
    x_error = turn_error = 0
    for group in groups:
        require(len(group) == len(reference), "Mismatched input lengths")
        require(sequence(group, "travel") == [FLY, LEAP, RUN, WALK], "Missing arrival")
        require(len(group) > 155, "Missing the run after the walk")
        # WalkRate follows the 27-frame H3 stride. A brake or the
        # initial runout must not satisfy a check of the player's walk.
        require(all(r["travel"] == WALK for r in group[56:]), "Left walking mode")
        paced = group[70:86]
        require(all(1.14 < r["walk"] < 1.26 for r in paced), "Walk did not reach the captured pace")
        require(math.dist(point(group[56]), point(group[119])) > 1.78, "Did not walk away")
        require(group[125]["walk"] < .02, "Did not stop before running")
        require(max(r["walk"] for r in group[127:146]) > 3.8, "Did not run after walking")
        for a, b in zip(reference, group):
            require(a["travel"] == b["travel"], "Camera affected the leap")
            x_error = max(x_error, math.dist(point(a), point(b)))
            turn_error = max(turn_error, abs((a["yaw"] - b["yaw"] + 180) % 360 - 180))
    views = [g[-1]["cam_yaw"] for g in groups]
    separation = min(abs((a-b+180) % 360 - 180) for a, b in itertools.combinations(views, 2))
    require(separation > 60, "Expected distinct camera angles")
    require(x_error < 0.001 and turn_error < 0.01, "The lens affected player movement")
    return {"frames_per_view": len(reference), "closest_views_deg": round(separation, 3),
            "path_difference_m": round(x_error, 5), "yaw_difference_deg": round(turn_error, 4)}


def run(folder):
    if folder.name == "tripod":
        return check_tripod(folder)
    if folder.name.startswith("walkabout"):
        return check_walks(folder)
    if folder.name.startswith("hearthlab"):
        return check_home(folder)
    if folder.name in ("portraits", "whiskers", "cast"):
        return check_faces(folder)
    if folder.name.startswith(("landingfields","fieldweave")):
        return check_fields(takes(folder))
    if folder.name == "errands":
        return check_errands(folder)
    if folder.name == "pip":
        return check_pip(folder)
    trials = takes(folder)
    first = next(trials)
    status = dict(line.split("=", 1) for line in (folder / "result.txt").read_text().splitlines())
    rendered = int(status["study"]) > 0
    result = {}
    if first[0]["deck"]:
        result.update(check_route(first, rendered))
        if rendered:
            require(status["arrivals"] == "63", "A parcel failed to reach its mailbox")
        first = next(trials, None)
    if first:
        result.update(check_recovery(first, rendered))
        if not rendered:
            result["landings"] = check_matrix(trials)
    require(next(trials, None) is None, "Unexpected extra trial")
    return result


if __name__ == "__main__":
    runs = []
    approaches = set()
    for arg in sys.argv[1:]:
        directory = Path(arg)
        result = run(directory)
        print(directory.name, result)
        if "landings" in result:
            runs.append(result)
        if "outcomes" in result:
            approaches.add(result["outcomes"])
    require(len(approaches) <= 1, "Cross-country outcome changed with frame rate")
    if len(runs) > 1:
        require(len({r["landings"] for r in runs}) == 1, "Landing outcome changed with frame rate")
