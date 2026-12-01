"""Builds assets/game-plugins/Minimalus UI v2.1 - GWR Extension.zip.

Extends the Minimalus UI texture mod with textures it leaves in the stock Guild Wars look,
drawn in the same style: flat black at alpha 138 with a 1 px grey (168) hairline, no ornaments.

gMod reads a plain .zip whose entries are named GW.EXE_0x<crc32>.dds; on a hash that two packs
share the pack loaded first wins, so the launcher puts this pack in front of Minimalus.

  python scripts/make-minimalus-extension.py

Needs Pillow. Writes the .dds sources to assets/texmods/minimalus-gwr and the zip next to the
other bundled game plugins.
"""

import pathlib
import zipfile

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "assets" / "texmods" / "minimalus-gwr"
OUT = ROOT / "assets" / "game-plugins" / "Minimalus UI v2.1 - GWR Extension.zip"

FILL = (0, 0, 0, 138)        # Minimalus panel fill
LINE = (168, 168, 168, 138)  # Minimalus hairline
SS = 8                       # supersampling for anti-aliased corners


def rounded_tile(size, box, radius, fill=FILL, line=LINE, inner_line=None):
    """A Minimalus tile: filled rounded rectangle with a 1 px border, anti-aliased."""
    w, h = size
    big = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    x0, y0, x1, y1 = (v * SS for v in box)
    d.rounded_rectangle((x0, y0, x1 - 1, y1 - 1), radius * SS, fill=line)
    d.rounded_rectangle((x0 + SS, y0 + SS, x1 - 1 - SS, y1 - 1 - SS), (radius - 1) * SS, fill=fill)
    if inner_line:
        d.rounded_rectangle((x0 + 2 * SS, y0 + 2 * SS, x1 - 1 - 2 * SS, y1 - 1 - 2 * SS), (radius - 2) * SS, outline=inner_line, width=SS)
    return big.resize(size, Image.LANCZOS)


def weapon_slots():
    """0x25DC3519 (128x64): the oval behind each weapon set (F1-F4), two mirrored variants.

    Stock/Minimalus draw a tilted glass oval inside x 2..62, y 2..53 of each 64x64 half; the
    replacement keeps that footprint so the weapon icons stay centred on it.
    """
    tex = Image.new("RGBA", (128, 64), (0, 0, 0, 0))
    slot = rounded_tile((64, 64), (5, 3, 59, 53), radius=6)
    tex.alpha_composite(slot, (0, 0))
    tex.alpha_composite(slot, (64, 0))
    return tex


TEXTURES = {
    0x25DC3519: weapon_slots,
}


def main():
    SRC.mkdir(parents=True, exist_ok=True)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    names = []
    for crc, make in TEXTURES.items():
        name = f"GW.EXE_0x{crc:08X}.dds"
        make().save(SRC / name, format="DDS")  # uncompressed A8R8G8B8
        names.append(name)
    with zipfile.ZipFile(OUT, "w", zipfile.ZIP_DEFLATED) as z:
        for name in names:
            z.write(SRC / name, name)
    print(f"{OUT.name}: {len(names)} texture(s)")


if __name__ == "__main__":
    main()
