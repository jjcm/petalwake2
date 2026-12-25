"""Single source of physical dimensions and intended usage. All units in metres."""
from typing import NamedTuple


class Profile(NamedTuple):
    source: str
    prop: str
    height: float
    width: bool = False
    carried: bool = False
    yaw: float = 0.


items = {
    "Trundle": Profile("Hunyuan", "FlowerCart", 2.82, width=True),
    "Bakehouse": Profile("Hunyuan", "BakersDoor", 2.65),
    "Homestead": Profile("Trellis", "BakersDoor", 2.65),
    "Postbox": Profile("Hunyuan", "Postbox", .926),
    "Satchel": Profile("Hunyuan", "Satchel", .459),
    "Cooper": Profile("Trellis", "Cooper", .821),
    "Mullion": Profile("Trellis", "Mullion", 1.604),
    "SeedPacket": Profile("Hunyuan", "SeedPacket", .504, carried=True),
    "HoneyPot": Profile("Hunyuan", "HoneyPot", .452, carried=True),
    "WoolMittens": Profile("Hunyuan", "WoolMittens", .38, carried=True),
    "LetterBundle": Profile("Hunyuan", "LetterBundle", .366, carried=True),
    "BakeryLoaf": Profile("Hunyuan", "BakeryLoaf", .566, carried=True),
    "HomeLetter": Profile("Hunyuan", "HomeLetter", .366, carried=True),
}
