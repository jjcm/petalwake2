"""Single-view PBR reconstruction trials of our own alpine props.
Run with an installed TRELLIS.2 checkout. All images need built-in transparency.
The alpha channel provides the silhouette. No segmentation or online services.
"""
from pathlib import Path
import argparse
import gc
import time
import json
import os

from PIL import Image
import torch
import o_voxel
os.environ.setdefault("ATTN_BACKEND", "xformers")
from trellis2.pipelines import Trellis2ImageTo3DPipeline, rembg

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("names", nargs="*")
parser.add_argument("--mode", default="1536_cascade")
parser.add_argument("--seed", type=int, default=694)
parser.add_argument("--tokens", type=int, default=79500)
parser.add_argument("--triangles", type=int, default=58000)
parser.add_argument("--size", type=int, default=4096)
parser.add_argument("--remesh", action="store_true")
parser.add_argument("--master", type=Path, help="Keep the dense geometry for surface baking")
parser.add_argument("--facade",type=int,default=0,
    help="Try up to this many cheap structural passes for a thin piece of joinery")
parser.add_argument("--out", type=Path, default=Path("stonework"))
args = parser.parse_args()
args.out.mkdir(exist_ok=True, parents=True)
# All inputs are already cut out. Leave the optional background removal network unloaded.
rembg.BiRefNet = lambda **kwargs: None
pipe = Trellis2ImageTo3DPipeline.from_pretrained("microsoft/TRELLIS.2-4B")
print("Models ready", time.ctime())
if args.names:
    pipe.cuda()


@torch.no_grad()
def sculpt(label):
    dest = args.out/(label+".glb")
    if dest.exists():
        return
    torch.cuda.reset_peak_memory_stats()
    start = time.monotonic()
    image = Image.open(Path(__file__).parent/"Concepts"/(label+".png"))
    assert image.mode == "RGBA"
    lo, hi = image.getextrema()[3]
    assert lo == 0 and hi >= 248, "Inputs require transparent cutouts"
    print("Sculpting", label, image.size, time.ctime())
    seed=args.seed
    if args.facade:
        # Shape ambiguity is especially strong on front elevations. A
        # shuttered frame can be mistaken for a box. Check the wall depth
        # before spending time on geometry, PBR, decimation and unwrap.
        assert args.mode.endswith("cascade")
        src=pipe.preprocess_image(image)
        cond=pipe.get_cond([src],512)
        candidates=[]
        for seed in range(args.seed,args.seed+args.facade):
            torch.manual_seed(seed)
            grid=pipe.sample_sparse_structure(cond,32,1,{"steps":16})[:,1:].cpu().numpy()
            dims=(grid.max(axis=0)-grid.min(axis=0)+1).tolist()
            print("Layout",seed,dims,len(grid),flush=True)
            narrow,middle,long=sorted(dims)
            if narrow/long<=.42 and .52<=middle/long<=.91:
                candidates.append((abs(narrow/long-.187)+abs(middle/long-.714),seed))
                if narrow/long<=.275 and abs(middle/long-.714)<.071:break
        if not candidates:
            raise SystemExit("No shallow facade found. Change the perspective.")
        seed=min(candidates)[1]
        print("Using layout",seed,flush=True)
        del cond
    mesh = pipe.run(image, seed=seed, pipeline_type=args.mode, max_num_tokens=args.tokens,
                    sparse_structure_sampler_params={"steps":16}, shape_slat_sampler_params={"steps":17},
                    tex_slat_sampler_params={"steps":18})[0]
    count = len(mesh.faces)
    if args.master:
        args.master.mkdir(exist_ok=True, parents=True)
        torch.save({"vertices": mesh.vertices.detach().cpu().clone(),
                    "faces": mesh.faces.detach().cpu().to(torch.int32).clone()},
                   args.master/(label+".pt"))
    print("Source", count, "faces", mesh.voxel_size)
    mesh.simplify(16777216)
    torch.cuda.empty_cache()
    obj = o_voxel.postprocess.to_glb(vertices=mesh.vertices, faces=mesh.faces,
            attr_volume=mesh.attrs, coords=mesh.coords, attr_layout=mesh.layout,
            voxel_size=mesh.voxel_size, aabb=[[-.5]*3,[.5]*3],
            decimation_target=args.triangles, texture_size=args.size, remesh=args.remesh,
            remesh_band=1., remesh_project=.7, verbose=True)
    obj.export(str(dest),extension_webp=False)
    record = dict(seed=seed,source_faces=count, triangles=len(obj.faces), extents=obj.extents.tolist(),
                  seconds=round(time.monotonic()-start,2), peak_gib=round(torch.cuda.max_memory_allocated()/2**30,2),
                  voxel=float(mesh.voxel_size),options=vars(args))
    dest.with_suffix(".json").write_text(json.dumps(record,indent=2,default=str))
    print("Exported",dest,record)


for name in args.names:
    sculpt(name)
    gc.collect()
    torch.cuda.empty_cache()
