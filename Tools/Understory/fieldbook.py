"""Nominal dimensions in metres. The long direction is local +X in game."""
from typing import NamedTuple


class Spec(NamedTuple):
    size: tuple
    grain: str
    wood: bool = False
    moss: bool = False
    cap: int = 4096


species = {
    "Gneiss": Spec((2.94, 1.89, 1.48), "AlpineDiffuse"),
    "Schist": Spec((4.08, 2.12, 1.45), "FaultDiffuse"),
    "NursePine": Spec((3.55, .904, .777), "PineDiffuse", wood=True),
    "Snag": Spec((1.46, 1.23, .88), "BarkDiffuse", wood=True),
    "FellMoss": Spec((1.35, 1.08, .681), "LedgeDiffuse", cap=2048),
    "Cushion": Spec((.672, .512, .16), "SwardDiffuse", moss=True, cap=2048),
    "BrookBed": Spec((1.41, .896, .241), "GravelDiffuse", cap=2048),
    "Birch": Spec((2.73, .492, .562), "BarkDiffuse", wood=True, cap=2048),
    "Bonnets": Spec((.256, .199, .236), "SwardDiffuse", cap=1024),
    "Spire": Spec((1.983, 1.892, 4.916), "PineDiffuse", wood=True),
    "Strata": Spec((5.683, 4.284, 4.954), "LedgeDiffuse"),
    "Riven": Spec((1.192, .632, .479), "FaultDiffuse", cap=2048),
    "Pinecone": Spec((.213, .171, .103), "BarkDiffuse", wood=True, cap=1024),
    "Sawcut": Spec((1.84, .367, .359), "PineDiffuse", wood=True, cap=2048),
    "Splitwood": Spec((1.316, .991, .642), "BarkDiffuse", wood=True, cap=2048),
    "Bolts": Spec((2.97, 1.021, .615), "PineDiffuse", wood=True, cap=2048),
    "Skerry": Spec((1.683, 1.279, .728), "AlpineDiffuse", cap=2048),
    "Torrent": Spec((2.264, 1.729, 1.032), "GravelDiffuse"),
    "Quartzite": Spec((1.41, .971, .643), "LedgeDiffuse", cap=2048),
    "Driftwood": Spec((2.616, .568, .654), "BarkDiffuse", wood=True, cap=2048),
    "Icecap": Spec((6.342, 5.333, 3.458), "AlpineDiffuse"),
    "Windthrow": Spec((2.783, 2.092, .683), "BarkDiffuse", wood=True),
    "Hollow": Spec((2.156, .993, .894), "BarkDiffuse", wood=True),
    "Fern": Spec((.73, .635, .372), "SwardDiffuse", cap=2048),
    "Wash": Spec((1.674, 1.289, .471), "AlpineDiffuse", cap=2048),
    "Cyclamen": Spec((.416, .384, .196), "SwardDiffuse", cap=2048),
    "Stacked": Spec((2.437, .403, .764), "GravelDiffuse"),
    "Coping": Spec((2.563, .416, .814), "LedgeDiffuse"),
    "Fieldwall": Spec((2.396, .447, .768), "AlpineDiffuse"),
    "Marble": Spec((1.183, .854, .583), "GravelDiffuse", cap=2048),
    "Flag": Spec((.503, .448, .769), "SwardDiffuse", cap=2048),
    "Caltha": Spec((.476, .392, .199), "SwardDiffuse", cap=2048),
    "Butterbur": Spec((1.127, .937, .604), "SwardDiffuse", cap=2048),
    "Gravel": Spec((1.944, 1.183, .146), "GravelDiffuse", cap=2048),
    "Moraine": Spec((2.3, 1.36, .56), "GravelDiffuse"),
    "Fluting": Spec((4.16, 3.25, 3.96), "LedgeDiffuse"),
    "Saxifrage": Spec((.40, .33, .22), "SwardDiffuse", cap=2048),
    "BogMoss": Spec((1.15, .60, .17), "SwardDiffuse", moss=True, cap=2048),
    "Willowherb": Spec((.75, .617, .96), "SwardDiffuse", cap=2048),
    "Rootbank": Spec((2.18, 1.04, .72), "BarkDiffuse", wood=True),
    "SnowBreak": Spec((4.596, 2.118, 1.463), "BarkDiffuse", wood=True),
    "WinterRose": Spec((.591, .451, .564), "SwardDiffuse", cap=2048),
    "StonePine": Spec((3.112, 2.571, 1.533), "BarkDiffuse", wood=True, cap=2048),
}

# The pier props use the same baking and grain maps but live on the
# constructed pier or animated boat. Do not scatter these onto terrain.
dock = {
    "Kingfisher": Spec((4.792, 1.778, 1.009), "BeechDiffuse", wood=True),
    "Piling": Spec((.359, .356, 1.45), "BarkDiffuse", wood=True, cap=2048),
    "Creel": Spec((.632, .448, .439), "BeechDiffuse", cap=2048),
    "Netting": Spec((1.037, .822, .416), "BarkDiffuse", cap=2048),
    "Hawser": Spec((.833, .731, .208), "PineDiffuse", cap=2048),
    "QuayCase": Spec((1.143, .811, .694), "BeechDiffuse", wood=True, cap=2048),
}

# Animals use the same detail and irradiance bake, and have their own
# moving materials. The bill points down the positive local X axis.
brood = {
    "Mallard": Spec((.623, .256, .335), "SwardDiffuse", cap=2048),
    "Duckling": Spec((.189, .108, .131), "SwardDiffuse", cap=2048),
}

# The chalet's small equipment has its own placements under the eaves.
winter = {
    "Toboggan": Spec((1.737, .681, .637), "BeechDiffuse", wood=True),
    "AshSkis": Spec((.383, .159, 1.979), "BeechDiffuse", wood=True),
}
# Non-interactive objects at the cottage. These sit on furniture.
table = {
    "Nook": Spec((1.333, .721, .362), "BeechDiffuse", cap=2048),
    "Redbreast": Spec((.514, .333, .329), "BeechDiffuse", cap=2048),
    "Edelweiss": Spec((.211, .166, .116), "BeechDiffuse", cap=1024),
}
all_props = {**species, **dock, **brood, **winter, **table}
