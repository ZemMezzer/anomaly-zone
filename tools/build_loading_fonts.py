"""Build local X-Ray CP1251 glyph atlases from Windows Bahnschrift (Pillow)."""
import os
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def build(folder, height, bold=False):
    font = ImageFont.truetype(str(Path(os.environ["WINDIR"]) / "Fonts/bahnschrift.ttf"),
                              round(height * .81))
    if bold:
        font.set_variation_by_name("Bold")
    elif height not in (30, 36, 48, 72):
        font.set_variation_by_name("SemiBold")
    atlas = Image.new("L", (1024 if height <= 48 else 2048, 16 * (height + 4)))
    draw = ImageDraw.Draw(atlas)
    coords = ["[symbol_coords]", f"height = {height}"]
    for i in range(256):
        ch = bytes([i]).decode("cp1251", errors="replace")
        if not ch.isprintable() or ch == "\ufffd":
            ch = " "
        left, _, right, _ = font.getbbox(ch)
        width = max(round(font.getlength(ch)), right) - min(0, left)
        x = i % 16 * (atlas.width // 16) + 2
        y = i // 16 * (height + 4) + 2
        assert width + 4 <= atlas.width // 16
        draw.text((x - min(0, left), y + round(height * .76)), ch,
                  font=font, anchor="ls", fill=255)
        coords.append(f"{i:03} = {x}, {y}, {x + width}")
    texture = Image.new("RGBA", atlas.size, "white")
    texture.putalpha(atlas)
    target = folder / f"bahnschrift_{'bold_' if bold else ''}{height}"
    texture.save(target.with_suffix(".dds"))
    target.with_suffix(".ini").write_text("\n".join(coords) + "\n", encoding="ascii")


if __name__ == "__main__":
    output = Path(sys.argv[1])
    output.mkdir(parents=True, exist_ok=True)
    for size in (14, 16, 18, 20, 22, 24, 26, 30, 36, 42, 48, 60, 72):
        build(output, size)
        build(output, size, bold=True)

