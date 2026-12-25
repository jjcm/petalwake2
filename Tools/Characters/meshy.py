"""Create a Meshy character or resume a previous run. Requires MESHY_API_KEY.

This optional artist tool consumes credits only with --create. The game and
all local import tools use the downloaded meshes without network access.
Re-use a name to resume a task. Never commit the API key or a signed URL.
"""

import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import time
import urllib.error
import urllib.parse
import urllib.request

ROOT = Path(__file__).resolve().parents[2]
CACHE = ROOT / "Saved/Review/Atelier/Meshy"
API = "https://api.meshy.ai/openapi/v2/"


def request(endpoint, body=None):
    data = json.dumps(body).encode() if body else None
    headers = {"Content-Type": "application/json", "Authorization": "Bearer " + os.environ["MESHY_API_KEY"]}
    req = urllib.request.Request(API + endpoint, data=data, headers=headers)
    for attempt in range(5):
        try:
            with urllib.request.urlopen(req, timeout=150) as response:
                return json.load(response)
        except urllib.error.HTTPError as error:
            if data is not None or error.code < 500 and error.code != 429:
                detail = error.read(4000).decode("utf-8", errors="ignore")
                detail = detail.replace(os.environ["MESHY_API_KEY"], "[redacted]")
                detail = re.sub(r"https?://\S+|[\w/+=.-]{48,}", "[…]", detail)
                raise SystemExit(f"Meshy HTTP {error.code} {detail[:500]}") from None
        except (urllib.error.URLError, TimeoutError):
            if data is not None:
                raise SystemExit("Check the Meshy task list before submitting again.") from None
        time.sleep(5 + 5 * attempt)
    raise SystemExit("Check the connection and resume the task.")


def download(url, dest):
    if dest.is_file() or not url:
        return
    parsed = urllib.parse.urlparse(url)
    if parsed.scheme != "https" or not parsed.hostname.endswith(".meshy.ai"):
        raise ValueError("Unexpected download origin")
    for _ in range(4):
        try:
            with urllib.request.urlopen(url, timeout=180) as response:
                content = response.read()
            if dest.suffix == ".glb" and content[:4] != b"glTF":
                raise ValueError("Invalid mesh")
            part = dest.with_suffix(".part")
            part.write_bytes(content)
            part.replace(dest)
            print(f"Downloaded {dest.name} ({len(content):,} bytes)")
            return
        except (urllib.error.URLError, TimeoutError):
            time.sleep(6)
    raise SystemExit("Could not download. Retry without --create.")


def submit(task, config, create, image=None):
    receipt = folder / (task + ".json")
    if not receipt.exists():
        if not create:
            raise SystemExit("No " + task + " task here. Submit a new paid task with --create.")
        payload = config.copy()
        if image:
            payload["image_url"] = "data:image/png;base64," + base64.b64encode(image.read_bytes()).decode()
        result = request(task, payload)
        record = {"id": result["id"], "config": config}
        if image:
            record["reference_sha256"] = hashlib.sha256(image.read_bytes()).hexdigest()
        receipt.write_text(json.dumps(record, indent=2) + "\n")
    record = json.loads(receipt.read_text())
    last = -1
    while True:
        t = request("tasks/" + record["id"])
        progress = t.get("progress", 0) or 0
        if last < 0 or progress >= last + 10 or t["status"] in ("SUCCEEDED", "FAILED"):
            print(args.name, task, t["status"], progress)
            last = progress
        if t["status"] in ("FAILED", "CANCELED"):
            raise SystemExit("Generation failed. Inspect the task on Meshy.")
        if t["status"] == "SUCCEEDED":
            record["credits"] = t.get("consumed_credits")
            receipt.write_text(json.dumps(record, indent=2) + "\n")
            print("Credits used", record["credits"])
            return record["id"], t["output"]
        time.sleep(10)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("name", type=str)
    parser.add_argument("--create", action="store_true")
    parser.add_argument("--rig", action="store_true")
    parser.add_argument("--height", type=float, default=1.68)
    parser.add_argument("--animal", action="store_true")
    parser.add_argument("--faces", type=int, default=33000)
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9_-]+", args.name):
        raise SystemExit("Invalid name.")
    folder = CACHE / args.name
    folder.mkdir(parents=True, exist_ok=True)
    image = Path(__file__).parent / "Concepts" / (args.name + ".png")
    config = dict(
        ai_model="meshy-7.5",
        geometry_resolution="4k",
        should_texture=True,
        texture_model="meshy-7",
        texture_resolution="4k",
        enable_pbr=True,
        should_remesh=True,
        target_polycount=args.faces,
        topology="triangle",
        image_enhancement=False,
        multi_view_thumbnails=True,
        thumbnail_resolution=1024,
        target_formats=["glb"],
    )
    ident, art = submit("image-to-3d", config, args.create, image)
    download(art["model_urls"]["glb"], folder / "body.glb")
    download(art.get("thumbnail_url"), folder / "preview.png")
    for side, url in (art.get("thumbnail_urls") or {}).items():
        if side in ("front", "back", "right", "left"):
            download(url, folder / f"{side}.png")
    if args.rig:
        setup = dict(input_task_id=ident, height_meters=args.height)
        if args.animal:
            setup.update(animation_type="quadruped")
        else:
            setup.update(animation_type="biped", skeleton_template="mixamo", include_fingers=True)
        _, result = submit("rigging", setup, args.create)
        download(result["rigged_character_glb_url"], folder / "rig.glb")
        for motion in ("walking", "running"):
            download((result.get("basic_animations") or {}).get(motion + "_glb_url"), folder / (motion + ".glb"))
