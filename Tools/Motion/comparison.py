"""Encode a short silent comparison for sharing with the game team."""

import subprocess
from pathlib import Path
from tempfile import TemporaryDirectory


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def film(folder, out, width, height, fps, frames, title):
    out.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=folder) as work:
        raw = Path(work) / "studio.mkv"
        with subprocess.Popen(
            [
                "ffmpeg",
                "-v",
                "error",
                "-f",
                "rawvideo",
                "-s",
                f"{width}x{height}",
                "-pix_fmt",
                "rgb24",
                "-r",
                str(fps),
                "-i",
                "-",
                "-threads",
                "5",
                "-c:v",
                "ffv1",
                str(raw),
            ],
            stdin=subprocess.PIPE,
        ) as proc:
            for image in frames:
                require(image.size == (width, height) and image.mode == "RGB", "Inconsistent frame")
                proc.stdin.write(image.tobytes())
            proc.stdin.close()
            require(proc.wait() == 0, "Comparison assembly failed")
        for stage in (1, 2):
            args = [
                "ffmpeg",
                "-y",
                "-v",
                "error",
                "-i",
                str(raw),
                "-threads",
                "8",
                "-c:v",
                "libx264",
                "-vf",
                "scale=in_range=full:out_range=limited:out_color_matrix=bt709,format=yuv420p",
                "-b:v",
                "14500k",
                "-preset",
                "medium",
                "-color_primaries",
                "bt709",
                "-color_trc",
                "bt709",
                "-colorspace",
                "bt709",
                "-pass",
                str(stage),
                "-passlogfile",
                str(Path(work) / "encode"),
            ]
            args += (
                ["-f", "null", "/dev/null"]
                if stage == 1
                else ["-movflags", "+faststart", "-metadata", "title=" + title, str(out)]
            )
            subprocess.run(args, check=True)
    require(out.stat().st_size < 25_000_000, "Film exceeds share size")
    subprocess.run(["ffmpeg", "-v", "error", "-xerror", "-i", str(out), "-f", "null", "-"], check=True)
