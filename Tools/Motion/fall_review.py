"""Compare in-engine passes with the same release, lens and controls.

Both inputs are native 1440 by 810 frames at 60 Hz. The second view
plays consecutive frames at half speed without synthesising in-betweens.
"""
import argparse
import csv
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess

import numpy as np
from PIL import Image, ImageDraw, ImageFont


def header(path, label, chapter):
    folder = Path("/System/Library/Fonts/Supplemental")
    def typeface(name, px):
        font = folder / (name + ".ttf")
        other = "DejaVuSerif.ttf" if name == "Georgia" else "DejaVuSans-Bold.ttf"
        return ImageFont.truetype(str(font) if font.exists() else other, px)
    im = Image.new("RGB", (1920, 138), "#12272b")
    dr = ImageDraw.Draw(im)
    dr.text((32, 13), "A hillside landing", fill="#fff1ce", font=typeface("Georgia", 49))
    dr.text((1887, 36), "P E T A L W A K E      /      "+chapter, anchor="rm",
            fill="#facb78", font=typeface("Arial Bold", 21))
    dr.line((32, 85, 1887, 85), fill="#355557", width=1)
    for x, s, col in ((32, "Earlier tumble", "#c1d0cd"), (986, "New tumble", "#96e6c9")):
        dr.text((x, 110), s, fill=col, anchor="lm", font=typeface("Arial Bold", 25))
    dr.text((1887, 110), label, anchor="rm", fill="#c1d0cd", font=typeface("Arial Bold", 22))
    im.save(path)


def cut(dirs, name, out, start, last, rate, title):
    a, b = (p / name for p in dirs)
    for root in (a, b):
        assert len(list(root.glob("study-*.png"))) >= last
    def spec(root):
        with (root / "takes.csv").open() as f:
            return list(csv.DictReader(f))
    assert spec(a) == spec(b), "Use the same camera and approach"
    before, after = (np.genfromtxt(root / "flight.csv", names=True, delimiter=",") for root in (a, b))
    for key in ("x", "y", "z", "speed", "cam_yaw", "fov"):
        if not np.allclose(before[key][:140], after[key][:140], atol=.002):
            raise ValueError(f"{key} changed before release")
    seconds = (last-start)/rate
    opts = []
    for root in (a,b):
        opts += ["-threads", "3", "-framerate", str(rate), "-start_number", str(start), "-i",
                 str(root / "study-%05d.png")]
    heading = out.with_suffix(".png")
    header(heading, "Real time" if rate == 60 else "Half speed", title)
    opts += ["-loop","1","-framerate","60","-i",str(heading),"-ss",str(start/60),"-i",str(b/"wind.wav")]
    crop = "crop=956:810:242:0,format=rgb24"
    graph = (f"[0:v]{crop},pad=964:810:0:0:0x12272b[x];"
             f"[1:v]{crop}[y];[x][y]hstack[take];[2:v][take]vstack,fps=60,"
             "scale=out_color_matrix=bt709,format=yuv420p[v];"
             f"[3:a]atempo={rate/60},aresample=48000,afade=t=in:d=0.046,"
             f"afade=t=out:st={seconds-.091}:d=0.09[a]")
    subprocess.run(["ffmpeg","-loglevel","error","-nostdin","-y",*opts,
                    "-filter_complex_threads","4","-filter_complex",graph,"-map","[v]","-map","[a]",
                    "-t",str(seconds),"-colorspace","bt709","-color_primaries","bt709","-color_trc","bt709",
                    "-c:v","libx264","-threads","7","-preset","fast","-crf","15","-pix_fmt","yuv420p",
                    "-c:a","pcm_s16le",str(out)],check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("earlier",type=Path)
    parser.add_argument("updated",type=Path)
    parser.add_argument("output",type=Path)
    args = parser.parse_args()
    pair = [args.earlier,args.updated]
    args.output.parent.mkdir(exist_ok=True, parents=True)
    with TemporaryDirectory() as temp:
        root = Path(temp)
        cut(pair, "turnover", root/"side.mov", 0, 278, 60, "01    FULL APPROACH")
        cut(pair, "bankfront", root/"front.mov", 36, 265, 30, "02    FROM THE BANK")
        inputs = root/"sequence.txt"
        inputs.write_text("file side.mov\nfile front.mov\n")
        subprocess.run(["ffmpeg","-nostdin","-loglevel","error","-y","-f","concat","-i",str(inputs),
                        "-c:v","copy","-c:a","aac","-b:a","224k","-movflags","+faststart",
                        str(args.output)],check=True)


if __name__ == "__main__":
    main()
