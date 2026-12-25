"""Trace light and recover facet normals from a full-resolution TRELLIS.2 sculpture.

Run after carve.sh --master Cache --out Bake. This only needs the reconstructed
geometry. No inference, photographs, latent features or material images are used.
The returned normal is +Y tangent space. Unreal flips Y once at import.
"""
import argparse
import json
from pathlib import Path
from time import monotonic

import cumesh
import numpy as np
import nvdiffrast.torch as dr
from PIL import Image
from scipy.ndimage import distance_transform_edt
import torch
import torch.nn.functional as F
import trimesh


def unit(x):
    return F.normalize(x, dim=-1, eps=1e-12)


def dot(a, b):
    return (a*b).sum(-1, keepdim=True)


def tangents(v, tri, n, uv):
    # Accumulate UV derivatives with a corner-angle weight. Atlas splits
    # already carry distinct indices in the output of the reconstruction.
    xyz = v[tri]
    coordinates = uv[tri]
    a = xyz[:,1]-xyz[:,0]
    b = xyz[:,2]-xyz[:,0]
    u, v = coordinates[:,1]-coordinates[:,0], coordinates[:,2]-coordinates[:,0]
    sign = torch.sign(u[:,:1]*v[:,1:2]-v[:,:1]*u[:,1:2])
    tangent = unit(a * v[:,1:2] - b * u[:,1:2]) * sign
    binormal = unit(b * u[:,:1] - a * v[:,:1]) * sign
    edge = unit(torch.roll(xyz,-1,1)-xyz)
    weight = dot(edge,-torch.roll(edge,1,1)).clamp(-1,1).acos()
    def sum_corners(x):
        result = torch.zeros_like(n)
        result.index_add_(0, tri.long().flatten(), (x.unsqueeze(1)*weight).reshape(-1,3))
        return result
    t = sum_corners(tangent)
    t = unit(t-n*dot(t,n))
    b = torch.cross(n,t,dim=-1)
    return t, b*torch.sign(dot(b,sum_corners(binormal)))


def surface(path, size):
    mesh = trimesh.load(path, force="mesh", process=False)
    def cast(x, dtype=torch.float32):
        return torch.tensor(np.asarray(x), device="cuda", dtype=dtype)
    def zup(x):
        return cast(x)[:,[0,2,1]]*cast([1,-1,1])
    v = zup(mesh.vertices)
    tri = cast(mesh.faces, torch.int32)
    uv = cast(mesh.visual.uv)
    n = unit(zup(mesh.vertex_normals))
    t, b = tangents(v,tri,n,uv)
    ctx = dr.RasterizeCudaContext()
    # Raster rows follow the downwards file convention. Keep the derivatives
    # above in the actual +V basis of the game mesh.
    clip = torch.cat([2*uv[:,:1]-1, 1-2*uv[:,1:], torch.zeros_like(uv[:,:1]), torch.ones_like(uv[:,:1])],-1)
    rast, _ = dr.rasterize(ctx,clip[None].contiguous(),tri,resolution=[size,size])
    valid = rast[0,:,:,3] > 0
    x = torch.cat([v,n,t,b],-1)
    fields = dr.interpolate(x[None].contiguous(), rast,tri)[0][0][valid]
    return valid.cpu().numpy(), fields


def trace(bvh, point, normal, count, pitch):
    # Two distances distinguish small bark pockets from the cast shadow
    # of an entire branch. The latter stays soft so sunlight can move.
    helper = torch.zeros_like(normal)
    vertical = normal[:,2].abs() < .886
    helper[:,2] = vertical.float()
    helper[:,0] = (~vertical).float()
    tangent = unit(torch.cross(helper,normal,dim=1))
    along = torch.cross(normal,tangent,dim=1)
    origin = point+normal*(pitch*.83)
    blocked = torch.zeros((len(point),2),device="cuda")
    ranges = torch.tensor([[.098,.0125]],device="cuda")
    for k in range(count):
        radius = ((k+.5)/count)**.5
        phi = 2.3999632297*k
        direction = (normal*(1-radius*radius)**.5
                     + tangent*(radius*np.cos(phi)) + along*(radius*np.sin(phi)))
        _, face, dist = bvh.ray_trace(origin,direction)
        valid = (face>=0)&(dist>=0)
        blocked += (1-dist[:,None]/ranges).clamp(0,1)*valid.float()[:,None]
    return 1-blocked/count

def measures(master, fields, rays, pitch):
    cloud = torch.load(master,map_location="cpu",weights_only=True)
    xyz = cloud["vertices"].float().cuda().contiguous()
    faces = cloud["faces"].int().cuda().contiguous()
    tree = cumesh.cuBVH(xyz,faces)
    geo = cumesh.CuMesh()
    geo.init(xyz,faces)
    geo.compute_vertex_normals()
    normals = unit(geo.read_vertex_normals().nan_to_num())
    total = len(faces)
    del geo,cloud
    output = []
    # Restrict the scratch space for the dense triangle gathers. A
    # 16M-face tree and a 4096 atlas fit while the next model is running.
    for chunk in fields.split(1048576):
        point, n, t, b = chunk.split(3,dim=-1)
        n = unit(n)
        t = unit(t-n*dot(n,t))
        other = torch.cross(n,t,dim=-1)
        b = other*torch.sign(dot(other,b))
        d, h, bary = tree.unsigned_distance(point,return_uvw=True)
        hit = faces[h.long()]
        xyz_hi = (xyz[hit]*bary[...,None]).sum(1)
        normal_hi = unit((normals[hit]*bary[...,None]).sum(1))
        # The decoded shell can carry opposite winding on adjacent
        # disconnected islands. Orient a matched surface to the final,
        # consistently wound LOD before tracing from the outside.
        signed = dot(normal_hi,n)
        normal_hi = torch.where(signed<0,-normal_hi,normal_hi)
        cosine = signed.abs()
        confidence = ((cosine-.09)/.413).clamp(0,1) * ((.019-d[:,None])/.013).clamp(0,1)
        fine = unit(torch.lerp(n,normal_hi,.866*confidence))
        relief = torch.cat([dot(t,fine),dot(b,fine),dot(n,fine)],1)
        light = trace(tree, xyz_hi, fine, rays, pitch)
        # A dimensionless curvature cue survives the atlas packing.
        depth = (.5+dot(xyz_hi-point,n)/(pitch*9.)).clamp(0,1)
        value = torch.cat([.5+.5*relief,light,depth,cosine,d[:,None]],1)
        assert bool(torch.isfinite(value).all())
        output.append(value.cpu().numpy())
    return total, np.concatenate(output,axis=0)


@torch.no_grad()
def bake(name,args):
    folder = args.output
    folder.mkdir(parents=True,exist_ok=True)
    start = monotonic()
    torch.cuda.reset_peak_memory_stats()
    glb = args.input/(name+".glb")
    meta = json.loads(glb.with_suffix(".json").read_text())
    mask, fields = surface(glb, args.size)
    print(name,"covered texels",len(fields),flush=True)
    faces, values = measures(args.master/(name+".pt"), fields,args.rays,meta['voxel'])
    assert faces == meta["source_faces"]
    del fields
    summary = dict(name=name,faces=faces,triangles=meta["triangles"],side=args.size,rays=args.rays,
                   used=len(values),seed=meta["seed"])
    for j,channel in enumerate(["nx","ny","nz","sky","cavity","relief","alignment","distance"]):
        summary[channel]=np.percentile(values[:,j],[1,10,50,90,99]).round(6).tolist()
    # Guard against pairing the wrong generation with this atlas.
    print(summary, flush=True)
    assert summary["distance"][2]<.004 and summary["alignment"][2]>.52
    # Transfer an extra border around each island for mip filtering.
    ij = distance_transform_edt(~mask,return_distances=False,return_indices=True)
    for key, begin in (("Relief",0),("Irradiance",3)):
        data=np.empty((args.size,args.size,3),dtype=np.uint8)
        data[mask]=np.rint(255*values[:,begin:begin+3].clip(0,1)).astype(np.uint8)
        Image.fromarray(data[tuple(ij)]).save(folder/(name+"_"+key+".png"),compress_level=3)
    summary["seconds"]=round(monotonic()-start,3)
    summary["peak_gib"]=round(torch.cuda.max_memory_allocated()/2**30,2)
    (folder/(name+".json")).write_text(json.dumps(summary,indent=2)+"\n")
    print("Baked",name, summary["seconds"],"seconds",summary["peak_gib"],"GiB",flush=True)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("names",nargs="+")
    parser.add_argument("--size",type=int,default=2048)
    parser.add_argument("--rays",type=int,default=48)
    parser.add_argument("--input",type=Path,default=Path("Bake"))
    parser.add_argument("--master",type=Path,default=Path("Cache"))
    parser.add_argument("--output",type=Path,default=Path("Ridges"))
    opts=parser.parse_args()
    assert opts.rays>0 and opts.size>=64
    for label in opts.names:
        bake(label, opts)
        torch.cuda.empty_cache()
