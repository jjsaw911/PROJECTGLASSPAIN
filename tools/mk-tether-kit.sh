#!/bin/sh
# Assemble the tether kit for the Mac proxyclient host.
#
# The guest is loaded RAW (run_guest.py -r), matching NTASP's own
# run_guest_kernel.sh: a concatenated m1n1.bin + payload image, entry 0x800.
# We do NOT use m1n1.macho — load_macho leaves the guest m1n1's globals
# unrelocated for the guest load base (observed: NULL store in _start_c).
#
# guest-raw.bin = m1n1.bin ++ <vGIC UEFI .fd, gzipped> ++ <j316s dtb>
# (identical format to the direct-boot payload, just run under the HV).
set -e
cd "$(dirname "$0")/.."

M1N1_BIN=vendor/m1n1_windows/build/m1n1.bin
FD=vendor/apple_silicon_platforms_mu/Build/MacBookPro2021-AARCH64/DEBUG_CLANGPDB/FV/J316SMACBOOKPRO2021_EFI.fd
DTDIR=vendor/apple_silicon_platforms_mu/Silicon/Apple/T600XFamilyPkg/DeviceTree

[ -f "$M1N1_BIN" ] || { echo "missing $M1N1_BIN" >&2; exit 1; }
[ -f "$FD" ]       || { echo "missing $FD (vGIC build)" >&2; exit 1; }

KIT=build/glasspain-tether-kit
rm -rf "$KIT"
mkdir -p "$KIT"

# devicetree (self-contained in DTDIR)
clang -E -nostdinc -I "$DTDIR" -undef -x assembler-with-cpp \
    "$DTDIR/t6000-j316s.dts" -o build/t6000-j316s.pre.dts
dtc -q -I dts -O dtb -o build/t6000-j316s.dtb build/t6000-j316s.pre.dts

gzip -9 -c "$FD" > build/uefi-j316s.fd.gz

# The raw guest image: m1n1.bin + gzipped fd + dtb (same as direct-boot).
cat "$M1N1_BIN" build/uefi-j316s.fd.gz build/t6000-j316s.dtb > "$KIT/guest-raw.bin"
cp docs/mac-tether-setup.md "$KIT/README.md"

(cd build && zip -qr glasspain-tether-kit.zip glasspain-tether-kit)
echo "guest-raw.bin: $(stat -f%z "$KIT/guest-raw.bin") bytes"
ls -la "$KIT" build/glasspain-tether-kit.zip
