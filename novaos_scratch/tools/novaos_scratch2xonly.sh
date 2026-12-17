#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")/.." && pwd)"
OUT="/var/tmp/n276_v1"
OUT32="/var/tmp/n276_32_v1"
REL_DIR="${REL_DIR:-$ROOT/../release_27500}"
ISO_BATCH="${ISO_BATCH:-en}"
export TMPDIR="${TMPDIR:-/var/tmp/mk_tmp}"
mkdir -p "$OUT" "$OUT32" "$REL_DIR" "$TMPDIR"

echo "=== [novaos_scratch2xonly] Compiling 2.00 (28000) x64 & x86 Kernels ==="
bash "$ROOT/tools/build_kernel.sh" "$OUT" 0 28000 0 0 "28000" 64
bash "$ROOT/tools/build_kernel.sh" "$OUT32" 0 28000 0 0 "28000" 32

echo "=== [novaos_scratch2xonly] Building Chrome.NOSP (x64 & x86) + Repo ==="
python3 "$ROOT/tools/build_nosp27500_repo.py" /var/tmp/nosp_repo_27500_p2_32 --arch 32 >/dev/null
python3 "$ROOT/tools/build_nosp27500_repo.py" /var/tmp/nosp_repo_27500_p2 >/dev/null
echo "[NOSP] Chrome.NOSP x64 ($(stat -c%s /var/tmp/nosp_repo_27500_p2/Chrome.NOSP) B) & x86 ($(stat -c%s /var/tmp/nosp_repo_27500_p2_32/Chrome.NOSP) B)"

echo "=== [novaos_scratch2xonly] Building 28000 Bootloaders & ISOs (ISO_BATCH=$ISO_BATCH) ==="
SKIP_COMPILE=1 ISO_BATCH="$ISO_BATCH" bash "$ROOT/tools/build_27500_isos.sh"
