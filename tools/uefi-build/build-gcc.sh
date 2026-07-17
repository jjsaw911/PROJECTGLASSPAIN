#!/bin/sh
# EXPERIMENT: build the Mu platform with the GCC5 AArch64 toolchain instead of
# CLANGPDB, so we can use -mcmodel=large (impossible on the clang windows target,
# which forces PIC). GCC's base flags carry -fno-pic, so large model is allowed.
# Goal: kill the systemic >4GB pointer truncation at the codegen level.
set -e

PKG="${1:?platform pkg dir, e.g. MacBookPro2021Pkg}"
TARGET="${2:-DEBUG}"
VENV=.venv-linux

cd /work

# The image installs gcc-aarch64-linux-gnu at /usr/bin/aarch64-linux-gnu-gcc.
# stuart's GCC toolchain plugin validates this as a FULL PATH prefix (os.path
# existence check), NOT a PATH-relative name, so give it the absolute prefix.
export GCC5_AARCH64_PREFIX=/usr/bin/aarch64-linux-gnu-

if [ ! -d "$VENV" ]; then
    python3 -m venv "$VENV"
fi
. "$VENV/bin/activate"
pip install -q --upgrade -r pip-requirements.txt 'setuptools<81' >/dev/null 2>&1 || true

# nasm extdep shim (same as CLANGPDB path)
NASM_EXTDEP=MU_BASECORE/BaseTools/Bin/mu_nasm_extdep
if [ ! -f "$NASM_EXTDEP/extdep_state.yaml" ]; then
    mkdir -p "$NASM_EXTDEP/Linux-x86-64"
    cp /usr/bin/nasm "$NASM_EXTDEP/Linux-x86-64/nasm"
    echo "version: 20016.1.1" > "$NASM_EXTDEP/extdep_state.yaml"
fi

echo "### GCC5 toolchain, prefix=$GCC5_AARCH64_PREFIX, $(aarch64-linux-gnu-gcc --version | head -1)"
stuart_setup  -c "Platform/$PKG/PlatformBuild.py" TOOL_CHAIN_TAG=GCC5 TARGET="$TARGET"
stuart_update -c "Platform/$PKG/PlatformBuild.py" TOOL_CHAIN_TAG=GCC5 TARGET="$TARGET"
stuart_build  -c "Platform/$PKG/PlatformBuild.py" TOOL_CHAIN_TAG=GCC5 TARGET="$TARGET"
