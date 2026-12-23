#!/usr/bin/env python3
"""Makes the pictures from bonobos.svg. Needs macOS (for qlmanage) and `uv run --with pillow`."""

import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
ABOUT = HERE.parent / "firmware/components/Settings/assets/logo.c"
MARKET = HERE.parent / "firmware/components/market/assets/icon.c"
SPLASH = HERE.parent / "firmware/main/splash.rgb565"
SIDE, RADIUS = 1024, 274


def main():
    with tempfile.TemporaryDirectory() as temp:
        subprocess.run(["qlmanage", "-t", "-s", str(SIDE), "-o", temp, HERE / "bonobos.svg"], check=True, capture_output=True)
        picture = Image.open(Path(temp) / "bonobos.svg.png").convert("RGBA")
    corners = Image.new("L", picture.size, 0)           # qlmanage draws on white
    ImageDraw.Draw(corners).rounded_rectangle((0, 0, SIDE - 1, SIDE - 1), RADIUS, fill=255)
    picture.putalpha(corners)
    picture.resize((512, 512), Image.LANCZOS).save(HERE / "bonobos.png")
    write(ABOUT, "logo", picture.resize((96, 96), Image.LANCZOS))
    # For the start: on black, as RGB565, ready for the panel
    splash = Image.new("RGB", (200, 200))
    splash.paste(picture.resize(splash.size, Image.LANCZOS), mask=picture.resize(splash.size, Image.LANCZOS))
    SPLASH.write_bytes(b"".join(((r >> 3) << 11 | (g >> 2) << 5 | b >> 3).to_bytes(2, "little")
                                for r, g, b in splash.getdata()))
    write(MARKET, "img_app_market", market().resize((112, 112), Image.LANCZOS))


def market():
    """A shop with an awning, like the icons of the other apps"""
    side = 448
    shade = Image.new("RGB", (1, side))
    for y in range(side):
        shade.putpixel((0, y), tuple(round(a + (b - a) * y / side) for a, b in zip((92, 214, 156), (24, 138, 110))))
    mask = Image.new("L", (side, side), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, side - 1, side - 1), 120, fill=255)
    picture = Image.new("RGBA", (side, side))
    picture.paste(shade.resize((side, side)), (0, 0), mask)
    draw = ImageDraw.Draw(picture)
    white, green = (255, 255, 255, 255), (36, 152, 118, 255)
    draw.rounded_rectangle((126, 200, 322, 342), 18, fill=white)
    draw.rounded_rectangle((238, 250, 290, 344), 8, fill=green)
    draw.rounded_rectangle((156, 250, 212, 300), 8, fill=green)
    draw.polygon([(134, 108), (314, 108), (350, 196), (98, 196)], fill=white)
    for i in range(4):
        left = 98 + i * 63
        draw.ellipse((left, 164, left + 63, 228), fill=white if i % 2 else (205, 244, 226, 255))
    return picture


def write(path, name, picture):
    data = b"".join(bytes((b, g, r, a)) for r, g, b, a in picture.getdata())
    rows = ",\n    ".join(", ".join(f"0x{byte:02x}" for byte in data[i:i + 24]) for i in range(0, len(data), 24))
    path.write_text(f"""// Made by brand/make_icons.py
#include "lvgl.h"

static const LV_ATTRIBUTE_MEM_ALIGN uint8_t {name}_map[] = {{
    {rows},
}};

const lv_image_dsc_t {name} = {{
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_ARGB8888,
    .header.w = {picture.width},
    .header.h = {picture.height},
    .header.stride = {picture.width * 4},
    .data_size = sizeof({name}_map),
    .data = {name}_map,
}};
""")


main()
