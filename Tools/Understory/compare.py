"""Lay out matched-angle Unreal captures. No retouching of the frames."""

import argparse
import csv
from pathlib import Path
import subprocess

fonts = Path("/System/Library/Fonts/Supplemental")
cream, saffron, sea = "#ffefd0", "#fac67b", "#94e6cb"
panels = {
    "tea": ("Morning at the post office", "A pot of tea for Tilda", 0, (2, 3, 5),
            ("Edelweiss and gold leaf", "Pip’s wicker basket", "At the counter")),
    "snow": ("Snowcap Lodge", "A winter garden", 0, (3, 4, 0),
             ("Ash skis and poles", "Rose hips in the drifts", "A storm-felled spruce")),
    "brook": ("The upper river", "New riverbanks", 3, (0, 8, 12),
              ("Reeds and yellow flag irises", "Windthrow at the bend", "A quiet pool")),
    "harbor": ("Kingfisher Lodge", "The new pier", 0, (4, 6, 10),
               ("Painted skiff and oak oars", "Parcel crates and a wicker creel", "The stair cut")),
    "grove": ("Bellflower Farm", "Along the fence", 0, (1, 4, 6),
              ("Bracket fungi at Bellflower", "Moss at Kingfisher Lodge", "Ferns at Fir Hollow")),
    "wall": ("Gull Point", "Dry stone and timber", 1, (3, 6, 11),
             ("By the lighthouse", "Above the sea", "The wall at Saltwind")),
    "fir": ("Fir Hollow", "The wood yard", 6, (3, 4, 10),
            ("A sheltered stump", "Seasoning pine", "Snowcap Lodge")),
}


def make(before, after, name, destination):
    def cameras(path):
        with (path / "takes.csv").open() as file:
            return list(csv.DictReader(file))
    if cameras(before) != cameras(after):
        raise RuntimeError("Cameras differ between passes")
    title, subject, hero, detail, captions = panels[name]
    cmd = ["magick", "-size", "2840x1642", "xc:#12272b"]
    def label(text, x, y, size, colour, font="Arial Bold"):
        cmd.extend(["-font", str(fonts / (font+".ttf")), "-fill", colour,
                    "-pointsize", str(size), "-annotate", f"+{x}+{y}", text])
    def plate(source, index, x, y, w, h):
        file = source / f"study-{index:05d}.png"
        cmd.extend(["(", str(file), "-resize", f"{w}x{h}", ")",
                    "-geometry", f"+{x}+{y}", "-composite"])
    label(title, 58, 90, 76, cream, "Georgia")
    label("P E T A L W A K E", 2433, 76, 34, saffron)
    previous = {"grove": "Without the new planting", "wall": "The timber fence",
                "brook": "Before the new planting and stones"}.get(name, "Earlier build")
    label(previous, 58, 159, 32, "#c7dcd7")
    label(subject, 1438, 159, 32, sea)
    plate(before, hero, 58, 196, 1344, 756)
    plate(after, hero, 1438, 196, 1344, 756)
    for x, i, note in zip((58, 976, 1894), detail, captions):
        source = after.parent / "understorycrags" if name == "snow" and x != 58 else after
        plate(source, i, x, 1000, 888, 500)
        label(note, x, 1564, 33, cream, "Georgia")
    destination.parent.mkdir(exist_ok=True, parents=True)
    subprocess.run(cmd+["-strip", "-quality", "94", str(destination)], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    parser.add_argument("target", type=Path)
    parser.add_argument("--name", choices=panels, default="fir")
    opts = parser.parse_args()
    make(opts.before, opts.after, opts.name, opts.target)
