"""Fine tune our first AnyMove reader on the same skeleton in five costumes.
Run at the pinned AnyMove root with the same arguments as mocap.train and
WARM_READER=runs/lark/reader.pt. No edits to the upstream checkout.
"""
from pathlib import Path
import os
import sys

sys.path.insert(0, str(Path.cwd()))
from mocap import train
import torch

if __name__ == "__main__":
    initial_reader = torch.load(os.environ["WARM_READER"], map_location="cpu", weights_only=True)
    src = Path(train.__file__).read_text()
    old = '    model = JointReader(len(names)).to(dev)'
    assert src.count(old) == 1 and src.count('base = [g["lr"] for g in opt.param_groups]') == 1
    src = src.replace(old, old + """
    assert names == initial_reader["names"]
    model.load_state_dict(initial_reader["state_dict"])
    del initial_reader["state_dict"]
    print("Initial garment", initial_reader["val"], flush=True)""")
    src = src.replace('base = [g["lr"] for g in opt.param_groups]', 'base = [1.e-5, .00035]')
    exec(compile(src, train.__file__, "exec"), {"__name__": "__main__", "initial_reader": initial_reader})
