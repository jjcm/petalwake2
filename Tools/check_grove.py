"""Compare the orchard's calm air with wind on five rendered flybys.

The frustum test counts particle positions in a narrow 16:9 viewing cone.
It does not infer texture visibility. Review the matching PNGs as well.
"""

import csv
import sys
from pathlib import Path


def read(path):
    with path.open() as file:
        return list(csv.DictReader(file))


def check(folder):
    rows = read(folder / "flight.csv")
    takes = read(folder / "takes.csv")
    if len(takes) != 8:
        raise SystemExit("Expected seven grovewind takes and one quiet flyby")
    cursor = flight = quiet = lit = 0
    for i, t in enumerate(takes):
        cursor += int(t["warmup"])
        cut = rows[cursor : cursor + int(t["frames"])]
        cursor += len(cut)
        # Builds through the first grove test advanced the shot counter
        # immediately after requesting the last screenshot.
        if (
            len(cut) != int(t["frames"])
            or any(int(row["take"]) != i for row in cut[:-1])
            or int(cut[-1]["take"]) not in (i, i + 1)
        ):
            raise SystemExit(f"Missing samples on take {i}")
        for r in cut:
            if not (
                0
                <= int(r["rising"])
                <= int(r["in_view"])
                <= int(r["swept"])
                <= int(r["petals"]) - int(r["loose"])
            ):
                raise SystemExit(f"Inconsistent foliage counts on frame {r['frame']}")

        def peak(name, rows=cut):
            return max(float(row[name]) for row in rows)

        through = sum(int(r["rising"]) >= 2 for r in cut)
        if float(t["velocity"]) == 0:
            if (
                peak("swept")
                or peak("branches")
                or peak("speed") > 0.05
                or peak("loose") < 3
            ):
                raise SystemExit(
                    f"Expected light, undisturbed leaf fall at rest on take {i}"
                )
            quiet += 1
        elif i == 7:
            if peak("speed") * 3.6 >= 100 or peak("branches") or peak("swept"):
                raise SystemExit("A slow flyby stripped the orchard")
            if peak("loose") < 1:
                raise SystemExit("Missed the flowering grove on the slow pass")
        elif peak("branches") > 0.23 and peak("swept") >= 12:
            flight += 1
            if through >= 3:
                lit += 1
        print(
            f"Grove {i + 1} peak wake {peak('branches'):.2f}, drifting {peak('loose'):.0f}, "
            f"swept {peak('swept'):.0f}, in frame {peak('in_view'):.0f}, at broom height {peak('rising'):.0f}, "
            f"{through} frames with a shower"
        )
    if quiet != 2 or flight < 3 or lit < 2:
        raise SystemExit("Check that foliage enters the camera view in the fast passes")
    print(
        f"Checked {quiet} quiet crowns, {flight} active passes, {lit} with leaves over the broom and a gentle flyby"
    )


if __name__ == "__main__":
    check(Path(sys.argv[1]))
