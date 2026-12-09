#!/usr/bin/env python3
"""
Pack authentic Nova OS 2.00 Beta 5/6 (Build 27400/27500) UI fonts, icons,
wallpapers, and logos into freestanding C source files for novaos_scratch.
"""
import io
import os
import subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent.parent
OUT_DIR = Path(__file__).resolve().parent.parent / "gfx" / "generated"
OUT_DIR.mkdir(parents=True, exist_ok=True)

SEGOE_REG = ROOT / "fonts" / "Segoe UI.ttf"
SEGOE_BLD = ROOT / "fonts" / "Segoe UI Bold.ttf"
ASSETS_DIR = ROOT / "novaos2" / "assets"
ICONS_DIR = ASSETS_DIR / "icons"

APP_IDS = [
    "files", "wifi", "settings", "appstore",
    "clock", "calendar", "calculator", "notepad", "tasks", "codeide",
    "chrome", "youtube", "exetonosp", "terminal", "videoplayer", "dvdplayer",
    "musicstudio", "paintstudio", "imageviewer", "sysmonitor", "diskutil",
    "nettools", "snake", "mines", "game2048", "weather", "piano",
    "pomodoro", "converter", "tictactoe", "devtools", "journal", "recorder",
    "budget", "sticky", "memory", "markdown", "colorstudio", "qrlab",
]

# Codepoints: ASCII 0x20..0x7E + Latin-1 0xA0..0xFF + UI symbols (arrow/dash/bullet/close/max)
EXTRA_CPS = [
    0x2022, # bullet •
    0x2014, # em dash —
    0x2715, # close ✕
    0x2750, # max ❐
    0x2190, # left arrow ←
    0x2192, # right arrow →
    0x2191, # up arrow ↑
    0x2193, # down arrow ↓
    0x27F3, # reload ⟳
]
CODEPOINTS = list(range(0x20, 0x7F)) + list(range(0xA0, 0x100)) + EXTRA_CPS


def build_fonts():
    specs = [
        ("f14_reg", SEGOE_REG, 15),
        ("f14_bld", SEGOE_BLD, 15),
        ("f22_bld", SEGOE_BLD, 23),
        ("f12_reg", SEGOE_REG, 13),
    ]
    out = io.StringIO()
    out.write('#include "nova_types.h"\n\n')
    out.write("typedef struct {\n"
              "    uint32_t cp;\n"
              "    uint32_t offset;\n"
              "    uint8_t  w, h;\n"
              "    int8_t   xoff, yoff;\n"
              "    uint8_t  adv;\n"
              "} NovaGlyph;\n\n"
              "typedef struct {\n"
              "    int line_h, ascent;\n"
              "    int count;\n"
              "    const NovaGlyph *glyphs;\n"
              "    const uint8_t   *bitmap;\n"
              "} NovaFont;\n\n")

    for name, ttf_path, px in specs:
        font = ImageFont.truetype(str(ttf_path), px)
        ascent, descent = font.getmetrics()
        line_h = ascent + descent
        blob = bytearray()
        glyphs = []
        for cp in CODEPOINTS:
            ch = chr(cp)
            bbox = font.getbbox(ch)
            adv = max(1, int(round(font.getlength(ch))))
            if not bbox:
                glyphs.append((cp, len(blob), 0, 0, 0, 0, adv))
                continue
            x0, y0, x1, y1 = bbox
            w = max(0, x1 - x0)
            h = max(0, y1 - y0)
            if w == 0 or h == 0:
                glyphs.append((cp, len(blob), 0, 0, 0, 0, adv))
                continue
            im = Image.new("L", (w, h), 0)
            dr = ImageDraw.Draw(im)
            dr.text((-x0, -y0), ch, fill=255, font=font)
            off = len(blob)
            blob.extend(im.tobytes())
            glyphs.append((cp, off, w, h, x0, y0, adv))

        out.write(f"static const uint8_t g_{name}_bmp[{len(blob)}] = {{\n")
        for i in range(0, len(blob), 24):
            out.write("  " + ",".join(f"0x{b:02x}" for b in blob[i:i+24]) + ",\n")
        out.write("};\n\n")
        out.write(f"static const NovaGlyph g_{name}_gl[{len(glyphs)}] = {{\n")
        for cp, off, w, h, xo, yo, adv in glyphs:
            out.write(f"  {{0x{cp:04x},{off},{w},{h},{xo},{yo},{adv}}},\n")
        out.write("};\n\n")
        out.write(f"const NovaFont g_font_{name} = {{ {line_h}, {ascent}, {len(glyphs)}, g_{name}_gl, g_{name}_bmp }};\n\n")

    (OUT_DIR / "nova_fonts_gen.c").write_text(out.getvalue(), encoding="utf-8")
    print(f"Generated nova_fonts_gen.c ({(OUT_DIR / 'nova_fonts_gen.c').stat().st_size // 1024} KB)")


def rle_encode_argb(im: Image.Image) -> bytes:
    """Simple fast 32-bit ARGB RLE: [count (1..255), B, G, R, A]."""
    im = im.convert("RGBA")
    raw = im.tobytes()
    out = bytearray()
    n = len(raw) // 4
    i = 0
    while i < n:
        r, g, b, a = raw[i*4], raw[i*4+1], raw[i*4+2], raw[i*4+3]
        run = 1
        while run < 255 and i + run < n:
            j = (i + run) * 4
            if raw[j] == r and raw[j+1] == g and raw[j+2] == b and raw[j+3] == a:
                run += 1
            else:
                break
        out.extend((run, b, g, r, a))
        i += run
    return bytes(out)


def render_svg_png(svg_path: Path, size: int) -> Image.Image:
    tmp_png = f"/tmp/n275_ico_{svg_path.stem}_{size}.png"
    subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), str(svg_path), "-o", tmp_png], check=True)
    return Image.open(tmp_png).convert("RGBA")


def emit_c_bytes(out, cname, data: bytes):
    out.write(f"static const uint8_t {cname}[{len(data)}] = {{\n")
    for i in range(0, len(data), 24):
        out.write("  " + ",".join(f"0x{b:02x}" for b in data[i:i+24]) + ",\n")
    out.write("};\n")


def build_assets():
    out = io.StringIO()
    out.write('#include "nova_types.h"\n\n')
    out.write("typedef struct {\n"
              "    const char *id;\n"
              "    int w56, h56; const uint8_t *rle56; uint32_t sz56;\n"
              "    int w28, h28; const uint8_t *rle28; uint32_t sz28;\n"
              "} NovaIconAsset;\n\n")

    # Wallpapers as original compressed JPEGs (decoded once via NanoJPEG at boot)
    for wname, fname in (("wp_light", "wp_light.jpg"), ("wp_dark", "wp_dark.jpg")):
        jb = (ASSETS_DIR / fname).read_bytes()
        emit_c_bytes(out, f"g_{wname}_jpg_data", jb)
        out.write(f"const uint8_t *g_{wname}_jpg = g_{wname}_jpg_data;\n")
        out.write(f"const uint32_t g_{wname}_jpg_len = {len(jb)};\n\n")

    # Start buttons & Nova N logo
    for sname, fname, sz in (("start_light", "start_btn_light.png", 36),
                             ("start_dark", "start_btn_dark.png", 36),
                             ("nova_logo", "nova_n_transparent.png", 56),
                             ("nova_emblem_bg", "nova_n_transparent.png", 220)):
        im = Image.open(ASSETS_DIR / fname).convert("RGBA").resize((sz, sz), Image.Resampling.LANCZOS)
        rle = rle_encode_argb(im)
        emit_c_bytes(out, f"g_{sname}_rle_data", rle)
        out.write(f"const uint8_t *g_{sname}_rle = g_{sname}_rle_data;\n")
        out.write(f"const uint32_t g_{sname}_rle_len = {len(rle)};\n")
        out.write(f"const int g_{sname}_sz = {sz};\n\n")

    wm_src = Image.open(ASSETS_DIR / "nova_wordmark.png").convert("RGBA")
    wm_w = 460
    wm_h = max(40, int(round(wm_src.height * (wm_w / wm_src.width))))
    wm_im = wm_src.resize((wm_w, wm_h), Image.Resampling.LANCZOS)
    wm_rle = rle_encode_argb(wm_im)
    emit_c_bytes(out, "g_nova_wordmark_rle_data", wm_rle)
    out.write("const uint8_t *g_nova_wordmark_rle = g_nova_wordmark_rle_data;\n")
    out.write(f"const uint32_t g_nova_wordmark_rle_len = {len(wm_rle)};\n")
    out.write(f"const int g_nova_wordmark_w = {wm_w};\n")
    out.write(f"const int g_nova_wordmark_h = {wm_h};\n\n")

    # 39 SVG icons -> 56x56 & 28x28 RLE ARGB
    entries = []
    for aid in APP_IDS:
        svg = ICONS_DIR / f"{aid}.svg"
        if not svg.exists():
            continue
        im56 = render_svg_png(svg, 56)
        im28 = render_svg_png(svg, 28)
        r56 = rle_encode_argb(im56)
        r28 = rle_encode_argb(im28)
        emit_c_bytes(out, f"g_ico_{aid}_56", r56)
        emit_c_bytes(out, f"g_ico_{aid}_28", r28)
        entries.append((aid, len(r56), len(r28)))

    out.write(f"const NovaIconAsset g_icon_assets[{len(entries)}] = {{\n")
    for aid, s56, s28 in entries:
        out.write(f'  {{"{aid}", 56, 56, g_ico_{aid}_56, {s56}, 28, 28, g_ico_{aid}_28, {s28}}},\n')
    out.write("};\n")
    out.write(f"const int g_icon_asset_count = {len(entries)};\n")

    (OUT_DIR / "nova_assets_gen.c").write_text(out.getvalue(), encoding="utf-8")
    print(f"Generated nova_assets_gen.c ({(OUT_DIR / 'nova_assets_gen.c').stat().st_size // 1024} KB, {len(entries)} icons)")


if __name__ == "__main__":
    build_fonts()
    build_assets()
