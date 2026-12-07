#!/usr/bin/env python3
"""Fast deterministic FAT16 disk image generator for NovaOS removable USB media (2112+ drivers)."""
import math
import os
import struct
import sys
from pathlib import Path


def lfn_checksum(sfn11: bytes) -> int:
    s = 0
    for b in sfn11:
        s = (((s & 1) << 7) + (s >> 1) + b) & 0xFF
    return s


def make_lfn_entries(name: str, sfn11: bytes) -> bytearray:
    cs = lfn_checksum(sfn11)
    u16 = name.encode("utf-16-le") + b"\x00\x00"
    n_ents = (len(u16) + 25) // 26
    padded = u16 + b"\xFF" * (n_ents * 26 - len(u16))
    out = bytearray()
    for seq in range(n_ents, 0, -1):
        chunk = padded[(seq - 1) * 26 : seq * 26]
        ord_b = seq | (0x40 if seq == n_ents else 0)
        out += struct.pack("<B10sBBB12sH4s", ord_b, chunk[0:10], 0x0F, 0, cs, chunk[10:22], 0, chunk[22:26])
    return out


def make_sfn_entry(sfn11: bytes, attr: int, clus: int, size: int) -> bytes:
    return struct.pack("<11sBBBHHHHHHHL", sfn11, attr, 0, 0, 0, 0, 0, 0, 0, 0, clus & 0xFFFF, size)


def build_fat16_image(out_img: Path, size_bytes: int, root_files: list[Path], drv_files: list[Path], label: str = "NOVA_USB_U") -> None:
    bps = 512
    spc = 4  # 2048 B cluster
    clus_bytes = bps * spc
    total_secs = size_bytes // bps
    res_secs = 4
    nfats = 2
    root_ents = 512
    root_secs = (root_ents * 32) // bps
    data_clus_est = (total_secs - res_secs - root_secs) // spc
    fatsz = (data_clus_est * 2 + bps - 1) // bps
    data_lba = res_secs + nfats * fatsz + root_secs
    total_clus = (total_secs - data_lba) // spc
    assert total_clus < 65525, f"Too many clusters for FAT16: {total_clus}"

    img = bytearray(total_secs * bps)
    fat = bytearray(fatsz * bps)
    struct.pack_into("<HH", fat, 0, 0xFFF8, 0xFFFF)

    next_clus = 2

    def alloc_chain(nbytes: int) -> tuple[int, list[int]]:
        nonlocal next_clus
        nclus = max(1, (nbytes + clus_bytes - 1) // clus_bytes)
        if next_clus + nclus - 2 > total_clus + 1:
            raise RuntimeError(f"USB image full at cluster {next_clus}")
        c0 = next_clus
        chain = []
        for i in range(nclus):
            c = next_clus
            next_clus += 1
            chain.append(c)
            nxt = (c + 1) if (i + 1 < nclus) else 0xFFFF
            struct.pack_into("<H", fat, c * 2, nxt)
        return c0, chain

    def write_data(chain: list[int], raw: bytes) -> None:
        for i, c in enumerate(chain):
            chunk = raw[i * clus_bytes : (i + 1) * clus_bytes]
            off = (data_lba + (c - 2) * spc) * bps
            img[off : off + len(chunk)] = chunk

    # Build drivers/ directory bytes first
    drv_dir_bytes = bytearray()
    for idx, fp in enumerate(drv_files):
        raw = fp.read_bytes()
        c0, chain = alloc_chain(len(raw))
        write_data(chain, raw)
        sfn = f"DRV{idx:05d}NSP".encode("ascii")
        drv_dir_bytes += make_lfn_entries(fp.name, sfn)
        drv_dir_bytes += make_sfn_entry(sfn, 0x20, c0, len(raw))

    drv_c0, drv_chain = alloc_chain(len(drv_dir_bytes))
    # Prepend . and .. entries at exact cluster start
    dots = make_sfn_entry(b".          ", 0x10, drv_c0, 0) + make_sfn_entry(b"..         ", 0x10, 0, 0)
    full_drv_dir = dots + drv_dir_bytes
    if len(full_drv_dir) > len(drv_chain) * clus_bytes:
        # Allocate 1 extra cluster cleanly before writing
        extra_c = next_clus
        next_clus += 1
        struct.pack_into("<H", fat, drv_chain[-1] * 2, extra_c)
        struct.pack_into("<H", fat, extra_c * 2, 0xFFFF)
        drv_chain.append(extra_c)
    write_data(drv_chain, bytes(full_drv_dir))

    # Root directory
    root_bytes = bytearray()
    vol_lbl = label.encode("ascii")[:11].ljust(11, b" ")
    root_bytes += make_sfn_entry(vol_lbl, 0x08, 0, 0)
    drv_sfn = b"DRIVERS    "
    root_bytes += make_lfn_entries("drivers", drv_sfn)
    root_bytes += make_sfn_entry(drv_sfn, 0x10, drv_c0, 0)
    for idx, fp in enumerate(root_files):
        raw = fp.read_bytes()
        c0, chain = alloc_chain(len(raw))
        write_data(chain, raw)
        ext = (fp.suffix.lstrip(".")[:3] or "BIN").upper().ljust(3, " ")
        sfn = f"RF{idx:06d}{ext}"[:11].encode("ascii")
        root_bytes += make_lfn_entries(fp.name, sfn)
        root_bytes += make_sfn_entry(sfn, 0x20, c0, len(raw))

    assert len(root_bytes) <= root_secs * bps
    root_off = (res_secs + nfats * fatsz) * bps
    img[root_off : root_off + len(root_bytes)] = root_bytes

    # Write FAT copies
    for fidx in range(nfats):
        foff = (res_secs + fidx * fatsz) * bps
        img[foff : foff + len(fat)] = fat

    # BPB sector 0
    bpb = bytearray(512)
    bpb[0:3] = b"\xEB\x3C\x90"
    bpb[3:11] = b"MSDOS5.0"
    struct.pack_into("<HBHBHHBHHHLL", bpb, 11, bps, spc, res_secs, nfats, root_ents,
                     0 if total_secs >= 65536 else total_secs, 0xF8, fatsz, 63, 255, 0,
                     total_secs if total_secs >= 65536 else 0)
    bpb[36] = 0x80
    bpb[38] = 0x29
    struct.pack_into("<I", bpb, 39, 0x27602026)
    bpb[43:54] = vol_lbl
    bpb[54:62] = b"FAT16   "
    bpb[510:512] = b"\x55\xAA"
    img[0:512] = bpb

    out_img.write_bytes(img)
    print(f"[USB-FAT16] Built {out_img} ({size_bytes >> 20} MB): drivers={len(drv_files)}, root={len(root_files)}, used_clus={next_clus}/{total_clus}")


if __name__ == "__main__":
    out_p = Path(sys.argv[1])
    drv_dir = Path(sys.argv[2])
    root_paths = [Path(p) for p in sys.argv[3:] if os.path.isfile(p)]
    drvs = sorted(drv_dir.glob("*.NOSP")) if drv_dir.is_dir() else []
    build_fat16_image(out_p, 58720256, root_paths, drvs)
