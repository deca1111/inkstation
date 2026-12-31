# Draws Noto Sans at the sizes of the screen and writes include/fonts.h, in the
# format of Adafruit GFX. Run it again only to change a size or the characters:
#   python scripts/make_fonts.py <folder with NotoSans-Bold.ttf>
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont  # pip install pillow

DIGITS = "0123456789,-"
TEXT = "".join(map(chr, range(0x20, 0x7F))) + "°ÉÛàâçèéêîôùû"  # one byte each in Latin-1

FONTS = [  # name, file, size in pixels, characters
    ("NotoHuge", "NotoSans-Bold.ttf", 66, DIGITS),
    ("NotoValue", "NotoSans-Bold.ttf", 28, DIGITS + "%"),
    ("NotoTitle", "NotoSans-Bold.ttf", 20, TEXT),
    ("NotoSmall", "NotoSans-Bold.ttf", 15, TEXT),  # bold: 1 px strokes are too thin to read
]


def convert(name, path, size, chars):
    # Big digits: drawn 8 times larger, then reduced, for smooth curves. Small text:
    # drawn directly, the hints of the font keep the strokes even.
    scale = 8 if size > 24 else 1
    font = ImageFont.truetype(str(path), size * scale)
    first, last = min(map(ord, chars)), max(map(ord, chars))
    data, glyphs = [], []
    for code in range(first, last + 1):
        if chr(code) not in chars:
            glyphs.append((0, 0, 0, 0, 0, 0))
            continue
        # Drawn in pure black and white, 100 px from the left, on the line y = 100
        image = Image.new("1", (200 * scale, 130 * scale))
        draw = ImageDraw.Draw(image)
        draw.text((100 * scale, 100 * scale), chr(code), font=font, fill=1, anchor="ls")
        if scale > 1:
            image = image.convert("L").resize((200, 130), Image.BOX).point(lambda v: 255 * (v > 127), "1")
        advance = round(font.getlength(chr(code)) / scale)
        left, top, right, bottom = image.getbbox() or (100, 100, 100, 100)
        w, h = right - left, bottom - top
        glyphs.append((len(data), w, h, advance, left - 100, top - 100))
        bits = [1 if image.getpixel((x, y)) else 0 for y in range(top, bottom) for x in range(left, right)]
        bits += [0] * (-len(bits) % 8)
        data += [int("".join(map(str, bits[i:i + 8])), 2) for i in range(0, len(bits), 8)]

    out = [f"const uint8_t {name}Bitmaps[] PROGMEM = {{"]
    out += ["  " + ", ".join(f"0x{b:02X}" for b in data[i:i + 16]) + "," for i in range(0, len(data), 16)]
    out += ["};", f"const GFXglyph {name}Glyphs[] PROGMEM = {{"]
    out += ["  {" + ", ".join(map(str, g)) + "}," + (f"  // 0x{first + i:02X}" if g[3] else "") for i, g in enumerate(glyphs)]
    line = sum(font.getmetrics()) // scale
    out += ["};", f"const GFXfont {name} PROGMEM = {{(uint8_t*){name}Bitmaps, (GFXglyph*){name}Glyphs, "
            f"0x{first:02X}, 0x{last:02X}, {line}}};", ""]
    print(f"{name}: {len(data) + 8 * len(glyphs)} bytes")
    return out


folder = Path(sys.argv[1])
lines = ["// Made by scripts/make_fonts.py: do not edit by hand.",
         "// Noto Sans, Copyright 2022 The Noto Project Authors, SIL Open Font License 1.1",
         "// (https://openfontlicense.org). Texts are in Latin-1: \"\\xB0\" is the degree sign.",
         "#pragma once", "#include <Adafruit_GFX.h>", ""]
for name, file, size, chars in FONTS:
    lines += convert(name, folder / file, size, chars)
(Path(__file__).parent.parent / "include" / "fonts.h").write_text("\n".join(lines), encoding="utf-8")
