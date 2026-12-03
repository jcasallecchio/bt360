#!/usr/bin/env python3
"""
Offline asset baker for BT360 Manager (Xbox 360 native 1280x720 Metro/Guide UI).
Generates manager/ui_atlas.h containing:
  - 4 Selawik faces (open Segoe UI metric-compatible font, SIL OFL 1.1, tools/fonts/Selawik_OFL.txt)
  - Spanish/Latin UTF-8 coverage + pairwise kerning table
  - 21 2x-supersampled crisp vector icons (Xbox Ring-of-Light Q1-Q4, face buttons, gamepad, audio, battery, BT, etc.)
  - PackBits-RLE compressed 512x512 A8 alpha atlas
"""

import math
import os
import re
import struct
from PIL import Image, ImageChops, ImageDraw, ImageFont

FONTS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts")

ATLAS_W = 512
ATLAS_H = 2048  # 512x2048 A8: room for the 500x320 controller drawing layers

FONTS = [
    ("UI_FONT_PIVOT",   os.path.join(FONTS_DIR, "selawksl.ttf"), 28),
    ("UI_FONT_TITLE",   os.path.join(FONTS_DIR, "selawk.ttf"), 22),
    ("UI_FONT_BODY",    os.path.join(FONTS_DIR, "selawk.ttf"), 18),
    ("UI_FONT_CAPTION", os.path.join(FONTS_DIR, "selawksb.ttf"), 14),
]

ASCII_CHARS = [chr(c) for c in range(0x20, 0x7F)]
EXTRA_CHARS = [
    "\u00E1", "\u00E9", "\u00ED", "\u00F3", "\u00FA", "\u00F1",  # aeioun acute/tilde lower
    "\u00C1", "\u00C9", "\u00CD", "\u00D3", "\u00DA", "\u00D1",  # AEIOUN upper
    "\u00FC", "\u00DC", "\u00BF", "\u00A1", "\u00B0", "\u2022",  # uU umlaut, inv ?!, deg, bullet
    "\u2194", "\u00D7",                                          # <->, times
    # Portuguese (appended: indices 115.. must stay in sync with decode_glyph() in manager/ui_d3d9.c)
    "\u00E3", "\u00F5", "\u00E7", "\u00E2", "\u00EA", "\u00F4", "\u00E0",
    "\u00C3", "\u00D5", "\u00C7", "\u00C2", "\u00CA", "\u00D4", "\u00C0",
]
ALL_CHARS = ASCII_CHARS + EXTRA_CHARS

KERN_PAIRS_TO_CHECK = [
    "AV", "AW", "AT", "AY", "Va", "Ve", "Vo", "VA", "To", "Tr", "Ta", "Te", "Tu",
    "Yo", "Ya", "Ye", "LT", "RT", "LB", "RB", "PA", "Po", "Pe", "Pa", "Wa", "We",
    "Wo", "Fe", "Fa", "Fo", "F.", "P.", "V.", "T.", "Y.", "L.", "DI", "ID", "AU",
    "UA", "IN", "MA", "AN", "CA", "CO", "AC", "TE", "TI", "LA", "LO", "LV", "KO",
]

def packbits_rle(data: bytes) -> bytes:
    out = bytearray()
    n = len(data)
    i = 0
    while i < n:
        # Check for run of >= 3 identical bytes
        run = 1
        while i + run < n and run < 130 and data[i + run] == data[i]:
            run += 1
        if run >= 3:
            out.append(0x80 | (run - 3))
            out.append(data[i])
            i += run
        else:
            lit_start = i
            lit_len = 0
            while i < n and lit_len < 128:
                r = 1
                while i + r < n and r < 3 and data[i + r] == data[i]:
                    r += 1
                if r >= 3 and lit_len > 0:
                    break
                i += 1
                lit_len += 1
            out.append(lit_len - 1)
            out.extend(data[lit_start:lit_start + lit_len])
    return bytes(out)

def draw_aa_icon(size, fn):
    s = size * 4
    img = Image.new("L", (s, s), 0)
    d = ImageDraw.Draw(img)
    fn(d, s)
    return img.resize((size, size), Image.Resampling.LANCZOS)

def _arc_to_points(x1, y1, rx, ry, phi_deg, fa, fs, x2, y2, steps=24):
    if rx == 0 or ry == 0:
        return [(x2, y2)]
    rx, ry = abs(rx), abs(ry)
    phi = math.radians(phi_deg % 360.0)
    cp, sp = math.cos(phi), math.sin(phi)
    dx2, dy2 = (x1 - x2) * 0.5, (y1 - y2) * 0.5
    x1p = cp * dx2 + sp * dy2
    y1p = -sp * dx2 + cp * dy2
    lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry)
    if lam > 1.0:
        s_lam = math.sqrt(lam)
        rx *= s_lam
        ry *= s_lam
    num = max(0.0, rx*rx*ry*ry - rx*rx*y1p*y1p - ry*ry*x1p*x1p)
    den = rx*rx*y1p*y1p + ry*ry*x1p*x1p
    coef = math.sqrt(num / den) if den > 1e-12 else 0.0
    if fa == fs:
        coef = -coef
    cxp = coef * (rx * y1p / ry)
    cyp = coef * (-ry * x1p / rx)
    cx = cp * cxp - sp * cyp + (x1 + x2) * 0.5
    cy = sp * cxp + cp * cyp + (y1 + y2) * 0.5

    def vec_angle(ux, uy, vx, vy):
        dot = ux * vx + uy * vy
        mag = math.hypot(ux, uy) * math.hypot(vx, vy)
        ang = math.acos(max(-1.0, min(1.0, dot / mag))) if mag > 1e-12 else 0.0
        return -ang if (ux * vy - uy * vx) < 0 else ang

    vx1, vy1 = (x1p - cxp) / rx, (y1p - cyp) / ry
    vx2, vy2 = (-x1p - cxp) / rx, (-y1p - cyp) / ry
    t1 = vec_angle(1.0, 0.0, vx1, vy1)
    dt = vec_angle(vx1, vy1, vx2, vy2)
    if not fs and dt > 0:
        dt -= 2.0 * math.pi
    elif fs and dt < 0:
        dt += 2.0 * math.pi

    pts = []
    for k in range(1, steps + 1):
        t = t1 + dt * (k / steps)
        ct, st = math.cos(t), math.sin(t)
        px = cp * (rx * ct) - sp * (ry * st) + cx
        py = sp * (rx * ct) + cp * (ry * st) + cy
        pts.append((px, py))
    return pts

def rasterize_svg_icon(svg_path, out_size):
    with open(svg_path, "r", encoding="utf-8") as f:
        svg_text = f.read()
    m = re.search(r'\bd="([^"]+)"', svg_text)
    if not m:
        raise RuntimeError(f"No path d= found in {svg_path}")
    s = out_size * 8
    scale = (s * 0.90) / 24.0
    off = s * 0.05
    canvas = _fill_evenodd(svg_path_subpaths(m.group(1)), s, s, scale, off)
    return canvas.resize((out_size, out_size), Image.Resampling.LANCZOS)

def _fill_evenodd(subpaths, w, h, scale, off):
    canvas = Image.new("L", (w, h), 0)
    for sp in subpaths:
        if len(sp) < 3:
            continue
        layer = Image.new("L", (w, h), 0)
        dr = ImageDraw.Draw(layer)
        dr.polygon([(off + px * scale, off + py * scale) for px, py in sp], fill=255)
        canvas = ImageChops.difference(canvas, layer)
    return canvas

def svg_path_subpaths(d_str):
    tokens = re.findall(r'[MmLlHhVvCcSsQqAaZz]|[-+]?(?:\d*\.\d+|\d+)(?:[eE][-+]?\d+)?', d_str)
    subpaths = []
    cur_pts = []
    x = y = sx = sy = 0.0
    prev_c2x = prev_c2y = 0.0
    prev_cmd = ''
    idx = 0
    cmd = ''

    def next_f():
        nonlocal idx
        v = float(tokens[idx])
        idx += 1
        return v

    def next_flag():
        nonlocal idx
        t = tokens[idx]
        flag = int(t[0])
        if len(t) > 1:
            tokens[idx] = t[1:]
        else:
            idx += 1
        return flag

    while idx < len(tokens):
        if tokens[idx].isalpha():
            cmd = tokens[idx]
            idx += 1
            if cmd in ('Z', 'z'):
                if cur_pts:
                    subpaths.append(cur_pts)
                    cur_pts = []
                x, y = sx, sy
                prev_cmd = cmd
                continue
        if cmd in ('M', 'm'):
            nx, ny = next_f(), next_f()
            if cmd == 'm':
                nx += x; ny += y
            if cur_pts:
                subpaths.append(cur_pts)
            x, y = nx, ny
            sx, sy = x, y
            cur_pts = [(x, y)]
            cmd = 'L' if cmd == 'M' else 'l'
        elif cmd in ('L', 'l'):
            nx, ny = next_f(), next_f()
            if cmd == 'l':
                nx += x; ny += y
            x, y = nx, ny
            cur_pts.append((x, y))
        elif cmd in ('H', 'h'):
            nx = next_f()
            if cmd == 'h':
                nx += x
            x = nx
            cur_pts.append((x, y))
        elif cmd in ('V', 'v'):
            ny = next_f()
            if cmd == 'v':
                ny += y
            y = ny
            cur_pts.append((x, y))
        elif cmd in ('C', 'c'):
            x1, y1, x2, y2, nx, ny = next_f(), next_f(), next_f(), next_f(), next_f(), next_f()
            if cmd == 'c':
                x1 += x; y1 += y; x2 += x; y2 += y; nx += x; ny += y
            for k in range(1, 17):
                t = k / 16.0
                mt = 1.0 - t
                px = mt*mt*mt*x + 3*mt*mt*t*x1 + 3*mt*t*t*x2 + t*t*t*nx
                py = mt*mt*mt*y + 3*mt*mt*t*y1 + 3*mt*t*t*y2 + t*t*t*ny
                cur_pts.append((px, py))
            prev_c2x, prev_c2y = x2, y2
            x, y = nx, ny
        elif cmd in ('S', 's'):
            if prev_cmd in ('C', 'c', 'S', 's'):
                x1, y1 = 2*x - prev_c2x, 2*y - prev_c2y
            else:
                x1, y1 = x, y
            x2, y2, nx, ny = next_f(), next_f(), next_f(), next_f()
            if cmd == 's':
                x2 += x; y2 += y; nx += x; ny += y
            for k in range(1, 17):
                t = k / 16.0
                mt = 1.0 - t
                px = mt*mt*mt*x + 3*mt*mt*t*x1 + 3*mt*t*t*x2 + t*t*t*nx
                py = mt*mt*mt*y + 3*mt*mt*t*y1 + 3*mt*t*t*y2 + t*t*t*ny
                cur_pts.append((px, py))
            prev_c2x, prev_c2y = x2, y2
            x, y = nx, ny
        elif cmd in ('A', 'a'):
            rx, ry, rot = next_f(), next_f(), next_f()
            fa, fs = next_flag(), next_flag()
            nx, ny = next_f(), next_f()
            if cmd == 'a':
                nx += x; ny += y
            cur_pts.extend(_arc_to_points(x, y, rx, ry, rot, fa, fs, nx, ny, 24))
            x, y = nx, ny
        elif cmd in ('Q', 'q'):
            x1, y1, nx, ny = next_f(), next_f(), next_f(), next_f()
            if cmd == 'q':
                x1 += x; y1 += y; nx += x; ny += y
            for k in range(1, 13):
                t = k / 12.0
                mt = 1.0 - t
                cur_pts.append((mt*mt*x + 2*mt*t*x1 + t*t*nx, mt*mt*y + 2*mt*t*y1 + t*t*ny))
            x, y = nx, ny
        else:
            break
        prev_cmd = cmd
    if cur_pts:
        subpaths.append(cur_pts)
    return subpaths

def build_icons():
    icons = []

    # 0: RoL outer subtle ring (48x48)
    def icon_rol_ring(d, s):
        m = s * 0.08
        d.ellipse([m, m, s - m, s - m], outline=90, width=int(s * 0.04))
        m2 = s * 0.30
        d.ellipse([m2, m2, s - m2, s - m2], fill=130)
    icons.append(("UI_ICON_ROL_RING", 48, 48, draw_aa_icon(48, icon_rol_ring)))

    # 1..4: RoL Q1 (Top-Left), Q2 (Top-Right), Q3 (Bottom-Left), Q4 (Bottom-Right)
    # PIL pieslice angles: 0=3oclock, 90=6oclock, 180=9oclock, 270=12oclock
    q_angles = [
        ("UI_ICON_ROL_Q1", 187, 263), # Top-Left (Player 1)
        ("UI_ICON_ROL_Q2", 277, 353), # Top-Right (Player 2)
        ("UI_ICON_ROL_Q3",  97, 173), # Bottom-Left (Player 3)
        ("UI_ICON_ROL_Q4",   7,  83), # Bottom-Right (Player 4)
    ]
    for name, a0, a1 in q_angles:
        def make_q(ang0=a0, ang1=a1):
            def _fn(d, s):
                m = s * 0.08
                d.pieslice([m, m, s - m, s - m], ang0, ang1, fill=255)
                c = s * 0.28
                d.ellipse([c, c, s - c, s - c], fill=0)
            return draw_aa_icon(48, _fn)
        icons.append((name, 48, 48, make_q()))

    # 5..7: Xbox 360 Glossy Button Layers (32x32)
    def icon_btn_base(d, s):
        m = s * 0.06
        d.ellipse([m, m, s - m, s - m], fill=255)
    icons.append(("UI_ICON_BTN_BASE", 32, 32, draw_aa_icon(32, icon_btn_base)))

    def icon_btn_gloss(d, s):
        d.ellipse([s * 0.16, s * 0.10, s * 0.84, s * 0.56], fill=215)
        d.ellipse([s * 0.14, s * 0.30, s * 0.86, s * 0.86], fill=0)
    icons.append(("UI_ICON_BTN_GLOSS", 32, 32, draw_aa_icon(32, icon_btn_gloss)))

    def icon_btn_rim(d, s):
        m = s * 0.04
        d.ellipse([m, m, s - m, s - m], outline=255, width=int(s * 0.10))
    icons.append(("UI_ICON_BTN_RIM", 32, 32, draw_aa_icon(32, icon_btn_rim)))

    # 8..26: Real crisp open-source SVGs from Material Design Icons & Simple Icons
    base_dir   = os.path.dirname(os.path.abspath(__file__))
    icons_dir  = os.path.join(base_dir, "icons")
    assets_dir = os.path.join(base_dir, "icons")  # Material Design Icons (Apache 2.0)

    icons.append(("UI_ICON_GAMEPAD",      44, 44, rasterize_svg_icon(os.path.join(assets_dir, "mdi_gamepad.svg"),    44)))
    icons.append(("UI_ICON_HEADPHONES",   44, 44, rasterize_svg_icon(os.path.join(assets_dir, "mdi_headphones.svg"), 44)))
    icons.append(("UI_ICON_SPEAKER",      36, 36, rasterize_svg_icon(os.path.join(assets_dir, "mdi_speaker.svg"),    36)))
    icons.append(("UI_ICON_MUTE",         36, 36, rasterize_svg_icon(os.path.join(assets_dir, "mdi_mute.svg"),       36)))
    icons.append(("UI_ICON_BLUETOOTH",    44, 44, rasterize_svg_icon(os.path.join(assets_dir, "mdi_bluetooth.svg"),  44)))

    # 13: USB (36x36)
    def icon_usb(d, s):
        w = int(s*0.075)
        d.line([(s*0.50, s*0.16), (s*0.50, s*0.78)], fill=255, width=w)
        d.polygon([(s*0.50, s*0.10), (s*0.38, s*0.26), (s*0.62, s*0.26)], fill=255)
        d.ellipse([s*0.38, s*0.72, s*0.62, s*0.92], fill=255)
        d.line([(s*0.50, s*0.60), (s*0.24, s*0.42), (s*0.24, s*0.30)], fill=255, width=w)
        d.ellipse([s*0.16, s*0.22, s*0.32, s*0.38], fill=255)
        d.line([(s*0.50, s*0.54), (s*0.76, s*0.38), (s*0.76, s*0.26)], fill=255, width=w)
        d.rectangle([s*0.68, s*0.20, s*0.84, s*0.34], fill=255)
    icons.append(("UI_ICON_USB", 36, 36, draw_aa_icon(36, icon_usb)))

    # 14: Rumble waves (36x36)
    def icon_rumble(d, s):
        d.rounded_rectangle([s*0.32, s*0.24, s*0.68, s*0.76], radius=s*0.08, fill=255)
        w = int(s*0.075)
        d.arc([s*0.08, s*0.22, s*0.40, s*0.78], 115, 245, fill=255, width=w)
        d.arc([s*0.60, s*0.22, s*0.92, s*0.78], 295,  65, fill=255, width=w)
    icons.append(("UI_ICON_RUMBLE", 36, 36, draw_aa_icon(36, icon_rumble)))

    icons.append(("UI_ICON_SLIDERS",      36, 36, rasterize_svg_icon(os.path.join(assets_dir, "mdi_sliders.svg"),    36)))
    icons.append(("UI_ICON_SEARCH",       36, 36, rasterize_svg_icon(os.path.join(assets_dir, "mdi_search.svg"),     36)))

    # 17: Battery outline (28x16)
    def draw_batt():
        sw, sh = 28*4, 16*4
        img = Image.new("L", (sw, sh), 0)
        d = ImageDraw.Draw(img)
        d.rectangle([4, 8, sw-18, sh-8], outline=255, width=8)
        d.rectangle([sw-18, 22, sw-6, sh-22], fill=255)
        return img.resize((28, 16), Image.Resampling.LANCZOS)
    icons.append(("UI_ICON_BATT", 28, 16, draw_batt()))

    # 18: Bolt (16x20)
    def draw_bolt():
        sw, sh = 16*4, 20*4
        img = Image.new("L", (sw, sh), 0)
        d = ImageDraw.Draw(img)
        d.polygon([(sw*0.58, sh*0.06), (sw*0.18, sh*0.54), (sw*0.48, sh*0.54),
                   (sw*0.38, sh*0.94), (sw*0.84, sh*0.44), (sw*0.52, sh*0.44)], fill=255)
        return img.resize((16, 20), Image.Resampling.LANCZOS)
    icons.append(("UI_ICON_BOLT", 16, 20, draw_bolt()))

    icons.append(("UI_ICON_CHECK",        32, 32, rasterize_svg_icon(os.path.join(assets_dir, "mdi_check.svg"),      32)))
    icons.append(("UI_ICON_WARN",         32, 32, rasterize_svg_icon(os.path.join(assets_dir, "mdi_warn.svg"),       32)))

    # 21..23: Official Brand Logos (Simple Icons SVGs)
    icons.append(("UI_ICON_PAD_XBOX",     44, 44, rasterize_svg_icon(os.path.join(icons_dir,  "xbox.svg"),           44)))
    icons.append(("UI_ICON_PAD_PS",       44, 44, rasterize_svg_icon(os.path.join(icons_dir,  "playstation.svg"),    44)))
    icons.append(("UI_ICON_PAD_NINTENDO", 44, 44, rasterize_svg_icon(os.path.join(icons_dir,  "nintendoswitch.svg"), 44)))
    icons.append(("UI_ICON_EARBUDS",      44, 44, rasterize_svg_icon(os.path.join(assets_dir, "mdi_earbuds.svg"),    44)))
    icons.append(("UI_ICON_SETTINGS",     44, 44, rasterize_svg_icon(os.path.join(assets_dir, "mdi_settings.svg"),   44)))
    icons.append(("UI_ICON_EXIT",         36, 36, rasterize_svg_icon(os.path.join(assets_dir, "mdi_exit.svg"),       36)))

    # 27: QR code to the project page (About screen). 255 = dark module; drawn on a white square at runtime.
    import segno
    qr = segno.make("https://github.com/sebastian09781/bt360", error="m", boost_error=False)
    mod = 4
    qn = qr.symbol_size(scale=1, border=4)[0]
    qimg = Image.new("L", (qn * mod, qn * mod), 0)
    qd = ImageDraw.Draw(qimg)
    for y, row in enumerate(qr.matrix_iter(scale=1, border=4)):
        for x, dark in enumerate(row):
            if dark:
                qd.rectangle((x * mod, y * mod, x * mod + mod - 1, y * mod + mod - 1), fill=255)
    icons.append(("UI_ICON_QR_GITHUB", qimg.width, qimg.height, qimg))

    return icons

def main():
    atlas = Image.new("L", (ATLAS_W, ATLAS_H), 0)
    pad = 2
    cx = pad
    cy = pad
    shelf_h = 0

    def place_bitmap(bmp: Image.Image):
        nonlocal cx, cy, shelf_h
        w, h = bmp.size
        if cx + w + pad > ATLAS_W:
            cx = pad
            cy += shelf_h + pad
            shelf_h = 0
        if cy + h + pad > ATLAS_H:
            raise RuntimeError(f"Atlas overflow at ({cx},{cy}) placing {w}x{h}!")
        atlas.paste(bmp, (cx, cy))
        rx, ry = cx, cy
        cx += w + pad
        if h > shelf_h:
            shelf_h = h
        return rx, ry, w, h

    font_metrics = []
    glyph_rows = []
    kern_entries = []

    for f_idx, (f_name, ttf_path, px_size) in enumerate(FONTS):
        font = ImageFont.truetype(ttf_path, px_size)
        ascent, descent = font.getmetrics()
        line_h = ascent + descent

        row_glyphs = []
        for ch in ALL_CHARS:
            adv = int(round(font.getlength(ch)))
            if adv < 1:
                adv = max(2, px_size // 3)
            # Render onto generous scratch canvas around baseline y = ascent + 4
            cw = max(adv + 20, px_size + 20)
            ch_h = ascent + descent + 16
            base_y = ascent + 6
            tmp = Image.new("L", (cw, ch_h), 0)
            dr = ImageDraw.Draw(tmp)
            dr.text((6, base_y), ch, font=font, fill=255, anchor="ls")
            bbox = tmp.getbbox()
            if bbox is None:
                row_glyphs.append((0, 0, 0, 0, 0, 0, min(255, adv)))
            else:
                x0, y0, x1, y1 = bbox
                crop = tmp.crop(bbox)
                ax, ay, gw, gh = place_bitmap(crop)
                bx = max(-127, min(127, x0 - 6))
                by = max(-127, min(127, y0 - base_y))
                row_glyphs.append((ax, ay, gw, gh, bx, by, min(255, adv)))
        glyph_rows.append(row_glyphs)

        # Compute non-zero kerning pairs
        char_to_idx = {ch: i for i, ch in enumerate(ALL_CHARS)}
        k_start = len(kern_entries)
        for pair in KERN_PAIRS_TO_CHECK:
            a, b = pair[0], pair[1]
            if a in char_to_idx and b in char_to_idx:
                w_pair = font.getlength(a + b)
                w_sep  = font.getlength(a) + font.getlength(b)
                dk = int(round(w_pair - w_sep))
                if dk != 0:
                    kern_entries.append((f_idx, char_to_idx[a], char_to_idx[b], max(-16, min(16, dk))))
        k_count = len(kern_entries) - k_start
        font_metrics.append((f_name, ascent, line_h, k_start, k_count))

    # Start icons on clean row
    cx = pad
    cy += shelf_h + 4
    shelf_h = 0

    icons = build_icons()
    icon_rects = []
    for name, iw, ih, bmp in icons:
        ax, ay, rw, rh = place_bitmap(bmp)
        icon_rects.append((name, ax, ay, rw, rh))

    raw_bytes = atlas.tobytes()
    rle_bytes = packbits_rle(raw_bytes)
    used_h = cy + shelf_h + pad

    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_path = os.path.join(repo_root, "manager", "ui_atlas.h")
    with open(out_path, "w", encoding="ascii", newline="\n") as f:
        f.write("#ifndef BT360_UI_ATLAS_H\n")
        f.write("#define BT360_UI_ATLAS_H\n\n")
        f.write("#include <stdint.h>\n\n")
        f.write(f"#define UI_ATLAS_W        {ATLAS_W}u\n")
        f.write(f"#define UI_ATLAS_H        {ATLAS_H}u\n")
        f.write(f"#define UI_ATLAS_RAW_SIZE ({ATLAS_W}u * {ATLAS_H}u)\n")
        f.write(f"#define UI_ATLAS_RLE_SIZE {len(rle_bytes)}u\n")
        f.write(f"#define UI_GLYPH_COUNT    {len(ALL_CHARS)}u\n")
        f.write(f"#define UI_FONT_COUNT     {len(FONTS)}u\n")
        f.write(f"#define UI_ICON_COUNT     {len(icon_rects)}u\n")
        f.write(f"#define UI_KERN_COUNT     {len(kern_entries)}u\n\n")

        for idx, (f_name, _, _) in enumerate(FONTS):
            f.write(f"#define {f_name:<16} {idx}u\n")
        f.write("\n")
        for idx, (i_name, _, _, _, _) in enumerate(icon_rects):
            f.write(f"#define {i_name:<20} {idx}u\n")
        f.write("\n")

        f.write("typedef struct _UI_GLYPH_INFO {\n")
        f.write("    uint16_t x, y;\n")
        f.write("    uint8_t  w, h;\n")
        f.write("    int8_t   bx, by;\n")
        f.write("    uint8_t  adv, pad;\n")
        f.write("} UI_GLYPH_INFO;\n\n")

        f.write("typedef struct _UI_FONT_INFO {\n")
        f.write("    uint16_t ascent;\n")
        f.write("    uint16_t lineHeight;\n")
        f.write("    uint16_t kernStart;\n")
        f.write("    uint16_t kernCount;\n")
        f.write("} UI_FONT_INFO;\n\n")

        f.write("typedef struct _UI_KERN_PAIR {\n")
        f.write("    uint8_t fontId;\n")
        f.write("    uint8_t leftIdx;\n")
        f.write("    uint8_t rightIdx;\n")
        f.write("    int8_t  delta;\n")
        f.write("} UI_KERN_PAIR;\n\n")

        f.write("typedef struct _UI_ICON_INFO {\n")
        f.write("    uint16_t x, y, w, h;\n")
        f.write("} UI_ICON_INFO;\n\n")

        f.write("static const UI_FONT_INFO g_uiFonts[UI_FONT_COUNT] = {\n")
        for f_name, asc, lh, ks, kc in font_metrics:
            f.write(f"    {{ {asc}u, {lh}u, {ks}u, {kc}u }},\n")
        f.write("};\n\n")

        f.write("static const UI_ICON_INFO g_uiIcons[UI_ICON_COUNT] = {\n")
        for i_name, rx, ry, rw, rh in icon_rects:
            f.write(f"    {{ {rx}u, {ry}u, {rw}u, {rh}u }}, /* {i_name} */\n")
        f.write("};\n\n")

        f.write("static const UI_KERN_PAIR g_uiKernPairs[UI_KERN_COUNT ? UI_KERN_COUNT : 1u] = {\n")
        for fid, li, ri, dk in kern_entries:
            f.write(f"    {{ {fid}u, {li}u, {ri}u, {dk} }},\n")
        if not kern_entries:
            f.write("    { 0u, 0u, 0u, 0 }\n")
        f.write("};\n\n")

        f.write("static const UI_GLYPH_INFO g_uiGlyphs[UI_FONT_COUNT][UI_GLYPH_COUNT] = {\n")
        for f_idx, row in enumerate(glyph_rows):
            f.write(f"    {{ /* Font {f_idx} */\n")
            for g in row:
                f.write(f"        {{ {g[0]}u, {g[1]}u, {g[2]}u, {g[3]}u, {g[4]}, {g[5]}, {g[6]}u, 0u }},\n")
            f.write("    },\n")
        f.write("};\n\n")

        f.write("static const uint8_t g_uiAtlasRle[UI_ATLAS_RLE_SIZE] = {\n")
        for off in range(0, len(rle_bytes), 20):
            chunk = ", ".join(f"0x{b:02X}" for b in rle_bytes[off:off+20])
            f.write(f"    {chunk},\n")
        f.write("};\n\n")
        f.write("#endif /* BT360_UI_ATLAS_H */\n")

    print(f"Generated {out_path}: used height {used_h}/{ATLAS_H} px, RLE {len(rle_bytes)} bytes ({len(rle_bytes)*100/len(raw_bytes):.1f}%), {len(kern_entries)} kern pairs.")

if __name__ == "__main__":
    main()
