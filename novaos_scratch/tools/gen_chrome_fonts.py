#!/usr/bin/env python3
"""
Subset & bundle Nova Chrome's multi-family TrueType font suite into
third_party/stb/nova_ttf_fonts.c so Chrome supports real web font families
(Arial/Helvetica, Times New Roman, Georgia/Cambria, Courier New, Consolas/JetBrains Mono,
Segoe UI/Calibri, Roboto/Inter/Open Sans, Verdana/Tahoma/DejaVu, Impact/Condensed, Light/Medium)
with Regular, Bold, Italic & BoldItalic faces while keeping Chrome.NOSP compact.
"""
import io
import os
import sys
from pathlib import Path

FONTTOOLS_SITE = "/tmp/fonts_ext/usr/lib/python3/dist-packages"
if os.path.isdir(FONTTOOLS_SITE) and FONTTOOLS_SITE not in sys.path:
    sys.path.insert(0, FONTTOOLS_SITE)

from fontTools import subset

ROOT = Path(__file__).resolve().parent.parent
OUT_FILE = ROOT / "third_party" / "stb" / "nova_ttf_fonts.c"
TMP_SUB = Path("/tmp/nova_ttf_sub")
TMP_SUB.mkdir(parents=True, exist_ok=True)

# Cover ASCII, Latin-1, Latin Extended-A/B, Greek, Cyrillic, Currency, Arrows, Math, Box, Bullets
UNICODE_RANGE = "U+0020-024F,U+0370-04FF,U+2000-27BF"

FAMILIES = [
    ("dejavu_sans",
     "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
     "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
     None, None),
    ("arial_lib",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationSans-Italic.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationSans-BoldItalic.ttf"),
    ("times_lib",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationSerif-Bold.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationSerif-Italic.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationSerif-BoldItalic.ttf"),
    ("courier_lib",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationMono-Bold.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationMono-Italic.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/liberation/LiberationMono-BoldItalic.ttf"),
    ("segoe_carlito",
     "/tmp/fonts_ext/usr/share/fonts/truetype/crosextra/Carlito-Regular.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/crosextra/Carlito-Bold.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/crosextra/Carlito-Italic.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/crosextra/Carlito-BoldItalic.ttf"),
    ("georgia_caladea",
     "/tmp/fonts_ext/usr/share/fonts/truetype/crosextra/Caladea-Regular.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/crosextra/Caladea-Bold.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/crosextra/Caladea-Italic.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/crosextra/Caladea-BoldItalic.ttf"),
    ("roboto_modern",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Regular.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Bold.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Italic.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-BoldItalic.ttf"),
    ("consolas_mono",
     "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
     "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
     "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Oblique.ttf",
     "/usr/share/fonts_ext/usr/share/fonts/truetype/dejavu/DejaVuSansMono-BoldOblique.ttf"
     if os.path.exists("/tmp/fonts_ext/usr/share/fonts/truetype/dejavu/DejaVuSansMono-BoldOblique.ttf")
     else "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-BoldOblique.ttf"),
    ("impact_cond",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-Regular.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Black.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-Italic.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoCondensed-BoldItalic.ttf"),
    ("dejavu_serif",
     "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf",
     "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf",
     None, None),
    ("roboto_light",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Light.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-Medium.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-LightItalic.ttf",
     "/tmp/fonts_ext/usr/share/fonts/truetype/roboto/unhinted/RobotoTTF/Roboto-MediumItalic.ttf"),
]


def subset_ttf(src_path: str, tag: str) -> bytes:
    dst = TMP_SUB / f"{tag}.ttf"
    subset.main([
        src_path,
        f"--unicodes={UNICODE_RANGE}",
        "--layout-features=kern,liga",
        "--no-hinting",
        "--desubroutinize",
        f"--output-file={dst}",
    ])
    return dst.read_bytes()


def emit_bytes(out, sym: str, data: bytes):
    out.write(f"static const unsigned char {sym}[] = {{\n")
    for i in range(0, len(data), 24):
        out.write(",".join(str(b) for b in data[i:i+24]) + ",\n")
    out.write("};\n")


def main():
    out = io.StringIO()
    out.write("#include <stdint.h>\n\n")
    total_bytes = 0
    fam_entries = []

    for idx, (fname, r_p, b_p, i_p, bi_p) in enumerate(FAMILIES):
        syms = []
        for slot, path in (("reg", r_p), ("bld", b_p), ("itl", i_p), ("bitl", bi_p)):
            if path and os.path.exists(path):
                data = subset_ttf(path, f"{fname}_{slot}")
                total_bytes += len(data)
                sym = f"g_ttf_{fname}_{slot}"
                emit_bytes(out, sym, data)
                syms.append((sym, len(data)))
                print(f"[FONT] {sym:28s}: {len(data)//1024:4d} KB  <- {os.path.basename(path)}")
            else:
                syms.append(("0", 0))
        fam_entries.append((fname, syms))

    # Backwards-compatible symbols for family 0 (DejaVuSans Regular & Bold)
    r0_sym, r0_len = fam_entries[0][1][0]
    b0_sym, b0_len = fam_entries[0][1][1]
    out.write(f"const unsigned char *const g_nova_ttf_reg_ptr = {r0_sym};\n")
    out.write(f"const unsigned char g_nova_ttf_reg[] = {{ 0 }};\n")  # placeholder unused if pointer used; wait: keep array aliases!
    # Wait: chrome_gfx.h currently declares `extern const unsigned char g_nova_ttf_reg[];`
    # Let's define `NovaTtfFamily` cleanly and update chrome_gfx.h to use `g_nova_ttf_families`!
    out.seek(0)
    hdr_text = out.getvalue()
    # Rebuild without placeholder
    out2 = io.StringIO()
    for line in hdr_text.splitlines(True):
        if "g_nova_ttf_reg" in line:
            continue
        out2.write(line)

    out2.write("\ntypedef struct {\n"
               "    const char          *name;\n"
               "    const unsigned char *reg;  unsigned int reg_len;\n"
               "    const unsigned char *bld;  unsigned int bld_len;\n"
               "    const unsigned char *itl;  unsigned int itl_len;\n"
               "    const unsigned char *bitl; unsigned int bitl_len;\n"
               "} NovaTtfFamily;\n\n")
    out2.write(f"const NovaTtfFamily g_nova_ttf_families[{len(fam_entries)}] = {{\n")
    for fname, syms in fam_entries:
        (rs, rl), (bs, bl), (is_, il), (bis, bil) = syms
        out2.write(f'    {{"{fname}", {rs}, {rl}u, {bs}, {bl}u, {is_}, {il}u, {bis}, {bil}u}},\n')
    out2.write("};\n")
    out2.write(f"const int g_nova_ttf_family_count = {len(fam_entries)};\n")
    out2.write(f"const unsigned int g_nova_ttf_reg_len = {r0_len}u;\n")
    out2.write(f"const unsigned int g_nova_ttf_bld_len = {b0_len}u;\n")

    OUT_FILE.write_text(out2.getvalue(), encoding="utf-8")
    print(f"\n[DONE] Generated {OUT_FILE} with {len(fam_entries)} TrueType families "
          f"(total raw TTF bytes = {total_bytes/1024:.1f} KB)")


if __name__ == "__main__":
    main()
