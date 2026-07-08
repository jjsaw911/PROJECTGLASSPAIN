#!/bin/sh
# Run the conformance guest under QEMU's GICv3 model and capture the trace.
# Usage: ./run.sh [output-file]
set -e
cd "$(dirname "$0")"

OUT="${1:-traces/reference.log}"
mkdir -p "$(dirname "$OUT")"

make -s

qemu-system-aarch64 \
    -M virt,gic-version=3,secure=off \
    -cpu cortex-a72 -smp 1 -m 512 \
    -nographic -no-reboot \
    -kernel build/vgic-test.elf \
    | tr -d '\r' > "$OUT"

if grep -q '^TRACE-END' "$OUT"; then
    echo "OK: trace captured to $OUT ($(wc -l < "$OUT" | tr -d ' ') lines)"
else
    echo "FAIL: trace incomplete (no TRACE-END) — see $OUT" >&2
    exit 1
fi
