"""A morning with Lark and Pip. These are normal inputs and camera cuts at 60 Hz.

First Post is in two-second bars. Leave the game playing across cuts so
the original arrangement continues under the changing local sounds.
"""

from dataclasses import replace


def tour(studies, retime):
    timeline = []
    total = 0

    def shot(until, name, index=0, *, hz=30, **options):
        nonlocal total
        take = studies(name)[index]
        if hz == 30:
            take = retime(take, 60)
        frames = round(60 * until)
        if frames <= total:
            raise ValueError("Non-increasing cut time")
        timeline.append(replace(take, frames=frames - total, **options))
        total = frames

    def still(end, scene, index, arc, **options):
        shot(end, scene, index, bearing=-arc / 2, swing=arc, **options)

    def post(end, recipient, arc):
        # The receipt camera cues the parcel once on frame 21. Give
        # the gesture time to land before cutting to the next address.
        # Snowcap has a longer five-clap response. Cut in as the
        # letter reaches Kit and stay through the final release.
        shot(end, "receipts", recipient, warmup=80 if recipient == 5 else 31, swing=arc)

    # The post house, first packet and takeoff.
    still(2, "understorytea", 0, -15, distance=1.143)
    shot(
        4.5,
        "friendship",
        hz=60,
        warmup=38,
        swing=8,
        bearing=-181,
        height=-0.116,
        distance=2.954,
        tilt=-14,
    )
    shot(6.5, "padclose", hz=60, warmup=228, swing=8)
    shot(9, "ensemble", 1, warmup=264)
    shot(12, "ensemble", 3, warmup=482)
    shot(
        14,
        "underhand",
        warmup=62,
        bearing=136,
        swing=-17,
        distance=2.54,
        height=0.27,
        tilt=-4,
        lens=53,
    )
    shot(16, "reel", 1)
    shot(18.5, "rudder60", 1, hz=60, warmup=93, swing=-16)

    # Bellflower, the watercourse and the skiff.
    still(20.5, "understorygrove", 0, 23, distance=2.65)
    post(23.5, 0, -9.0)
    still(26, "understorywater", 0, -26, distance=2.78)
    still(28, "understoryharbor", 4, 21, distance=6.14)
    shot(31, "understoryglide", 0)
    post(34, 1, 9.0)

    # Upper valley, the sea and Saltwind.
    still(36, "understory", 6, -23, distance=3.58)
    post(38, 2, -14.0)
    still(40, "understorywalls", 1, 22, distance=3.22)
    post(42.5, 3, 8.0)
    still(44.5, "saltwind", 2, -22, distance=5.26)
    shot(47.5, "saltwind", 1, warmup=47)

    # Last letter, snowy footprints and flight home.
    shot(51, "reel", 14)
    snow = studies("understoryboots")[1]
    shot(
        53.5,
        "arriving",
        1,
        x=snow.x,
        y=snow.y,
        direction=snow.direction,
        bearing=-73,
        swing=7,
    )
    shot(
        56.5,
        "understoryboots",
        1,
        hz=60,
        warmup=76,
        bearing=-61,
        swing=-10,
        height=-0.636,
        distance=2.54,
        tilt=-37,
        lens=55,
    )
    still(58.5, "understorychalet", 0, -22, distance=3.15)
    post(61.5, 5, 11.0)
    shot(64, "riding", 3)
    return timeline
