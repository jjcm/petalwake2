"""Close-ups of actual placements. AGL is the physical floor, prior to the lens offset."""
from math import cos, sin, radians

posts = [(-360, -191, 15.54), (126, 245, 41.9), (477, 426, 27), (826, 308, -18),
         (1226, -213, -53), (-684, -876, -160), (-730, -293, 15.4)]


def sequence(name, Shot):
    # check.py reads the post locations directly, outside the camera package.
    if __package__ and "." in __package__:
        from ..Motion.stage import retime
    else:
        from Motion.stage import retime

    def at(i, x, y, z, heading, distance, tilt, lens, **opts):
        a, b, c = posts[i]
        r = radians(c)
        return Shot(a + cos(r)*x - sin(r)*y, b + sin(r)*x + cos(r)*y, z, 1,
                    c + heading, 0, ui=-4, height=0., distance=distance, tilt=tilt,
                    lens=lens, fixed_heading=1, **opts)

    def bank(x, y, z, heading, distance, tilt, lens=61):
        return Shot(x, y, z, 0, heading, 0, ui=-1, height=.035,
                    distance=distance, tilt=tilt, lens=lens, fixed_heading=1)

    def ducks(actor, compass, distance, pitch, height, frames=1, warmup=16, lens=58, swing=0.):
        # Target 5 frames the centre of the group. Hide the courier on
        # these observation cameras so she cannot startle the birds.
        return Shot(138., 185.4, 39.8, 0, compass, 0, ui=-5, height=height,
                    distance=distance, tilt=pitch, lens=lens, fixed_heading=1,
                    target=actor, frames=frames, warmup=warmup, swing=swing)

    if name.startswith("understoryease"):
        from dataclasses import replace
        rate=int(name[len("understoryease"):])
        shot=sequence("understoryhike",Shot)[0]
        return [retime(replace(shot,warmup=8,frames=t+34,inputs=f"{t}:W|{t+32}:"),rate)
                for t in (93,117,138,152,174,191)]
    if name.startswith("understoryprints"):
        from dataclasses import replace
        rate=int(name[len("understoryprints"):])
        gait=sequence("understoryhike",Shot)[0]
        lines=["16:W|166:", "14:W|97:A|124:|174:W|194:", "9:W|54:D|88:W|118:",
               "16:W|28:|45:W|59:|63:W|103:|107:S|148:", "7:W|52:BW|73:W|101:",
               "19:W|118:|144:S|192:", "138:W|177:"]
        shots=[replace(gait,frames=229,warmup=8,inputs=keys) for keys in lines]
        return [retime(s,rate) for s in shots]
    if name in ("understoryhike", "understorytracks", "understorycoat", "understoryboots", "understorymist"):
        def walk(x, y, heading, angle, dist, tilt, height, length=224, lead=18,
                 buttons="16:W|166:", lens=52, swing=0.):
            a, b, c = posts[5]
            r = radians(c)
            return Shot(a + cos(r)*x - sin(r)*y, b + sin(r)*x + cos(r)*y, .98, 1, c + heading, 0,
                        ui=27, bearing=angle, tilt=tilt, distance=dist, height=height,
                        warmup=lead, frames=length, target=5, fixed_heading=1,
                        lens=lens, inputs=buttons, swing=swing)
        if name == "understoryboots":
            return [retime(s,60) for s in (
                walk(-19.326, 1.142, -1, -121, 3.517, -9, -.036, 219, 10, "16:W|166:", 57, 64),
                walk(-20.33, -1.17, -2, -73, 2.098, -22, -.623, 205, 9, "10:W|157:", 58, -37),
                walk(-19.83, .024, 0, -15, 2.612, -49, -.681, 174, 15, "10:W|126:", 53, -27))]
        if name == "understorymist":
            return [walk(-14.67, 1.706, 2, a, 1.844, -4, .359, 253, 46, "0:", 51, 19)
                    for a in (-144, -99, -180)]
        if name == "understoryhike":
            return [
                walk(-19.516, 1.136, 0, 87, 2.087, -16, -.487, 216, 19),
                walk(-18.57, 1.25, 0, -28, 3.64, -17, -.246, 183, 8, "14:W|179:"),
                walk(-20.23, -.01, 0, 109, 1.89, -17, -.544, 191, 8, "11:W|178:"),
            ]
        if name == "understorycoat":
            return [walk(-14.67, 1.706, 2, a, 2.93, -6, .07, 253, 55, "0:", 47, 24)
                    for a in (132, -91, 32)]
        return [
            walk(-19.1, 1.216, 0, -138, 2.66, -14, -.197, 113, 11),
            walk(-18.67, 1.63, 0, 52, 1.91, -32, -.797, 161, 16, "10:W|135:", 54, 73),
            walk(-20.33, .516, 0, 83, 2.44, -21, -.535, 214, 11, "10:W|156:"),
            walk(-21.171, 1.31, -1, 2, 3.34, -25., -.396, 204, 22,
                 "19:W|75:BW|93:W|108:", 55, 26),
        ]
    if name == "understorycat":
        from dataclasses import replace
        cat=sequence("understorygroom",Shot)[0]
        return [replace(cat, bearing=b, tilt=-11, warmup=307,frames=170,
                         distance=.862,height=.222,lens=52,swing=11) for b in (-45,-107)]
    if name in ("understorytravel", "understoryfeet", "understoryoverhead", "understorybreath"):
        return [sequence("understorydrifts",Shot)[
            ("understorytravel","understoryfeet","understoryoverhead","understorybreath").index(name)]]
    if name == "understorydrifts":
        return sequence("understoryboots",Shot) + [retime(sequence("understorymist",Shot)[0],60)]
    if name == "understorywashfilm":
        from dataclasses import replace
        return [retime(replace(s, distance=.972, height=.196),60)
                for s in sequence("understorycat",Shot)]
    if name.startswith("understorywash"):
        from dataclasses import replace
        rate=int(name[len("understorywash"):])
        cat=sequence("understorygroom",Shot)[0]
        return [retime(replace(cat,inputs=cat.inputs+line),rate) for line in
                ("","|368:W|405:","|387:S|419:","|379:K|381:")]
    if name == "understorypause":
        return [sequence("understorycoat",Shot)[0],*sequence("understorymittens",Shot)]
    if name == "understorymittens":
        return [Shot(ui=13, warmup=lead, frames=179, distance=2.926,
                     tilt=-8, bearing=bearing, height=.248, lens=45, swing=17, inputs=keys)
                for lead,bearing,keys in [(216,131,"0:"),(272,-112,"12:D|66:")]]
    if name == "understorygroom":
        return [Shot(ui=20,warmup=297,frames=188,inputs="0:W|61:X|87:W|209:",height=.241,
                    tilt=-10, distance=1.156, bearing=b, lens=54, swing=5) for b in (-47,-104)]
    if name == "understorytea":
        from dataclasses import replace
        # Porch floor relative to the sea. The ground below slopes.
        return [replace(at(6, *s, warmup=51), z=250.388+s[2]-3.35, agl=0) for s in (
            (2.437, 1.954, 4.407, 73., 1.082, -16., 49),
            (2.374, 2.113, 4.439, 97., .738, -13., 55),
            (2.543, 1.791, 4.357, 40., .521, -29., 48),
            (-3.589, 1.932, 4.091, 95., 1.882, -19., 51),
            (-3.724, 1.961, 4.181, 115., 1.115, -32., 52),
            (2.949, 1.838, 4.471, 37., 2.23, -17., 59),
        )]
    if name == "understorycostume":
        return [at(5, -16.78, 7.43, .672, -32, 4.29, -16, 57)]
    if name == "understorycrags":
        return [at(5, *s) for s in (
            (-16.78, 7.43, .672, -32, 4.29, -16, 57),
            (-16.43, 7.62, .397, -44, 2.81, -14, 62),
            (-9.85, 7.75, 1.008, -83, 4.09, -16, 56),
            (-9.963, 7.651, .881, -118, 3.9, -11, 59),
            (-8.99, 5.62, .424, -122, 1.368, -17, 61),
            (-6.58, 4.55, .455, 26, 1.367, -15, 53),
            (-8.96, 4.32, .338, 61, 3.841, -27, 52),
            (-8.62, 4.39, .422, -95, 2.469, -22., 61),
            (-8.91, 5.56, .61, 107, 5.37, -8, 61),
            (-11.71, 2.484, .514, 66, 2.16, -18, 58),
            (-11.97, -3.67, .511, -48, 2.124, -18, 62),
            (-13.68, 6.821, 1.078, 11, 7.92, -9.4, 68))]
    if name == "understorychalet":
        return [at(5, *s) for s in (
            (-8.4, 4.87, .595, -61, 2.857, -19, 56),
            (-8.57, 4.88, .346, 64, 2.35, -17, 51),
            (-6.04, 1.78, 1.12, 9, 3.117, -4, 49),
            (-6.42, 3.15, 1.21, -17, 5.77, -2, 52),
            (-7.73, -.14, .124, 36, 2.08, -32, 59),
            (-11., .71, .20, -13, 3.04, -27, 57),
            (-12.63, -.48, .35, 38, 4.29, -13, 59),
            (-6.61, -7.6, .651, -29, 4.06, -19, 51),
            (-10.38, -3.42, .67, -36, 4.1, -6, 53),
            (-11., -.04, 1.23, 1, 12.06, -6.3, 62),
            (-8.31, 2.5, .19, -86, 5.26, -39, 63),
            (-12.2, -6.88, .46, 78, 6.14, -17, 65),
            (-9.61, 1.71, .51, -13, 12.3, -56, 61),
            (0., -1.8, 3.7, 37, 36, -23, 51))]
    if name == "understorybrood":
        return [
            ducks(5, 91, 2.79, -13, .047, warmup=53),
            ducks(0, 118, 1.11, -8.4, .089),
            ducks(1, 123, .56, -14, .033),
            ducks(0, -83, .91, -27, .079),
            ducks(5, 167, 2.07, -9, .043),
            ducks(2, 73, .49, -22, .033),
            ducks(5, 1, 2.674, -65, .031),
            ducks(0, 29, .91, -7, .092),
            ducks(5, 75, 3.135, -7, .031),
            ducks(4, -136, .616, -11, .042),
            ducks(5, 110, 6.81, -8.6, .191),
        ]
    if name == "understoryglide":
        return [ducks(5, 101, 2.86, -12.3, .057, 211, 49, 57, 17.),
                ducks(1, 51, .915, -12.1, .055, 118, 7, 51, 29.),
                ducks(0, 71, 1.42, -9.1, .094, 139, 7, 53, -11.),
                ducks(5, 129, 3.91, -24., .126, 181, 12, 59, 18.)]
    if name == "understoryflyby":
        # Same family, tripod directly opposite them. The courier
        # crosses the frame at full speed, then the birds steer away.
        return [ducks(5, 94, 2.82, -14, .082, 149, 39, 55, 12.),
                Shot(128.41, 184.68, 1.39, 1, 0, 25., ui=-2, distance=6.52, bearing=81,
                     tilt=-21.8, height=.597, lens=61, fixed_heading=1, warmup=2, frames=51),
                ducks(5, 104, 3.642, -26.7, .069, 136, 5, 58, -16.)]
    if name == "understorypond":
        return [ducks(5, 96., 2.81, -17.7, .067, 302, 39, 58, 22.),
                Shot(122.1, 184.51, 1.371, 1, 0, 25., ui=-2, distance=7.3, bearing=79,
                     tilt=-16.8, height=.75, lens=67, fixed_heading=1, warmup=3, frames=74),
                ducks(5, 124., 3.97, -32., .087, 207, 11, 57, -11.)]
    if name == 'understorywater':
        return [
            bank(-231.96,502.32,214.707,152,2.4,-13),
            bank(-232.49,501.41,214.74,122,3.03,-10),
            bank(-232.12,502.39,214.73,110,4.28,-16,53),
            bank(-232.14,502.98,214.808,179,6.98,-12),
            bank(-231.91,502.42,214.601,182,1.42,-12),
            bank(-232.39,501.41,214.652,149,1.613,-9),
            bank(-397.83,-74.23,86.61,-91,2.58,-12),
            bank(-397.45,-73.67,86.289,-111,1.79,-15),
            bank(-397.92,-73.98,86.311,-49,4.5,-7.5),
            bank(300.86,13.65,35.031,-107,2.371,-12.9),
            bank(302.63,14.76,35.214,-120,2.768,-14.51),
            bank(305.14,17.09,35.012,-108,1.692,-10.46),
            bank(302.94,15.43,35.17,-144,5.84,-9.83),
            bank(302.01,14.66,35.083,-64,6.34,-8.38),
        ]
    if name == 'understoryharbor':
        return [
            bank(138.4,191.91,39.822,74,13.09,-13),
            bank(138.04,191.14,39.773,117,11.32,-9),
            bank(138.91,189.98,39.31,142,8.811,-14),
            bank(139.63,188.416,39.161,99,5.148,-19),
            bank(139.84,188.589,39.307,44,5.407,-8.21),
            bank(139.28,188.53,39.127,226,3.421,-31.3),
            bank(135.83,191.079,39.736,118,3.694,-9.6),
            bank(141.34,191.362,39.735,-53,3.72,-11.5),
            bank(133.824,192.68,40.031,44,5.116,-8.44),
            bank(138.0,200.228,39.53,-83,7.119,-8.89),
            bank(138.071,207.183,39.991,62,8.511,-7.52),
            bank(138.135,213.781,45.247,113,14.894,-11.9),
            bank(138.068,192.79,39.99,268,23.417,-21.2),
            bank(137,202,40.123,64,19,-14,62),
        ]
    if name == 'understorywalls':
        return [
            at(3,-10.861,-8.331,.617,167,3.338,-16,62),
            at(3,-10.546,-7.495,.304,223,2.51,-7.57,59),
            at(3,-11.327,-10.542,.671,11,4.762,-7.9,66),
            at(3,-5.726,-16.17,.857,128,5.789,-7.1,59),
            at(3,1.574,-16.171,.54,46,4.327,-8.4,60),
            at(3,12.776,-14.806,1.422,-66,7.169,-13.81,66),
            at(3,12.,-11.21,2.974,190,22.571,-6,74),
            at(3,-3.174,14.134,.621,36,5.412,-9.53,54),
            at(4,-12.774,6.571,.528,157,4.627,-11.79,63),
            at(4,-12.14,9.476,.683,-108,4.119,-12.79,64),
            at(4,-11.361,14.472,.629,-23,6.281,-10.4,57),
            at(4,-12.921,9.817,.573,229,3.227,-12,61),
        ]
    if name == 'understoryatlas':
        return [at(i, 0, 0, 1., 0., 38.2, -86., 81.) for i in range(len(posts))]
    if name == 'understory':
        return [
            at(0, -10.31, 12.75, .4, 79, 4.26, -11, 64),
            at(0, -9.89, 12.91, .427, 48, 2.34, -9., 54),
            at(0, -11.52, 12.57, .346, 115, 1.76, -9, 58),
            at(0, -13.249, 5.01, .241, 160, 1.91, -14, 51),
            at(1, -5.952, 10.92, .345, 40, 2.51, -11, 57),
            at(1, -11.91, 14.1, .8, -88, 6.35, -9, 60),
            at(2, -10.9, 12.69, .54, 47, 2.96, -11, 48),
            at(3, -9.22, -14.46, .44, -115, 4.64, -7, 58),
            at(4, -3.357, -13.31, .35, -68, 3.753, -11.5, 60),
            at(5, -8.48, 11.22, .624, 79, 5.4, -6, 59),
            at(6, 9.54, -7.061, .54, -118, 4.21, -15, 60),
            at(6, 14.82, 9.854, .899, -46, 5.26, -15, 69),
        ]
    if name == 'understorydetail':
        return [
            at(0, -11.53, 12.073, .139, 115, .87, -13.5, 61),
            at(0, -14.153, 6.033, .245, 161, 2.651, -9., 64),
            at(1, -6.381, 11.48, .417, 134, 3.84, -17.2, 63),
            at(2, -11.158, 12.473, .315, 47, 1.578, -9, 59),
            at(2, -9.135, 8.785, .645, 16, 4.483, -8.5, 53),
            at(2, -8.461, 12.56, .838, -16, 2.73, -5, 64),
            at(2, -8.19, 10.52, .824, 36, 7.406, -12.7, 64),
            at(2, -11.88, -10.421, .519, -25, 3.933, -13.5, 65),
            at(2, -14.569, 17.695, 1.73, 133, 5.482, -14.7, 75),
            at(3, -5.872, -9.549, .484, -27, 5.376, -13., 65),
            at(5, -5.73, -8.217, .798, 15, 6.417, -11.6, 57),
            at(5, -10.318, 12.367, 1.43, 119, 6.12, -12, 68),
            at(6, 8.292, -6.189, .228, -127, 1.549, -16, 65),
            at(6, 9.382, -6.322, .462, -73, 3.964, -8.4, 61),
        ]
    if name == 'understorygrove':
        return [
            at(0, -9.958, 12.712, .39, 103, 2.214, -9.67, 59),
            at(0, -9.818, 12.7, .417, 37, 2.194, -13, 60),
            at(0, -9.129, 12.914, .481, 150, 1.814, -9.6, 61),
            at(0, -10.269, 11.969, .339, 79, 2.831, -11.8, 63),
            at(0, -10.783, 11.802, .189, 84, 1.736, -11.1, 58),
            at(0, -10.41, 12.828, .322, 76, 3.624, -13.2, 56),
            at(1, -7.457, 13.693, .302, -47, 3.528, -12.22, 59),
            at(1, -7.423, 13.71, .321, -122, 2.814, -11., 64),
            at(1, -5.622, 10.434, .216, 52, 1.83, -7.8, 54),
            at(2, -11.102, 12.67, .357, 110, 2.517, -13.9, 61),
            at(6, 11.323, 9.921, .381, -56, 3.928, -20, 60),
            at(6, 11.427, 9.924, .402, 80, 3.013, -9.5, 65),
            at(6, 8.336, -5.814, .22, -82, 2.183, -9.32, 54),
        ]
    raise ValueError("No understory study " + name)
