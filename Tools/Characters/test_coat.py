"""Check the same FBX weights used for real-time hand and sleeve clearance.

Run after refreshing Tools/Cloth/Forms. The optional --before folder holds
the previous bind meshes, with matching vertex and bone indices. It is useful
for catching accidental changes to weights outside the tailored panels.
"""

import argparse
import json
from pathlib import Path

import numpy as np
from coat_fit import NEIGHBOURS, arm, lower_garment

FORMS = Path(__file__).resolve().parents[1] / "Cloth" / "Forms"


def inspect(name, folder=FORMS, before=None):
    filename = name + "Bind.npz"
    with np.load(folder / filename) as rig:
        vertices, faces, weights = rig["v"], rig["faces"], rig["w"]
        names, rest = rig["labels"], rig["rest"]
    edges = np.concatenate([faces[:, [k, (k + 1) % 3]] for k in range(3)])
    blend, top = lower_garment(vertices, edges, dict(zip(names, rest)))
    sleeves = np.array([arm(s) for s in names])
    on_coat = blend >= 1. - 1.e-6
    if not np.isfinite(weights).all() or weights.min() < 0 or not np.allclose(
        weights.sum(1), 1., atol=1.e-6, rtol=0.
    ):
        raise ValueError(name + " invalid skin weights")
    if on_coat.sum() < 1000 or not sleeves.any():
        raise ValueError(name + " lost the waist or sleeve landmarks")
    pull = weights[:, sleeves].sum(1)
    # The round trip through the FBX importer converts to single precision.
    # Check deep inside the panel as well as the vicinity of the blend.
    if pull[on_coat].max() > .00001 or pull[blend == 0.].max() < .95:
        raise ValueError(name + " coat still lifts or the arms no longer move")
    result = {
        "vertices": int(on_coat.sum()),
        "armhole_m": round(float(top), 5),
        "max_sleeve_weight": round(float(pull[on_coat].max()), 7),
    }
    if before:
        with np.load(before / filename) as original:
            for key, data in (("v", vertices), ("faces", faces), ("labels", names), ("rest", rest)):
                if not np.array_equal(data, original[key]):
                    raise ValueError(f"{name} changed geometry or skeleton ({key})")
            old = original["w"]
        prev = old[:, sleeves].sum(1)
        if not np.allclose(weights[blend == 0.], old[blend == 0.], atol=.00001):
            raise ValueError(name + " altered weights outside the coat")
        if np.max(np.abs((1. - blend) * prev - pull)) > .002:
            raise ValueError(name + " altered the blend through the armpit")
        result["previous_max"] = round(float(prev[on_coat].max()), 5)
        result["reweighted"] = int(((prev - pull) > .00001).sum())
    return result


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--forms", type=Path, default=FORMS)
    cli.add_argument("--before", type=Path)
    args = cli.parse_args()
    print(json.dumps({name: inspect(name, args.forms, args.before) for name in NEIGHBOURS}, indent=2))
