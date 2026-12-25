"""Request single-view Hunyuan reconstructions or enhance a calibrated albedo.
No submission unless --submit is set. Rerunning an existing job resumes retrieval.
Run from the project root with a temporary FAL_KEY in the environment.
"""
import argparse
import base64
import fcntl
import hashlib
import json
import os
import time
from pathlib import Path
from urllib.parse import urlparse

import requests

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--submit", action="store_true")
parser.add_argument("--enhance", action="store_true")
parser.add_argument("--triangles", type=int, default=58000)
parser.add_argument("props", nargs="+")
args = parser.parse_args()
if not all(n.isalnum() for n in args.props):
    raise SystemExit("Expected prop names")
folder=Path("Saved/Review/Joinery")
root=folder/("Resurface" if args.enhance else "Hunyuan")
root.mkdir(exist_ok=True, parents=True)
if args.enhance:
    endpoint="https://queue.fal.run/google/nano-banana-3/edit"
    settings=dict(num_images=1, output_format="png", resolution="4K",
                  limit_generations=True, thinking_level="minimal", enable_web_search=False,
                  background="opaque")
    cost=2.00  # Reserve ample headroom for a single token-metered image.
    unit=1.
    ext=".png"
    src=folder/"Projected"
else:
    endpoint="https://queue.fal.run/hunyuan-3d/v3.6/image-to-3d"
    settings=dict(generate_type="Normal", face_count=args.triangles, face_strict_mode=True,
                  enable_pbr=True, texture_resolution="4k", texture_format="png",
                  seamless_texture=False, bake_lighting=False)
    cost=1.40
    unit=.02
    ext=".glb"
    src=Path(__file__).parent/"Concepts"


def spent():
    # Count pending jobs too. The comparison pair predates the budget
    # ledger. Both completed at 70 units * $0.02.
    total=0.
    for group in ("Hunyuan", "Resurface"):
        for job in (folder/group).glob("*.job.json"):
            rec=job.with_name(job.name.replace(".job.json",".json"))
            meta=json.loads(rec.read_text()) if rec.exists() else {}
            total+=meta.get("usd", 1.4 if group=="Hunyuan" else 2.)
    return total


def queue(url, data=None):
    loc = urlparse(url)
    if loc.scheme != "https" or loc.netloc != "queue.fal.run":
        raise ValueError("unexpected queue URL")
    headers = {"Authorization": "Key " + os.environ["FAL_KEY"].strip()}
    rsp = requests.request("GET" if data is None else "POST", url, headers=headers,
                           json=data, timeout=(20,140), allow_redirects=False)
    if rsp.status_code not in (200,201,202):
        if rsp.status_code == 422:
            for issue in rsp.json().get("detail", []):
                if isinstance(issue, dict):
                    print(issue.get("loc"), issue.get("type"), str(issue.get("msg",""))[:170])
        raise SystemExit(f"Queue returned HTTP {rsp.status_code}")
    response=rsp.json()
    if "x-fal-billable-units" in rsp.headers:
        response["billable_units"]=float(rsp.headers["x-fal-billable-units"])
    return response


def find_job(name):
    path = root / f"{name}.job.json"
    if path.exists():
        return json.loads(path.read_text())
    if not args.submit:
        raise SystemExit("No submitted job for " + name)
    if spent()+cost > 30.+1.e-6:
        raise SystemExit("Insufficient budget")
    buf = (src / (name + ".png")).read_bytes()
    source="data:image/png;base64,"+base64.b64encode(buf).decode("ascii")
    options=settings.copy()
    if args.enhance:
        options["prompt"]=(Path(__file__).parent/"Retouch"/(name+".txt")).read_text()
        options["aspect_ratio"]={"BakersDoor":"3:4","Mullion":"4:3","Cooper":"1:1"}.get(name,"16:9")
        data=dict(options,image_urls=[source])
    else:
        data=dict(options,image_url=source)
    result = queue(endpoint, data)
    job = {k: result[k] for k in ("request_id", "status_url", "response_url")}
    job.update(sha256=hashlib.sha256(buf).hexdigest(), submitted=time.time(), settings=options)
    with path.open("x") as f:
        json.dump(job, f, indent=2)
        f.flush()
        os.fsync(f.fileno())
    print("Submitted", name, time.ctime(), flush=True)
    return job


def collect(name, job):
    status = queue(job["status_url"])["status"]
    if status != "COMPLETED":
        if status not in ("IN_QUEUE", "IN_PROGRESS"):
            raise SystemExit(f"Unexpected status {status}")
        return False
    out = queue(job["response_url"])
    url = out["images"][0]["url"] if args.enhance else out["model_glb"]["url"]
    if urlparse(url).scheme != "https":
        raise ValueError("File transfer requires HTTPS")
    # Object store requests never carry queue credentials.
    rsp = requests.get(url, timeout=(20,240))
    if rsp.status_code != 200 or rsp.content[:4] != (b"\x89PNG" if args.enhance else b"glTF"):
        raise SystemExit(f"Invalid result, HTTP {rsp.status_code}")
    target = root / (name+ext)
    temp = target.with_suffix(".part")
    temp.write_bytes(rsp.content)
    temp.replace(target)
    meta = dict(model=endpoint.split("run/")[1], parameters=job["settings"],
                image_sha256=job["sha256"], sha256=hashlib.sha256(rsp.content).hexdigest(),
                size=len(rsp.content), elapsed_seconds=round(time.time()-job["submitted"]))
    if "billable_units" in out:
        meta.update(billable_units=out["billable_units"],usd=out["billable_units"]*unit)
    target.with_suffix(".json").write_text(json.dumps(meta, indent=2))
    print("Saved", target, meta["size"], "bytes", time.ctime(), flush=True)
    print(f"Pass including reservations: USD {spent():.4f}",flush=True)
    return True


try:
    with (folder/".budget.lock").open("a") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        active = {n: find_job(n) for n in dict.fromkeys(args.props) if not (root/(n+ext)).exists()}
    for _ in range(200):
        for n in list(active):
            if collect(n, active[n]):
                del active[n]
        if not active:
            break
        time.sleep(10)
    if active:
        raise SystemExit("Still queued. Rerun without --submit to resume.")
except requests.RequestException as exc:
    raise SystemExit(f"Network error ({type(exc).__name__}). Check for submitted jobs before retrying.") from None
