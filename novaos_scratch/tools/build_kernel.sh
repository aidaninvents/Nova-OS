#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-/tmp/n275_chk}"
TARGET_103="${2:-0}"
BUILD_NUM="${3:-27500}"
BETA_NUM="${4:-6}"
MINIMAL_DOT1="${5:-0}"
BUILD_STR="${6:-}"
mkdir -p "$OUT"

CFLAGS="-m64 -ffreestanding -nostdlib -fno-stack-protector -fno-pic -fno-pie \
  -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -DNOVA_TARGET_103=${TARGET_103} \
  -DNOVA_BUILD_NUM=${BUILD_NUM} -DNOVA_BETA_NUM=${BETA_NUM} \
  -DNOVA_MINIMAL_DOT1=${MINIMAL_DOT1} -DNOVA_BUILD_STR=\"${BUILD_STR}\" -mcmodel=kernel -mno-red-zone -O2 \
  -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-misleading-indentation \
  -I$ROOT/include -I$ROOT/third_party/bearssl/inc -I$ROOT/third_party/bearssl/compat"

BEARSSL_A="$OUT/libbearssl.a"
if [ ! -f "$BEARSSL_A" ]; then
    bash "$ROOT/tools/build_bearssl.sh" "$BEARSSL_A"
fi

echo "[ASM] entry.asm"
nasm -f elf64 "$ROOT/boot/entry.asm" -o "$OUT/entry.o"

SRCS=(
    "arch/libc.c"
    "arch/pmm_heap.c"
    "arch/pci_serial.c"
    "arch/gdt_idt.c"
    "drivers/ata_ahci.c"
    "drivers/e1000.c"
    "drivers/wifi_drv.c"
    "drivers/rem_media.c"
    "drivers/vbox_sf.c"
    "drivers/ac97.c"
    "fs/fat32.c"
    "net/net.c"
    "gfx/nanojpeg.c"
    "gfx/gfx.c"
    "gfx/generated/nova_fonts_gen.c"
    "gfx/generated/nova_assets_gen.c"
    "apps/state_i18n.c"
    "apps/ui_core.c"
    "apps/setup_installer.c"
    "apps/core_apps.c"
    "apps/nosp_pe_loader.c"
    "apps/browser_exe.c"
    "apps/kernel_main.c"
)

OBJS=("$OUT/entry.o")
for rel in "${SRCS[@]}"; do
    src="$ROOT/$rel"
    obj="$OUT/$(basename "${rel%.c}.o")"
    OBJS+=("$obj")
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
        echo "[CC] $rel"
        gcc $CFLAGS -c "$src" -o "$obj"
    fi
done

echo "[LD] novaos.elf"
ld -m elf_x86_64 -n --gc-sections -T "$ROOT/linker.ld" -o "$OUT/novaos.elf" "${OBJS[@]}" "$BEARSSL_A"
ls -lh "$OUT/novaos.elf"
readelf -S "$OUT/novaos.elf" | head -n 30
nm -n "$OUT/novaos.elf" | grep -E "(_start|kmain|g_kboot_info)" | head -n 10
echo "KERNEL LINK OK"
