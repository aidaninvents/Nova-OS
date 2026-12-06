#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="/var/tmp/n275_v2"
OUT103="/var/tmp/n1032_v1"
REL_DIR="$ROOT/../release_27500"
mkdir -p "$OUT" "$OUT103" "$REL_DIR"

echo "=== 1. Compiling Bare-Metal x86_64 Kernels (Betas 27100..27500 & 1.03.5000.2 Bugfix) ==="
bash "$ROOT/tools/build_kernel.sh" "$OUT" 0 27500 6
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

echo "=== 1c. Building Chrome.NOSP (QuickJS ES2023 + TTF + SVG/PNG) + Terminal.NOSP + .NOSP Repo ==="
python3 "$ROOT/tools/build_nosp27500_repo.py" /var/tmp/nosp_repo_27500_p2 >/dev/null
echo "[NOSP] Built Chrome.NOSP ($(stat -c%s /var/tmp/nosp_repo_27500_p2/Chrome.NOSP) B) + Terminal.NOSP"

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

echo "=== 3. Packing NVBP275 bootpack.bin ==="
python3 - <<PY
import struct
from pathlib import Path
out = Path("$OUT")
mbr = (out / "mbr.bin").read_bytes()
st2 = (out / "stage2.bin").read_bytes()
efi = (out / "bootx64.efi").read_bytes()
krn = (out / "novaos.elf").read_bytes()
hdr = struct.pack("<8sIIII", b"NVBP275\x00", len(mbr), len(st2), len(efi), len(krn))
(out / "bootpack.bin").write_bytes(hdr + mbr + st2 + efi + krn)
print(f"[PACK] bootpack.bin = {len(hdr)+len(mbr)+len(st2)+len(efi)+len(krn)} B")
PY

make_iso() {
    local iso_name="$1"
    local mode="$2"
    local stage="$OUT/iso_${mode}"
    rm -rf "$stage"
    mkdir -p "$stage/boot/grub" "$stage/drivers" "$stage/patches" "$stage/apps"
    cp "$OUT/novaos.elf" "$stage/boot/novaos.elf"
    cp "$OUT/bootpack.bin" "$stage/boot/bootpack.bin"
    if [ -d "$REL_DIR/sample_wifi_nosp" ]; then
        cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$stage/drivers/" 2>/dev/null || true
    fi
    local patch_src="/var/tmp/nosp_repo_27500_p2"
    [ ! -f "$patch_src/Chrome.NOSP" ] && patch_src="/var/tmp/nosp_repo_27500"
    if [ -f "$patch_src/Chrome.NOSP" ]; then
        cp "$patch_src/Chrome.NOSP" "$stage/patches/Chrome.NOSP"
        cp "$patch_src/Chrome.NOSP" "$stage/patches/KB202612-P3.NOSP"
        cp "$patch_src/Chrome.NOSP" "$stage/patches/KB202612-P2.NOSP"
        for appn in Chrome.NOSP EXEtoNOSP.NOSP Terminal.NOSP Calculator.NOSP Notepad.NOSP SystemMonitor.NOSP NetTools.NOSP; do
            [ -f "$patch_src/$appn" ] && cp "$patch_src/$appn" "$stage/apps/$appn"
        done
        cp "$patch_src/updates/UT27500-202612-P3.json" "$stage/patches/UT27500-202612-P3.json" 2>/dev/null || true
    fi

    if [ "$mode" = "MultiLang" ]; then
        cat > "$stage/boot/grub/grub.cfg" <<'EOF'
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=5
set default=0

menuentry "Nova OS 2.00 Beta 6 (Build 27500) - English (US)" {
    multiboot2 /boot/novaos.elf lang=en-US
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Beta 6 (Build 27500) - Italiano (IT)" {
    multiboot2 /boot/novaos.elf lang=it-IT
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Beta 6 (Build 27500) - Espanol (ES)" {
    multiboot2 /boot/novaos.elf lang=es-ES
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Beta 6 (Build 27500) - Francais (FR)" {
    multiboot2 /boot/novaos.elf lang=fr-FR
    module2 /boot/bootpack.bin bootpack
}
menuentry "Nova OS 2.00 Beta 6 (Build 27500) - Deutsch (DE)" {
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

menuentry "Nova OS 2.00 Beta 6 (Build 27500) - $mode" {
    multiboot2 /boot/novaos.elf lang=$lang_arg
    module2 /boot/bootpack.bin bootpack
}
EOF
    fi

    grub-mkrescue -o "$REL_DIR/$iso_name" "$stage" -- -compliance iso_9660_level=3 -volid "NOVAOS_27500" >/dev/null 2>&1
    ls -lh "$REL_DIR/$iso_name"
}

echo "=== 4. Building Pure Bare-Metal Build 27500 Hybrid ISOs (BIOS+UEFI, Zero Linux) ==="
make_iso "NovaOS-2.00-Beta6-27500-MultiLang.iso" "MultiLang"
make_iso "NovaOS-2.00-Beta6-27500-EN.iso" "EN"
make_iso "NovaOS-2.00-Beta6-27500-ES.iso" "ES"
make_iso "NovaOS-2.00-Beta6-27500-IT.iso" "IT"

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
    if [ -d "$REL_DIR/sample_wifi_nosp" ]; then
        cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$stage/drivers/" 2>/dev/null || true
    fi
    local patch_src="/var/tmp/nosp_repo_27500_p2"
    [ ! -f "$patch_src/Chrome.NOSP" ] && patch_src="/var/tmp/nosp_repo_27500"
    if [ -f "$patch_src/Chrome.NOSP" ]; then
        cp "$patch_src/Chrome.NOSP" "$stage/patches/Chrome.NOSP"
        cp "$patch_src/Chrome.NOSP" "$stage/patches/KB202612-P3.NOSP"
        cp "$patch_src/Chrome.NOSP" "$stage/patches/KB202612-P2.NOSP"
        for appn in Chrome.NOSP EXEtoNOSP.NOSP Terminal.NOSP Calculator.NOSP Notepad.NOSP SystemMonitor.NOSP NetTools.NOSP; do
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
    ls -lh "$REL_DIR/$iso_name"
}

make_iso_103 "NovaOS-1.03.5000.2-MultiLang.iso" "MultiLang"
make_iso_103 "NovaOS-1.03.5000.2-EN.iso" "EN"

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
    ls -lh "$REL_DIR/$iso_name"
}

echo "=== 5b. Building Prepared 1.00.0000.2 & 1.01.0000.2 Pre-EOL ISOs ==="
make_iso_eol2 "1.00.0000.2"
make_iso_eol2 "1.01.0000.2"

echo "=== 6. Building Removable Media Driver Packs (Floppy FAT12, USB FAT32, DVD ISO) ==="
if [ -d "$REL_DIR/sample_wifi_nosp" ]; then
    rm -f "$REL_DIR/NovaOS-WiFi-Drivers-Floppy.img" "$REL_DIR/NovaOS-WiFi-Drivers-USB.img" "$REL_DIR/NovaOS-WiFi-Drivers-Pack.iso"
    FL_TMP="$OUT/floppy.img"
    USB_TMP="$OUT/usb.img"
    rm -f "$FL_TMP" "$USB_TMP"
    truncate -s 1474560 "$FL_TMP"
    mkfs.fat -F 12 -n "NOVA_DRV_A" "$FL_TMP" >/dev/null
    mcopy -i "$FL_TMP" "$REL_DIR/sample_wifi_nosp/WiFi-"*.NOSP ::/
    cp "$FL_TMP" "$REL_DIR/NovaOS-WiFi-Drivers-Floppy.img"
    echo "Floppy A: contents:" && mdir -i "$REL_DIR/NovaOS-WiFi-Drivers-Floppy.img" ::/ | head -n 15

    truncate -s 8388608 "$USB_TMP"
    mkfs.fat -F 16 -s 2 -n "NOVA_USB_U" "$USB_TMP" >/dev/null
    mcopy -o -i "$USB_TMP" "$REL_DIR/sample_wifi_nosp/"*.NOSP ::/
    [ -f "/var/tmp/nosp_repo_27500_p2/Chrome.NOSP" ] && mcopy -o -i "$USB_TMP" "/var/tmp/nosp_repo_27500_p2/Chrome.NOSP" ::/Chrome.NOSP
    [ -f "/var/tmp/nosp_repo_27500_p2/Terminal.NOSP" ] && mcopy -o -i "$USB_TMP" "/var/tmp/nosp_repo_27500_p2/Terminal.NOSP" ::/Terminal.NOSP
    cp "$USB_TMP" "$REL_DIR/NovaOS-WiFi-Drivers-USB.img"
    echo "USB U: contents:" && mdir -i "$REL_DIR/NovaOS-WiFi-Drivers-USB.img" ::/ | head -n 15

    DRV_STAGE="$OUT/drv_pack_iso"
    rm -rf "$DRV_STAGE"
    mkdir -p "$DRV_STAGE/drivers"
    cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$DRV_STAGE/drivers/"
    cp "$REL_DIR/sample_wifi_nosp/"*.NOSP "$DRV_STAGE/"
    xorriso -as mkisofs -iso-level 3 -V "NOVA_WIFI_DRV" -o "$REL_DIR/NovaOS-WiFi-Drivers-Pack.iso" "$DRV_STAGE" >/dev/null 2>&1
    ls -lh "$REL_DIR/NovaOS-WiFi-Drivers-"*
fi
echo "ALL_27500_AND_103_ISOS_BUILT_OK"
