#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="/var/tmp/n28010_1"
REL_DIR="${REL_DIR:-$ROOT/../release_27500}"
REPO="/var/tmp/nosp_repo_27500_p2"
ISO_NAME="NovaOS-2.01-Beta1-28010-x64-EN.iso"
mkdir -p "$OUT" "$REL_DIR"

echo "=== [2.01.28010] Compiling 2.01 Beta 1 (28010) 64-bit Kernel ==="
bash "$ROOT/tools/build_kernel.sh" "$OUT" 0 28010 0 0 "28010" 64

echo "=== [2.01.28010] Staging ~100 MB Full-Feature ISO ==="
STAGE="$OUT/iso_28010"
rm -rf "$STAGE"
mkdir -p "$STAGE/boot/grub" "$STAGE/drivers" "$STAGE/patches" "$STAGE/apps" "$STAGE/packages" "$STAGE/media"

cp "$OUT/novaos.elf" "$STAGE/boot/novaos.elf"
if [ -f "/var/tmp/n276_v1/bootpack.bin" ]; then
    cp "/var/tmp/n276_v1/bootpack.bin" "$STAGE/boot/bootpack.bin"
fi

# Bundle all 42 .NOSP packages + Chrome + YouTubeTV + Setup
cp "$REPO/"*.NOSP "$STAGE/packages/" 2>/dev/null || true
[ -f "$REPO/Chrome.NOSP" ] && cp "$REPO/Chrome.NOSP" "$STAGE/apps/Chrome.NOSP"
[ -f "$REPO/YouTubeTV.NOSP" ] && cp "$REPO/YouTubeTV.NOSP" "$STAGE/apps/YouTubeTV.NOSP"
[ -f "$REPO/Setup.NOSP" ] && cp "$REPO/Setup.NOSP" "$STAGE/setup.nosp"

# Bundle 1,000 offline + 1,000 online drivers
[ -f "$REPO/NovaDrivers1000.pak" ] && cp "$REPO/NovaDrivers1000.pak" "$STAGE/drivers/NovaDrivers1000.pak"
[ -d "$REPO/offline-drivers" ] && find "$REPO/offline-drivers" -maxdepth 1 -name '*.NOSP' -exec cp -t "$STAGE/drivers/" {} +
[ -d "$REPO/wifi-drivers" ] && mkdir -p "$STAGE/drivers/online" && find "$REPO/wifi-drivers" -maxdepth 1 -name '*.NOSP' -exec cp -t "$STAGE/drivers/online/" {} +

# Bundle 2.01 media & update payload assets (~100 MB total ISO target)
[ -d "$REPO/yt" ] && cp -r "$REPO/yt" "$STAGE/media/"
[ -f "$REPO/NovaOS-2.00.1-Update.bin" ] && cp "$REPO/NovaOS-2.00.1-Update.bin" "$STAGE/patches/"
[ -d "$REPO/updates" ] && cp -r "$REPO/updates" "$STAGE/patches/"

cat > "$STAGE/boot/grub/grub.cfg" <<'EOF'
insmod all_video
set gfxmode=1280x800x32,1024x768x32,auto
set gfxpayload=keep
set timeout=0
set default=0

menuentry "Nova OS 2.01 Beta 1 (Build 28010) - Quantum 1" {
    multiboot2 /boot/novaos.elf lang=en-US
    module2 /boot/bootpack.bin bootpack
}
EOF

grub-mkrescue -o "$REL_DIR/$ISO_NAME" "$STAGE" -- -compliance iso_9660_level=3 -volid "NOVAOS_28010"
rm -rf "$STAGE"
ls -lh "$REL_DIR/$ISO_NAME"
