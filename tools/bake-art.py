"""Convert the launcher art for the Xbox. Requires Pillow on the PC only.

    python3 tools/bake-art.py Background.png Logo.png

Writes images/background.rgb, images/logo.argb and images/titleimage.png. The
build copies the first two files to the ui folder as they are.
"""
import struct
import sys
from pathlib import Path

from PIL import Image

if len(sys.argv) != 3:
    raise SystemExit(__doc__)
images = Path(__file__).resolve().parents[1] / "images"

BACK = (1280, 720)
LOGO = (640, 328)     # keep both numbers in step with src/video.cpp

back = Image.open(sys.argv[1]).convert("RGB").resize(BACK, Image.LANCZOS)
(images / "background.rgb").write_bytes(back.tobytes())

# Remove the faint haze around the logo and make its body fully solid. Scale
# with color weighted by opacity, or the edges pick up a light fringe.
logo = Image.open(sys.argv[2]).convert("RGBA")
r, g, b, a = logo.split()
a = a.point([0 if v < 24 else 255 if v > 232 else (v - 24) * 255 // 208 for v in range(256)])
logo = Image.merge("RGBA", (r, g, b, a))
logo = logo.crop(a.getbbox())
scale = min((LOGO[0] - 2) / logo.width, (LOGO[1] - 2) / logo.height)
size = (round(logo.width * scale), round(logo.height * scale))
logo = logo.convert("RGBa").resize(size, Image.LANCZOS).convert("RGBA")
sheet = Image.new("RGBA", LOGO)
sheet.paste(logo, ((LOGO[0] - size[0]) // 2, (LOGO[1] - size[1]) // 2))
pixels = sheet.tobytes()
(images / "logo.argb").write_bytes(b"".join(
    struct.pack("<I", pixels[i + 3] << 24 | pixels[i] << 16 | pixels[i + 1] << 8 | pixels[i + 2])
    for i in range(0, len(pixels), 4)))

# Dashboard icon: the castle and moon with the logo across the lower half.
icon = back.crop((560, 0, 1280, 720)).resize((128, 128), Image.LANCZOS).convert("RGBA")
small = logo.resize((124, round(124 * logo.height / logo.width)), Image.LANCZOS)
icon.alpha_composite(small, (2, 126 - small.height))
icon.convert("RGB").save(images / "titleimage.png", optimize=True)
print("background", BACK, "logo", LOGO, "drawn at", size)
