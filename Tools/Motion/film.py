"""Local MiniMax H3 camera stage. Run with the LakonLab environment from the capture root.
Each cue is one JSON file with role, name, prompt, seed and optionally frames or width.
Input is a two-camera render of our own character in its reader's bind pose.
Set loop_pose for gestures that return to rest. It constrains the end camera too.
"""
import gc
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import traceback

import torch
from PIL import Image
from diffusers import ComponentsManager
from lakonlab.models.architectures import RGBColorEncoder
from lakonlab.models.architectures.diffusers.attention import default_attention_backend, set_attention_backends
from lakonlab.models.diffusions.schedulers import FlowEulerODEScheduler
from lakonlab.ops import quantize_frozen_linears
from lakonlab.pipelines.pipeline_minimax_h3 import MiniMaxH3DWDBlocks
from lakonlab.pipelines.utils import load_lakonlab_adapter

root = Path(os.environ.get("PI_H3_ROOT", Path.home()/"models/pi-h3"))
steps = int(os.environ.get("H3_STEPS", 4))
max_t = {2: 0.93, 4: 0.96}[steps]
parts = ComponentsManager()
print("Loading local H3 weights", root, time.ctime())
pipeline = MiniMaxH3DWDBlocks().init_pipeline(str(root/"H3-Pruned"), components_manager=parts)
# Stage the two largest networks independently so the quantized copies don't coexist in host memory.
pipeline.load_components(names=["transformer"], dtype=torch.bfloat16, trust_remote_code=True)
load_lakonlab_adapter(pipeline, str(root/"pi-H3"), subfolder=f"pi_h3_{steps}step_dwd_adapter")
pipeline.transformer.requires_grad_(False)
quantize_frozen_linears(pipeline.transformer, exclude_keys=["lora", "norm_out", "proj_out", "dwd_linear_head"])
pipeline.transformer.to("cuda")
gc.collect()
print("Loading Qwen", time.ctime())
pipeline.load_components(names=["text_encoder", "tokenizer", "processor", "vae", "audio_vae"], dtype=torch.bfloat16)
pipeline.text_encoder.requires_grad_(False)
quantize_frozen_linears(pipeline.text_encoder, exclude_keys=["lm_head"])
set_attention_backends(pipeline.transformer, backend=default_attention_backend("dense"),
                       overrides={"self.dwd_pixel_refiner": default_attention_backend("varlen")})


def schedule(shift):
    return FlowEulerODEScheduler(num_train_timesteps=1, shift=shift, max_raw_t=max_t, final_step_size_scale=0.6)


pipeline.update_components(scheduler=schedule(12.0), audio_scheduler=schedule(3.0))
pipeline.to("cuda")
color_encoder = RGBColorEncoder(use_affine_norm=True, mean=(-0.03,-0.088,-0.188), std=(0.458,0.448,0.45)).cuda()
gc.collect()
torch.cuda.empty_cache()
print("Ready", round(torch.cuda.memory_allocated()/2**30, 2), "GiB", time.ctime())


@torch.inference_mode()
def render(cue):
    started = time.monotonic()
    data = json.loads(cue.read_text())
    src = Path("runs")/data["role"]
    ref = Image.open(src/"ref"/data.get("ref", "ref.png")).convert("RGB")
    width = data.get("width", 1024)
    height = data.get("height", width * 9 // 16)
    out = src/"films"/(data["name"]+".mp4")
    out.parent.mkdir(exist_ok=True)
    if out.exists():
        print("Already filmed", out)
        return
    print("Filming", out, width, height, time.ctime())
    torch.cuda.reset_peak_memory_stats()
    # Short reactions often turn into an untrackable portrait zoom
    # if only the first frame is constrained. End at the same distance
    # and pose. Leave locomotion and changes of posture unconstrained.
    ends = {"last_image": ref.copy()} if data.get("loop_pose", False) else {}
    result = pipeline(prompt=data["prompt"], image=ref, **ends, num_frames=data.get("frames",124),
                      height=height, width=width, num_inference_steps=steps,
                      generator=torch.Generator().manual_seed(data["seed"]), output=["dwd_pixels"])
    video = result.pop("dwd_pixels")[0]
    temp = out.with_suffix(".partial.mp4")
    cmd = ["ffmpeg", "-y", "-nostdin", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24",
           "-s", f"{width}x{height}", "-r", "24", "-i", "-", "-an", "-c:v", "libx264",
           "-pix_fmt", "yuv420p", "-preset", "fast", "-threads", "6", "-crf", "13", "-movflags", "+faststart", str(temp)]
    with subprocess.Popen(cmd, stdin=subprocess.PIPE) as proc:
        for chunk in video.split(8, dim=1):
            pixels = color_encoder.decode(chunk[None]).add_(1).mul_(127.5).clamp_(0,255)
            proc.stdin.write(pixels[0].permute(1,2,3,0).byte().contiguous().cpu().numpy().tobytes())
        proc.stdin.close()
        if proc.wait() != 0:
            raise RuntimeError("ffmpeg encode failed")
    temp.replace(out)
    out.with_suffix(".json").write_text(json.dumps(dict(data, width=width, height=height, steps=steps), indent=2))
    print("Finished", out, tuple(video.shape), "in", round(time.monotonic()-started,1), "s. Peak",
          round(torch.cuda.max_memory_allocated()/2**30,2), "GiB", time.ctime())


if len(sys.argv) > 1:
    for path in sys.argv[1:]:
        render(Path(path))
        torch.cuda.empty_cache()
else:
    queue = Path("queue")
    queue.mkdir(exist_ok=True)
    finish = time.monotonic() + 1500
    while time.monotonic() < finish and not (queue/"stop").exists():
        cue = next(iter(sorted(queue.glob("*.json"))), None)
        if cue is None:
            time.sleep(1.5)
            continue
        try:
            render(cue)
        except Exception:
            traceback.print_exc()
            cue.replace(cue.with_suffix(".failed"))
        else:
            cue.replace(cue.with_suffix(".done"))
        gc.collect()
        torch.cuda.empty_cache()
        finish = time.monotonic() + 900
    print("Camera shutdown", time.ctime())
