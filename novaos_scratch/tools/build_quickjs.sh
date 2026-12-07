#!/bin/bash
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
QJ="$ROOT/novaos_scratch/third_party/quickjs"
QJC="$ROOT/novaos_scratch/third_party/quickjs_compat"
DK="$ROOT/novaos_scratch/third_party/duktape"
OUT="${1:-/var/tmp/qjs_chk}"
ARCH_BITS="${2:-64}"
mkdir -p "$OUT"

if [ "$ARCH_BITS" = "32" ]; then
  INC32="/tmp/novaos_inc32"
  mkdir -p "$INC32/gnu"
  touch "$INC32/gnu/stubs-32.h"
  ARCH_FLAGS="-m32 -isystem $INC32 -isystem /usr/include/x86_64-linux-gnu"
else
  ARCH_FLAGS="-m64 -mno-red-zone"
fi

CFLAGS="$ARCH_FLAGS -ffreestanding -nostdlib -fno-builtin -fno-stack-protector -fPIC -fvisibility=hidden -fno-plt \
  -U__linux__ -U__gnu_linux__ -U__GLIBC__ -U__unix__ -U__unix -Uunix -Os \
  -DCONFIG_VERSION=\"0.8.0\" -DEMSCRIPTEN -DNO_STRLCPY -DNO_TM_GMTOFF \
  -Wno-unused-parameter -Wno-sign-compare \
  -I$QJC -I$DK/compat -I$QJ"

for f in cutils.c libregexp.c libunicode.c libbf.c quickjs.c; do
  o="$OUT/${f%.c}.o"
  if [ ! -f "$o" ] || [ "$QJ/$f" -nt "$o" ]; then
    echo "CC quickjs/$f"
    gcc $CFLAGS -c "$QJ/$f" -o "$o"
  fi
done
echo "CC nova_qjs_libc.c"
gcc $CFLAGS -c "$QJC/nova_qjs_libc.c" -o "$OUT/nova_qjs_libc.o"

ar rcs "$OUT/libquickjs_nova.a" "$OUT"/*.o
ls -lh "$OUT/libquickjs_nova.a"
echo "=== Undefined symbols in libquickjs_nova.a ==="
nm -u "$OUT/libquickjs_nova.a" | grep ' U ' | awk '{print $2}' | sort -u
