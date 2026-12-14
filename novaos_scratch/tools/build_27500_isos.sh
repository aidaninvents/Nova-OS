#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="/var/tmp/n276_v1"
OUT32="/var/tmp/n276_32_v1"
OUT275="/var/tmp/n275_v2"
OUT103="/var/tmp/n1032_v1"
REL_DIR="${REL_DIR:-$ROOT/../release_27500}"
SKIP_COMPILE="${SKIP_COMPILE:-0}"
ONLY_EN="${ONLY_EN:-0}"
ISO_BATCH="${ISO_BATCH:-all}"
export TMPDIR="${TMPDIR:-/var/tmp/mk_tmp}"
mkdir -p "$OUT" "$OUT32" "$OUT275" "$OUT103" "$REL_DIR" "$TMPDIR"

if [ "$SKIP_COMPILE" != "1" ]; then
echo "=== 1. Compiling Bare-Metal x86_64 & x86 (32-bit) Kernels (27900 Final Beta, Betas 27100..27600 & 1.03.5000.2) ==="
bash "$ROOT/tools/build_kernel.sh" "$OUT" 0 27900 10 0 "" 64
bash "$ROOT/tools/build_kernel.sh" "$OUT32" 0 27900 10 0 "" 32
cp -u "$OUT/libbearssl.a" "$OUT275/libbearssl.a"
bash "$ROOT/tools/build_kernel.sh" "$OUT275" 0 27500 6
cp -u "$OUT/libbearssl.a" "$OUT103/libbearssl.a"
bash "$ROOT/tools/build_kernel.sh" "$OUT103" 1 10350002 0 0 "1.03.5000.2"
for pair in "27400:5" "27300:4" "27200:3" "27100:2"; do
    B_NUM="${pair%%:*}"
    B_IDX="${pair##*:}"
    BOUT="/var/tmp/n${B_NUM}_v1"
    mkdir -p "$BOUT"
    cp -u "$OUT/libbearssl.a" "$BOUT/libbearssl.a"
    bash "$ROOT/tools/build_kernel.sh" "$BOUT" 0 "$B_NUM" "$B_IDX"
done

echo "=== 1b. Compiling 1.00 - 1.02.5000 Minimal .1 EOL & Prepared 1.00/1.01 .2 Security Kernels ==="
for bver in 1.00.0000.1 1.00.0000.2 1.01.0000.1 1.01.0000.2 1.02.0000.1 1.02.1000.1 1.02.2000.1 1.02.3000.1 1.02.4000.1 1.02.5000.1; do
    btag="${bver//./}"
    DOUT="/var/tmp/ndot1_${btag}"
    mkdir -p "$DOUT"
    cp -u "$OUT103/"*.o "$DOUT/" 2>/dev/null || true
    cp -u "$OUT103/libbearssl.a" "$DOUT/libbearssl.a"
    rm -f "$DOUT/state_i18n.o" "$DOUT/ui_core.o" "$DOUT/core_apps.o" "$DOUT/kernel_main.o"
    bash "$ROOT/tools/build_kernel.sh" "$DOUT" 1 10350001 0 1 "$bver" >/dev/null
    echo "[EOL] $bver -> $DOUT/novaos.elf ($(stat -c%s "$DOUT/novaos.elf") B)"
done

echo "=== 1c. Building Chrome.NOSP (64-bit & 32-bit QuickJS ES2023 + LiteHTML CSS3) + .NOSP Repo ==="
python3 "$ROOT/tools/build_nosp27500_repo.py" /var/tmp/nosp_repo_27500_p2_32 --arch 32 >/dev/null
python3 "$ROOT/tools/build_nosp27500_repo.py" /var/tmp/nosp_repo_27500_p2 >/dev/null
echo "[NOSP] Built Chrome.NOSP x64 ($(stat -c%s /var/tmp/nosp_repo_27500_p2/Chrome.NOSP) B) & x86-32bit ($(stat -c%s /var/tmp/nosp_repo_27500_p2_32/Chrome.NOSP) B)"
fi

echo "=== 2. Compiling BIOS MBR + Stage2 + UEFI BOOTX64.EFI ==="
nasm -f bin "$ROOT/boot/disk_mbr.asm" -o "$OUT/mbr.bin"
MBR_SZ=$(stat -c%s "$OUT/mbr.bin")
if [ "$MBR_SZ" -ne 512 ]; then
    echo "ERROR: mbr.bin must be 512 bytes, got $MBR_SZ"
    exit 1
fi

nasm -f elf32 "$ROOT/boot/disk_stage2.asm" -o "$OUT/disk_stage2.o"
gcc -m32 -ffreestanding -nostdlib -fno-stack-protector -fno-pic -fno-pie \
    -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -O2 -Wall -Wextra \
    -c "$ROOT/boot/stage2_elf.c" -o "$OUT/stage2_elf.o"
ld -m elf_i386 --oformat binary -T "$ROOT/boot/stage2.ld" \
    -o "$OUT/stage2.bin" "$OUT/disk_stage2.o" "$OUT/stage2_elf.o"
ST2_SZ=$(stat -c%s "$OUT/stage2.bin")
if [ "$ST2_SZ" -gt 32768 ]; then
    echo "ERROR: stage2.bin exceeds 32 KiB MBR load limit ($ST2_SZ B)"
    exit 1
fi

nasm -f bin "$ROOT/boot/efi_boot.asm" -o "$OUT/bootx64.efi"
EFI_SZ=$(stat -c%s "$OUT/bootx64.efi")
KRN_SZ=$(stat -c%s "$OUT/novaos.elf")
echo "[BOOT] mbr=${MBR_SZ} B | stage2=${ST2_SZ} B | efi=${EFI_SZ} B | kernel=${KRN_SZ} B"

echo "=== 3. Packing NVBP275 bootpack.bin (64-bit & 32-bit) ==="
python3 - <<PY
import struct
from pathlib import Path
out = Path("$OUT")
out32 = Path("$OUT32")
mbr = (out / "mbr.bin").read_bytes()
st2 = (out / "stage2.bin").read_bytes()
efi = (out / "bootx64.efi").read_bytes()
krn = (out / "novaos.elf").read_bytes()
hdr = struct.pack("<8sIIII", b"NVBP275\x00", len(mbr), len(st2), len(efi), len(krn))
(out / "bootpack.bin").write_bytes(hdr + mbr + st2 + efi + krn)
print(f"[PACK-64] bootpack.bin = {len(hdr)+len(mbr)+len(st2)+len(efi)+len(krn)} B")
k32 = (out32 / "novaos32.elf").read_bytes()
h32 = struct.pack("<8sIIII", b"NVBP275\x00", len(mbr), len(st2), len(efi), len(k32))
(out32 / "bootpack.bin").write_bytes(h32 + mbr + st2 + efi + k32)
print(f"[PACK-32] bootpack.bin = {len(h32)+len(mbr)+len(st2)+len(efi)+len(k32)} B")
PY

make_iso() {
    local iso_name="$1"
    local mode="$2"
    local stage="$OUT/iso_${mode}"
    rm -rf "$stage"
    mkdir -p "$stage/boot/grub" "$stage/drivers" "$stage/patches" "$stage/apps"
    cp "$OUT/novaos.elf" "$stage/boot/novaos.elf"
    cp "$OUT/bootpack.bin" "$stage/boot/bootpack.bin"
    if [ -d "/var/tmp/nosp_repo_27500_p2/offline-drivers" ]; then
        find /var/tmp/nosp_repo_27500_p2/offline-drivers -maxdepth 1 -name '*.NOSP' -exec cp -t "$stage/drivers/" {} +
        [ -f "/var/tmp/nosp_repo_27500_p2/NovaDrivers1000.pak" ] && cp "/var/tmp/nosp_repo_27500_p2/NovaDrivers1000.pak" "$stage/drivers/NovaDrivers1000.pak"
    elif [ -d "/var/tmp/nosp_repo_27500_p2/wifi-drivers" ]; then
        find /var/tmp/nosp_repo_27500_p2/wifi-drivers -maxdepth 1 -name '*.NOSP' -exec cp -t "$stage/drivers/" {} +
    elif [ -d "$REL_DIR/sample_wifi_nosp" ]; then
        cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$stage/drivers/" 2>/dev/null || true
    fi
    local patch_src="/var/tmp/nosp_repo_27500_p2"
    [ ! -f "$patch_src/Chrome.NOSP" ] && patch_src="/var/tmp/nosp_repo_27500"
    if [ -f "$patch_src/Chrome.NOSP" ]; then
        cp "$patch_src/Chrome.NOSP" "$stage/patches/Chrome.NOSP"
        cp "$patch_src/Chrome.NOSP" "$stage/patches/KB202612-P3.NOSP"
        cp "$patch_src/Chrome.NOSP" "$stage/patches/KB202612-P2.NOSP"
        for appn in Chrome.NOSP Setup.NOSP EXEtoNOSP.NOSP Terminal.NOSP Calculator.NOSP Notepad.NOSP SystemMonitor.NOSP NetTools.NOSP PaintStudio.NOSP Minesweeper.NOSP StickyNotes.NOSP MusicPlayer.NOSP Calendar.NOSP ColorStudio.NOSP Sudoku.NOSP MemoryMatch.NOSP FocusTimer.NOSP NovaBench.NOSP NovaPiano.NOSP Mail.NOSP; do
            [ -f "$patch_src/$appn" ] && cp "$patch_src/$appn" "$stage/apps/$appn"
        done
        [ -f "$patch_src/Setup.NOSP" ] && cp "$patch_src/Setup.NOSP" "$stage/setup.nosp"
        cp "$patch_src/updates/UT27900-FINAL.json" "$stage/patches/UT27900-FINAL.json" 2>/dev/null || true
    fi

    if [ "$mode" = "MultiLang" ]; then
        cat > "$stage/boot/grub/grub.cfg" <<'EOF'
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=5
set default=0

menuentry "Nova OS 2.00 Final Beta (Build 27900) - English (US)" {
    multiboot2 /boot/novaos.elf lang=en-US
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Final Beta (Build 27900) - Italiano (IT)" {
    multiboot2 /boot/novaos.elf lang=it-IT
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Final Beta (Build 27900) - Espanol (ES)" {
    multiboot2 /boot/novaos.elf lang=es-ES
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Final Beta (Build 27900) - Francais (FR)" {
    multiboot2 /boot/novaos.elf lang=fr-FR
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Final Beta (Build 27900) - Deutsch (DE)" {
    multiboot2 /boot/novaos.elf lang=de-DE
    module2 /boot/bootpack.bin bootpack
}
EOF
    else
        local lang_arg="en-US"
        [ "$mode" = "ES" ] && lang_arg="es-ES"
        [ "$mode" = "IT" ] && lang_arg="it-IT"
        cat > "$stage/boot/grub/grub.cfg" <<EOF
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=0
set default=0

menuentry "Nova OS 2.00 Final Beta (Build 27900) - $mode" {
    multiboot2 /boot/novaos.elf lang=$lang_arg
    module2 /boot/bootpack.bin bootpack
}
EOF
    fi

    grub-mkrescue -o "$REL_DIR/$iso_name" "$stage" -- -compliance iso_9660_level=3 -volid "NOVAOS_27900"
    rm -rf "$stage"
    ls -lh "$REL_DIR/$iso_name"
}

make_iso_32() {
    local iso_name="$1"
    local mode="$2"
    local stage="$OUT32/iso_${mode}"
    rm -rf "$stage"
    mkdir -p "$stage/boot/grub" "$stage/drivers" "$stage/patches" "$stage/apps"
    cp "$OUT32/novaos32.elf" "$stage/boot/novaos.elf"
    cp "$OUT32/bootpack.bin" "$stage/boot/bootpack.bin"
    if [ -d "/var/tmp/nosp_repo_27500_p2/offline-drivers" ]; then
        find /var/tmp/nosp_repo_27500_p2/offline-drivers -maxdepth 1 -name '*.NOSP' -exec cp -t "$stage/drivers/" {} +
        [ -f "/var/tmp/nosp_repo_27500_p2/NovaDrivers1000.pak" ] && cp "/var/tmp/nosp_repo_27500_p2/NovaDrivers1000.pak" "$stage/drivers/NovaDrivers1000.pak"
    elif [ -d "/var/tmp/nosp_repo_27500_p2/wifi-drivers" ]; then
        find /var/tmp/nosp_repo_27500_p2/wifi-drivers -maxdepth 1 -name '*.NOSP' -exec cp -t "$stage/drivers/" {} +
    elif [ -d "$REL_DIR/sample_wifi_nosp" ]; then
        cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$stage/drivers/" 2>/dev/null || true
    fi
    local patch_src="/var/tmp/nosp_repo_27500_p2_32"
    if [ -f "$patch_src/Chrome.NOSP" ]; then
        cp "$patch_src/Chrome.NOSP" "$stage/patches/Chrome.NOSP"
        for appn in Chrome.NOSP Setup.NOSP EXEtoNOSP.NOSP Terminal.NOSP Calculator.NOSP Notepad.NOSP SystemMonitor.NOSP NetTools.NOSP PaintStudio.NOSP Minesweeper.NOSP StickyNotes.NOSP MusicPlayer.NOSP Calendar.NOSP ColorStudio.NOSP Sudoku.NOSP MemoryMatch.NOSP FocusTimer.NOSP NovaBench.NOSP NovaPiano.NOSP Mail.NOSP; do
            [ -f "$patch_src/$appn" ] && cp "$patch_src/$appn" "$stage/apps/$appn"
        done
        [ -f "$patch_src/Setup.NOSP" ] && cp "$patch_src/Setup.NOSP" "$stage/setup.nosp"
    fi

    if [ "$mode" = "MultiLang" ]; then
        cat > "$stage/boot/grub/grub.cfg" <<'EOF'
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=5
set default=0

menuentry "Nova OS 2.00 Final Beta (Build 27900, 32-bit x86) - English (US)" {
    multiboot2 /boot/novaos.elf lang=en-US
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Final Beta (Build 27900, 32-bit x86) - Italiano (IT)" {
    multiboot2 /boot/novaos.elf lang=it-IT
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Final Beta (Build 27900, 32-bit x86) - Espanol (ES)" {
    multiboot2 /boot/novaos.elf lang=es-ES
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Final Beta (Build 27900, 32-bit x86) - Francais (FR)" {
    multiboot2 /boot/novaos.elf lang=fr-FR
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Final Beta (Build 27900, 32-bit x86) - Deutsch (DE)" {
    multiboot2 /boot/novaos.elf lang=de-DE
    module2 /boot/bootpack.bin bootpack
}
EOF
    else
        local lang_arg="en-US"
        [ "$mode" = "ES" ] && lang_arg="es-ES"
        [ "$mode" = "IT" ] && lang_arg="it-IT"
        cat > "$stage/boot/grub/grub.cfg" <<EOF
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=0
set default=0

menuentry "Nova OS 2.00 Final Beta (Build 27900, 32-bit x86) - $mode" {
    multiboot2 /boot/novaos.elf lang=$lang_arg
    module2 /boot/bootpack.bin bootpack
}
EOF
    fi

    grub-mkrescue -o "$REL_DIR/$iso_name" "$stage" -- -compliance iso_9660_level=3 -volid "NOVAOS_27900_32"
    rm -rf "$stage"
    ls -lh "$REL_DIR/$iso_name"
}

echo "=== 4. Building Pure Bare-Metal Build 27900 Hybrid ISOs (64-bit x64 + 32-bit x86, Zero Linux) ==="
if [ "$ISO_BATCH" = "all" ] || [ "$ISO_BATCH" = "en" ]; then
    make_iso "NovaOS-2.00-FinalBeta-27900-x64-EN.iso" "EN"
    make_iso_32 "NovaOS-2.00-FinalBeta-27900-x86-32bit-EN.iso" "EN"
fi
if [ "$ISO_BATCH" = "all" ] && [ "$ONLY_EN" != "1" ] || [ "$ISO_BATCH" = "x64_lang" ]; then
    make_iso "NovaOS-2.00-FinalBeta-27900-x64-MultiLang.iso" "MultiLang"
    make_iso "NovaOS-2.00-FinalBeta-27900-x64-ES.iso" "ES"
    make_iso "NovaOS-2.00-FinalBeta-27900-x64-IT.iso" "IT"
fi
if [ "$ISO_BATCH" = "all" ] && [ "$ONLY_EN" != "1" ] || [ "$ISO_BATCH" = "x86_lang" ]; then
    make_iso_32 "NovaOS-2.00-FinalBeta-27900-x86-32bit-MultiLang.iso" "MultiLang"
    make_iso_32 "NovaOS-2.00-FinalBeta-27900-x86-32bit-ES.iso" "ES"
    make_iso_32 "NovaOS-2.00-FinalBeta-27900-x86-32bit-IT.iso" "IT"
fi

if [ "$ISO_BATCH" = "all" ] && [ "$ONLY_EN" != "1" ] || [ "$ISO_BATCH" = "lts" ]; then
echo "=== 5. Packing NVBP275 bootpack for 1.03.5000.2 & Building 1.03.5000.2 Bugfix ISOs (1.03.5000.1 frozen) ==="
python3 - <<PY
import struct
from pathlib import Path
out = Path("$OUT")
out103 = Path("$OUT103")
mbr = (out / "mbr.bin").read_bytes()
st2 = (out / "stage2.bin").read_bytes()
efi = (out / "bootx64.efi").read_bytes()
krn = (out103 / "novaos.elf").read_bytes()
hdr = struct.pack("<8sIIII", b"NVBP275\x00", len(mbr), len(st2), len(efi), len(krn))
(out103 / "bootpack.bin").write_bytes(hdr + mbr + st2 + efi + krn)
print(f"[PACK-103] bootpack.bin = {len(hdr)+len(mbr)+len(st2)+len(efi)+len(krn)} B")
PY

make_iso_103() {
    local iso_name="$1"
    local mode="$2"
    local stage="$OUT103/iso_${mode}"
    rm -rf "$stage"
    mkdir -p "$stage/boot/grub" "$stage/drivers" "$stage/patches" "$stage/apps"
    cp "$OUT103/novaos.elf" "$stage/boot/novaos.elf"
    cp "$OUT103/bootpack.bin" "$stage/boot/bootpack.bin"
    if [ -d "/var/tmp/nosp_repo_27500_p2/wifi-drivers" ]; then
        find /var/tmp/nosp_repo_27500_p2/wifi-drivers -maxdepth 1 -name '*.NOSP' -exec cp -t "$stage/drivers/" {} +
    elif [ -d "$REL_DIR/sample_wifi_nosp" ]; then
        cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$stage/drivers/" 2>/dev/null || true
    fi
    local patch_src="/var/tmp/nosp_repo_27500_p2"
    [ ! -f "$patch_src/Chrome.NOSP" ] && patch_src="/var/tmp/nosp_repo_27500"
    if [ -f "$patch_src/Chrome.NOSP" ]; then
        cp "$patch_src/Chrome.NOSP" "$stage/patches/Chrome.NOSP"
        cp "$patch_src/Chrome.NOSP" "$stage/patches/KB202612-P3.NOSP"
        cp "$patch_src/Chrome.NOSP" "$stage/patches/KB202612-P2.NOSP"
        for appn in Chrome.NOSP EXEtoNOSP.NOSP Terminal.NOSP Calculator.NOSP Notepad.NOSP SystemMonitor.NOSP NetTools.NOSP PaintStudio.NOSP Minesweeper.NOSP StickyNotes.NOSP MusicPlayer.NOSP Calendar.NOSP ColorStudio.NOSP Sudoku.NOSP MemoryMatch.NOSP FocusTimer.NOSP NovaBench.NOSP NovaPiano.NOSP Mail.NOSP; do
            [ -f "$patch_src/$appn" ] && cp "$patch_src/$appn" "$stage/apps/$appn"
        done
        cp "$patch_src/updates/UT10350002-202612-P5.json" "$stage/patches/UT10350002-202612-P5.json" 2>/dev/null || true
    fi
    if [ "$mode" = "MultiLang" ]; then
        cat > "$stage/boot/grub/grub.cfg" <<'EOF'
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=5
set default=0

menuentry "NovaOS 1.03.5000.2 (Bugfix + Chrome ES2023) - English (US)" {
    multiboot2 /boot/novaos.elf lang=en-US
    module2 /boot/bootpack.bin bootpack
}
menuentry "NovaOS 1.03.5000.2 (Bugfix + Chrome ES2023) - Italiano (IT)" {
    multiboot2 /boot/novaos.elf lang=it-IT
    module2 /boot/bootpack.bin bootpack
}
menuentry "NovaOS 1.03.5000.2 (Bugfix + Chrome ES2023) - Espanol (ES)" {
    multiboot2 /boot/novaos.elf lang=es-ES
    module2 /boot/bootpack.bin bootpack
}
EOF
    else
        cat > "$stage/boot/grub/grub.cfg" <<'EOF'
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=0
set default=0

menuentry "NovaOS 1.03.5000.2 (Bugfix + Chrome ES2023)" {
    multiboot2 /boot/novaos.elf lang=en-US
    module2 /boot/bootpack.bin bootpack
}
EOF
    fi
    grub-mkrescue -o "$REL_DIR/$iso_name" "$stage" -- -compliance iso_9660_level=3 -volid "NOVAOS_1032" >/dev/null 2>&1
    rm -rf "$stage"
    ls -lh "$REL_DIR/$iso_name"
}

make_iso_103 "NovaOS-1.03.5000.2-MultiLang.iso" "MultiLang"
make_iso_103 "NovaOS-1.03.5000.2-EN.iso" "EN"
fi

make_iso_eol2() {
    local bver="$1"
    local btag="${bver//./}"
    local ksrc="/var/tmp/ndot1_${btag}/novaos.elf"
    local stage="$OUT103/iso_eol_${btag}"
    local iso_name="NovaOS-${bver}-EN.iso"
    rm -rf "$stage"
    mkdir -p "$stage/boot/grub" "$stage/apps"
    cp "$ksrc" "$stage/boot/novaos.elf"
    python3 - <<PY
import struct
from pathlib import Path
out = Path("$OUT")
k = Path("$ksrc").read_bytes()
m = (out / "mbr.bin").read_bytes()
s = (out / "stage2.bin").read_bytes()
e = (out / "bootx64.efi").read_bytes()
hdr = struct.pack("<8sIIII", b"NVBP275\x00", len(m), len(s), len(e), len(k))
Path("$stage/boot/bootpack.bin").write_bytes(hdr + m + s + e + k)
PY
    local patch_src="/var/tmp/nosp_repo_27500_p2"
    [ -f "$patch_src/Terminal.NOSP" ] && cp "$patch_src/Terminal.NOSP" "$stage/apps/Terminal.NOSP"
    cat > "$stage/boot/grub/grub.cfg" <<EOF
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=0
set default=0

menuentry "NovaOS ${bver} (Prepared EOL .2 Update)" {
    multiboot2 /boot/novaos.elf lang=en-US
    module2 /boot/bootpack.bin bootpack
}
EOF
    grub-mkrescue -o "$REL_DIR/$iso_name" "$stage" -- -compliance iso_9660_level=3 -volid "NOVAOS_${btag}" >/dev/null 2>&1
    rm -rf "$stage"
    ls -lh "$REL_DIR/$iso_name"
}

if [ "$ISO_BATCH" = "all" ] && [ "$ONLY_EN" != "1" ] || [ "$ISO_BATCH" = "eol2" ]; then
echo "=== 5b. Building Prepared 1.00.0000.2 & 1.01.0000.2 Pre-EOL ISOs ==="
make_iso_eol2 "1.00.0000.2"
make_iso_eol2 "1.01.0000.2"
fi

if [ "$ISO_BATCH" = "all" ] || [ "$ISO_BATCH" = "media" ] || [ "$ONLY_EN" = "1" ]; then
echo "=== 6. Building Removable Media Driver Packs (Floppy FAT12, USB FAT32 2112 Drivers, DVD ISO 2112 Drivers) ==="
WIFI_REPO_DIR="/var/tmp/nosp_repo_27500_p2/wifi-drivers"
if [ -d "$REL_DIR/sample_wifi_nosp" ] || [ -d "$WIFI_REPO_DIR" ]; then
    rm -f "$REL_DIR/NovaOS-WiFi-Drivers-Floppy.img" "$REL_DIR/NovaOS-WiFi-Drivers-USB.img" "$REL_DIR/NovaOS-WiFi-Drivers-Pack.iso"
    FL_TMP="$OUT/floppy.img"
    USB_TMP="$OUT/usb.img"
    rm -f "$FL_TMP" "$USB_TMP"
    truncate -s 1474560 "$FL_TMP"
    mkfs.fat -F 12 -n "NOVA_DRV_A" "$FL_TMP" >/dev/null
    [ -d "$REL_DIR/sample_wifi_nosp" ] && mcopy -i "$FL_TMP" "$REL_DIR/sample_wifi_nosp/WiFi-"*.NOSP ::/
    cp "$FL_TMP" "$REL_DIR/NovaOS-WiFi-Drivers-Floppy.img"
    echo "Floppy A: contents:" && mdir -i "$REL_DIR/NovaOS-WiFi-Drivers-Floppy.img" ::/ | head -n 15

    USB_SRC_DRV="$WIFI_REPO_DIR"
    [ ! -d "$USB_SRC_DRV" ] && USB_SRC_DRV="$REL_DIR/sample_wifi_nosp"
    python3 "$ROOT/tools/mk_driver_usb.py" "$USB_TMP" "$USB_SRC_DRV" \
        "$REL_DIR/sample_wifi_nosp/"*.NOSP \
        "/var/tmp/nosp_repo_27500_p2/Chrome.NOSP" \
        "/var/tmp/nosp_repo_27500_p2/Terminal.NOSP"
    cp "$USB_TMP" "$REL_DIR/NovaOS-WiFi-Drivers-USB.img"
    rm -f "$FL_TMP" "$USB_TMP"
    echo "USB U:/drivers count:" && mdir -b -i "$REL_DIR/NovaOS-WiFi-Drivers-USB.img" ::/drivers/ | wc -l

    DRV_STAGE="$OUT/drv_pack_iso"
    rm -rf "$DRV_STAGE"
    mkdir -p "$DRV_STAGE/drivers"
    if [ -d "$WIFI_REPO_DIR" ]; then
        find "$WIFI_REPO_DIR" -maxdepth 1 -name '*.NOSP' -exec cp -t "$DRV_STAGE/drivers/" {} +
    elif [ -d "$REL_DIR/sample_wifi_nosp" ]; then
        cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$DRV_STAGE/drivers/"
    fi
    [ -f "/var/tmp/nosp_repo_27500_p2/NovaDrivers1000.pak" ] && cp "/var/tmp/nosp_repo_27500_p2/NovaDrivers1000.pak" "$DRV_STAGE/" 2>/dev/null || true
    [ -d "$REL_DIR/sample_wifi_nosp" ] && cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$DRV_STAGE/" 2>/dev/null || true
    xorriso -as mkisofs -iso-level 3 -V "NOVA_WIFI_DRV" -o "$REL_DIR/NovaOS-WiFi-Drivers-Pack.iso" "$DRV_STAGE" >/dev/null 2>&1
    rm -rf "$DRV_STAGE"
    ls -lh "$REL_DIR/NovaOS-WiFi-Drivers-"*
fi
fi
echo "ALL_27500_AND_103_ISOS_BUILT_OK"
