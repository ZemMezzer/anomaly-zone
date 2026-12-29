"""Build an isolated DX11 preview override from the resources overlay/gamedata folder.

Run with the matching engine and -surge_preview. The console variable
r4_surge_preview_time scrubs the 35 second effect, e.g. 23.12 for the hero
frame. The live game is driven by surge_manager and needs no launch flag.
For an older resource tree, use the standalone shader snapshot.
"""
from argparse import ArgumentParser
from pathlib import Path


def build(source: Path, destination: Path):
    folder = Path("shaders/r3")
    if (source / folder / "nomads_surge.h").exists():
        for name in ("nomads_surge.h", "combine_2_naa.ps", "combine_2_aa.ps"):
            target = destination / folder / name
            target.parent.mkdir(parents=True, exist_ok=True)
            with target.open("xb") as output:
                output.write((source / folder / name).read_bytes())
        return

    shader = folder / "combine_2_naa.ps"
    text = (source / shader).read_text(encoding="latin1")
    include = '#include "hdr10.h"'
    output = 'res.Color = float4(img,1.0);'
    if text.count(include) != 1 or text.count(output) != 1:
        raise ValueError("Unexpected combine shader layout")
    effect = Path(__file__).with_name("surge-v2.hlsl").read_text(encoding="ascii")
    text = text.replace(include, include + chr(10) + effect)
    text = text.replace(output, "res.Color = float4(stormScene(img,I.HPos.xy,depth),1.0);")
    target = destination / shader
    target.parent.mkdir(parents=True, exist_ok=True)
    with target.open("x", encoding="latin1", newline="") as f:
        f.write(text)


if __name__ == "__main__":
    args = ArgumentParser(description=__doc__)
    args.add_argument("gamedata", type=Path)
    args.add_argument("preview_gamedata", type=Path)
    params = args.parse_args()
    build(params.gamedata, params.preview_gamedata)
