#!/usr/bin/env python3
"""Makes the pictures from bonobos.svg. Needs macOS (for qlmanage) and `uv run --with pillow`."""

import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
ABOUT = HERE.parent / "firmware/components/Settings/assets/logo.c"
SIDE, RADIUS = 1024, 274


def main():
    with tempfile.TemporaryDirectory() as temp:
        subprocess.run(["qlmanage", "-t", "-s", str(SIDE), "-o", temp, HERE / "bonobos.svg"], check=True, capture_output=True)
        picture = Image.open(Path(temp) / "bonobos.svg.png").convert("RGBA")
    corners = Image.new("L", picture.size, 0)           # qlmanage draws on white
    ImageDraw.Draw(corners).rounded_rectangle((0, 0, SIDE - 1, SIDE - 1), RADIUS, fill=255)
    picture.putalpha(corners)
    picture.resize((512, 512), Image.LANCZOS).save(HERE / "bonobos.png")
    small = picture.resize((96, 96), Image.LANCZOS)
    data = b"".join(bytes((b, g, r, a)) for r, g, b, a in small.getdata())
    rows = ",\n    ".join(", ".join(f"0x{byte:02x}" for byte in data[i:i + 24]) for i in range(0, len(data), 24))
    ABOUT.write_text(f"""// Made by brand/make_icons.py
#include "lvgl.h"

static const LV_ATTRIBUTE_MEM_ALIGN uint8_t logo_map[] = {{
    {rows},
}};

const lv_image_dsc_t logo = {{
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_ARGB8888,
    .header.w = {small.width},
    .header.h = {small.height},
    .header.stride = {small.width * 4},
    .data_size = sizeof(logo_map),
    .data = logo_map,
}};
""")


main()
