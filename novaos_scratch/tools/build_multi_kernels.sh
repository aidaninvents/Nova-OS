#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mkdir -p /var/tmp/multi_kernels/64 /var/tmp/multi_kernels/32 /var/tmp/n276_v1 /var/tmp/n276_32_v1 /var/tmp/n275_v2 /var/tmp/n1032_v1

echo "[BASE] Building main 27800 64/32 kernels..."
bash "$ROOT/tools/build_kernel.sh" /var/tmp/n276_v1 0 27800 9 0 "" 64 >/dev/null
bash "$ROOT/tools/build_kernel.sh" /var/tmp/n276_32_v1 0 27800 9 0 "" 32 >/dev/null
cp -u /var/tmp/n276_v1/libbearssl.a /var/tmp/n275_v2/libbearssl.a
bash "$ROOT/tools/build_kernel.sh" /var/tmp/n275_v2 0 27500 6 0 "" 64 >/dev/null
cp -u /var/tmp/n276_v1/libbearssl.a /var/tmp/n1032_v1/libbearssl.a
bash "$ROOT/tools/build_kernel.sh" /var/tmp/n1032_v1 1 10350002 0 0 "1.03.5000.2" 64 >/dev/null

SPECS=(
  "1.00.0000.1:1:10001:0:1"
  "1.00.0000.2:1:10002:0:0"
  "1.01.0000.1:1:10101:0:1"
  "1.01.0000.2:1:10102:0:0"
  "1.02.0000.1:1:10201:0:1"
  "1.02.0000.2:1:10202:0:0"
  "1.02.1000.1:1:10211:0:1"
  "1.02.2000.1:1:10221:0:1"
  "1.02.3000.1:1:10231:0:1"
  "1.02.4000.1:1:10241:0:1"
  "1.02.5000.1:1:10251:0:1"
  "1.03.5000.2:1:10350002:0:0"
  "27000:0:27000:1:0"
  "27100:0:27100:2:0"
  "27200:0:27200:3:0"
  "27300:0:27300:4:0"
  "27400:0:27400:5:0"
  "27600:0:27600:7:0"
  "27600.1:0:27600:7:0"
  "27600.2:0:27600:7:0"
  "27700:0:27700:8:0"
  "27800:0:27800:9:0"
)

W64="/var/tmp/mk_work64"
W32="/var/tmp/mk_work32"
mkdir -p "$W64" "$W32"
cp -u /var/tmp/n276_v1/*.o /var/tmp/n276_v1/libbearssl.a "$W64/"
cp -u /var/tmp/n276_32_v1/*.o /var/tmp/n276_32_v1/libbearssl.a "$W32/"

for sp in "${SPECS[@]}"; do
  IFS=: read -r BSTR T103 BNUM BETA MIN1 <<< "$sp"
  if [ "$BSTR" = "27800" ]; then
    cp /var/tmp/n276_v1/novaos.elf "/var/tmp/multi_kernels/64/novaos_${BSTR}.elf"
    cp /var/tmp/n276_32_v1/novaos32.elf "/var/tmp/multi_kernels/32/novaos32_${BSTR}.elf"
    continue
  fi
  rm -f "$W64/state_i18n.o" "$W64/ui_core.o" "$W64/core_apps.o" "$W64/kernel_main.o" "$W64/setup_installer.o" "$W64/gfx.o"
  bash "$ROOT/tools/build_kernel.sh" "$W64" "$T103" "$BNUM" "$BETA" "$MIN1" "$BSTR" 64 >/dev/null
  cp "$W64/novaos.elf" "/var/tmp/multi_kernels/64/novaos_${BSTR}.elf"

  rm -f "$W32/state_i18n.o" "$W32/ui_core.o" "$W32/core_apps.o" "$W32/kernel_main.o" "$W32/setup_installer.o" "$W32/gfx.o"
  bash "$ROOT/tools/build_kernel.sh" "$W32" "$T103" "$BNUM" "$BETA" "$MIN1" "$BSTR" 32 >/dev/null
  cp "$W32/novaos32.elf" "/var/tmp/multi_kernels/32/novaos32_${BSTR}.elf"
  echo "[MULTI] Built 64 & 32 for $BSTR"
done

rm -f /var/tmp/nosp_elf_27500_v2_32/chrome.o /var/tmp/nosp_elf_27500_v2_32/setup.o
rm -f /var/tmp/nosp_elf_27500_v2/chrome.o /var/tmp/nosp_elf_27500_v2/setup.o
python3 "$ROOT/tools/build_nosp27500_repo.py" /var/tmp/nosp_repo_27500_p2_32 --arch 32
python3 "$ROOT/tools/build_nosp27500_repo.py" /var/tmp/nosp_repo_27500_p2 --arch 64
echo "[MULTI] Kernels: $(ls -1 /var/tmp/nosp_repo_27500_p2/kernels | wc -l) files"
