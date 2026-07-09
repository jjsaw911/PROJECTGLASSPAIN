#!/bin/sh
# Assemble the tether kit: everything the Windows PC (proxyclient host)
# needs to drive the M1 over USB-C. See docs/pc-proxyclient-setup.md.
set -e
cd "$(dirname "$0")/.."

M1N1_MACHO=vendor/m1n1_windows/build/m1n1.macho
FD=vendor/apple_silicon_platforms_mu/Build/MacBookPro2021-AARCH64/DEBUG_CLANGPDB/FV/J316SMACBOOKPRO2021_EFI.fd
DTB=build/t6000-j316s.dtb

[ -f "$M1N1_MACHO" ] || { echo "missing $M1N1_MACHO" >&2; exit 1; }
[ -f "$FD" ]         || { echo "missing $FD (vGIC build)" >&2; exit 1; }
[ -f "$DTB" ]        || sh tools/mk-payload.sh >/dev/null

KIT=build/glasspain-tether-kit
rm -rf "$KIT"
mkdir -p "$KIT"

cp "$M1N1_MACHO" "$KIT/m1n1.macho"
gzip -9 -c "$FD" > "$KIT/uefi-j316s.fd.gz"
cp "$DTB" "$KIT/t6000-j316s.dtb"
cp docs/pc-proxyclient-setup.md "$KIT/README.md"

(cd build && zip -qr glasspain-tether-kit.zip glasspain-tether-kit)
ls -la "$KIT" build/glasspain-tether-kit.zip
