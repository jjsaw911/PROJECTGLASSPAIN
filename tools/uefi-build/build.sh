#!/bin/sh
# Build an apple_silicon_platforms_mu platform inside the container.
# Usage (inside container): ./build.sh <PlatformPkgDir> [TARGET]
# e.g. ./build.sh MacStudio2022Pkg DEBUG
set -e

PKG="${1:?platform pkg dir, e.g. MacStudio2022Pkg}"
TARGET="${2:-DEBUG}"
VENV=.venv-linux

cd /work

if [ ! -d "$VENV" ]; then
    python3 -m venv "$VENV"
fi
. "$VENV/bin/activate"
pip install -q --upgrade -r pip-requirements.txt 'setuptools<81'

# The mu_nasm NuGet fetch crashes (mono aborts under Rosetta emulation), so
# provision the extdep by hand from the apt nasm: stuart's verify() only
# needs the version in extdep_state.yaml to match and a host-named subdir
# (Linux-x86-64) containing the tool for set_path/host_specific flags.
NASM_EXTDEP=MU_BASECORE/BaseTools/Bin/mu_nasm_extdep
if [ ! -f "$NASM_EXTDEP/extdep_state.yaml" ]; then
    mkdir -p "$NASM_EXTDEP/Linux-x86-64"
    cp /usr/bin/nasm "$NASM_EXTDEP/Linux-x86-64/nasm"
    echo "version: 20016.1.1" > "$NASM_EXTDEP/extdep_state.yaml"
fi

stuart_setup  -c "Platform/$PKG/PlatformBuild.py" TOOL_CHAIN_TAG=CLANGPDB TARGET="$TARGET"
stuart_update -c "Platform/$PKG/PlatformBuild.py" TOOL_CHAIN_TAG=CLANGPDB TARGET="$TARGET"
stuart_build  -c "Platform/$PKG/PlatformBuild.py" TOOL_CHAIN_TAG=CLANGPDB TARGET="$TARGET"
