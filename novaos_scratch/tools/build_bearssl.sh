#!/bin/bash
set -e
BR_DIR="$(cd "$(dirname "$0")/../third_party/bearssl" && pwd)"
INC_DIR="$(cd "$(dirname "$0")/../include" && pwd)"
OUT_LIB="${1:-/tmp/libbearssl.a}"
OBJ_DIR="/tmp/novaos_br_objs"
mkdir -p "$OBJ_DIR"
if [ -f "$OUT_LIB" ] && [ "$(ls -1 "$OBJ_DIR"/*.o 2>/dev/null | wc -l)" -gt 50 ]; then
  echo "[BearSSL] cached: $OUT_LIB"
  exit 0
fi
echo "[BearSSL] compiling freestanding library from $BR_DIR ..."
for f in $(find "$BR_DIR/src" -name '*.c' | sort); do
  rel="${f#$BR_DIR/src/}"
  obj="$OBJ_DIR/${rel//\//_}.o"
  if [ ! -f "$obj" ] || [ "$f" -nt "$obj" ]; then
    gcc -m64 -ffreestanding -nostdlib -fno-stack-protector -fno-pic -fno-pie \
      -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -mcmodel=kernel -mno-red-zone -O2 \
      -DBR_USE_UNIX_TIME=0 -DBR_USE_WIN32_TIME=0 -DBR_USE_URANDOM=0 -DBR_RDRAND=0 \
      -I"$INC_DIR" -I"$BR_DIR/inc" -I"$BR_DIR/src" \
      -c "$f" -o "$obj"
  fi
done
ar rcs "$OUT_LIB" "$OBJ_DIR"/*.o
ls -lh "$OUT_LIB"
