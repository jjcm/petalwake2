"""Cook the Petalwake survey into a playable island valley. Units are metres.
Run fetch_alps.py once for the local source cache. The cliff terraces, sea stacks,
meadow, stream cuts, tracks and geography between ranges are original to the game.
Terrain source for the high ridges and their colour variation © swisstopo.
"""

import time

import numpy as np
from scipy import ndimage as nd
from scipy.interpolate import CubicSpline
import rasterio
from PIL import Image
from fetch_alps import CACHE, ROOT, X0, Y0, X1, Y1
from banks import seal_banks
from Geology.weathering import weather
from Geology.frost import lay
from Geology.coast import benches
from Geology.tarn import tarn, level_tarn

START = time.monotonic()
OUT = ROOT / "Content" / "Valley"
MAPS = ROOT / "Tools" / "Scans"
REVIEW = ROOT / "Saved" / "Review"
for out in (OUT, MAPS, REVIEW):
    out.mkdir(exist_ok=True, parents=True)

HALF, DX = 2560, 2
W = 1 + 2 * HALF // DX
R = np.arange(-HALF, HALF + 1, DX, dtype="f")
x, y = R[None, :], R[:, None]
stops = [(-360, -191), (126, 245), (477, 426), (826, 308), (1226, -213), (-684, -876)]


def report(*what):
    print(f"{time.monotonic() - START:.1f}s", *what, flush=True)


def sat(f):
    return np.clip(f, 0, 1)


def sm(a, b, z):
    f = sat((z - a) / (b - a))
    return f * f * (3 - 2 * f)


def mix(a, b, f):
    return a + (b - a) * f


def noise(span, seed):
    """An independent, non-repeated smooth lattice for each geological scale."""
    rng = np.random.default_rng(seed)
    size = int(np.ceil((W - 1) * DX / span)) + 4
    field = rng.normal(0, 0.472, (size, size)).astype("f")
    # grid_mode false matches the end vertices of the simulation.
    return nd.zoom(field, W / size, order=3, mode="mirror", prefilter=True)


def mosaic(name):
    p = CACHE / (name + ".npy")
    if p.exists():
        return np.load(p, mmap_mode="r")
    dim = (500 * (Y1 - Y0), 500 * (X1 - X0))
    arr = np.empty(dim if name == "dem" else dim + (3,), "f" if name == "dem" else "uint8")
    for e in range(X0, X1):
        for n in range(Y0, Y1):
            file = CACHE / f"{name}-{e}-{n}.tif"
            i, j = (Y1 - 1 - n) * 500, (e - X0) * 500
            with rasterio.open(file) as src:
                assert src.width == 500 and src.height == 500
                arr[i : i + 500, j : j + 500] = (
                    src.read(1) if name == "dem" else src.read().transpose(1, 2, 0)
                )
    np.save(p, arr)
    return arr


def reproject(table, east, north):
    # East and north in metres, LV95. The 2 m survey samples refer to pixel centres.
    coords = np.broadcast_arrays((Y1 * 1000 - north - 1) * 0.5, (east - X0 * 1000 - 1) * 0.5)
    return nd.map_coordinates(table, coords, order=1, mode="reflect")


def alps():
    dem, image = mosaic("dem"), mosaic("ortho")
    report("Loaded survey", float(dem.min()), float(dem.max()))
    # Two different pieces of the Bernese Oberland frame the new river.
    # Keep the relief of the rock walls, with a shortened approach across pasture.
    es, ns = 2645280.0 - x * 2.94 + 0.32 * (y - 1200.0), 1163360.0 - 4.06 * y - 0.16 * x
    en, nn = 2647780.0 - 3.61 * y - 0.29 * x, 1162310.0 + x * 2.32 + 0.41 * (y + 950.0)
    orient = sm(-370, 230, y)
    e, n = mix(en, es, orient), mix(nn, ns, orient)
    # Retain registration between the orthoimagery and the terrain grid.
    dem = reproject(dem, e, n)
    col = np.stack([reproject(image[:, :, i], e, n) for i in range(3)], axis=2)
    # Preserve rugged north faces but let outer saddles roll into the distant folds.
    alt = (dem - 982) * mix(0.279, 0.347, orient)
    alt *= 1.0 - sm(2100, 2640, abs(y)) * 0.61
    return alt, col


def river(x):
    return 98 * np.sin(x * 0.006) + 48 * np.sin(x * 0.0123 + 0.8) + 0.08 * x


def water_level(x):
    return (
        0.024 * np.maximum(0, 840 - x)
        + 8 * sm(810, 564, x)
        + 14 * sm(505, 354, x)
        + 30 * sm(-60, -471, x)
        + 41 * sm(-256, -804, x)
        + 160 * sm(-720, -1830, x)
        + 61 * sm(-1112, -1600, x)
    )


def river_radius(x):
    return (
        15
        + 4 * np.sin(x * 0.017)
        + 52 * sm(512, 830, x)
        + 69 * sm(245, 84, abs(x - 164))
        + 10 * sm(260, 88, abs(x + 902))
    )


def tracks(points):
    points = np.asarray(points)
    curve = CubicSpline(np.arange(len(points)), points)
    ij = np.round((curve(np.linspace(0, len(points) - 1, 6000)) + HALF) / DX).astype(int)
    f = np.ones((W, W), bool)
    f[ij[:, 1], ij[:, 0]] = False
    return nd.distance_transform_edt(f).astype("f") * DX


def disk(x0, y0):
    return np.hypot(x - x0, y - y0)


def at(table, a, b):
    return float(table[round((b + HALF) / DX), round((a + HALF) / DX)])


def main():
    massif, ortho = alps()
    rough, ridgelets, crimp, pocks = noise(113, 1), noise(36, 4), noise(11, 5), noise(4, 81)
    mottle, fissure = noise(64, 231), noise(23, 301)
    report("Projected ridges")
    level = water_level(x)
    dy = y - river(x)
    bank = abs(dy) - river_radius(x) + rough * 9 + ridgelets * 6 + crimp * 1.95 + pocks * 0.56
    # Submerged gravel bars and a low two-stage bank instead of a vertical blue edge.
    bench = (
        -5 + sm(-18, 15, bank) * 8 + sm(12, 78, bank) * 6 + crimp * 0.68 + pocks * 0.26 + ridgelets * 1.84
    )
    bench -= 4 * sm(-18, -114, bank)
    reach = np.maximum(0, bank)
    face = sm(323, 895, abs(y) + 93 * rough + 18 * ridgelets)
    face = np.maximum(face, sm(-1260, -2140, x) * sm(0, 472, bank))
    # Warm rolling fields, a long downhill runway and a shelf for the lighthouse.
    pasture = (
        15 + 0.11 * reach + noise(272, 8) * 32 + rough * 25 + ridgelets * 6 + crimp * 1.15 + pocks * 0.42
    )
    pasture += 56 * sm(-380, -770, x) * sm(-62, -300, y) + 60 * sm(343, 882, x) * sm(42, 228, reach)
    pasture += 28 * sm(270, 52, disk(455, 352)) + 32 * sm(414, 78, disk(-720, 112))
    hills = mix(np.maximum(pasture, 7), np.maximum(massif, 0.42 * pasture + 61 + rough * 74), face)
    # Restore the incisions and joint faces that the long transition from
    # pasture to the survey would otherwise erase. The height residual comes
    # from the measured terrain, independent from the local colour textures.
    ribs = massif - nd.gaussian_filter(massif, 11)
    flutes = massif - nd.gaussian_filter(massif, 2.6)
    ribs += 0.46 * flutes
    face_zone = sm(0.039, 0.51, face) * sm(1.32, 0.69, face) * sm(207, 516, hills)
    hills += face_zone * np.clip(0.86 * ribs + ridgelets * 5.1 + crimp * 2.87, -38.0, 41.0)
    apron = sm(0, 156, reach)
    z = level + bench + apron * (hills - 0.8 * face * level)
    z = np.minimum(z, level - 1.8 + sm(2.8, 16, abs(dy)) * 1180)
    # A glacial tributary cuts across the lower shoulder and steps down through the gorge.
    branch = -91 + 65 * np.sin(y * 0.0072) - 0.185 * y + 19 * np.sin(y * 0.024)
    right = abs(x - branch) - 5.2 - 2.2 * np.sin(y * 0.053) + ridgelets * 1.4 + crimp * 1.7
    down = sm(12, 111, y) * sm(788, 642, y)
    branch_level = (
        water_level(branch)
        + 0.13 * np.maximum(0, y - 21)
        + (5.4 * sm(277, 282, y) + 13.2 * sm(285, 289, y) + 8.4 * sm(295, 301, y))
    )
    branch_level += 67 * sm(450, 460, y) + 64 * sm(540, 640, y)
    incise = down * sm(131, 0, right)
    base = branch_level + sm(-5, 16, right) * 6 - 1.88 + 0.64 * crimp + 0.33 * pocks
    z = mix(z, np.minimum(z, base + reach * 0.11), incise)
    z = mix(z, base, down * sm(45, 8, right))
    stream = sm(32, 13, right) * sm(37, 82, y) * sm(710, 630, y)
    channel = 1 - sm(12, 58, bank)
    water = mix(level * channel, branch_level, stream)
    # The tributary must reach the same elevation as the main river before
    # merging. Cut the last bend across the meadow with no dry stretch.
    lower = sm(-139, -109, y) * sm(142, 99, y)
    target = mix(level, 47.65 + 0.028 * np.maximum(y + 111, 0), sm(-111, -80, y))
    target = mix(target, branch_level, sm(87, 133, y))
    throat = abs(x - branch) - 6.1 + crimp * 0.91 + ridgelets * 0.82
    bed = target - 2.35 + sm(-3, 15, throat) * 7.4 + 0.61 * crimp + 0.27 * pocks
    verge = bed + sm(4, 59, throat) * 33
    z = mix(z, np.minimum(z, verge), lower * sm(65, 9, throat))
    z = mix(z, bed, lower * sm(23, 4, throat) * sm(-107, -68, y))
    water = np.maximum(water, target * sm(-147, -117, y) * sm(144, 127, y) * sm(34, 16, throat))
    # At the confluence the last few metres of the tributary share the
    # receiving river's grade, including over the diagonal between cells.
    water = mix(water, level, sm(19, 4, abs(dy)) * sm(64, 36, abs(x + 124)))
    # Widen and deepen the plunge pool where the two cascades land.
    for cx, cy, rx, ry in [(-73, 272, 13, 10), (-196, 439, 21, 15)]:
        pool = np.hypot((x - cx) / rx, (y - cy) / ry) + 0.21 * crimp + 0.08 * pocks
        z = mix(z, np.minimum(z, branch_level - 4.4 + sm(0.19, 1.24, pool) * 6.6), sm(1.4, 0.54, pool))
    # Rock spurs break the lip into irregular channels. Keep a continuous
    # core through every step of the cascades even on the 2 m collision grid.
    band = sm(9, 38, y) * sm(695, 612, y) * sm(124, 24, right)
    shelf = sm(4, 18, abs(x - branch))
    ledges = sm(75, 5, abs(y - 291)) + 0.89 * sm(94, 9, abs(y - 455)) + 0.54 * sm(115, 13, abs(y - 590))
    fold = 2.2 * crimp + 1.78 * ridgelets + 0.65 * pocks
    z += band * ledges * shelf * (fold + sm(2.0, 8.0, fold) * 4.25)
    low = sm(263, 280, y) * sm(313, 302, y)
    high = sm(433, 450, y) * sm(506, 466, y)
    ridge = abs(x - branch) + 1.1 * crimp + 0.56 * pocks
    wall = sm(3, 9, ridge) * sm(59, 17, ridge)
    z += wall * (low + high) * np.maximum(0.1, 3.597 + 3.8 * crimp + 1.662 * ridgelets + 0.88 * pocks)
    # The glacial run is almost vertical at the lip, then fans out below.
    z += band * shelf * sm(29, 10, abs(y - 457)) * sm(0.0, 39.0, right) * (6 + 3.293 * fold)
    z = np.minimum(
        z,
        branch_level
        - 0.658
        + (sm(2.46, 5.11, abs(x - branch)) + 1.0 - sm(197, 244, y) * sm(644, 615, y)) * 1281,
    )
    # The upper stream issues from a cirque lake backed by a glacial wall.
    lake = np.hypot((x + 327) / 72, (y - 700) / 45) + 0.134 * ridgelets + 0.086 * crimp + 0.029 * pocks
    lake_level = mix(branch_level, 312.5, sm(628, 677, y))
    source = sm(584, 632, y) * sm(725, 689, y) * sm(37, 12, right)
    z = mix(z, lake_level - 2.46 + sm(-4, 16, right) * 8.6 + 0.6 * crimp + 0.33 * pocks, source)
    water = np.maximum(water, lake_level * source)
    bowl = lake_level - 9.8 + sm(0.24, 1.26, lake) * 14.5 + 1.4 * crimp + 2.2 * ridgelets
    z = mix(z, np.minimum(z, bowl), sm(1.86, 0.73, lake))
    ingress = sm(651, 679, y)
    z = mix(z, bowl, sm(1.49, 1.08, lake) * ingress)
    water = np.maximum(water, lake_level * sm(1.42, 1.16, lake) * sm(644, 666, y))
    z = np.minimum(z, level - 1.8 + sm(2.8, 16, abs(dy)) * 1180)
    # Break a headland into wave-cut platforms. Gull Point stands on the lip.
    shore = (
        927
        - x
        + np.sin(y * 0.013 + 2.2) * 49
        + np.sin(y * 0.035) * 18
        + rough * 83
        + ridgelets * 33
        + crimp * 9
        + pocks * 2.4
        + 119 * sm(195, 24, disk(889, 319))
        - 124 * sm(353, 40, disk(940, -674))
    )
    shore += 94 * sm(148, 12, abs(dy)) * sm(967, 858, x)
    crest = sm(22, 176, bank)
    # The sea cuts across the mountain toes. Limit the height of the final escarpment.
    z = mix(z, np.minimum(z, 116 + (0.072 * abs(y)) + rough * 36 + ridgelets * 10), sm(490, 909, x))
    z += sm(560, 902, x) * crest * (12 + mottle * 9 + crimp * 3)
    wash = -35 + 8 * rough + ridgelets * 4 + crimp * 1.3 + 16 * sm(-146, -19, shore)
    shelf = (
        -5.1
        + 1.36 * crimp
        + 2 * ridgelets
        + 0.64 * pocks
        + 5.3 * sm(-32, -15, shore)
        + 3.1 * sm(-14, -7, shore)
        + 6 * sm(-5, 3, shore)
    )
    toe = mix(wash, shelf, sm(-96, -42, shore))
    outcrop = (
        0.175 * sm(-3, 3, shore)
        + 0.18 * sm(3, 6, shore)
        + 0.36 * sm(6, 12, shore)
        + 0.18 * sm(16, 19, shore)
        + 0.11 * sm(18, 38, shore)
    )
    beach = sm(-15, 14, shore)
    mainland = mix(toe, np.maximum(z, 12), outcrop)
    mainland = mix(mix(wash, z, beach), mainland, sm(4, 95, bank))
    z = mix(z, mainland, sm(430, 722, x))
    benches(z, shore, bank, x, y, rough, mottle, fissure, ridgelets, crimp, pocks)
    z = z - np.maximum(0, z - 934) * 0.49
    report("Cut coast and waterways")
    # Chains of sea stacks share a bedding direction. Unequal scarp and dip slopes
    # give a broken profile from shore as well as at the water line.
    blocks = [
        (1226, -213, 113, 75, 67, -0.76),
        (1142, -150, 55, 32, 31, -0.69),
        (1320, -286, 54, 31, 36, -0.85),
        (1355, -330, 31, 17, 18, -0.56),
        (1232, -311, 27, 12, 19, -0.74),
        (1306, -219, 19, 13, 26, -0.5),
        (1148, 94, 41, 22, 58, -0.63),
        (1161, 70, 28, 15, 22, -0.61),
        (1133, 141, 25, 13, 16, -0.4),
        (1263, 310, 94, 32, 49, -0.34),
        (1342, 282, 60, 21, 19, -0.42),
        (1206, 354, 45, 25, 25, -0.39),
        (1257, 238, 31, 13, 11, -0.45),
        (1338, 237, 27, 16, 24, -0.7),
        (1110, 288, 19, 12, 23, -0.6),
        (1505, 436, 36, 19, 45, -0.35),
        (1528, 428, 19, 11, 11, -0.4),
        (1102, -563, 66, 21, 32, -0.72),
        (1128, -618, 24, 13, 17, -0.65),
        (1155, -691, 54, 27, 43, -0.47),
        (1397, -846, 196, 97, 96, -0.73),
        (1510, -953, 94, 60, 62, -0.76),
        (1470, -820, 55, 18, 22, -0.8),
        (1135, 917, 88, 64, 42, -0.6),
        (1214, 872, 51, 32, 32, -0.55),
        (1190, 851, 26, 21, 16, -0.84),
        (1360, 1228, 246, 112, 113, -0.42),
        (1527, 1128, 123, 60, 86, -0.31),
        (1482, 1039, 66, 22, 41, -0.4),
        (1747, -1381, 156, 53, 46, -0.47),
        (1770, -1419, 55, 29, 57, -0.43),
    ]
    for cx, cy, a, b, h, t in blocks:
        r = int(a + b + 94)
        s = np.s_[
            max(0, (cy - r + HALF) // DX) : (cy + r + HALF) // DX,
            max(0, (cx - r + HALF) // DX) : (cx + r + HALF) // DX,
        ]
        lx = x[:, s[1]] - cx
        ly = y[s[0], :] - cy
        u = (np.cos(t) * lx + np.sin(t) * ly) / a
        v = (-np.sin(t) * lx + np.cos(t) * ly) / b
        d = (1 - (abs(u + 0.18 * v) ** 4 + abs(v) ** 3) ** 0.28) * b
        d += (10 * ridgelets[s] + 3.84 * crimp[s] + 1.21 * pocks[s]) * min(1, b / 26)
        # Close isolated teeth of only one or two samples on a stack.
        d = mix(d, nd.gaussian_filter(d, 0.87), 0.417)
        rim = (
            0.17 * sm(-13, -3, d)
            + 0.35 * sm(-2, 1, d)
            + 0.16 * sm(1, 4, d)
            + 0.28 * sm(4, 7, d)
            + 0.04 * sm(7, 13, d)
        )
        top = (
            h * (1 - 0.19 * u + 0.09 * v - 0.18 * sm(0.5, 1.1, abs(u)))
            + 2 * crimp[s]
            + 3 * ridgelets[s]
            + 0.7 * pocks[s]
        )
        block = mix(-12 + crimp[s] * 2 + ridgelets[s] * 3 + 4 * sm(-29, -9, d), top, rim)
        block = mix(-52 + rough[s] * 13, block, sm(-89, -20, d))
        z[s] = np.maximum(z[s], block)
    # Normalise each building footprint with a smooth sloping verge.
    for i, (a, b) in enumerate(stops):
        anchor = at(z, a, b)
        print("Stop", i + 1, (a, b), round(anchor, 1), "water", round(at(water, a, b), 1))
        assert anchor > at(water, a, b) + 1
        z = mix(z, anchor, sm(46 if i != 5 else 68, 15 if i != 3 else 20, disk(a, b)))
    # The starter slope follows the line to Bellflower and opens a clear sight line.
    trail = abs(y + 280 - (x + 680) * 0.278)
    slope = sm(-798, -684, x) * sm(-322, -379, x) * sm(78, 0, trail)
    startZ = at(z, -680, -280)
    endZ = at(z, *stops[0])
    z = mix(z, mix(startZ, endZ, sat((x + 680) / 320)) + ridgelets * 4 + crimp * 0.73, slope * 0.73)
    z = mix(z, endZ, sm(26, 12, disk(*stops[0])))
    report("Garden elevation", at(z, -680, -280), "extent", float(z.min()), float(z.max()))
    z = z.astype("f")
    water = water.astype("f")
    seal_banks(water, z)
    tarn(z, water, mottle, ridgelets, crimp, pocks)
    z, occlusion, shelter, alluvium = weather(z, DX)
    level_tarn(z, water)
    lay(z, occlusion, shelter, alluvium, MAPS / "Crust.png")
    depth = water - z
    bank_d = nd.distance_transform_edt(depth < 0).astype("f") * DX
    sea_d = nd.distance_transform_edt(depth >= 0).astype("f") * DX
    # Crop path crossings at water and rock, but leave the routes legible from flight.
    path = tracks(
        [
            (-1350, -388),
            (-864, -428),
            (-586, -362),
            (-487, -273),
            (-453, -222),
            (-370, -199),
            (-338, -182),
            (-297, -124),
            (-198, -162),
            (-85, -77),
            (21, -115),
            (141, -64),
            (394, -192),
            (653, -190),
        ]
    )
    path = np.minimum(
        path,
        tracks(
            [
                (-474, 64),
                (-270, 90),
                (-106, 62),
                (75, 214),
                (125, 249),
                (214, 262),
                (327, 306),
                (364, 392),
                (473, 433),
                (623, 467),
                (748, 413),
                (821, 303),
                (868, 242),
            ]
        ),
    )
    path = np.minimum(
        path,
        tracks(
            [
                (-681, -871),
                (-805, -790),
                (-751, -712),
                (-693, -681),
                (-828, -633),
                (-876, -549),
                (-864, -428),
            ]
        ),
    )
    path = np.minimum(path, tracks([(1167, -170), (1207, -186), (1224, -209), (1269, -249)]))
    sy, sx = np.gradient(z, DX)
    grade = np.hypot(sy, sx)
    np.nan_to_num(grade, copy=False)
    slope_cos = 1 / np.sqrt(1 + grade**2)
    scree = sm(0.56, 1.05, grade + 0.14 * crimp + 0.055 * pocks + 0.10 * rough)
    rock = np.maximum(scree, sm(412, 691, z + 78 * rough + 38 * ridgelets + 20 * crimp))
    # Dark wet basalt band below lighter layered rock and vegetated ledges.
    rock = np.maximum(rock, sm(17, 1, z + 3.8 * crimp) * sm(635, 872, x))
    rock = np.maximum(rock, sm(0, 2, -depth) * sm(26, 1, bank_d) * sm(0.29, 0.86, grade) * 0.9)
    paths = sm(3.4, 1.05, path - 0.56 * pocks) * sm(1, 4, bank_d) * sm(1, 0.38, grade)
    # House aprons connect the paths with the porches, scuffed to gravel by
    # passing feet. A lighter trace of snow remains by the mountain chalet.
    for (a, b), heading, door in zip(
        stops, (15.54, 41.9, 27, -18, -53, -160), (1.21, -2, 1.4, 5.698, -6.878, 0)
    ):
        angle = np.deg2rad(heading)
        forward = (x - a) * np.cos(angle) + (y - b) * np.sin(angle)
        sideways = (y - b) * np.cos(angle) - (x - a) * np.sin(angle)
        foot = abs(sideways - door * sm(-13, -6, forward) - 0.48 * crimp)
        walk = sm(-25, -10, forward) * sm(0.46, -4.5, forward) * sm(2.4, 0.577, foot)
        clearing = sm(15, 10, disk(a, b) + crimp) * sm(0, -4, forward) * 0.39
        paths = np.maximum(paths, np.maximum(walk, clearing) * (0.58 if b < -800 else 1.0))
    field = noise(219, 226) * 0.62 + mottle * 0.7 + ridgelets * 0.33 + pocks * 0.07
    flower = sat(0.51 + 0.71 * field + 0.42 * fissure + 0.23 * crimp + sm(65, 0, trail) * 0.56)
    coverage = (
        sm(-0.04, 0.48, noise(103, 241) + ridgelets * 0.49 + crimp * 0.16 + 0.16 * sm(69, 294, z))
        * sm(5, 26, bank_d)
        * sm(582, 328, z)
        * sm(1, 0.52, grade)
        * sm(2, 9, path)
    )
    coverage *= 1.0 - 0.99 * sm(68, 8, trail) * sm(-825, -691, x) * sm(-221, -348, x)
    for a, b in stops:
        coverage *= sm(22, 45, disk(a, b))
        flower *= sm(8, 18, disk(a, b))
    flower *= (
        sm(2, 8, bank_d) * (1 - sat(rock * 1.25)) * (1 - coverage * 0.94) * (1 - paths) * sm(495, 285, z)
    )
    # Integrate occluded sky with the broader valley floor. Soft shadows
    # remain legible on the distant ridges beyond the dynamic cascades.
    hollow = (
        sat((nd.gaussian_filter(z, 5) - z) * 0.12) * 0.33
        + sat((nd.gaussian_filter(z, 19) - z) * 0.036) * 0.39
    )
    shade = nd.gaussian_filter(occlusion, 0.88)
    shelter = nd.gaussian_filter(shelter, 0.49)
    alpine_slope = sm(182, 423, z) * sm(985, 710, x)
    ravines = sm(0.06, 0.49, shelter) * alpine_slope
    upland = sm(113, 262, z) * sm(912, 706, x) * sm(277, 513, abs(y))
    meadow_light = 1.0 - 0.313 * shade - 0.52 * hollow
    crag_light = (1.0 - 0.25 * shade) * (1.0 - 0.478 * shelter - 0.154 * hollow)
    incident = mix(meadow_light, crag_light, sm(0.26, 0.78, rock) * upland)
    report("Baked relief and light")
    snow = sm(659, 840, z + rough * 91 + crimp * 43 + ridgelets * 46 + slope_cos * 166 - 90) * sm(
        0.29, 0.79, slope_cos + 0.16 * crimp
    )
    snow = np.maximum(
        snow, sm(485, 652, z) * sm(0.36, 0.84, slope_cos) * sm(133, 221, ortho[:, :, 1].astype("f"))
    )
    # Wind scours convex shoulders, leaving snowy fans below couloirs.
    scour = sat((z - nd.gaussian_filter(z, 4)) * 0.159) * sm(0.80, 0.24, slope_cos)
    drift = sm(576, 808, z + rough * 51 + ridgelets * 27 + 76 * ravines) * sm(
        0.361, 0.771, slope_cos + 0.083 * crimp
    )
    snow = mix(
        snow,
        np.maximum(snow * 0.66, drift * sat(0.539 + 0.56 * alluvium + 0.31 * ravines)) * (1 - 0.62 * scour),
        upland,
    )
    landmarks = sm(282, 595, z) * face * sm(725, 530, x)
    stone = sat(rock + 0.67 * snow)
    light = np.clip(incident - 0.34 * coverage + 0.042 * rough + 0.044 * mottle, 0.322, 1.07)
    # Terrain atlas is authored in sRGB. Its alpha stores the material transition.
    green = sat(0.47 + field * 0.54 + 0.25 * rough + 0.16 * fissure + 0.1 * crimp - 0.12 * coverage)
    for i in range(3):
        grass = mix((62, 106, 54)[i], (171, 180, 73)[i], green)
        grass = mix(grass, (204, 178, 96)[i], sm(0.52, 0.85, flower) * 0.10)
        grass = mix(grass, (154, 143, 113)[i], sm(9, 0, bank_d) * sm(1, 0.14, grade) * 0.9)
        stonecolor = (117, 116, 115)[i] + rough * 13 + ridgelets * 11 + mottle * 12 + crimp * 13
        stonecolor = mix(stonecolor, (79, 79, 83)[i] + mottle * 16 + ridgelets * 7, sm(320, 83, z))
        alpine = np.clip(ortho[:, :, i].astype("f"), 24, 240)
        stonecolor = mix(stonecolor, stonecolor * 0.24 + 0.78 * alpine, landmarks * 0.85)
        # Pale limestone chips on the talus, cool dark seams where
        # percolating water has stained the underlying shale.
        fan = sm(0.217, 0.74, alluvium) * sm(2.01, 0.42, grade) * sm(0.106, 0.43, shelter)
        veins = sm(0.296, 0.74, alluvium + 0.238 * crimp + 0.102 * ridgelets) * sm(0.52, 1.29, grade)
        aprons = mix(
            (109, 104, 101)[i],
            (164, 151, 137)[i],
            sat(0.63 + 0.53 * crimp + 0.36 * ridgelets + 0.22 * pocks),
        )
        stonecolor = mix(stonecolor, aprons, fan * upland * 0.612)
        stonecolor *= 1.0 - veins * (0.229, 0.182, 0.133)[i] * upland
        col = mix(grass, stonecolor, stone)
        col = mix(col, (224, 233, 245)[i] + crimp * 10, snow)
        col = col * light * (1 - 0.21 * sm(2, -0.3, -depth))
        if i == 0:
            relief = np.empty((W, W, 4), "uint8")
        relief[:, :, i] = np.clip(col, 0, 255)
    relief[:, :, 3] = stone * 255
    hydro = np.empty_like(relief)
    # G = signed proximity to shoreline, B = gravel, A = trail/rock dust
    hydro[:, :, 0] = 255 * sat(0.5 + depth / 44)
    hydro[:, :, 1] = 255 * sat(0.5 + (sea_d - bank_d) / 72)
    hydro[:, :, 2] = 255 * sm(20, 0, bank_d) * sm(14, 1, sea_d) * sm(1, 0.24, grade)
    hydro[:, :, 3] = 255 * paths

    # Pixel centres match world space UVs on all edges.
    # Resize colour and data planes independently to avoid premultiplied-alpha filtering.
    def atlas(arr, key):
        Image.merge(
            "RGBA",
            [
                Image.fromarray(arr[:, :, k]).resize((4096, 4096), resample=Image.Resampling.BICUBIC)
                for k in range(4)
            ],
        ).save(MAPS / (key + ".png"), compress_level=1)

    atlas(relief, "Relief")
    atlas(hydro, "Hydrology")
    assert z.min() > -96 and z.max() < 1542
    raw = np.empty((W, W, 8), dtype="uint8")
    raw[:, :, :2] = np.rint((z + 96) * 40).astype("<u2").view("u1").reshape(W, W, 2)
    raw[:, :, 2:4] = np.rint(water * 40).astype("<u2").view("u1").reshape(W, W, 2)
    raw[:, :, 4], raw[:, :, 5] = stone * 255, coverage * 255
    raw[:, :, 6], raw[:, :, 7] = flower * 255, 255 * sat(np.maximum(paths, sm(6, 1, path)))
    raw.tofile(OUT / "Spring.pwv")
    # Top-down diagnostic for art direction and test flight planning.
    sun = (0.545 * (-sx) + 0.733 * sy + 0.407) * slope_cos
    lit = np.clip((0.57 + 0.65 * sun)[:, :, None] * relief[:, :, :3].astype("f"), 0, 255)
    for i in range(3):
        lit[:, :, i] = np.where(
            depth > 0, mix((67, 170, 171)[i], (14, 52, 83)[i], sm(0, 24, depth)), lit[:, :, i]
        )
    lit[paths > 0.45] = [183, 149, 105]
    Image.fromarray(lit.astype("uint8")).save(REVIEW / "map.jpg", quality=92)
    print(
        "River centre margin",
        np.percentile(depth[np.round((river(R) + HALF) / DX).astype(int), np.arange(W)], [0, 5, 50, 99]),
    )
    report("Written", raw.nbytes, "bytes")


if __name__ == "__main__":
    main()
