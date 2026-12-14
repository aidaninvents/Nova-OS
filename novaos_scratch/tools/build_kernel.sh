#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-/tmp/n275_chk}"
TARGET_103="${2:-0}"
BUILD_NUM="${3:-27500}"
BETA_NUM="${4:-6}"
MINIMAL_DOT1="${5:-0}"
BUILD_STR="${6:-}"
ARCH_BITS="${7:-64}"
mkdir -p "$OUT"

if [ "$ARCH_BITS" = "32" ]; then
  INC32="/tmp/novaos_inc32"
  mkdir -p "$INC32/gnu"
  touch "$INC32/gnu/stubs-32.h"
  ARCH_CFLAGS="-m32 -isystem $INC32 -isystem /usr/include/x86_64-linux-gnu"
  ASM_FMT="elf32"
  ENTRY_ASM="$ROOT/boot/entry32.asm"
  LD_EMUL="elf_i386"
  LINKER_LD="$ROOT/linker32.ld"
  ELF_NAME="novaos32.elf"
else
  ARCH_CFLAGS="-m64 -mcmodel=kernel -mno-red-zone"
  ASM_FMT="elf64"
  ENTRY_ASM="$ROOT/boot/entry.asm"
  LD_EMUL="elf_x86_64"
  LINKER_LD="$ROOT/linker.ld"
  ELF_NAME="novaos.elf"
fi

CFLAGS="$ARCH_CFLAGS -ffreestanding -nostdlib -fno-stack-protector -fno-pic -fno-pie \
  -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -DNOVA_TARGET_103=${TARGET_103} \
  -DNOVA_BUILD_NUM=${BUILD_NUM} -DNOVA_BETA_NUM=${BETA_NUM} \
  -DNOVA_MINIMAL_DOT1=${MINIMAL_DOT1} -DNOVA_BUILD_STR=\"${BUILD_STR}\" -O2 \
  -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-misleading-indentation \
  -I$ROOT/include -I$ROOT/third_party/bearssl/inc -I$ROOT/third_party/bearssl/compat"

STAMP="$OUT/.cflags.stamp"
if [ ! -f "$STAMP" ] || [ "$(cat "$STAMP" 2>/dev/null || true)" != "$CFLAGS" ]; then
    rm -f "$OUT/"*.o
    printf '%s' "$CFLAGS" > "$STAMP"
fi

BEARSSL_A="$OUT/libbearssl.a"
if [ ! -f "$BEARSSL_A" ]; then
    bash "$ROOT/tools/build_bearssl.sh" "$BEARSSL_A" "$ARCH_BITS"
fi

echo "[ASM] $(basename "$ENTRY_ASM")"
nasm -f "$ASM_FMT" "$ENTRY_ASM" -o "$OUT/entry.o"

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
    "fs/iso9660_vfs.c"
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
    hdr_newer=$(find "$ROOT/include" -maxdepth 2 -name '*.h' -newer "$obj" 2>/dev/null | head -n 1 || true)
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ] || [ -n "$hdr_newer" ]; then
        echo "[CC] $rel"
        gcc $CFLAGS -c "$src" -o "$obj"
    fi
done

echo "[LD] $ELF_NAME ($ARCH_BITS-bit)"
ld -m "$LD_EMUL" -n --gc-sections -T "$LINKER_LD" -o "$OUT/$ELF_NAME" "${OBJS[@]}" "$BEARSSL_A"
if [ "$ARCH_BITS" = "32" ]; then
    cp -f "$OUT/$ELF_NAME" "$OUT/novaos.elf"
fi
ls -lh "$OUT/$ELF_NAME"
readelf -S "$OUT/$ELF_NAME" | head -n 30
nm -n "$OUT/$ELF_NAME" | grep -E "(_start|kmain|g_kboot_info)" | head -n 10
echo "KERNEL LINK OK"
