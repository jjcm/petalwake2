"""Build the support surface of Lark's right glove for the hat return.

After regenerating LarkBind.npz, run this with the cloth test interpreter.
Store the extremal points of each segment with the weights used for skinning.
The game resolves the joints by digit and phalanx, independent of FBX order.
"""

from itertools import product
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parents[1] / "Source/Petalwake/FeltPalm.inl"


def bake():
    data = np.load(HERE / "LarkBind.npz")
    labels, mesh, weights = (data[k] for k in ("labels", "v", "w"))
    ordered = ["RightForeArm", "RightHand"] + [
        "RightHand" + finger + str(j)
        for finger in ("Thumb", "Index", "Middle", "Ring", "Pinky")
        for j in (1, 2, 3)
    ]
    mapped = np.array([list(labels).index(name) for name in ordered])
    if len(set(mapped)) != len(ordered):
        raise ValueError("Ambiguous glove joint")
    selected = set()
    directions = np.array(list(product((-1.0, 0.0, 1.0), repeat=3)))
    directions = directions[np.any(directions, axis=1)]
    for index in mapped[1:]:
        patch = np.flatnonzero(weights.argmax(axis=1) == index)
        if len(patch):
            chosen = np.argmax(mesh[patch] @ directions.T, axis=0)
            selected.update(patch[chosen].tolist())
    rows = ["// Generated from LarkBind.npz by Tools/Cloth/palm.py"]
    for v in sorted(selected):
        weight = weights[v, mapped]
        if abs(weight.sum() - 1) > 1.e-5 or np.count_nonzero(weight) > 4:
            raise ValueError(f"Unsupported skin weights at {v}")
        j = np.argsort(-weight)[:4]
        point = ", ".join(f"{x:.8f}f" for x in mesh[v])
        chain = ", ".join(map(str, j))
        bind = ", ".join(f"{x:.8f}f" for x in weight[j])
        rows.append(f"    {{{{{point}}}, {{{chain}}}, {{{bind}}}}},")
    OUTPUT.write_text("\n".join(rows) + "\n")
    print(f"Saved {len(selected)} glove landmarks in {OUTPUT.name}")


if __name__ == "__main__":
    bake()
