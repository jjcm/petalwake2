"""Measure wall time between ticks in a rendered offscreen route.

Use with -RouteFlight -UseFixedTimeStep -FPS=30. Simulation time is fixed.
The wall interval includes engine and GPU scheduling on this Mac. It isn't a
display FPS measurement. Exclude load and screenshot readbacks in the report.
"""

import csv
from pathlib import Path
import re
import statistics
import sys


def detail(cuts):
    # Component timers measure the CPU portion of the game-mode tick.
    # Draw counts include shadow passes. Metal may not expose GPU timing.
    groups = ["pilot", "animation", "village", "weather", "meadow", "wake", "audio"]

    def quant(series, pct):
        return statistics.quantiles(series, n=100, method="inclusive")[pct - 1]

    print("Wall p50/p95 and asynchronous GPU p50 in ms. Draws and millions of primitives are medians.")
    print("Tick cost p95 in ms, followed by individual p95s. Component percentiles do not add.")
    print(
        f"{'Location':<15}{'Wall':>8}{'p95':>8}{'GPU':>8}{'Draws':>8}{'M prim':>8}{'Tick':>8}"
        + "".join(f"{key[:6]:>8}" for key in groups)
    )
    for label, rows in cuts:
        if len(rows) < 3:
            continue

        def q(key, pct=50):
            return quant([float(r[key]) for r in rows], pct)

        total = [sum(float(r[k + "_ms"]) for k in groups) for r in rows]
        gpu = f"{q('gpu_ms'):.2f}" if q("gpu_ms") > 0 else "n/a"
        draws = f"{q('draws'):.0f}" if q("draws") > 0 else "n/a"
        prims = f"{q('primitives') / 1e6:.2f}" if q("primitives") > 0 else "n/a"
        print(
            f"{label:<15}{q('wall_ms'):>8.2f}{q('wall_ms', 95):>8.2f}{gpu:>8}"
            + f"{draws:>8}{prims:>8}{quant(total, 95):>8.2f}"
            + "".join(f"{q(key + '_ms', 95):>8.2f}" for key in groups)
        )


def report(folder):
    with (folder / "flight.csv").open() as data:
        rows = list(csv.DictReader(data))
    if (folder / "takes.csv").exists():
        with (folder / "takes.csv").open() as data:
            takes = list(csv.DictReader(data))
        if "omit" in takes[0]:
            draw_cost(rows, takes)
            return
        if "layers" in takes[0] and any(int(t["layers"]) != 7 for t in takes):
            meadow_cost(rows, takes)
            return
        labels = [
            "Hover",
            "Wildflowers",
            "Orchard",
            "Tributary",
            "Headland",
            "Cliff dive",
            "Sea skim",
            "High air",
            "Saddle",
            "Waterfall",
        ]
        if len(takes) == 6 and takes[0]["x"] == "-186":
            labels = ["Snowmelt", "Crocuses", "Traverse", "High glade", "Timberline", "Ridge dive"]
        if len(takes) == 8 and int(float(takes[0]["x"])) == -71:
            labels = [
                "Tarn hover",
                "Rush",
                "Skim",
                "Pine bank",
                "Sun glint",
                "Side view",
                "High ridge",
                "Above lake",
            ]
        if len(takes) == 9 and int(float(takes[0]["x"])) == 310:
            labels = [
                "Kingfisher",
                "Rush lake",
                "Lake pan",
                "Bank",
                "Arch hover",
                "Inside arch",
                "Reefs",
                "Sea skim",
                "Cliff dive",
            ]
        if len(takes) != len(labels) or "gpu_ms" not in rows[0]:
            raise ValueError("Expected a timing study from Tools/verify.sh pacing")
        first = 0
        cuts = []
        for label, take in zip(labels, takes):
            end = first + int(take["warmup"])
            cuts.append((label, rows[first + 24 : end - 1]))
            first = end + int(take["frames"])
        detail(cuts)
        return
    photos = sorted(int(re.search("route-(.*?)-", file.name)[1]) for file in folder.glob("route-*.png"))
    if not photos:
        raise ValueError("Expected a rendered route and its screenshots")
    skip = {j for frame in photos for j in range(frame, frame + 4)}
    active = [r for r in rows[90:] if int(r["frame"]) not in skip]

    def summary(label, selection):
        ms = [float(r["wall_ms"]) for r in selection]
        if len(ms) < 4:
            return
        p = statistics.quantiles(ms, n=100, method="inclusive")
        print(f"{label:<11} {len(ms):>5} {p[49]:>7.2f} {p[94]:>7.2f} {p[98]:>7.2f} {max(ms):>8.2f}")

    print("Tick intervals in ms, excluding the first 90 frames and four per snapshot")
    print("Segment       Count     p50     p95     p99      max")
    summary("All", active)
    for leg in range(6):
        summary("Leg " + str(leg + 1), [r for r in active if int(r["target"]) == leg])
    summary("Sea skim", [r for r in active if int(r["wet"]) and float(r["agl"]) < 6])
    summary("Low land", [r for r in active if not int(r["wet"]) and float(r["agl"]) < 6])
    summary("High air", [r for r in active if float(r["agl"]) > 110])
    if "gpu_ms" in rows[0]:
        detail(
            [
                ("All", active),
                ("Low land", [r for r in active if float(r["agl"]) < 6]),
                ("High air", [r for r in active if float(r["agl"]) > 110]),
            ]
        )


def draw_cost(rows, takes):
    names = {-686: "Hover", 611: "Headland", 1521: "Sea"}
    labels = ["GPU", "Canopy", "Ground", "Tide", "Cloud", "Range", "Shadows", "SSR", "AO", "Bloom"]
    groups = {}
    start = 0
    for take in takes:
        end = start + int(take["warmup"])
        name = names[int(take["x"])]
        times = groups.setdefault(name, {}).setdefault(int(take["omit"]), [])
        times.extend(float(s["gpu_ms"]) for s in rows[start + 24 : end - 1] if float(s["gpu_ms"]) > 0)
        start = end + int(take["frames"])
    print("GPU ms with all layers, then the difference when each layer is omitted.")
    print("Removing a surface changes occlusion. These times do not add.")
    print("Site".ljust(12) + "".join(k.rjust(8) for k in labels))
    for label, results in groups.items():
        if len(results) != len(labels) or min(map(len, results.values())) < 40:
            raise ValueError("Incomplete timings for " + label)
        cost = [statistics.median(results[i]) for i in range(len(labels))]
        print(f"{label:<12}{cost[0]:8.2f}" + "".join(f"{cost[0] - c:8.2f}" for c in cost[1:]))


def meadow_cost(rows, takes):
    """Paired measurements with the same camera paths in opposite order."""
    names = {-686: "Hover", -699: "Wildflowers", 611: "Headland"}
    groups = {}
    first = 0
    for take in takes:
        start = first + 32
        end = first + int(take["warmup"])
        label = names[int(take["x"])]
        packet = groups.setdefault(label, {}).setdefault(int(take["layers"]), [])
        packet.extend(float(s["gpu_ms"]) for s in rows[start : end - 1] if float(s["gpu_ms"]) > 0)
        first = end + int(take["frames"])
    print("GPU ms. Times for individual passes are differences of medians, including changes in occlusion.")
    print(f"{'Site':<15}{'Bare':>8}{'Grass':>8}{'Flowers':>9}{'Shadows':>9}{'Total':>8}{'p95':>8}")
    for name, s in groups.items():
        p = {k: statistics.median(v) for k, v in s.items()}
        grass = (p[1] - p[0] + p[3] - p[2] + p[7] - p[6]) / 3.0
        flowers = (p[2] - p[0] + p[3] - p[1]) * 0.5
        shadow = (p[6] - p[2] + p[7] - p[3]) * 0.5
        slow = statistics.quantiles(s[7], n=100, method="inclusive")[94]
        print(f"{name:<15}{p[0]:>8.2f}{grass:>8.2f}{flowers:>9.2f}{shadow:>9.2f}{p[7]:>8.2f}{slow:>8.2f}")
        print("    " + ", ".join(f"{key} = {p[key]:.2f}" for key in sorted(p)))


if __name__ == "__main__":
    report(Path(sys.argv[1]))
