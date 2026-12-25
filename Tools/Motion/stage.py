"""Matched camera passes for the rider, parcel exchange, recovery and Pip.

Invoke through Tools/studies.py so the format always follows the game.
"""

from dataclasses import replace


STUDIES = ("offbalance", "afterspill", "partners", "friendship", "padclose", "onthedeck", "pawlens", "together", "pawgame30", "pawgame60", "pawgame120", "listening", "answer", "promises", "riding", "bough", "performers", "closefriends", "guestbook",
           "birdseye", "steps", "understudy", "hellos", "receipts", "doorchecks", "errandbreak", "private", "dailies", "afternoon", "ribbons", "rushes", "storybook", "foothold", "arriving", "tripod", "angles", "cantle", "swing", "bareback", "stepoff", "rough", "slant", "hardturn", "lead", "steep", "lookout", "closeup", "crosswind", "turnover", "dusting", "dustcheck", "dustframes", "bluebird", "sapphire", "butterfly", "bluestill", "quiet30", "quiet60", "quiet120", "farmbank30", "crossing30", "highbank30", "bankfront", "bankover", "bankclose", "fallarc", "settling", "wear30", "wear60", "wear120", "seam30", "seam60", "seam120", "settle30", "settle60", "settle120", "settle240", "roots30", "roots60", "roots120", "getup", "spillframes", "gauntlets", "underhand", "leather", "grasp60", "salute60", "release30", "release60", "release120", "ribbons60", "unfurl", "unfurlstills", "promenade", "promenade60", "onset", "rudder", "rudder60", "lean30", "lean60", "lean120", "lean240", "turnlens", "pawsteps30", "pawsteps60", "pawsteps120", "pawsteps240", "padding", "paddinglens", "planted60", "studio30", "studio60", "studio120", "studio240",
           "meadowlandings", "highpass", "flightkeys", "bracing", "takeoff", "braking")


def retime(shot, rate):
    """Preserve the real-time durations of a take authored at 30 Hz."""
    def scale(value):
        return round(int(value) * rate / 30)

    pulses = []
    for pulse in shot.inputs.split("|"):
        if pulse:
            t, value = pulse.split(":", 1)
            pulses.append(f"{scale(t)}:{value}")
    return replace(shot, warmup=scale(shot.warmup), frames=scale(shot.frames),
                   delay=scale(shot.delay), inputs="|".join(pulses))


def arrival_film(name, Shot, lookup):
    """Re-run each approach from input, including the lead-in before a camera cut."""
    if __package__ == "Motion":
        from arrivals import cases
    else:
        from ..arrivals import cases
    if name == "bracing":
        # Keep the same physical key events as the arrival suite.
        # Leave enough frames around each contact for the edit to sync
        # by the actual impact rather than by the end of a shot.
        bank = cases(120, Shot, lookup)
        return [
            replace(bank[tag], warmup=hit-41, frames=150, bearing=angle, tilt=tilt,
                    height=.095, distance=distance, lens=52, swing=0, fixed_heading=1)
            for tag, hit, angle, tilt, distance in [
                ("dive", 217, -83, -24, 4.51), ("bank", 77, -69, -18, 4.51),
                ("building", 217, -48, -13, 4.51), ("shoulder", 261, -71, -29, 4.75),
            ]
        ]
    bank = cases(60 if name == "takeoff" else 30, Shot, lookup)
    cuts = []

    def camera(shot, start, frames, bearing, tilt, height, distance, lens, swing, **changes):
        cuts.append(replace(shot, warmup=start, frames=frames, bearing=bearing, tilt=tilt,
                            height=height, distance=distance, lens=lens, swing=swing,
                            fixed_heading=1, **changes))

    def follow(key, start, end):
        cuts.append(replace(bank[key], warmup=start, frames=end - start))

    if name == "takeoff":
        # The recovery controller walks the length of the crash site to
        # find the broom. Warm it up at the actual 60 Hz playback rate.
        camera(bank["porch"], 6, 162, 119, -10, .16, 5.10, 51, -6)
        camera(bank["vault"], 1, 144, -124, -10, .16, 4.71, 52, 14,
               x=611, y=296, direction=-24)
        camera(bank["canter"], 1, 155, -110, -10, .13, 5.0, 52, 15,
               x=143, y=240, direction=-19)
        camera(bank["gather"], 653, 200, 113, -11, .119, 4.98, 52, -14, ui=18)
        return cuts
    if name == "meadowlandings":
        hill = dict(x=143, y=240, direction=-19)
        camera(bank["run"], 14, 75, -136, -7, .124, 4.71, 53, 22, **hill)
        camera(bank["canter"], 5, 60, 93, -10, .151, 5.15, 52, -24, **hill)
        camera(bank["step"], 3, 60, -117, -9, .166, 4.63, 54, 11, **hill)
        camera(bank["hop"], 3, 60, 78, -10, .13, 4.78, 54, -16, **hill)
        camera(bank["stride"], 3, 60, -149, -9, .128, 4.77, 54, 14, x=611, y=296, direction=-24)
        camera(bank["roll"], 3, 77, -69, -16, .072, 5.23, 56, 11)
        camera(bank["roll"], 80, 42, -155, -8, .175, 4.61, 52, 9)
        # Keep the catch, lift and release together. The wide brim
        # needs extra headroom at the top of the wrist's arc.
        camera(bank["roll"], 122, 46, -134, -3, .555, 3.02, 52, 6)
    elif name == "highpass":
        def ridge(i):
            return replace(lookup("headwalls")[i], ui=14, steer=0, lift=0, delay=0,
                           velocity=63, inputs="0:@B|93:@Q", rush=1)

        follow("pull-up", 6, 107)
        follow("dive", 8, 43)
        camera(bank["dive"], 43, 54, 70, -20, .014, 5.81, 54, -14)
        camera(ridge(49), 18, 59, -57, -10, .054, 5.98, 54, -8)
        follow("shoulder", 19, 57)
        camera(bank["shoulder"], 57, 45, -54, -16, .173, 6.95, 53, -7)
        follow("building", 21, 47)
        camera(bank["building"], 47, 56, -34, -10, .186, 6.04, 54, 17)
        camera(ridge(129), 10, 54, 58, -12, .054, 5.76, 54, 8)
        follow("roll", 5, 173)
    else:
        raise KeyError(name)
    return [retime(shot, 60) for shot in cuts]


def sequence(name, Shot, lookup):
    if name == "braking":
        # Until the landing cue all three views are identical. The hold
        # starts at 1.2 s in each pass and the player chooses what to
        # do with the thrust. Use the matching gusts in reel.sh as well.
        return [
            Shot(587, 307, 1.2, 1, -24, 26, ui=14, warmup=20, frames=486,
                 bearing=-99, tilt=-14, distance=7.64, height=.207, lens=54, fixed_heading=1,
                 inputs=f"0:@_|72:@{buttons}|116:@")
            for buttons in ("QI", "I", "_I")
        ]
    if name == "flightkeys":
        # An uninterrupted pass with the live chase camera and physical
        # key bindings. Leave space for both releases to finish in free air.
        ride = Shot(0, 0, 104, 1, 12, 0, ui=14, warmup=18, frames=438,
                    inputs="0:@|25:@_|80:@_S|83:@_|116:@_S|157:@_|208:@_W|250:@_|"
                           "305:@_A|332:@_|347:@_D|377:@_|402:@Q|439:@")
        return [retime(ride, 60)]
    if name in ("meadowlandings", "highpass", "bracing", "takeoff"):
        return arrival_film(name, Shot, lookup)
    seat = lookup("pillion")[0]
    trot = lookup("trot")
    crew = lookup("ensemble")
    take = lookup("passing")
    deliver = lookup("gestures")[2]
    tests = lookup("touchmatrix30")

    if name in ("partners", "friendship", "padclose", "onthedeck", "pawlens", "together", "pawgame30", "pawgame60", "pawgame120"):
        # The second pat cue is ordinary player input. Let Pip approach
        # and step back once. Inspect the second exchange from both sides.
        pet = Shot(ui=13, warmup=104, frames=97, inputs="15:K|16:|111:K|112:",
                   bearing=-83, tilt=-12, height=-.397, distance=1.98, lens=58)
        if name == "partners":
            return [pet, replace(pet, bearing=89),
                    replace(pet, bearing=-40, height=-.477, distance=1.12),
                    replace(pet, bearing=51, height=-.427, distance=1.09)]
        if name == "friendship":
            return [retime(replace(pet, warmup=8, frames=204, distance=2.27, height=-.273,
                                   fixed_heading=1, bearing=-186, swing=16, tilt=-9), 60)]
        if name == "onthedeck":
            return [retime(replace(pet, warmup=8, frames=204, distance=4.33, height=.064,
                                   fixed_heading=1, bearing=-207, swing=12, tilt=-5), 60)]
        if name == "pawlens":
            return [retime(replace(pet, ui=20, fixed_heading=1, height=.231, warmup=151, frames=1,
                    bearing=b, tilt=-8, lens=54, distance=1.016),60) for b in (-178,-196,-154,17)]
        if name == "padclose":
            return [retime(replace(pet, ui=20, fixed_heading=1, height=.259,
                                   bearing=-158, swing=12, tilt=-5, lens=54, distance=1.11), 60)]
        if name == "together":
            return [replace(pet, warmup=8, frames=204, distance=0.)]
        hz = int(name[7:])
        moments = [pet] + [replace(pet, inputs=pet.inputs+f"|{111+d}:{key}|{119+d}:")
                           for d, key in ((9,"W"),(19,"A"),(34,"W"),(42,"D"),(53,"W"),(66,"S"))]
        return [retime(s,hz) for s in moments]

    if name in ("listening", "answer", "promises"):
        # The counter and the Saltwind commission. Show the courier's
        # side of each conversation including early accept / dismissal.
        def reply(home, delay, accept=True):
            start = 115 if home else 10
            approach = "0:W|105:|" if home else ""
            end = start + delay
            inputs = f"{approach}{start}:I|{start+1}:|{end}:{'I' if accept else 'E'}|{end+1}:"
            return Shot(ui=13 if home else 15, target=0 if home else 5, warmup=start-6, frames=delay+49,
                        bearing=-129 if home else 127, tilt=-5, height=.233, distance=1.927, lens=53,
                        swing=-24 if home else 21, inputs=inputs)
        pair = [reply(i,161) for i in (False, True)]
        if name == "answer":
            return pair
        if name == "promises":
            return [replace(s, distance=0., height=.0, bearing=.0, swing=.0) for s in pair]
        return pair + [reply(home,d,bool(k%2)) for home in (False,True)
                       for k,d in enumerate((9,19,27,34,39,49,64,78,104,129))]

    if name in ("private", "errandbreak"):
        # Step the ordinary in-game clock to the next idle phrase.
        # No actor is given a special pose or time during the test.
        periods = (13.18,16.43,14.91,18.13,12.38,11.07,15.57)
        offsets = (5.63,1.87,4.13,.365,10.13,0.,7.38)
        time = 0
        result = []
        for i,shot in enumerate(lookup("hellos")):
            rate=1. + i*.026
            step=217
            phase=(time+step)/30 * rate + i*3.294 + offsets[i]
            step += round((-phase % periods[i]) * 30 / rate)
            frames=round(30*5.241/rate)
            result.append(replace(shot,warmup=step,frames=frames))
            time += step+frames
        if name == "errandbreak":
            return [replace(s, bearing=-38, tilt=-9, height=-.173, distance=2.248) for s in result]
        return result

    if name in ("hellos", "receipts", "doorchecks"):
        # Study lenses compensate for each doorway's slope. Hold the
        # broom beyond conversation range and let the actors respond.
        def gallery(i, mail):
            return Shot(ui=26 if mail else 25, target=i, warmup=5,
                        frames=171 if mail else 136, bearing=-8 if i%2 else 11,
                        lens=55, tilt=-2.5, distance=2.777 if i==5 else 2.617,
                        height=-.279 if i!=6 else -.197)
        welcome = [gallery(i,False) for i in range(7)]
        thank = [gallery(i,True) for i in range(6)]
        if name == "doorchecks":
            return welcome + thank + lookup("greetings")
        return welcome if name == "hellos" else thank

    if name in ("rough", "slant", "hardturn", "lead", "steep"):
        # Selected from the full field matrix. Keep the wind-up and
        # the real controls, including the step after she gets up.
        field = lookup("landingfields30")
        trials = {
            "rough": (4,16,34,39,58,76,86,90,94,98,99,106,107,110,112,114,117,118,122,135,142),
            "slant": (4,16,39,58,99,110,112,142),
            "steep": (14, 29, 82, 102, 114, 117, 118, 134, 142, 58, 96, 39, 94, 16, 4, 110),
            "lead": (8, 9, 16, 25, 37, 45, 57, 68, 80, 85, 93, 97, 104, 118, 122, 136, 141, 142),
            "hardturn": (6,18,30,42,54,66,78,87,90,96,126,138,17,57,69,19),
        }
        return [field[i] for i in trials[name]]


    if name in ("promenade", "promenade60", "onset"):
        # First steps on the balcony, a stop at the counter, the same
        # gait on open ground and an acceleration into a run.
        steps = [
            Shot(ui=13, inputs="9:W|66:", warmup=4, frames=81,
                 bearing=-69, tilt=-9, distance=2.34, height=.067, lens=84),
            Shot(ui=13, inputs="9:W|66:", warmup=4, frames=81,
                 bearing=23, tilt=-7, distance=3.54, height=.04, lens=63, fixed_heading=1),
            Shot(ui=15, target=3, inputs="6:S|18:SA|46:A|79:", warmup=4, frames=93,
                 bearing=154, tilt=-10, distance=4.17, height=.073, lens=56),
            Shot(ui=15, target=5, inputs="9:D|38:DB|64:D|94:", warmup=4, frames=105,
                 bearing=104, tilt=-5, distance=4.06, height=.018, lens=60),
        ]
        if name == "onset":
            return steps[:1]
        return [retime(s, 60) for s in steps] if name == "promenade60" else steps

    if name in ("rudder", "rudder60", "lean30", "lean60", "lean120", "lean240", "turnlens"):
        # A paired slalom and a wide shot that keeps the horizon.
        # The pad camera measures Pip's own movement during a bank.
        turn = replace(seat, ui=22, bearing=-10, height=.159, lens=44,
                       distance=1.19, tilt=-19, warmup=23, frames=178,
                       inputs="0:B|32:BD|66:BA|103:B|124:BA|140:BD|159:B", velocity=46)
        mirrored = replace(turn, inputs=turn.inputs.translate(str.maketrans("AD","DA")))
        if name == "turnlens":
            return [replace(turn, warmup=t, frames=1, bearing=a, distance=d,
                            tilt=r, height=h, lens=l)
                    for t in (28, 61, 96)
                    for a,d,r,h,l in ((-10,1.19,-19,.159,44),(0,1.17,-8,.151,40),
                                       (38,1.436,-17,.172,42),(-81,1.49,-23,.159,44),
                                       (8,1.105,-65,.141,39),(-37,1.1,-32,.133,50))]
        if name.startswith("lean"):
            rate = int(name[4:])
            slow = replace(turn, inputs="0:S|31:SD|61:SA|92:S|115:W|149:WA|182:W", velocity=0)
            long = replace(turn, inputs="0:B|20:BD|62:B|90:BA|132:B")
            return [replace(retime(shot, rate),ui=14,distance=0) for shot in (turn,mirrored,slow,long)]
        clips = [turn, replace(mirrored,bearing=39,tilt=-27,distance=1.32,swing=-40),
                 replace(turn,ui=23,bearing=54,tilt=-21,distance=2.16,lens=53,swing=-37)]
        return [retime(c,60) for c in clips] if name=="rudder60" else clips

    if name.startswith("studio"):
        # Symmetric actors-only playback uses the exact poses logged for
        # a real walk across the porch. Include the start and the stop.
        rate = int(name[6:])
        return [retime(Shot(ui=13,warmup=1,frames=180,inputs="12:W|142:"),rate),
                retime(Shot(ui=13,warmup=1,frames=113,inputs="12:WB|54:"),rate)]

    if name in ("bluebird", "sapphire", "butterfly", "bluestill", "quiet30", "quiet60", "quiet120"):
        # The first butterfly, a stretch after the encounter and the
        # idle sniff use the same balcony spawn as a normal morning.
        cat = Shot(ui=20, warmup=83, frames=168, height=.316, tilt=-9.6,
                   distance=1.151, bearing=102, lens=62)
        if name.startswith("quiet"):
            rate = int(name[5:])
            # Start walking, petting or mounting in the middle of a swat.
            return [retime(s, rate) for s in
                [replace(cat,warmup=1,frames=1396),
                 replace(cat,inputs='174:W|203:'),
                 replace(cat,inputs='175:K|176:'),
                 Shot(ui=13,warmup=1,frames=280,inputs='170:WB|193:|202:U|205:')]]
        shots = [cat,replace(cat,bearing=-51,lens=55,tilt=-11),
                 replace(cat,bearing=63,height=.271,warmup=564,frames=170,tilt=-9),
                 replace(cat,bearing=104,height=.26,warmup=1098, frames=151)]
        if name == "sapphire":
            return [replace(cat,warmup=cat.warmup+j,frames=1,distance=1.32, height=.274, lens=53, bearing=b) for b in (47, 70, 87, 116, 139, -141, -103,-82,-67,-43,-27,11) for j in (42,91)]
        if name == "butterfly":
            return [retime(s,60) for s in [
                replace(cat, bearing=118, distance=1.644, height=.291, lens=48, tilt=-8.,swing=11),
                replace(shots[2], bearing=-58, distance=1.317, lens=52, height=.239, tilt=-6.,swing=8)]]
        if name == "bluestill":
            return [replace(s,warmup=s.warmup+j,frames=1) for s in shots
                    for j in (17,48,68,77,92,124)]
        return [retime(s,60) for s in shots]
    if name in ("paddinglens","planted60"):
        # Match the porch entrance and the first dash across the boards.
        # Looking across the planks makes foot skating easy to spot.
        scenes = sequence("padding",Shot,lookup)
        shots = [
            replace(scenes[0],warmup=4,frames=93,ui=20,fixed_heading=1,bearing=72,distance=1.38,height=.225,tilt=-12,lens=53),
            replace(scenes[0],warmup=4,frames=93,ui=20,fixed_heading=1,bearing=42,distance=1.61,height=.227,tilt=-11,lens=56),
            replace(scenes[1],ui=20,fixed_heading=1,bearing=86,tilt=-13,distance=1.38,height=.27,lens=57),
            replace(scenes[2],ui=20,fixed_heading=1,warmup=47,frames=70,bearing=53,height=.354,tilt=-13,distance=1.85,lens=61),
        ]
        if name == "paddinglens":
            return [replace(s,frames=1,warmup=s.warmup+int(t*(s.frames-1))) for s in shots
                    for t in (.0,.235,.453,.677,.9)]
        approach = replace(lookup("firstpost")[0], ui=20, fixed_heading=1,
                           warmup=135, frames=115, bearing=97, height=.238,
                           tilt=-12, distance=1.548,lens=54)
        boarding = replace(approach, warmup=328, frames=54, bearing=-48,
                           swing=-11,distance=1.93,lens=61,height=.292,tilt=-17)
        return [retime(s,60) for s in (shots[0],shots[2],approach,boarding)]
    if name.startswith("pawsteps") or name == "padding":
        balcony = [
            Shot(ui=13, warmup=9, frames=114,
                 inputs="16:W|57:|69:S|96:", bearing=-59, height=-.487, tilt=-12, distance=1.743, lens=69),
            Shot(ui=13, warmup=14, frames=105, inputs="16:K|17:|99:W",
                 bearing=63, height=-.56, tilt=-19, distance=1.764, lens=72),
            Shot(ui=13, warmup=11,frames=120,inputs="13:W|46:|70:U|72:|89:W",
                 bearing=-57, height=-.218, tilt=-7,distance=2.27,lens=68),
        ]
        if name == "padding":
            return balcony
        rate = int(name[len("pawsteps"):])
        # Stops, turns in place, a nuzzle, a dash and a rougher
        # departure. Leave the cameras on gameplay for the probes.
        route = balcony + [
            Shot(ui=13, warmup=5,frames=148,inputs="14:K|16:|40:WD|61:|83:A|109:"),
            Shot(ui=15, target=4, warmup=1,frames=211,inputs="21:S|56:A|91:|122:WB|164:DW|182:"),
            Shot(ui=15, target=2, warmup=2,frames=161,inputs="7:D|44:WD|71:WB|100:W|115:"),
        ]
        return [replace(retime(s,rate),distance=0) for s in route]+[lookup(f"landingfields{rate}")[58]]

    # Replay high-pressure clothing contacts using the same breeze
    # and take immediately preceding each fall in the 144-run survey.
    if name == "highbank30":  # -StudyLead=27840
        return lookup("landingfields30")[116:121]
    if name == "farmbank30":  # -StudyLead=7680
        return lookup("landingfields30")[32:36]
    if name == "crossing30":  # -StudyLead=22080
        return lookup("landingfields30")[92:101]

    if name == "crosswind":
        # Run with -StudyLead=20880. Includes the approach before
        # the abrupt uphill spill to warm the preceding frames.
        return lookup("landingfields30")[87:113]

    if name.startswith("release"):
        # Keep every simulation step through peel, unhook, recovery
        # and the very last instant of the hand touching the grip.
        sample = sequence("foothold", Shot, lookup)
        rate = int(name[len("release"):])
        result = [retime(sample[i], rate) for i in (3, 4, 11, 14, 19, 38)]
        result += [replace(lookup(f"landingfields{rate}")[i],
                           frames=round(rate * 3.0) - 1) for i in (58, 114, 118)]
        return [retime(seat, rate), *result]

    if name == "ribbons60":
        return [retime(s, 60) for s in sequence("ribbons", Shot, lookup)]

    if name == "unfurl":
        # One motion at a time. Follow the hands, hat and scarf through
        # a fast transfer, a wave, a clean stop and a rougher one.
        r = sequence("ribbons", Shot, lookup)
        cuts = [
            replace(r[1], warmup=30, frames=49, distance=2.614, tilt=-12, swing=-21),
            replace(r[5], warmup=192, frames=67, height=.103, swing=-27),
            replace(seat, warmup=19, frames=61, distance=1.297, height=.214, tilt=-17,
                    bearing=133, lens=46, swing=-18),
            replace(seat, warmup=80, frames=72, distance=2.921, height=.127, tilt=-8,
                    bearing=83, lens=56, swing=-33),
            replace(r[9],warmup=18,frames=72),
            replace(deliver,ui=14,warmup=7,frames=78,distance=2.681,height=.259,
                    bearing=155,tilt=-8,lens=56,swing=37),
            replace(r[12],warmup=5,frames=76),
        ]
        return [retime(s, 60) for s in cuts] + sequence("turnover", Shot, lookup)

    if name == "unfurlstills":
        return [replace(s, warmup=s.warmup+t, frames=1,
                        bearing=s.bearing + s.swing*t/max(s.frames-1,1), swing=0)
                for s in sequence("unfurl", Shot, lookup)
                for t in (0, s.frames//3, 2*s.frames//3, s.frames-1)]

    if name.startswith(("wear", "seam")):
        rate = int(name[4:])
        field = lookup(f"landingfields{rate}")
        chosen = (110,142,90,106,117,58,86,107,39,34,102,14,118,143,134,94)
        if name.startswith("seam"):
            chosen = (9,7,33,37,39,41,56,68,69,92,98,99,104,112,137,142,143)
        return [lookup(f"weavelab{rate}")[12]]+[field[i] for i in chosen]

    if name.startswith("roots"):
        # A rolling toe crosses a contour line, a knee gets close to
        # singular, and a fast palm leads the body onto the hillside.
        field = lookup(f"landingfields{int(name[5:])}")
        return [field[i] for i in (112,135,58,107,39,110,118,143)]

    if name.startswith("settle") or name == "settling":
        # Launch, impact, maximum roll and the complete rise. Cover
        # both arms up-slope and both landing directions.
        rate = 60 if name=="settling" else int(name[6:])
        field = lookup(f"landingfields{rate}")
        chosen = (58,114,118,142,39,110,4,16,94,134,82,102,117,14)
        return [field[i] for i in (chosen[:5] if name=="settling" else chosen)]

    if name in ("dusting", "dustframes", "dustcheck"):
        field = lookup("landingfields60")
        # Pick up at the final step so there is a continuous transition
        # from kneeling through brushing off to the player's idle pose.
        angles = ((58, 124), (58, 62), (118, 92))
        shots = [replace(field[i], warmup=333, frames=268, distance=3.16, height=.052,
                         inputs="|".join(field[i].inputs.split("|")[:2]),
                         lens=53, bearing=a, swing=36, tilt=-11, fixed_heading=1) for i,a in angles]
        if name == "dusting":
            return shots
        if name == "dustframes":
            return [replace(s,warmup=warmup,frames=1) for s in shots
                    for warmup in (405,435,456,477,512,523,565)]
        # A player can interrupt the motion to go and fetch the broom.
        return shots + [replace(shots[0],inputs=shots[0].inputs+f"|{at}:W|{at+35}:") for at in (402,452,495)]

    if name in ("offbalance", "afterspill"):
        # Real controls through the fall and rise. Holding no movement
        # keys after the spill lets Lark finish brushing down her coat.
        field = lookup("landingfields60")
        return [replace(field[i], warmup=122, frames=503, distance=4.084,
                        inputs="|".join(field[i].inputs.split("|")[:2]),
                        lens=49, height=-.095, bearing=yaw, swing=52., tilt=-14.7,
                        fixed_heading=1)
                for i,yaw in ([(58, 61.)] if name == "offbalance" else [(118, 128.), (58, -134.)])]

    if name == "turnover":
        # Short test of a fast release, cloth and sound at 60 Hz.
        s=lookup("landingfields60")[58]
        return [replace(s,warmup=130,frames=278,distance=4.124,
                        lens=62,height=-.024,bearing=-119,swing=49,tilt=-27,fixed_heading=1)]

    if name in ("bankfront", "bankover", "bankclose", "fallarc"):
        # All use the same clock and flight as turnover. Rotate the
        # camera only. The foot and palm contacts are most visible on
        # the uphill side, where the satchel can't hide the far arm.
        s, = sequence("turnover", Shot, lookup)
        if name == "bankfront":
            return [replace(s, bearing=62, swing=49, tilt=-21, height=-.192, distance=3.44)]
        if name == "bankover":
            return [replace(s, bearing=-58, swing=0, tilt=-72, height=-.26, distance=3.43)]
        if name == "bankclose":
            return [replace(s, bearing=90, swing=16, tilt=-16, height=-.288,
                            warmup=196, frames=146, distance=2.86)]
        return [replace(s, warmup=t, frames=1, height=-.219, bearing=a, tilt=tilt, swing=0,
                        distance=3.35) for a, tilt in ((94,-16), (-58,-72), (-107,-31))
                for t in (200,212,222,238,254,264,269,273,277,281,285,291,306,329)]

    if name in ("spillframes", "getup"):
        # Let the camera keep its original heading as the recovery
        # chooses a direction. Include the first steps after standing.
        field = lookup("landingfields60")
        shots = [replace(field[i], warmup=t, frames=388-t,
                         distance=4.56, lens=61, height=-.135, bearing=a,
                         swing=38, tilt=-15, fixed_heading=1)
                 for i,t,a in ((58, 124, 79), (39, 142, -91), (110, 28, 135))]
        if name == "getup":
            return shots
        return [replace(s, frames=1, warmup=j, swing=0,
                        bearing=s.bearing + s.swing*(j-s.warmup)/max(s.frames-1,1))
                for s in shots for j in range(s.warmup, s.warmup+s.frames, 26)]

    if name in ("leather", "grasp60"):
        if name == "leather":
            return [
                replace(seat, warmup=t, frames=1, ui=24, distance=distance, height=z,
                        tilt=tilt, lens=45, bearing=a, swing=0)
                for t in (27,128,198)
                for a,distance,z,tilt in (
                    (125,.574,.012,-15),(-127,.607,.002,-9),(141,.658,.019,4),
                    (-117,.707,.006,4),(94,.57,.006,14),(-141,.661,.013,-17))
            ]
        return [retime(replace(seat, warmup=t, frames=duration, ui=24, distance=d, height=.018,
                        tilt=l, lens=44, bearing=b, swing=s),60)
                for t,duration,b,s,d,l in ((6,63,154,-43,.626,2),(83,59,-143,24,.658,-11),
                                             (157,63,112,36,.609,-9))]

    if name in ("underhand","salute60"):
        if name == "salute60":
            return [retime(replace(deliver, bearing=-112, swing=-45, lens=54,
                          height=.31, distance=1.94, tilt=-11, warmup=4, frames=81),60)]
        return [
            replace(s, warmup=t, frames=1, ui=14, distance=d, height=z,
                    tilt=tilt, lens=44, bearing=a, swing=0)
            for s,t in ((seat,27),(seat,128),(seat,198),(deliver,36))
            for a,d,z,tilt in (
                (129,1.106,.054,-10),(-131,1.098,.027,-3),(148,1.106,.107,7),
                (-150,1.091,.114,7),(112,1.08,.132,14),(-164,1.298,-.015,-18))
        ]

    if name == "gauntlets":
        # Hold, speed, brake and release under matched close lenses.
        return [
            replace(s, warmup=t, frames=1, ui=14, distance=d, height=z,
                    tilt=tilt, lens=43, bearing=a, swing=0)
            for s,t in ((seat,27),(seat,128),(seat,198),(deliver,36))
            for a,d,z,tilt in (
                (129,1.072,.216,-21),(-117,1.182,.154,-8),(148,1.086,.17,6),
                (-164,1.207,.172,-22),(112,1.13,.231,13))
        ]

    if name == "lookout":
        # Look at each tumble through the same lens during departure,
        # contact, roll and recovery. Match 60 Hz input boundaries.
        hills = lookup("landingfields60")
        picks = (
            (4, 36, -93), (34,65,104), (39,94,-64), (58,86,96),
            (86,74,-97), (98,37,82), (99,27,-78), (106,31,123),
            (110,31,63), (114,48,-103), (118,17,96), (122,50,-74),
            (134,31,64), (142,84,109), (143,38,72),
        )
        return [replace(hills[i], warmup=t*2+at, frames=1, distance=4.51, lens=61, height=-.041,
                        bearing=angle+at*.197, tilt=-17,fixed_heading=1)
                for i,t,angle in picks for at in (-9,17,44,77)]

    if name == "closeup":
        # Inspect the forelock, clasp, rim and both hands while the
        # courier releases one hand for the passing salute.
        return [
            replace(s, warmup=t, frames=1, ui=14, distance=d, height=z,
                    tilt=tilt, lens=49, bearing=a)
            for s, t in ((seat, 27), (seat, 81), (seat, 137), (deliver, 36))
            for a, d, z, tilt in (
                (73,1.342,.254,-11), (-72,1.357,.196,-4), (120,1.84,.445,-15),
                (47,1.52,.525,-3), (-131,1.74,.467,-6), (4,1.947,.512,-11),
                (162,1.52,.193,4), (18,1.849,.239,1))
        ]

    if name == "foothold":
        # Repeat the acting studies. Finish with a wave while climbing
        # away from the delivery under hard braking.
        return sequence("understudy",Shot,lookup)+[
            Shot(1211.24,-197.15,1.39,1,-55,10,ui=14,target=4,warmup=5,frames=79,
                 inputs="0:W|7:SI|40:|51:W|97:", height=.139,tilt=-9,distance=4.44,
                 bearing=-52,swing=24,lens=59)]

    if name == "tripod":
        # Repeat identical inputs with and without inspection lenses.
        # Test both the 1.20 m/s walk and a short run after the stop.
        s = replace(sequence("arriving",Shot,lookup)[3], frames=171,
                    inputs="0:SI|48:|56:W|87:WD|108:|127:BWD|146:")
        return [replace(s,distance=0), s, replace(s,bearing=-113,swing=26)]

    if name == "arriving":
        return [Shot(1212.30,-198.71,h,1,-61,speed,ui=14,target=5,warmup=6,frames=74,
                     inputs="0:SI|48:|56:W|76:",height=.134,tilt=-9,distance=4.176,
                     bearing=az,swing=17,lens=56,fixed_heading=1)
                for h,speed,az in ((5.1,1.74,-56),(7.41,3.02,61),(3.05,2.53,-107),(1.83,.94,98))]

    if name == "storybook":
        # Additional contact checks including interrupted greetings,
        # the porch transfer, stepped ground and an uphill spill.
        return [*sequence("understudy", Shot, lookup),lookup("postrun30")[0]]

    if name == "rushes":
        # Same full controls and cloth history as the moving shots.
        # Move the lens along its arc to check framing before the shoot.
        return [replace(s,frames=1,warmup=s.warmup+time,swing=0,
                        bearing=s.bearing+s.swing*time/max(1,s.frames-1))
                for s in sequence("ribbons",Shot,lookup)
                for time in (0,s.frames//3,2*s.frames//3,s.frames-1)]

    if name == "cantle":
        # Same leather seat under a crouch, brakes and a raised hand.
        # Low views of the boots reveal the point where the hazel
        # shaft emerges from under the saddle.
        return [
            replace(s, warmup=t, frames=1, height=-.022, distance=1.146,
                    bearing=b, lens=56, tilt=8, swing=0)
            for s,t in ((seat,27),(seat,76),(seat,123),(deliver,35))
            for b in (-166,-114,-72,105,162)
        ]

    if name == "stepoff":
        # Three meadow approaches and a pair of steep, fast
        # releases. The cameras share their headings with the ground.
        return [replace(tests[i], warmup=t, frames=n, distance=4.378,
                        bearing=b, tilt=-9, height=.074, lens=59, fixed_heading=1)
                for i,t,n,b in ((5,12,45,124),(8,12,45,-112),(1,12,44,94),
                                (3,23,46,-81),(6,15,47,125))]

    if name == "swing":
        # Inspect both directions in contact with the deck and distant
        # terrain. A second warm-up uses exactly the same controls.
        return [replace(trot[2],warmup=194,frames=46,height=.097,distance=3.837,
                        lens=65,bearing=az,tilt=-13,fixed_heading=1)
                for az in (63,101)] + sequence("stepoff",Shot,lookup)

    if name == "bareback":
        return [replace(s,warmup=s.warmup+t,frames=1)
                for s in sequence("swing",Shot,lookup)
                for t in (1,6,10,13,16,19,22,25,31,37)]

    if name == "angles":
        # Match the apex of the wave across the orbit before choosing
        # a lens for a tracking shot. Include both sides of the letter.
        return [
            replace(deliver,ui=14,warmup=33,frames=1,height=.202,bearing=a,
                    tilt=-9,lens=54,distance=3.88)
            for a in (-169,-151,-132,-82,-50,-34,25,51,90,114,150,166)
        ] + [
            replace(take[3],warmup=86+t,frames=1,height=.295,bearing=a)
            for a in (-62,-17,0,30,53,156) for t in (9,15)
        ]

    if name == "ribbons":
        return [
            replace(trot[0],warmup=9,frames=35,distance=3.81,height=.058,tilt=-11,
                    bearing=34,lens=61,swing=-14,fixed_heading=1),
            replace(trot[0],warmup=44,frames=41,distance=2.453,height=-.294,tilt=-9,
                    bearing=89,lens=59,swing=-14),
            replace(trot[0],warmup=85,frames=53,distance=2.414,height=.052,tilt=-11,
                    bearing=-59,lens=78,swing=-14,fixed_heading=1),
            replace(take[0],warmup=86,frames=43,distance=0),
            replace(take[0],warmup=129,frames=51,bearing=55,swing=10,height=.335,distance=2.37,tilt=-13,lens=58),
            replace(trot[2],warmup=195,frames=67,distance=3.69,height=.148,
                    bearing=88,tilt=-13,lens=64,swing=-21,fixed_heading=1),
            replace(trot[2],warmup=262,frames=69,distance=0),
            replace(seat, warmup=54,frames=96,distance=3.51,height=.157,lens=56,
                    tilt=-9,bearing=98,swing=-33),
            replace(lookup("couture")[4],ui=14,warmup=81,frames=60,bearing=-72,swing=-19,
                    distance=2.98,height=.274,lens=59),
            replace(lookup("reel")[1],ui=14),
            replace(deliver,ui=14,warmup=7,frames=84,distance=3.96,
                    height=.202,bearing=-181,tilt=-9,lens=54,swing=44),
            replace(lookup("reel")[12],ui=14),
            replace(sequence("arriving",Shot,lookup)[3],distance=4.71,
                    height=.167,tilt=-8,bearing=82,swing=24),
            replace(lookup("tracks")[0],warmup=12,frames=49,bearing=-82,swing=21),
            replace(take[3],distance=0,warmup=16,frames=65),
            replace(take[3],warmup=81,frames=40,height=.337,bearing=49,swing=14,tilt=-5,lens=64),
            replace(lookup("tarnflight")[1],ui=14,target=5,warmup=12,frames=106),
            replace(lookup("reel")[-1],ui=14,warmup=20,frames=97),
        ]

    if name == "riding":
        # First fly past both shoulders. Then cut to the actual chase
        # camera, assess the wave over the receiving house, and brake.
        return [
            replace(seat, warmup=18, frames=193, distance=3.46, height=.118, lens=56,
                    tilt=-9, bearing=91, swing=-29),
            replace(seat, warmup=31, frames=182, distance=3.32, height=.129, lens=58,
                    bearing=-66, swing=-37, tilt=-12),
            replace(crew[4], warmup=23, frames=152, distance=0),
            replace(deliver, ui=14, warmup=5, frames=81, distance=3.96, height=.148,
                    bearing=132, tilt=-9, lens=53, swing=-29),
            replace(deliver, ui=14, warmup=7, frames=77, distance=0),
        ]

    if name == "closefriends":
        # A clean side view of the free hand, feet, pounce and cushion.
        return [
            replace(trot[0],warmup=12,frames=82,distance=2.68,height=-.164,
                    lens=55,bearing=116,swing=-23,tilt=-11),
            replace(trot[1],warmup=25,frames=64,distance=2.34,height=-.312,
                    bearing=-79,tilt=-18,lens=68),
            replace(trot[2],warmup=188,frames=72,distance=3.39,height=.043,
                    bearing=85,tilt=-16,lens=63,swing=-17),
            replace(seat, warmup=29, frames=156, distance=2.77, height=.203, lens=60,
                    tilt=-6, bearing=63,swing=32),
        ]

    if name == "bough":
        return [replace(crew[0], distance=2.67,height=.13,tilt=-11,lens=66,
                        bearing=b,frames=76,warmup=17) for b in (-94, -63, 56,125)] + [
            replace(trot[1],warmup=25,frames=61,distance=3.06,height=.018,
                    bearing=-96,tilt=-14,lens=61,inputs="30:BW|71:"),
            replace(trot[1],warmup=25,frames=61,distance=3.12,height=.112,
                    bearing=128,tilt=-13,lens=62,inputs="30:BW|71:"),
        ]

    if name == "steps":
        return [
            replace(tests[i],warmup=start,frames=duration,distance=dist,
                    bearing=bearing,tilt=-24,height=.075,lens=64)
            for i, bearing, dist, start, duration in (
                (5, -68, 4.27, 5, 57), (8, 78, 4.51, 5, 58),
                (1, -107, 3.84, 6, 57), (4, -57, 4.83, 14, 80),
                (3, -74, 4.76, 17, 94), (6, 85, 4.39, 6, 98))
        ]

    if name == "birdseye":
        return [replace(s, bearing=b, distance=0., ui=14, warmup=9)
                for b, s in enumerate(sequence("steps", Shot, lookup))]

    if name == "understudy":
        return (sequence("riding",Shot,lookup)+sequence("bough",Shot,lookup)
                +sequence("steps",Shot,lookup)+sequence("closefriends",Shot,lookup)
                +take + lookup("gestures") + lookup("pip"))

    if name == "guestbook":
        return lookup("salon")+take+lookup("players")

    if name == "performers":
        return (sequence("closefriends",Shot,lookup)+sequence("riding",Shot,lookup)
                +sequence("steps",Shot,lookup)[:2]+take)

    if name == "afternoon":
        shots = sequence("performers",Shot,lookup)+sequence("bough",Shot,lookup)+sequence("steps",Shot,lookup)[2:]
        # Keep the full physics history for every still. No pose controls.
        return [replace(s, warmup=s.warmup+dt, frames=1, swing=0,
                        bearing=s.bearing + s.swing * dt / max(1,s.frames-1))
                for s in shots for dt in (s.frames//5, s.frames//2, s.frames*4//5)]

    if name == "dailies":
        return lookup("voices")+lookup("passing")+sequence("performers",Shot,lookup)

    raise ValueError(name)
