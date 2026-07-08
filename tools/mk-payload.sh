#!/bin/sh
# Assemble the bootable m1n1_windows + Project Mu UEFI payload for the
# MacBook Pro 16" 2021 (j316s / T6000).
#
#   m1n1.bin ++ <UEFI .fd, gzipped> ++ <j316s devicetree blob>
#
# per m1n1's payload convention (the .fd carries an ARM64 kernel-image
# header, so m1n1's kboot path treats it as the kernel).
#
# Output: build/m1n1-uefi-j316s.bin — chainloadable via proxyclient, or
# blessable with:
#   kmutil configure-boot -c build/m1n1-uefi-j316s.bin --raw \
#     --entry-point 2048 --lowest-virtual-address 0 -v <OS volume>
set -e
cd "$(dirname "$0")/.."

M1N1=vendor/m1n1_windows/build/m1n1.bin
FD=vendor/apple_silicon_platforms_mu/Build/MacBookPro2021-AARCH64/DEBUG_CLANGPDB/FV/J316SMACBOOKPRO2021_EFI.fd
DTDIR=vendor/apple_silicon_platforms_mu/Silicon/Apple/T600XFamilyPkg/DeviceTree

[ -f "$M1N1" ] || { echo "missing $M1N1 - build m1n1_windows first" >&2; exit 1; }
[ -f "$FD" ]   || { echo "missing $FD - run the UEFI build first" >&2; exit 1; }

mkdir -p build

# devicetree: preprocess with cpp, then dtc (self-contained in DTDIR)
clang -E -nostdinc -I "$DTDIR" -undef -x assembler-with-cpp \
    "$DTDIR/t6000-j316s.dts" -o build/t6000-j316s.pre.dts
dtc -q -I dts -O dtb -o build/t6000-j316s.dtb build/t6000-j316s.pre.dts

gzip -9 -c "$FD" > build/uefi-j316s.fd.gz

cat "$M1N1" build/uefi-j316s.fd.gz build/t6000-j316s.dtb > build/m1n1-uefi-j316s.bin
ls -la build/m1n1-uefi-j316s.bin
