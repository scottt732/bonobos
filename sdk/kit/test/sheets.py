#!/usr/bin/env python3
"""Puts what `sheets` drew next to each other. Needs Pillow: uv run --with pillow sheets.py <drawn> <pictures>"""
import sys
from collections import defaultdict
from pathlib import Path

from PIL import Image

GAP, COLUMNS, GROUND = 12, 3, (80, 85, 95)


def main():
    drawn, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    parts = defaultdict(dict)
    for path in drawn.glob("*.ppm"):
        name, skin = path.stem.rsplit(".", 1)
        picture = Image.open(path)
        parts[name][int(skin)] = picture.resize((picture.width * 3, picture.height * 3), Image.Resampling.NEAREST) if name == "tiny" else picture
    for name, by_skin in sorted(parts.items()):
        first = by_skin[0]
        columns = min(COLUMNS, len(by_skin))
        rows = -(-len(by_skin) // columns)
        sheet = Image.new("RGB", (columns * (first.width + GAP) + GAP, rows * (first.height + GAP) + GAP), GROUND)
        for i, (_, picture) in enumerate(sorted(by_skin.items())):
            sheet.paste(picture, (GAP + i % columns * (first.width + GAP), GAP + i // columns * (first.height + GAP)))
        sheet.quantize(128, dither=Image.Dither.NONE).save(out / f"{name}.png", optimize=True)


if __name__ == "__main__":
    main()
