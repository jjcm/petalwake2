"""Bake the distant, unflyable ranges as an outer mesh with metre-aligned inner edges.
Reuses the © swisstopo height and colour mosaic at a different geographic extent.
The channels between the headlands are open sea in the fictional Petalwake setting.
"""

from Geology.weathering import weather
import numpy as np
from scipy import ndimage as nd
from PIL import Image
from watershed import mosaic, reproject, mix, sm, sat, OUT, MAPS

limit, step = 8192, 16
r = np.arange(-limit, limit + 1, step, dtype="f")
n = len(r)
x, y = r[None, :], r[:, None]
extent = np.maximum(abs(x), abs(y))
edge = extent - 2560


def rand(scale, seed):
    size = round((n - 1) * step / scale) + 4
    a = np.random.default_rng(seed).normal(0, 0.46, (size, size)).astype("f")
    return nd.zoom(a, n / size, order=3, mode="mirror")


height = mosaic("dem")
ortho = mosaic("ortho")
ridge = rand(379, 21)
fault = rand(137, 12)
fold = rand(66, 91)
e = 2646910.0 - 1.47 * y + 0.185 * x
north = 1162050.0 + 1.46 * x + 0.36 * y
western = reproject(height, e, north)


# Across the water are two complete drainage basins of a submerged
# range. Intersect the sea with the surveyed slopes so headlands have
# natural bays between them and the receding shores leave gaps of sky.
def cape(e0, n0, xx, xy, yx, yy, submersion):
    east = e0 + xx * (x - 2460.0) + xy * y
    north = n0 + yx * (x - 2460.0) + yy * y
    return east, north, reproject(height, east, north) - submersion


e1, n1, r1 = cape(2641070.0, 1164570.0, 1.59, -0.37, -0.341, -0.966, 1590.0)
e2, n2, r2 = cape(2645880.0, 1163530.0, 0.165, 1.563, -1.377, -0.019, 2340.0)
grain = rand(37, 2352)
crease = rand(211, 751)
shore = sm(-520.0, 730.0, y + 0.056 * x)
east = mix(e1, e2, shore)
ne = mix(n1, n2, shore)
bank = mix(r1, r2, shore)
sky = sm(2890.0, 6920.0, x) + 0.347 * sm(3260.0, 6120.0, abs(y))
coast = sm(1160.0, 2980.0, x - 173.0 * ridge - 39.0 * fault)
flood = sm(1950.0, 361.0, abs(y - 0.015 * x)) * (87.0 + 229.0 * sm(4270.0, 6780.0, x))
# Give the strait a width and a fall line. The upper flanks keep their
# elevation, while the two leading spurs project deeper into the water.
terrain = (bank + 79.0 * ridge + 19.0 * fault) * (0.359 + 0.123 * sky) + 18.0 * sky - flood
# The shallow basin continues round the two corners of the survey.
# Keep a flooded trench behind the nearer capes. Past the sea cliffs
# finger ridges carry on inland towards the higher second range.
trough = sm(3520.0, 2510.0, x + 194.0 * ridge + 84.0 * crease) * sm(4200.0, 1370.0, abs(y))
terrain -= trough * (461.0 + 104.0 * ridge)
terrain -= sm(6450.0, 7899.0, x) * sm(3010.0, 631.0, abs(y - 0.091 * x)) * 577.0
terrain += sm(2230.0, 3410.0, x) * sm(3060.0, 4370.0, abs(y)) * (137.0 + 38.0 * ridge)
# Below the smoother hanging valleys, let the sea undercut one terrace,
# then return to the measured gradient on the rise towards the ridge.
ledge = sm(-68.0, 44.0, terrain)
terrain += (-0.5 + ledge) * 41.0 * sm(213.0, 32.0, abs(terrain))
terrain = np.maximum(-202.0, terrain)

background = (western - 1160.0) * 0.363 + 162.0 + ridge * 39 + fault * 13 + fold * 6
background += 104 * sm(-3080, -5530, x)
embayment = sm(371.0, 2870.0, x) * sm(7020.0, 2120.0, abs(y))
background -= embayment * 687
strait = sm(1030.0, 1964.0, x + 106.0 * fault + 132.0 * ridge) * sm(6120.0, 2781.0, abs(y))
background = mix(background, np.minimum(background, -148.0 + 61.0 * ridge + 39.0 * fault), strait)
z = mix(background, terrain, coast)


# Cut the tips of three minor ridges at a third water level. They are
# the low stepping stones at the end of each line of sea stacks.
def skerry(cx, cy, a, b, rise, theta, e, n):
    along = (x - cx) * np.cos(theta) + (y - cy) * np.sin(theta)
    across = (y - cy) * np.cos(theta) - (x - cx) * np.sin(theta)
    rx = e + 1.26 * along - 0.37 * across
    ry = n + 0.34 * along + 1.73 * across
    bed = reproject(height, rx, ry)
    crest = float(reproject(height, np.array([e]), np.array([n]))[0])
    shoulder = np.hypot(along / a + 0.112 * ridge, across / b + 0.139 * crease + 0.091 * fault)
    rim = (1.0 - shoulder) * rise
    relief = (bed - crest) * 0.152 + 21.0 * crease + 18.0 * fault + 11.0 * fold + 3.0 * grain
    surface = rim + np.clip(relief, -58.0, 63.0)
    return np.where(shoulder < 3.0, surface, -165.0)


z = np.maximum(z, skerry(3230.0, -1531.0, 408.0, 187.0, 97.0, -0.57, 2644240.0, 1158590.0))
z = np.maximum(z, skerry(3781.0, -1809.0, 310.0, 103.0, 51.0, -0.36, 2646842.0, 1162510.0))
z = np.maximum(z, skerry(3581.0, 940.0, 601.0, 156.0, 74.0, -0.33, 2647932.0, 1165230.0))
source = mix(western, bank + mix(1590.0, 2340.0, shore), coast)
# Match the drainage at the same geographic position. Keep a fine
# residual only on a gradient and make narrow joints a fraction of
# a height sample. Large-scale relief comes from the survey itself.
incisions = nd.gaussian_filter(source, 0.625) - nd.gaussian_filter(source, 5.14)
rills = nd.gaussian_filter(source, 0.54) - nd.gaussian_filter(source, 1.73)
slope = np.hypot(*np.gradient(nd.gaussian_filter(z, 1.12), step))
cut = sm(0.121, 0.697, slope)
fine = np.clip(0.181 * incisions + 0.217 * rills, -26.0, 31.0) + grain * 3.1 + fold * 3.67
z += sm(-20.0, 79.0, z) * fine * (0.31 + cut * 0.782)
# Mass movement on unsupported slopes. Talus spreads across the flat
# toe while resistant faces retain some of the original steepness.
hard = sm(-0.44, 0.68, 0.62 * ridge + 0.31 * fault + 0.36 * crease + 0.17 * fold)
threshold = 1.01 + hard * 0.883
for _ in range(17):
    deposit = np.zeros_like(z)
    for axis in (0, 1):
        slope = z - np.roll(z, 1, axis)
        loose = np.sign(slope) * np.maximum(abs(slope) - step * threshold, 0.0) * 0.204
        deposit += np.roll(loose, -1, axis) - loose
    z += deposit
z = mix(nd.gaussian_filter(z, 0.73), z, 0.612)

# At the survey boundary impose the recorded height and the last
# 48 metres of fall, then taper their influence with distance. Continue
# short tributaries further than a single isolated point in the skyline.
local = np.memmap(OUT / "Spring.pwv", "<u2", "r", shape=(2561, 2561, 4))[:, :, 0].astype("f") * 0.025 - 96
ix = np.clip(np.round(1280 + x / 2), 0, 2560).astype(int)
iy = np.clip(np.round(1280 + y / 2), 0, 2560).astype(int)
base = local[iy, ix]
bx = np.clip(ix, 24, 2536)
by = np.clip(iy, 24, 2536)
grade = (base - local[by, bx]) / 48.0
apron = nd.gaussian_filter(base, 2.83)
lowpass = nd.gaussian_filter(apron, 7.43)
direction = nd.gaussian_filter(grade, 1.18)
out = sm(0.0, 116.0, edge) * sm(379.0, 216.0, edge)
dip = np.clip(0.82 * direction + 0.18 * grade, -0.77, 0.53)
terrace = mix(base, apron, sm(0, 107, edge))
terrace = mix(terrace, lowpass, sm(90, 364, edge))
terrace += np.maximum(0, edge) * np.exp(-np.maximum(0, edge) * 0.0067) * dip
terrace += out * (15.0 * fault + 21.0 * ridge + 8.0 * fold + 4.87 * grain)
# Draw through smaller features before the silhouette dissolves into
# the next range. This keeps a scree slope from looking like a shelf.
width = np.maximum(518.0, 1071.0 + 283.0 * ridge + 156.0 * crease)
width *= mix(1.0, 0.628, sm(1540.0, 2560.0, x))
dissolve = sm(0.0, width, edge)
slope = mix(terrace, z, dissolve)
slope += sm(0.0, 163.0, edge) * (1.0 - dissolve) * np.clip(0.34 * incisions, -39.0, 35.0)
z = mix(slope, z, sm(0.0, 1.0, dissolve) * 0.33)
z = mix(z, -150.0, sm(7240, 8176, extent))
z = np.maximum(z, -150)
# At low elevations the channel-cut spurs retain their exposed planes.
# Restrict the extra uplift there so a foothill cannot become a summit.
relief = nd.gaussian_filter(z, 3.8)
z = mix(z, z * 0.967 + 0.078 * (z - relief), sm(2636.0, 3271.0, x) * sm(0.0, 164.0, z))
z, occlusion, shelter, alluvium = weather(z, step)
dy, dx = np.gradient(z, step)
slope = 1 / np.sqrt(1 + dx * dx + dy * dy)
snow = sm(713, 969, z + ridge * 92 + fault * 85 + slope * 255 - 78) * sm(0.24, 0.79, slope + 0.22 * fold)
forest = sm(30, 123, z) * sm(583, 323, z) * sm(0.48, 0.86, slope)
ice = sm(903, 1350, z) * sm(0.14, 0.89, slope)
debris = sm(0.16, 0.89, np.hypot(dx, dy))
lee = sat((nd.gaussian_filter(z, 3.4) - z) * 0.016)
darkness = nd.gaussian_filter(occlusion, 0.64)
lee = 0.28 * lee + 0.82 * shelter
# Keep some dark, bare ribs through the highest parts of the ice fields.
ribs = sm(1.92, 0.51, np.hypot(dx, dy)) * sm(
    0.171, 0.782, 0.38 + 0.51 * slope + 0.21 * alluvium + 0.17 * fold
)
snow = np.maximum(ice, snow) * (0.26 + 0.74 * ribs)
atlas = np.asarray(Image.open(MAPS / "Relief.png"))
cube = np.empty((n, n, 6), dtype="uint8")
cube[:, :, :2] = np.rint((z + 160) * 16).astype("<u2").view("u1").reshape(n, n, 2)
for i in range(3):
    plate = reproject(ortho[:, :, i], mix(e, east, coast), mix(north, ne, coast))
    granite = (92, 96, 104)[i] + ridge * 13 + fault * 9 + fold * 19
    granite = mix(granite, plate * 0.77 + granite * 0.23, sm(260, 825, z))
    green = mix((77, 99, 59)[i] + 33 * ridge, (46, 72, 54)[i] + 17 * fold, forest)
    color = mix(green, granite, np.maximum(debris, sm(309, 691, z)))
    color *= (0.983 + 0.094 * fold + 0.064 * fault + 0.082 * grain) * (
        0.994 - 0.432 * lee - 0.261 * darkness
    )
    frost = ((201, 212, 226)[i] + fold * 14 + grain * 11) * (1.0 - 0.291 * darkness - 0.279 * lee)
    color = mix(color, frost, snow)
    color = mix(color, (60, 67, 74)[i] + 23 * fold, sm(74, 6, z))
    boundary = atlas[
        np.rint((iy + 0.5) * 4096 / 2561 - 0.5).astype(int),
        np.rint((ix + 0.5) * 4096 / 2561 - 0.5).astype(int),
        i,
    ]
    color = mix(boundary, color, sm(4, 431, edge))
    cube[:, :, i + 2] = np.clip(color, 0, 255)
# Direct-sun visibility is independent of the photos and needs to remain
# available when the coast is well outside the dynamic shadow cascades.
cube[:, :, 5] = np.rint(255 * sat(1.0 - darkness))
cube.tofile(OUT / "Skyline.pwv")
print("Range height", z.max(), "max. seam delta", np.max(abs(z[edge == 0] - base[edge == 0])))

# Reserve the full extent outside the survey for sea reflections. Evaluate
# the heights between samples before finding the shoreline. The bands encode
# relief, distance to dry land, occlusion by mountains and local rock colour.
uv = (np.arange(2048, dtype="f") + 0.5) * 0.5
coords = np.broadcast_arrays(uv[:, None], uv[None, :])


def resample(a):
    return nd.map_coordinates(a, coords, order=1)


high = resample(z)
distance = nd.distance_transform_edt(high < 0).astype("f") * 8.0
islands = np.empty((2048, 2048, 4), "uint8")
islands[:, :, 0] = np.clip(np.rint((high + 64.0) / 6.4), 0, 255)
islands[:, :, 1] = np.clip(distance, 0, 255)
islands[:, :, 2] = np.clip(resample(darkness) * 255, 0, 255)
islands[:, :, 3] = resample(cube[:, :, 3])
Image.fromarray(islands).save(MAPS / "Shoals.png", compress_level=2)
