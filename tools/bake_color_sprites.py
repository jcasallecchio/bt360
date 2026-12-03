#!/usr/bin/env python3
"""Draw Blue360's own glossy A/B/X/Y buttons and Guide button, plus the CC0 controller drawing
(tools/icons/xbox360_gamepad_cc0.svg, Grumbel / Open Clip Art) into manager/ui_color_atlas.h."""
import os
import math
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
OUT_H    = os.path.normpath(os.path.join(BASE_DIR, "..", "manager", "ui_color_atlas.h"))
PREVIEW  = os.path.normpath(os.path.join(BASE_DIR, "..", "build", "color_sprites_preview.png"))
FONT     = os.path.join(BASE_DIR, "fonts", "selawkb.ttf")

PAD_SVG  = os.path.join(BASE_DIR, "icons", "xbox360_gamepad_cc0.svg")  # CC0 1.0, Open Clip Art user Grumbel

SPRITE_S = 64
SS       = 8                 # supersampling factor
BIG      = SPRITE_S * SS
COUNT    = 5
PAD_W    = 500               # controller drawing for the tester, below the sprite row
PAD_H    = 358               # 750.6 x 536.9 SVG scaled to 500 wide
SHEET_W  = 512
SHEET_H  = SPRITE_S + PAD_H  # 64 + 358


def circle_mask(r_frac, blur=0):
    m = Image.new("L", (BIG, BIG), 0)
    c = BIG / 2.0
    r = BIG * r_frac
    ImageDraw.Draw(m).ellipse((c - r, c - r, c + r, c + r), fill=255)
    return m.filter(ImageFilter.GaussianBlur(blur)) if blur else m


def radial(inner, outer, cx, cy, radius):
    """Radial gradient from inner colour at (cx, cy) to outer colour at `radius` (fractions of BIG)."""
    img = Image.new("RGB", (BIG, BIG))
    px = img.load()
    for y in range(BIG):
        for x in range(BIG):
            d = math.hypot(x / BIG - cx, y / BIG - cy) / radius
            t = min(1.0, d)
            px[x, y] = tuple(int(inner[i] + (outer[i] - inner[i]) * t) for i in range(3))
    return img


def gem(base, dark):
    """Round glossy button: darker rim, radial body, soft top highlight, light drop shadow."""
    out = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    shadow = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 120))
    out.paste(shadow, (0, int(BIG * 0.03)), circle_mask(0.44, BIG * 0.02))
    rim = Image.new("RGBA", (BIG, BIG), dark + (255,))
    out.alpha_composite(Image.composite(rim, Image.new("RGBA", (BIG, BIG)), circle_mask(0.44)))
    light = tuple(min(255, int(c * 1.25 + 30)) for c in base)
    body = radial(light, dark, 0.5, 0.62, 0.48).convert("RGBA")
    out.alpha_composite(Image.composite(body, Image.new("RGBA", (BIG, BIG)), circle_mask(0.405)))
    # Glass highlight: white ellipse on the upper half fading downwards
    hl = Image.new("L", (BIG, BIG), 0)
    ImageDraw.Draw(hl).ellipse((BIG * 0.2, BIG * 0.12, BIG * 0.8, BIG * 0.5), fill=150)
    grad = Image.linear_gradient("L").resize((BIG, BIG)).transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    hl = ImageChops.multiply(hl.filter(ImageFilter.GaussianBlur(BIG * 0.015)), grad)
    out.alpha_composite(Image.merge("RGBA", (Image.new("L", (BIG, BIG), 255),) * 3 + (hl,)))
    return out


def letter(img, ch):
    d = ImageDraw.Draw(img)
    font = ImageFont.truetype(FONT, int(34 * SS))
    bb = d.textbbox((0, 0), ch, font=font)
    tx = (BIG - (bb[2] - bb[0])) / 2 - bb[0]
    ty = (BIG - (bb[3] - bb[1])) / 2 - bb[1] - SS
    d.text((tx + SS, ty + 2 * SS), ch, font=font, fill=(0, 0, 0, 160))
    d.text((tx, ty), ch, font=font, fill=(255, 255, 255, 255))
    return img


def guide_button():
    """Silver dome with a green glow ring and a simple stylised X of two crossing curved strokes."""
    out = Image.new("RGBA", (BIG, BIG), (0, 0, 0, 0))
    glow = Image.new("RGBA", (BIG, BIG), (150, 230, 60, 255))
    out.alpha_composite(Image.composite(glow, Image.new("RGBA", (BIG, BIG)), circle_mask(0.47, BIG * 0.025)))
    ring = Image.new("RGBA", (BIG, BIG), (110, 200, 40, 255))
    out.alpha_composite(Image.composite(ring, Image.new("RGBA", (BIG, BIG)), circle_mask(0.43)))
    dome = radial((250, 252, 252), (130, 138, 145), 0.42, 0.35, 0.5).convert("RGBA")
    out.alpha_composite(Image.composite(dome, Image.new("RGBA", (BIG, BIG)), circle_mask(0.36)))
    # Two crossing strokes, each a quadratic curve bowing upward, meeting in the centre
    d = ImageDraw.Draw(out)
    w = int(BIG * 0.075)
    col = (55, 135, 25, 255)

    def curve(p0, p1, p2):
        pts = []
        for i in range(41):
            t = i / 40.0
            x = (1 - t) ** 2 * p0[0] + 2 * (1 - t) * t * p1[0] + t * t * p2[0]
            y = (1 - t) ** 2 * p0[1] + 2 * (1 - t) * t * p1[1] + t * t * p2[1]
            pts.append((x * BIG, y * BIG))
        d.line(pts, fill=col, width=w, joint="curve")
        for x, y in (pts[0], pts[-1]):
            d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=col)

    curve((0.32, 0.30), (0.52, 0.42), (0.66, 0.72))
    curve((0.68, 0.30), (0.48, 0.42), (0.34, 0.72))
    # Clip strokes to the dome
    a = ImageChops.multiply(out.getchannel("A"), circle_mask(0.47, BIG * 0.025).point(lambda v: 255 if v else 0))
    out.putalpha(a)
    return out


def finish(big):
    return big.resize((SPRITE_S, SPRITE_S), Image.Resampling.LANCZOS)


def pad_drawing():
    """Render the CC0 controller SVG at 2x with PyMuPDF, then downscale to PAD_W x PAD_H."""
    import pymupdf
    page = pymupdf.open(PAD_SVG)[0]
    pm = page.get_pixmap(alpha=True, matrix=pymupdf.Matrix(2, 2))
    img = Image.frombytes("RGBA", (pm.width, pm.height), pm.samples)
    return img.resize((PAD_W, PAD_H), Image.Resampling.LANCZOS)


def rle_compress(data):
    """Simple PackBits RLE over byte stream."""
    out = bytearray()
    n = len(data)
    i = 0
    while i < n:
        run = 1
        while i + run < n and run < 128 and data[i + run] == data[i]:
            run += 1
        if run >= 3:
            out.append(257 - run)
            out.append(data[i])
            i += run
        else:
            start = i
            lit = 0
            while i < n and lit < 128:
                r2 = 1
                while i + r2 < n and r2 < 3 and data[i + r2] == data[i]:
                    r2 += 1
                if r2 >= 3 and lit > 0:
                    break
                i += 1
                lit += 1
            out.append(lit - 1)
            out.extend(data[start:start + lit])
    return bytes(out)


def main():
    sprites = [
        finish(letter(gem((70, 170, 30), (25, 85, 10)), "A")),
        finish(letter(gem((215, 45, 35), (110, 15, 10)), "B")),
        finish(letter(gem((35, 110, 225), (10, 45, 120)), "X")),
        finish(letter(gem((240, 170, 20), (140, 85, 0)), "Y")),
        finish(guide_button()),
    ]

    sheet = Image.new("RGBA", (SHEET_W, SHEET_H), (0, 0, 0, 0))
    for i, sp in enumerate(sprites):
        sheet.paste(sp, (i * SPRITE_S, 0))
    sheet.paste(pad_drawing(), (0, SPRITE_S))

    os.makedirs(os.path.dirname(PREVIEW), exist_ok=True)
    sheet.save(PREVIEW)

    # Xbox 360 Big-Endian D3DFMT_LIN_A8R8G8B8 byte order: [A, R, G, B] per pixel
    raw = bytearray()
    px = sheet.load()
    for y in range(SHEET_H):
        for x in range(SHEET_W):
            r, g, b, a = px[x, y]
            raw.extend((a, r, g, b))

    comp = rle_compress(bytes(raw))
    print(f"Color sprite sheet {SHEET_W}x{SHEET_H}: raw={len(raw)} B -> RLE={len(comp)} B")

    lines = [
        "#ifndef BT360_UI_COLOR_ATLAS_H",
        "#define BT360_UI_COLOR_ATLAS_H",
        "#include <stdint.h>",
        "/* Generated by tools/bake_color_sprites.py: BT360's own drawn button sprites */",
        f"#define UI_COLOR_ATLAS_W    {SHEET_W}u",
        f"#define UI_COLOR_ATLAS_H    {SHEET_H}u",
        f"#define UI_COLOR_SPRITE_S   {SPRITE_S}u",
        "#define UI_SPRITE_A         0u",
        "#define UI_SPRITE_B         1u",
        "#define UI_SPRITE_X         2u",
        "#define UI_SPRITE_Y         3u",
        "#define UI_SPRITE_ORB       4u",
        "/* Controller drawing (CC0, Grumbel / Open Clip Art) at (0, UI_COLOR_SPRITE_S) */",
        f"#define UI_COLOR_PAD_W      {PAD_W}u",
        f"#define UI_COLOR_PAD_H      {PAD_H}u",
        f"#define UI_COLOR_RLE_SIZE   {len(comp)}u",
        "",
        f"static const uint8_t g_uiColorAtlasRle[{len(comp)}] = {{",
    ]
    for i in range(0, len(comp), 16):
        chunk = ", ".join(f"0x{b:02X}u" for b in comp[i:i + 16])
        lines.append("    " + chunk + ("," if i + 16 < len(comp) else ""))
    lines.append("};")
    lines.append("#endif")

    with open(OUT_H, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print(f"Wrote {OUT_H} (preview {PREVIEW})")


if __name__ == "__main__":
    main()
