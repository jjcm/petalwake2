"""Export the NeDO weights and actual PyTorch predictions, without a CUDA SDK.

Clone zhojyu/nedo at REV into Saved/Review/Cloth/nedo. Python 3.12,
NumPy and PyTorch are needed only here, never in the packaged app.
"""

import argparse
import hashlib
import struct
import subprocess
import sys
import zlib
from pathlib import Path
from types import ModuleType

import numpy as np
import torch

ROOT = Path(__file__).resolve().parents[2]
CACHE = ROOT / "Saved/Review/Cloth"
UPSTREAM = CACHE / "nedo"
REV = "50b39c715a5ccbe2599a58eaea6a425e58de780c"
CHECKPOINT = "2026-12-05.pt"
SHA = "2be06733c735120e89ad008b1a79e216290a3026db9b83d5cb6389e06b3c498f"
ORDER = (
    "input_encoder.0",
    "input_encoder.2",
    "blocks.0.norm1",
    "blocks.0.projection",
    "blocks.0.norm2",
    "blocks.0.mlp.0",
    "blocks.0.mlp.2",
    "output_norm",
    "direction_head.0",
    "direction_head.2",
    "scale_head.0",
    "scale_head.2",
)


def reference():
    assert (
        subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=UPSTREAM, text=True
        ).strip()
        == REV
    )
    subprocess.run(
        [
            "git",
            "diff",
            "--exit-code",
            "HEAD",
            "--",
            "nedo/nn/network.py",
            "nedo/state.py",
            "LICENSE",
        ],
        cwd=UPSTREAM,
        check=True,
    )
    pt = UPSTREAM / "checkpoints" / CHECKPOINT
    assert hashlib.sha256(pt.read_bytes()).hexdigest() == SHA
    state = torch.load(pt, map_location="cpu", weights_only=True)
    # Load the unmodified forward pass independently of Warp/CUDA graph capture.
    for k in ["nedo", "nedo.nn"]:
        mod = sys.modules[k] = ModuleType(k)
        mod.__path__ = [str(UPSTREAM / k.replace(".", "/"))]
    from nedo.nn.network import LearnedOptimizer, MeshGraph

    model = LearnedOptimizer(**state["config"]["network"])
    model.load_state_dict(state["network"], strict=True)
    model.eval()
    return model, MeshGraph


def block(array):
    return np.asarray(array.detach().contiguous(), dtype="<f4").tobytes()


def export(model):
    s = model.state_dict()
    assert list(s) == [k + "." + v for k in ORDER for v in ("weight", "bias")]
    data = b"".join(block(s[k]) for k in s)
    header = struct.pack("<4sIII", b"NDO1", 96, len(data), zlib.crc32(data))
    (ROOT / "Content/Valley/Thread.pwv").write_bytes(header + data)
    print(f"{len(data) // 4} parameters, CRC32 {zlib.crc32(data):08x}")
    rights = ROOT / "Content/Credits/NeDO.txt"
    rights.parent.mkdir(parents=True, exist_ok=True)
    rights.write_text(
        "Neural Deformable Optimizer (NeDO)\n"
        "https://github.com/zhojyu/nedo\n"
        f"Revision {REV}\n"
        f"Checkpoint {CHECKPOINT}, SHA-256 {SHA}\n\n"
        "Changes in Petalwake\n"
        "The pretrained tensor data has been repacked as little-endian float32.\n"
        "The neural inference code has been adapted to C++ with Apple Accelerate.\n"
        "Petalwake uses its own cloth, contact and integration code.\n\n"
        + (UPSTREAM / "LICENSE").read_text(),
        encoding="utf-8",
    )


def topology(name):
    """The three live material graphs, including the pinned waist and creases."""
    shapes = {
        "silk": ((14, 3), (18, 3)),
        "felt": ((3, 12), (4, 3)),
        "pleats": ((5, 21),),
    }
    edges, pinned = [], []
    for rows, cols in shapes[name]:
        first = len(pinned)
        for row in range(rows):
            for col in range(cols):
                i = first + row * cols + col
                pinned.append(row < (2 if name == "silk" else 1))
                if name == "felt":
                    right = first + row * cols + (col + 1) % cols
                    edges.append([i, right])
                    if row:
                        edges.extend([[i, i - cols], [i, right - cols]])
                else:
                    if col:
                        edges.append([i, i - 1])
                    if row:
                        edges.append([i, i - cols])
                        even = (row + col) % 2 == 0
                        if col and (name == "silk" or even):
                            edges.append([i, i - cols - 1])
                        if col + 1 < cols and name == "pleats" and even:
                            edges.append([i, i - cols + 1])
    return edges, torch.tensor(pinned, dtype=torch.bool)


@torch.no_grad()
def examples(model, mesh_graph, name):
    edges, pinned = topology(name)
    n = len(pinned)
    links = torch.tensor(edges).T
    self_edges = torch.arange(n)[None].expand(2, -1)
    graph = mesh_graph.build(torch.cat((links, links.flip(0), self_edges), dim=1), n)
    frames = 20
    torch.manual_seed(10431)
    torch.set_num_threads(1)
    with (CACHE / f"{name}.bin").open("wb") as f:
        f.write(struct.pack("<III", n, len(edges), frames))
        f.write(np.asarray(edges, dtype="<i4").tobytes())
        f.write(np.asarray(pinned, dtype="u1").tobytes())
        for j in range(frames):
            g = torch.randn(1, n, 3) * (1.0e-4 * 1.8**j)
            g[..., 1] += torch.linspace(0.0, 0.025, n)
            h = model.initial_history(torch.zeros_like(g))
            if j:
                h.last_gradient.copy_(g * 0.35 + torch.randn_like(g) * 0.003)
                h.log_scale.add_(torch.randn_like(h.log_scale) * 0.81)
                h.last_update.copy_(torch.randn_like(g) * h.log_scale.exp())
            if j == 19:
                g.zero_()
            update, result = model(gradient=g, history=h, pinned=pinned, graph=graph)
            for a in (
                g,
                h.last_gradient,
                h.last_update,
                h.log_scale,
                update,
                result.log_scale,
            ):
                f.write(block(a))
    print(f"{name} reference comparison covers {frames * n} nodes.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--test-only", action="store_true")
    args = parser.parse_args()
    model, graph = reference()
    if not args.test_only:
        export(model)
    for name in ("silk", "felt", "pleats"):
        examples(model, graph, name)
