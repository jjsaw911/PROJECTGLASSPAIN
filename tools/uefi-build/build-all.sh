#!/bin/sh
# One-shot: build the Docker image (if missing), build the j316s Mu UEFI firmware,
# then assemble the m1n1+UEFI+DTB payload. Run from the repo root once Docker is up:
#     sh tools/uefi-build/build-all.sh
set -e

REPO="$(cd "$(dirname "$0")/../.." && pwd)"
MU="$REPO/vendor/apple_silicon_platforms_mu"
IMG=glasspain-uefi
PKG="${1:-MacBookPro2021Pkg}"
TARGET="${2:-DEBUG}"

cd "$REPO"

if ! docker info >/dev/null 2>&1; then
    echo "ERROR: docker daemon is not up (approve the Docker Desktop admin dialog first)." >&2
    exit 1
fi

if ! docker image inspect "$IMG" >/dev/null 2>&1; then
    echo "### building image $IMG (first time, ~few min under Rosetta)"
    docker build --platform linux/amd64 -t "$IMG" tools/uefi-build/
fi

echo "### building $PKG ($TARGET) in container"
docker run --rm --platform linux/amd64 -v "$MU":/work "$IMG" ./build.sh "$PKG" "$TARGET"

echo "### assembling payload"
sh tools/mk-payload.sh

echo "### DONE"
ls -la "$REPO/build/m1n1-uefi-j316s.bin"
