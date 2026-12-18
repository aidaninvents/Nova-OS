#!/usr/bin/env python3
"""
Patch official OG NovaOS-Installer.iso release assets directly (1.00, 1.01,
1.02.0000..1.02.5000, 1.03.0000..1.03.5000) to inject Notifications, Update UI,
and EOL App Shop lock/revive while preserving 100% of each OG version's authentic
UI, bootloader, fonts, apps, and installer.
"""
import argparse
import gzip
import os
import re
import shutil
import struct
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OG_EXT_ASM = ROOT / "tools" / "og_ext.asm"

# Regular EOS days since 2026-01-01 (2026 non-leap = 365, 2027 non-leap = 365):
# Dec 7 2026 = 340, Dec 10 = 343, Dec 14 = 347, Dec 15 = 348, Dec 20 = 353, Dec 21 = 354
# Jan 31 2027 = 395, Nov 20 2027 = 688, Nov 21 2027 = 689
TARGETS = {
    "1.00.0000.1": {
        "og_tag": "NovaOS_1.00_Release", "era_b": 0, "is_eol": 1, "eol_day": 340,
        "ver_short": "1.00.0000.1", "eos_date": "Dec 7, 2026 (Ext Jan 31, 2027)",
        "upd_target": "1.00.0000.2 (Prep) / 1.03.5000.2",
        "str_repls": [
            ("Nova OS 1.00 26Q4 (Build 26110.0000)", "Nova OS 1.00.0000.1 (EOL Sec Update)"),
            ("NovaOS 1.00 26Q4 (Build 26110.0000)",  "NovaOS 1.00.0000.1 (EOL Sec Update)"),
            ("NovaOS 1.00 26Q4 Build 26110.0000",    "NovaOS 1.00.0000.1 (Build 26110)"),
            ("1.00 26Q4 Build 26110.0000",           "1.00.0000.1 Build 26110.1"),
            ("NovaOS 1.00 26Q4",                     "1.00.0000.1 EOL"),
            ("NovaOS 1.00",                          "1.00.0000.1"),
        ],
    },
    "1.00.0000.2": {
        "og_tag": "NovaOS_1.00_Release", "era_b": 0, "is_eol": 1, "eol_day": 395,
        "ver_short": "1.00.0000.2", "eos_date": "Jan 31, 2027 (Pre-EOL Prep)",
        "upd_target": "1.03.5000.2 LTS (nosp-repo-27500)",
        "str_repls": [
            ("Nova OS 1.00 26Q4 (Build 26110.0000)", "Nova OS 1.00.0000.2 (Pre-EOL Bugfix)"),
            ("NovaOS 1.00 26Q4 (Build 26110.0000)",  "NovaOS 1.00.0000.2 (Pre-EOL Bugfix)"),
            ("NovaOS 1.00 26Q4 Build 26110.0000",    "NovaOS 1.00.0000.2 (Build 26110)"),
            ("1.00 26Q4 Build 26110.0000",           "1.00.0000.2 Build 26110.2"),
            ("NovaOS 1.00 26Q4",                     "1.00.0000.2 Prep"),
            ("NovaOS 1.00",                          "1.00.0000.2"),
        ],
    },
    "1.01.0000.1": {
        "og_tag": "NovaOS_1.01_Release", "era_b": 0, "is_eol": 1, "eol_day": 343,
        "ver_short": "1.01.0000.1", "eos_date": "Dec 10, 2026 (Ext Jan 31, 2027)",
        "upd_target": "1.01.0000.2 (Prep) / 1.03.5000.2",
        "str_repls": [
            ("Nova OS 1.01.0100 26Q4 (Build 26110.0100)", "Nova OS 1.01.0000.1 (EOL Security Update)"),
            ("NovaOS 1.01.0100 26Q4 (Build 26110.0100)",  "NovaOS 1.01.0000.1 (EOL Security Update)"),
            ("NovaOS 1.01.0100 26Q4 Build 26110.0100",    "NovaOS 1.01.0000.1 (Build 26110.0101)"),
            ("1.01.0100 26Q4 Build 26110.0100",           "1.01.0000.1 Build 26110.0101"),
            ("1.01.0100 26Q4",                            "1.01.0000.1"),
            ("NovaOS 1.01.0100",                          "1.01.0000.1"),
            ("1.01.0100",                                 "1.01.0000"),
        ],
    },
    "1.01.0000.2": {
        "og_tag": "NovaOS_1.01_Release", "era_b": 0, "is_eol": 1, "eol_day": 395,
        "ver_short": "1.01.0000.2", "eos_date": "Jan 31, 2027 (Pre-EOL Prep)",
        "upd_target": "1.03.5000.2 LTS (nosp-repo-27500)",
        "str_repls": [
            ("Nova OS 1.01.0100 26Q4 (Build 26110.0100)", "Nova OS 1.01.0000.2 (Pre-EOL Bugfix Prep)"),
            ("NovaOS 1.01.0100 26Q4 (Build 26110.0100)",  "NovaOS 1.01.0000.2 (Pre-EOL Bugfix Prep)"),
            ("NovaOS 1.01.0100 26Q4 Build 26110.0100",    "NovaOS 1.01.0000.2 (Build 26110.0102)"),
            ("1.01.0100 26Q4 Build 26110.0100",           "1.01.0000.2 Build 26110.0102"),
            ("1.01.0100 26Q4",                            "1.01.0000.2"),
            ("NovaOS 1.01.0100",                          "1.01.0000.2"),
            ("1.01.0100",                                 "1.01.0000"),
        ],
    },
    "1.00.0000.3": {
        "og_tag": "NovaOS_1.00_Release", "era_b": 0, "is_eol": 1, "eol_day": 413,
        "ver_short": "1.00.0000.3", "eos_date": "Feb 18, 2027 (Final .3 + New Updater)",
        "upd_target": "1.03.5000.2 LTS / 2.00 (Final 1.00)",
        "str_repls": [
            ("Nova OS 1.00 26Q4 (Build 26110.0000)", "Nova OS 1.00.0000.3 (Final Updater)"),
            ("NovaOS 1.00 26Q4 (Build 26110.0000)",  "NovaOS 1.00.0000.3 (Final Updater)"),
            ("NovaOS 1.00 26Q4 Build 26110.0000",    "NovaOS 1.00.0000.3 (Build 26110)"),
            ("1.00 26Q4 Build 26110.0000",           "1.00.0000.3 Build 26110.3"),
            ("NovaOS 1.00 26Q4",                     "1.00.0000.3 Final"),
            ("NovaOS 1.00",                          "1.00.0000.3"),
        ],
    },
    "1.01.0000.3": {
        "og_tag": "NovaOS_1.01_Release", "era_b": 0, "is_eol": 1, "eol_day": 413,
        "ver_short": "1.01.0000.3", "eos_date": "Feb 18, 2027 (Final .3 + New Updater)",
        "upd_target": "1.03.5000.2 LTS / 2.00 (Final 1.01)",
        "str_repls": [
            ("Nova OS 1.01.0100 26Q4 (Build 26110.0100)", "Nova OS 1.01.0000.3 (Final Updater)"),
            ("NovaOS 1.01.0100 26Q4 (Build 26110.0100)",  "NovaOS 1.01.0000.3 (Final Updater)"),
            ("NovaOS 1.01.0100 26Q4 Build 26110.0100",    "NovaOS 1.01.0000.3 (Build 26110.0103)"),
            ("1.01.0100 26Q4 Build 26110.0100",           "1.01.0000.3 Build 26110.0103"),
            ("1.01.0100 26Q4",                            "1.01.0000.3"),
            ("NovaOS 1.01.0100",                          "1.01.0000.3"),
            ("1.01.0100",                                 "1.01.0000"),
        ],
    },
}

# Add 1.02x (both base w/ Notifications AND .1 EOL Security Update builds)
for build, tag, eol_d, eos_str in [
    ("1.02.0000", "NovaOs_1.02_Release",      343, "Dec 10, 2026"),
    ("1.02.1000", "NovaOs_1.02.1000_Release", 347, "Dec 14, 2026"),
    ("1.02.2000", "NovaOs_1.02.2000_Release", 347, "Dec 14, 2026"),
    ("1.02.3000", "NovaOs_1.02.3000_Release", 348, "Dec 15, 2026"),
    ("1.02.4000", "NovaOs_1.02.4000_Release", 348, "Dec 15, 2026"),
    ("1.02.5000", "NovaOs_1.02.5000_Release", 688, "Nov 20, 2027 (LTS)"),
]:
    era_b = 1 if build == "1.02.5000" else 0
    # 1.02.x base with Notifications
    TARGETS[build] = {
        "og_tag": tag, "era_b": era_b, "is_eol": 0, "eol_day": eol_d,
        "ver_short": build, "eos_date": eos_str,
        "upd_target": "1.03.5000.2 LTS (nosp-repo-27500)",
        "str_repls": [],
    }
    # 1.02.x.1 EOL Security Update (Update + Notifications + App Shop close/revive)
    dot1 = f"{build}.1"
    repls = []
    if era_b:
        repls = [
            (f"Nova OS {build} (Build 5000)", f"Nova OS {dot1} (EOL LTS)"),
            (f"NovaOS {build} (Build 5000)",  f"NovaOS {dot1} (EOL LTS)"),
            (f"NovaOS {build}",               f"{dot1} EOL"),
        ]
    else:
        repls = [
            ("NovaOS 1.02.0000 26Q4 (Build 26110.0200)", f"NovaOS {dot1} (EOL Sec Update)"),
            ("NovaOS 1.02.0000 (Build 26110.0100)",      f"NovaOS {dot1} (EOL Security)"),
            ("NovaOS 1.02.4000 26Q4 (Build 26110.4000)", f"NovaOS {dot1} (EOL Sec Update)"),
            ("NovaOS 1.02.4000 (Build 26110.4000)",      f"NovaOS {dot1} (EOL Security)"),
            ("NovaOS 1.02.4000",                         f"{dot1}"),
            ("NovaOS 1.02.0000",                         f"{dot1}"),
        ]
    TARGETS[dot1] = {
        "og_tag": tag, "era_b": era_b, "is_eol": 1, "eol_day": eol_d,
        "ver_short": dot1, "eos_date": f"{eos_str} (Ext Jan 31, 2027)" if not era_b else eos_str,
        "upd_target": "1.03.5000.2 LTS (nosp-repo-27500)",
        "str_repls": repls,
    }
    if build == "1.02.0000":
        dot3 = "1.02.0000.3"
        TARGETS[dot3] = {
            "og_tag": tag, "era_b": 0, "is_eol": 1, "eol_day": 413,
            "ver_short": dot3, "eos_date": "Feb 18, 2027 (Final .3 + New Updater)",
            "upd_target": "1.03.5000.2 LTS / 2.00 (Final 1.02.0000)",
            "str_repls": [
                ("NovaOS 1.02.0000 26Q4 (Build 26110.0200)", f"NovaOS {dot3} (Final Updater)"),
                ("NovaOS 1.02.0000 (Build 26110.0100)",      f"NovaOS {dot3} (Final Updater)"),
                ("NovaOS 1.02.0000",                         f"{dot3}"),
            ],
        }
    else:
        dot2 = f"{build}.2"
        TARGETS[dot2] = {
            "og_tag": tag, "era_b": era_b, "is_eol": 1, "eol_day": 688 if era_b else 413,
            "ver_short": dot2, "eos_date": "Dec 20, 2027 (Final .2 + YT/Chrome)" if era_b else "Feb 18, 2027 (Final .2 + YT/Chrome)",
            "upd_target": "1.03.5000.2 LTS / 2.00 (Final 1.02.x)",
            "include_apps": True,
            "str_repls": [
                (f"Nova OS {build} (Build 5000)", f"Nova OS {dot2} (Final YT+Chrome)"),
                (f"NovaOS {build} (Build 5000)",  f"NovaOS {dot2} (Final YT+Chrome)"),
                ("NovaOS 1.02.4000 26Q4 (Build 26110.4000)", f"NovaOS {dot2} (Final YT+Chrome)"),
                ("NovaOS 1.02.4000 (Build 26110.4000)",      f"NovaOS {dot2} (Final YT+Chrome)"),
                (f"NovaOS {build}", f"{dot2}"),
            ],
        }

# Add 1.03x OG Notification builds
for build, tag, eol_d, eos_str in [
    ("1.03.0000", "NovaOs_1.03_Release",      353, "Dec 20, 2026"),
    ("1.03.1000", "NovaOs_1.03.1000_Release", 354, "Dec 21, 2026"),
    ("1.03.2000", "NovaOs_1.03.2000_Release", 354, "Dec 21, 2026"),
    ("1.03.3000", "NovaOs_1.03.3000_Release", 354, "Dec 21, 2026"),
    ("1.03.4000", "NovaOs_1.03.4000_Release", 354, "Dec 21, 2026"),
    ("1.03.5000", "NovaOs_1.03.5000_Release", 689, "Nov 21, 2027 (LTS)"),
]:
    TARGETS[build] = {
        "og_tag": tag, "era_b": 1, "is_eol": 0, "eol_day": eol_d,
        "ver_short": build, "eos_date": eos_str,
        "upd_target": "1.03.5000.2 LTS (nosp-repo-27500)",
        "str_repls": [],
    }
    if build != "1.03.5000":
        dot2 = f"{build}.2"
        TARGETS[dot2] = {
            "og_tag": tag, "era_b": 1, "is_eol": 1, "eol_day": 385,
            "ver_short": dot2, "eos_date": "Jan 21, 2027 (EEOL + YT/Chrome)",
            "upd_target": "1.03.5000.2 LTS / 2.00",
            "include_apps": True,
            "str_repls": [
                (f"Nova OS {build}", f"Nova OS {dot2} (YT+Chrome)"),
                (f"NovaOS {build}",  f"NovaOS {dot2}"),
            ],
        }


def find_all(data: bytes, sub: bytes):
    res = []
    pos = 0
    while True:
        i = data.find(sub, pos)
        if i == -1:
            break
        res.append(i)
        pos = i + 1
    return res


def detect_kernel_hooks(k: bytes, era_b: int):
    def must(pat, name):
        idx = k.find(pat)
        if idx == -1:
            raise RuntimeError(f"Signature not found: {name}")
        return 0x10000 + idx

    draw_rect = must(bytes.fromhex("5053515257415041514152"), "draw_rect")
    clear_screen = must(bytes.fromhex("5053515257c60425"), "clear_screen")
    gui_desktop = must(bytes.fromhex("41534154415541564157"), "gui_desktop")
    putchar = must(bytes.fromhex("50535152565788c23c0a"), "putchar")
    fn_print = must(bytes.fromhex("50ac84c074"), "print")
    get_key = must(bytes.fromhex("e464a80174fa"), "get_key")
    draw_mouse = must(bytes.fromhex("5053515256574150415141524153"), "draw_mouse_cursor")
    skip_spaces = must(bytes.fromhex("803e207505"), "skip_spaces")
    print_number = must(bytes.fromhex("5053515256575583f800"), "print_number")

    cs_idx = k.find(b"\xc1\xeb\x02\x89\xd9\xf3\xab\xc6\x04\x25")
    assert cs_idx != -1, "clear_screen rep stosd not found"
    va_cx = struct.unpack("<I", k[cs_idx + 10 : cs_idx + 14])[0]
    va_cy = struct.unpack("<I", k[cs_idx + 18 : cs_idx + 22])[0]
    va_sw = va_cx - 8
    va_sh = va_cx - 4

    tfg_idx = k[:0xA00].find(b"\xff\xff\xff\x00\xc7\x04\x25")
    assert tfg_idx > 4, "text_fg_color not found"
    va_tfg = struct.unpack("<I", k[tfg_idx - 4 : tfg_idx])[0]
    va_tbg = struct.unpack("<I", k[tfg_idx + 7 : tfg_idx + 11])[0]
    va_ttbg = struct.unpack("<I", k[tfg_idx + 18 : tfg_idx + 22])[0]

    va_mx = 0
    va_my = 0
    for val in (640, 512, 320):
        pos = 0
        while True:
            idx = k.find(b"\xc7\x04\x25", pos)
            if idx == -1:
                break
            if idx + 18 <= len(k) and struct.unpack("<I", k[idx + 7 : idx + 11])[0] == val:
                va_mx = struct.unpack("<I", k[idx + 3 : idx + 7])[0]
                if k[idx + 11 : idx + 14] == b"\xc7\x04\x25":
                    va_my = struct.unpack("<I", k[idx + 14 : idx + 18])[0]
                break
            pos = idx + 1
        if va_mx:
            break
    assert va_mx and va_my, "mouse_x/mouse_y not found"

    s_off = k.find(b"NovaOS App Shop")
    assert s_off != -1
    s_ref = find_all(k, struct.pack("<I", 0x10000 + s_off))[0]
    back = k[max(0, s_ref - 220) : s_ref]
    p_shop = back.rfind(b"\x41\x53\x41\x54\x41\x55\x41\x56\x41\x57")
    assert p_shop != -1
    shop_entry = 0x10000 + max(0, s_ref - 220) + p_shop

    # net_connected from command_shop
    va_nc = 0
    chunk = k[shop_entry - 0x10000 : shop_entry - 0x10000 + 300]
    pos = chunk.find(b"\x80\x3c\x25")
    while pos != -1:
        if chunk[pos + 7] == 1:
            va_nc = struct.unpack("<I", chunk[pos + 3 : pos + 7])[0]
            break
        pos = chunk.find(b"\x80\x3c\x25", pos + 1)
    assert va_nc, "net_connected not found"

    # read_line_loop & clk_tgt
    c_off = k.find(b"\x3d\x89\x00\x00\x00")
    assert c_off != -1 and c_off < 0x3000
    j_off = c_off + 5
    if k[j_off] == 0x74:
        clk_tgt_off = j_off + 2 + struct.unpack("<b", k[j_off + 1 : j_off + 2])[0]
    else:
        clk_tgt_off = j_off + 6 + struct.unpack("<i", k[j_off + 2 : j_off + 6])[0]
    clk_tgt = 0x10000 + clk_tgt_off
    assert k[clk_tgt_off] == 0xE8, f"Expected call draw_mouse at 0x{clk_tgt:x}"

    rl_loop = 0
    for back_i in range(c_off - 20, c_off):
        if k[back_i] == 0xE8 and k[back_i + 5 : back_i + 10] == b"\x3d\x8a\x00\x00\x00":
            rl_loop = 0x10000 + back_i
            break
    assert rl_loop, "read_line_loop not found"

    # command: entry
    cmd_va = 0
    va_input = 0
    for i in find_all(k, b"\x80\x3e\x00"):
        if i > 0x1000 and k[i - 15 : i - 13] == b"\x48\xbe" and k[i - 5] == 0xE8:
            rel = struct.unpack("<i", k[i - 4 : i])[0]
            if 0x10000 + i + rel == skip_spaces:
                cmd_va = 0x10000 + i - 15
                va_input = struct.unpack("<Q", k[i - 13 : i - 5])[0]
                break
    assert cmd_va and va_input, "command entry not found"

    # gui_end
    gui_end = 0
    if era_b:
        p_end = k[0x480:0x900].find(bytes.fromhex("415f415e415d415c415bc3"))
        assert p_end != -1, "gui_desktop pop5 ret not found"
        gui_end = 0x10000 + 0x480 + p_end
    else:
        for i in range(0x400, 0x900):
            if k[i] == 0xE8:
                rel = struct.unpack("<i", k[i + 1 : i + 5])[0]
                if 0x10000 + i + 5 + rel == draw_mouse:
                    gui_end = 0x10000 + i
                    break
        assert gui_end, "gui_desktop end call dmc not found"

    # upd_chk for Era B Settings -> Check / Install
    va_upd_chk = 0
    if era_b:
        cu = k.find(b"Checking for Nova OS updates")
        if cu != -1:
            ref = find_all(k, struct.pack("<I", 0x10000 + cu))[0]
            va_upd_chk = 0x10000 + ref - 2  # mov rsi, imm64 starts at ref-2 (48 BE)
            assert k[va_upd_chk - 0x10000] == 0x48 and k[va_upd_chk - 0x10000 + 1] == 0xBE

    return {
        "draw_rect": draw_rect, "clear_screen": clear_screen, "gui_desktop": gui_desktop,
        "putchar": putchar, "print": fn_print, "get_key": get_key,
        "draw_mouse": draw_mouse, "skip_spaces": skip_spaces, "print_number": print_number,
        "va_sw": va_sw, "va_sh": va_sh, "va_mx": va_mx, "va_my": va_my,
        "va_cx": va_cx, "va_cy": va_cy, "va_tfg": va_tfg, "va_tbg": va_tbg,
        "va_ttbg": va_ttbg, "va_nc": va_nc, "va_input": va_input,
        "rl_loop": rl_loop, "clk_tgt": clk_tgt, "cmd_va": cmd_va,
        "shop_entry": shop_entry, "gui_end": gui_end, "va_upd_chk": va_upd_chk,
    }


def equal_len_replace(buf: bytearray, old_str: str, new_str: str):
    ob = old_str.encode("ascii")
    nb = new_str.encode("ascii")
    assert len(nb) <= len(ob), f"Replacement '{new_str}' longer than '{old_str}'"
    rep = nb + b" " * (len(ob) - len(nb))
    pos = 0
    cnt = 0
    while True:
        idx = buf.find(ob, pos)
        if idx == -1:
            break
        buf[idx : idx + len(ob)] = rep
        cnt += 1
        pos = idx + len(ob)
    return cnt


def patch_rel_branch(buf: bytearray, src_va: int, opcode: int, dst_va: int):
    off = src_va - 0x10000
    rel = dst_va - (src_va + 5)
    buf[off : off + 5] = struct.pack("<Bi", opcode, rel)


def rewrite_cpio_gz(src_gz: Path, dst_gz: Path, replacements: dict, ver_str_repls: list):
    raw = gzip.decompress(src_gz.read_bytes())
    out = bytearray()
    pos = 0
    while pos + 110 <= len(raw):
        assert raw[pos : pos + 6] == b"070701", f"Bad cpio header at {pos}"
        hdr = raw[pos : pos + 110]
        namesize = int(hdr[94:102], 16)
        filesize = int(hdr[54:62], 16)
        name_start = pos + 110
        name_bytes = raw[name_start : name_start + namesize]
        name = name_bytes[:-1].decode("utf-8", "ignore")
        data_start = ((name_start + namesize + 3) // 4) * 4
        data_end = ((data_start + filesize + 3) // 4) * 4
        if name == "TRAILER!!!":
            out.extend(hdr)
            out.extend(name_bytes)
            while len(out) % 4 != 0:
                out.append(0)
            break
        fdata = raw[data_start : data_start + filesize]
        clean_name = name.lstrip("./")
        if clean_name in replacements:
            fdata = replacements[clean_name]
        elif clean_name == "init" and ver_str_repls:
            txt = fdata.decode("utf-8", "ignore")
            for old_s, new_s in ver_str_repls:
                txt = txt.replace(old_s, new_s)
            fdata = txt.encode("utf-8")

        new_hdr = bytearray(hdr)
        new_hdr[54:62] = f"{len(fdata):08x}".encode("ascii")
        out.extend(new_hdr)
        out.extend(name_bytes)
        while len(out) % 4 != 0:
            out.append(0)
        out.extend(fdata)
        while len(out) % 4 != 0:
            out.append(0)
        pos = data_end

    # Pad to 512 bytes like mkinitfs
    while len(out) % 512 != 0:
        out.append(0)
    with gzip.GzipFile(dst_gz, "wb", compresslevel=6) as gf:
        gf.write(out)


def trim_novafs_for_memdisk(img: bytearray, fs_lba: int, fs_sec: int, fs_seg: int):
    """Ensure BIOS stage2 FS load (fs_seg*16 + fs_sec*512) stays strictly below 0x9e000 (memdisk)."""
    max_ram = 0x9D800
    if (fs_seg << 4) + fs_sec * 512 <= max_ram:
        return None
    max_fs_sec = (max_ram - (fs_seg << 4)) // 512
    nv = fs_lba * 512
    if img[nv : nv + 4] != b"NVFS":
        return None
    ver, entry_sz, cnt, first_sec = struct.unpack("<HHII", img[nv + 4 : nv + 16])
    files = []
    for i in range(cnt):
        ent = img[nv + 512 + i * 32 : nv + 512 + (i + 1) * 32]
        nm = ent[:12].split(b"\x00")[0].decode("ascii", "ignore")
        st, sz = struct.unpack("<II", ent[12:20])
        files.append([nm, bytearray(img[nv + st * 512 : nv + st * 512 + sz])])
    total_data_secs = sum((len(d) + 511) // 512 for _, d in files)
    if first_sec + total_data_secs > max_fs_sec:
        over_bytes = ((first_sec + total_data_secs) - max_fs_sec) * 512 + 4096
        for nm, d in files:
            if nm == "STARTUP.WAV" and len(d) > over_bytes + 8192:
                cut = over_bytes & ~3
                new_d = bytearray(d[: len(d) - cut])
                if new_d[:4] == b"RIFF":
                    struct.pack_into("<I", new_d, 4, len(new_d) - 8)
                    di = new_d.find(b"data")
                    if di != -1 and di + 8 <= len(new_d):
                        struct.pack_into("<I", new_d, di + 4, len(new_d) - (di + 8))
                d[:] = new_d
                break
    # Rebuild NVFS cleanly
    hdr = bytearray(512)
    struct.pack_into("<4sHHII", hdr, 0, b"NVFS", ver, entry_sz, len(files), first_sec)
    dir_sec = bytearray(512)
    data = bytearray()
    for idx, (nm, d) in enumerate(files):
        st = first_sec + len(data) // 512
        entry = struct.pack("<12sII", nm.encode("ascii")[:12].ljust(12, b"\x00"), st, len(d)).ljust(32, b"\x00")
        dir_sec[idx * 32 : (idx + 1) * 32] = entry
        data.extend(d)
        data.extend(b"\x00" * ((-len(data)) % 512))
    nv_img = hdr + dir_sec + data
    new_fs_sec = len(nv_img) // 512
    assert (fs_seg << 4) + new_fs_sec * 512 <= max_ram
    img[nv : len(img)] = nv_img + b"\x00" * (len(img) - nv - len(nv_img))
    pat_st2 = b"\x66\xb8" + struct.pack("<I", fs_lba) + b"\x66\xb9" + struct.pack("<I", fs_sec)
    idx_st2 = img[512:2560].find(pat_st2)
    assert idx_st2 != -1
    img[512 + idx_st2 + 8 : 512 + idx_st2 + 12] = struct.pack("<I", new_fs_sec)
    print(f"  [MEMDISK-FIX] Repacked NVFS & clamped FS_SECTORS {fs_sec} -> {new_fs_sec} (ram_end=0x{(fs_seg<<4)+new_fs_sec*512:05x})")
    return bytes(nv_img)


def patch_one_target(ver_key: str, spec: dict, iso_cache: Path, out_iso_dir: Path, out_krn_dir: Path):
    print(f"\n=== Patching {ver_key} from OG {spec['og_tag']} ===")
    og_iso = iso_cache / f"{spec['og_tag']}.iso"
    if not og_iso.exists():
        url = f"https://github.com/aidaninvents/Nova-OS/releases/download/{spec['og_tag']}/NovaOS-Installer.iso"
        print(f"  Downloading {url}...")
        subprocess.run(["curl", "-sL", "-o", str(og_iso), url], check=True)

    work = Path("/var/tmp/og_patch_work")
    if work.exists():
        shutil.rmtree(work)
    iso_root = work / "iso_root"
    iso_root.mkdir(parents=True)

    subprocess.run(["xorriso", "-osirrox", "on", "-indev", str(og_iso), "-extract", "/", str(iso_root)],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    # Fix permissions on extracted ISO files
    subprocess.run(["chmod", "-R", "u+w", str(iso_root)], check=True)

    img_path = iso_root / "boot" / "novaos.img"
    k_path = iso_root / "EFI" / "NOVA" / "KERNEL.BIN"
    fs_path = iso_root / "EFI" / "NOVA" / "NOVAFS.BIN"
    efi_img_path = iso_root / "boot" / "efiboot.img"

    img = bytearray(img_path.read_bytes())
    k_orig = bytearray(k_path.read_bytes())
    fs_orig = bytearray(fs_path.read_bytes())

    hooks = detect_kernel_hooks(bytes(k_orig), spec["era_b"])

    # Locate stage2 kernel/fs load geometry
    st2 = img[512:2560]
    reads = re.findall(b"\x66\xb8(....)\x66\xb9(....)\xbb(..)", st2, re.DOTALL)
    k_lba, k_sec, k_seg = struct.unpack("<IIH", b"".join(reads[0]))
    fs_lba, fs_sec, fs_seg = struct.unpack("<IIH", b"".join(reads[1]))
    k_max_bytes = k_sec * 512

    # Choose placement for og_ext: either right at end of KERNEL.BIN, or at unused tail of NOVAFS
    if len(k_orig) + 4600 <= k_max_bytes:
        mode = "kernel_tail"
        ext_off_in_k = (len(k_orig) + 15) & ~15
        ext_base = 0x10000 + ext_off_in_k
    else:
        mode = "novafs_tail"
        # Place after actual non-zero end of NOVAFS in novaos.img (keeping 512-byte sector alignment)
        nv_start = fs_lba * 512
        last_nz = max(i for i in range(nv_start, len(img)) if img[i] != 0)
        ext_img_lba = (last_nz // 512) + 1
        ext_off_in_fs = (ext_img_lba - fs_lba) * 512
        ext_base = (fs_seg << 4) + ext_off_in_fs
        avail_tail = len(img) - ext_img_lba * 512
        assert avail_tail >= 4200, f"{ver_key}: insufficient img tail ({avail_tail} B)"

    cfg_path = work / "og_cfg.inc"
    cfg_lines = [
        f"%define EXT_BASE 0x{ext_base:x}",
        f"%define ERA_B {spec['era_b']}",
        f"%define IS_EOL {spec['is_eol']}",
        f"%define EOL_DAY {spec['eol_day']}",
        f"%define FN_DRAW_RECT 0x{hooks['draw_rect']:x}",
        f"%define FN_PRINT 0x{hooks['print']:x}",
        f"%define FN_PUTCHAR 0x{hooks['putchar']:x}",
        f"%define FN_GET_KEY 0x{hooks['get_key']:x}",
        f"%define FN_CLEAR_SCREEN 0x{hooks['clear_screen']:x}",
        f"%define FN_DRAW_MOUSE 0x{hooks['draw_mouse']:x}",
        f"%define FN_GUI_DESKTOP 0x{hooks['gui_desktop']:x}",
        f"%define FN_SKIP_SPACES 0x{hooks['skip_spaces']:x}",
        f"%define FN_PRINT_NUMBER 0x{hooks['print_number']:x}",
        f"%define VA_SW 0x{hooks['va_sw']:x}",
        f"%define VA_SH 0x{hooks['va_sh']:x}",
        f"%define VA_MX 0x{hooks['va_mx']:x}",
        f"%define VA_MY 0x{hooks['va_my']:x}",
        f"%define VA_CX 0x{hooks['va_cx']:x}",
        f"%define VA_CY 0x{hooks['va_cy']:x}",
        f"%define VA_TFG 0x{hooks['va_tfg']:x}",
        f"%define VA_TBG 0x{hooks['va_tbg']:x}",
        f"%define VA_TTBG 0x{hooks['va_ttbg']:x}",
        f"%define VA_NC 0x{hooks['va_nc']:x}",
        f"%define VA_INPUT 0x{hooks['va_input']:x}",
        f"%define VA_RL_LOOP 0x{hooks['rl_loop']:x}",
        f"%define VA_CLK_RES 0x{hooks['clk_tgt'] + 5:x}",
        f"%define VA_CMD_RES 0x{hooks['cmd_va'] + 15:x}",
        f"%define VA_SHOP_RES 0x{hooks['shop_entry'] + 10:x}",
        f"%define HAS_UPD_CHK {1 if hooks['va_upd_chk'] else 0}",
        f"%define VA_UPD_CHK 0x{hooks['va_upd_chk']:x}",
        f'%define STR_VER_SHORT "{spec["ver_short"]}"',
        f'%define STR_EOS_DATE "{spec["eos_date"]}"',
        f'%define STR_UPD_TARGET "{spec["upd_target"]}"',
    ]
    cfg_path.write_text("\n".join(cfg_lines) + "\n")
    ext_bin_path = work / "og_ext.bin"
    subprocess.run(["nasm", "-f", "bin", "-P", str(cfg_path), str(OG_EXT_ASM), "-o", str(ext_bin_path)], check=True)
    ext_bytes = ext_bin_path.read_bytes()
    print(f"  [ASM] mode={mode} EXT_BASE=0x{ext_base:05x} ext={len(ext_bytes)} B")

    # Replace version strings inside kernel first
    for old_s, new_s in spec["str_repls"]:
        equal_len_replace(k_orig, old_s, new_s)

    # Patch the hooks into k_orig
    if spec["era_b"]:
        patch_rel_branch(k_orig, hooks["gui_end"], 0xE9, ext_base + 0x00)
    else:
        patch_rel_branch(k_orig, hooks["gui_end"], 0xE8, ext_base + 0x00)
    patch_rel_branch(k_orig, hooks["clk_tgt"], 0xE9, ext_base + 0x08)
    patch_rel_branch(k_orig, hooks["cmd_va"], 0xE9, ext_base + 0x10)
    patch_rel_branch(k_orig, hooks["shop_entry"], 0xE9, ext_base + 0x18)

    if hooks["va_upd_chk"]:
        off_u = hooks["va_upd_chk"] - 0x10000
        # Verify exact bytes: mov rsi, imm64 (10B) + call print (5B) + call spinner (5B) + test rax,rax (3B = 48 85 C0)
        if k_orig[off_u + 10] == 0xE8 and k_orig[off_u + 15] == 0xE8 and k_orig[off_u + 20 : off_u + 23] == b"\x48\x85\xc0":
            rel_u = (ext_base + 0x20) - (hooks["va_upd_chk"] + 5)
            patch_u = struct.pack("<Bi", 0xE8, rel_u) + b"\x31\xc0" + b"\x90" * 16
            k_orig[off_u : off_u + 23] = patch_u
        else:
            print(f"  [WARN] Unexpected upd_chk bytes at 0x{hooks['va_upd_chk']:x}: {k_orig[off_u:off_u+24].hex()}")

    if mode == "kernel_tail":
        k_final = bytearray(ext_off_in_k + len(ext_bytes))
        k_final[:len(k_orig)] = k_orig
        k_final[ext_off_in_k:] = ext_bytes
        assert len(k_final) <= k_max_bytes, f"Kernel {len(k_final)} > max {k_max_bytes}"
        img[k_lba * 512 : k_lba * 512 + len(k_final)] = k_final
        fixed_nv = trim_novafs_for_memdisk(img, fs_lba, fs_sec, fs_seg)
        fs_final = fixed_nv if fixed_nv is not None else bytes(fs_orig)
    else:
        k_final = bytes(k_orig)
        assert len(k_final) <= k_max_bytes
        img[k_lba * 512 : k_lba * 512 + len(k_final)] = k_final
        ext_img_off = ext_img_lba * 512
        img[ext_img_off : ext_img_off + len(ext_bytes)] = ext_bytes
        new_fs_sec = ext_off_in_fs // 512 + (len(ext_bytes) + 511) // 512
        assert fs_lba + new_fs_sec <= len(img) // 512
        # Patch FS_SECTORS in stage2 inside img (find 66 B8 <fs_lba> 66 B9 <fs_sec>)
        pat_st2 = b"\x66\xb8" + struct.pack("<I", fs_lba) + b"\x66\xb9" + struct.pack("<I", fs_sec)
        idx_st2 = img[512:2560].find(pat_st2)
        assert idx_st2 != -1, "stage2 FS_SECTORS pattern not found"
        img[512 + idx_st2 + 8 : 512 + idx_st2 + 12] = struct.pack("<I", new_fs_sec)
        # Update UEFI NOVAFS.BIN identically
        fs_buf = bytearray(max(len(fs_orig), ext_off_in_fs + len(ext_bytes)))
        fs_buf[:len(fs_orig)] = fs_orig
        fs_buf[ext_off_in_fs : ext_off_in_fs + len(ext_bytes)] = ext_bytes
        fs_final = bytes(fs_buf)
        print(f"  [STAGE2] Bumped FS_SECTORS {fs_sec} -> {new_fs_sec} (ends LBA {fs_lba + new_fs_sec})")

    # Write updated files into iso_root
    k_path.write_bytes(k_final)
    fs_path.write_bytes(fs_final)
    img_path.write_bytes(img)
    (iso_root / "novaos.img").write_bytes(img)

    # Update efiboot.img
    subprocess.run(["mcopy", "-o", "-i", str(efi_img_path), str(k_path), "::/KERNEL.BIN"], check=True)
    subprocess.run(["mcopy", "-o", "-i", str(efi_img_path), str(k_path), "::/EFI/NOVA/KERNEL.BIN"], check=True)
    if mode == "novafs_tail" or (mode == "kernel_tail" and fixed_nv is not None):
        subprocess.run(["mcopy", "-o", "-i", str(efi_img_path), str(fs_path), "::/NOVAFS.BIN"], check=True)
        subprocess.run(["mcopy", "-o", "-i", str(efi_img_path), str(fs_path), "::/EFI/NOVA/NOVAFS.BIN"], check=True)
    if (iso_root / "efiboot.img").exists():
        (iso_root / "efiboot.img").write_bytes(efi_img_path.read_bytes())

    # Update isolinux.cfg
    for cfg_p in [iso_root / "boot" / "isolinux" / "isolinux.cfg", iso_root / "isolinux.cfg"]:
        if cfg_p.exists():
            txt = cfg_p.read_text(encoding="utf-8", errors="ignore")
            for old_s, new_s in spec["str_repls"]:
                txt = txt.replace(old_s, new_s)
            if spec["era_b"] and "(Notifications)" not in txt:
                txt = txt.replace(" - Installation", " + Notifications - Installation")
            cfg_p.write_text(txt, encoding="utf-8")

    # Update initramfs.cpio.gz
    initrd_p = iso_root / "boot" / "initramfs.cpio.gz"
    initrd_tmp = work / "initramfs_new.cpio.gz"
    rewrite_cpio_gz(
        initrd_p,
        initrd_tmp,
        {"novaos.img": bytes(img), "efiboot.img": efi_img_path.read_bytes()},
        spec["str_repls"],
    )
    shutil.copy2(initrd_tmp, initrd_p)

    # Inject updated Chrome.NOSP & YouTubeTV.NOSP when requested (.2 builds)
    if spec.get("include_apps"):
        for app_name in ("Chrome.NOSP", "YouTubeTV.NOSP"):
            for cand in [
                Path("/var/tmp/nosp_repo_27500_p2") / app_name,
                ROOT.parent / "NovaOS_real" / "release_27500" / app_name,
            ]:
                if cand.exists():
                    shutil.copy2(cand, iso_root / app_name)
                    break

    # Rebuild ISO cleanly
    out_iso_dir.mkdir(parents=True, exist_ok=True)
    out_krn_dir.mkdir(parents=True, exist_ok=True)
    out_iso = out_iso_dir / f"NovaOS-{ver_key}.iso"
    out_krn = out_krn_dir / f"novaos-{ver_key.replace('.', '')}.bin"
    out_krn.write_bytes(k_final)

    subprocess.run([
        "xorriso", "-as", "mkisofs",
        "-iso-level", "3", "-full-iso9660-filenames", "-volid", "NOVAOS_INST",
        "-b", "boot/isolinux/isolinux.bin", "-c", "boot/isolinux/boot.cat",
        "-no-emul-boot", "-boot-load-size", "4", "-boot-info-table",
        "-eltorito-alt-boot", "-e", "boot/efiboot.img", "-no-emul-boot", "-isohybrid-gpt-basdat",
        "-output", str(out_iso), str(iso_root),
    ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    print(f"  [ISO] Built {out_iso} ({out_iso.stat().st_size // 1024} KiB) + {out_krn.name}")
    shutil.rmtree(work)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--targets", nargs="*", default=["1.00.0000.1", "1.01.0000.1", "1.03.5000"])
    ap.add_argument("--iso-cache", default="/var/tmp/og_iso_cache")
    ap.add_argument("--out-iso-dir", default="/var/tmp/og_patched_isos")
    ap.add_argument("--out-krn-dir", default="/var/tmp/og_patched_kernels")
    ap.add_argument("--clean-cache", action="store_true")
    args = ap.parse_args()

    cache = Path(args.iso_cache)
    cache.mkdir(parents=True, exist_ok=True)
    local_100 = Path("/mnt/c/Users/aidan/.gemini/antigravity/brain/ba770e27-cfc2-4b4e-be8f-1af3e0a2b90f/scratch/og_chk/og100.iso")
    if local_100.exists() and not (cache / "NovaOS_1.00_Release.iso").exists():
        shutil.copy2(local_100, cache / "NovaOS_1.00_Release.iso")

    for t in args.targets:
        patch_one_target(t, TARGETS[t], cache, Path(args.out_iso_dir), Path(args.out_krn_dir))
        if args.clean_cache:
            # Remove OG iso if no more targets in this run need it
            og_file = cache / f"{TARGETS[t]['og_tag']}.iso"
            remaining = [x for x in args.targets[args.targets.index(t) + 1 :] if TARGETS[x]["og_tag"] == TARGETS[t]["og_tag"]]
            if not remaining and og_file.exists():
                og_file.unlink()


if __name__ == "__main__":
    main()
