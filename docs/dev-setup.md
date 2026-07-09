# Development setup

## This machine (Windows 11, no WSL currently)

Checked 2026-07-08: `wsl --status` fails — WSL is not installed.

### Building m1n1 / m1n1_windows

m1n1 needs an `aarch64-linux-gnu-gcc` cross toolchain. Options on this box:

1. **WSL2 (recommended)**: `wsl --install -d Ubuntu`, then
   `sudo apt install gcc-aarch64-linux-gnu make python3` and `make` in the m1n1 tree.
2. **Docker Desktop**: upstream m1n1 ships a `Dockerfile` + `docker-compose.yml`
   with the full build env — `docker-compose run m1n1 make`.

### Windows driver work (native on this box)

- Visual Studio + Windows Driver Kit (WDK), ARM64 build tools — cross-compiles
  ARM64 drivers from x64 fine.
- `testsigning` boot config on the target for unsigned/boot-critical drivers.

### UEFI (Project Mu) work

- Project Mu builds via Python (`stuart` toolchain) — works on Windows natively
  with VS or clang; check `apple_silicon_platforms_mu` CI for the exact matrix.

### ACPI work

- ACPICA tools (`iasl`) — Windows binaries available.

## Hardware needed for real boots

| Item | Purpose |
|------|---------|
| M1-family Mac — **available** (user's second machine) | the target. Dev partition runs Permissive Security; macOS stays installed and dual-bootable |
| Debug host + USB-C data cable — this Windows PC | m1n1 proxyclient debug channel (Python tooling, traces, guest single-stepping). Proxyclient is developed on Linux/macOS; on Windows run it inside WSL2 with `usbipd-win` to attach the USB device, falling back to running it from the M1's macOS side only if that fights us |
| Windows 11 ARM64 install media / WinPE ARM64 | the guest. WinPE first — far smaller surface |

Note the target Mac keeps macOS on a stub partition; that's mandatory (boot policy
lives there). Installing the dev environment is exactly the Asahi flow:
`curl https://alx.sh | sh` style installer partitioning, then `kmutil configure-boot`
(run once from recovery/macOS) to bless a custom m1n1 build.

## Guest-first development (no Mac yet)

QEMU can stand in for parts of the stack:

- `qemu-system-aarch64 -M virt,gic-version=3` boots Windows ARM64 with a *real* GICv3
  model — the reference behavior our vGIC must match. Capture its register traces to
  build conformance tests.
- Project Mu firmware logic and the vTPM can be exercised under QEMU too.

This lets us produce meaningful patches before any hardware arrives.

## Asahi dev-install gotcha (2026-07-08, learned the hard way)

Delete Time Machine local snapshots BEFORE running the installer resize:
`tmutil listlocalsnapshots / && tmutil deletelocalsnapshots /` (or per-date).
Snapshots do not just limit how far APFS can shrink - they make the shrink
extremely slow (transaction-bound extent relocation; ~1hr at 72% on a 1TB
SSD with ~30GB of snapshots, vs minutes without). The installer warns about
size, not speed. Also: GitHub rate limiting can corrupt the installer
installer_data.json download (bootstrap curl lacks -f, saves the 429 page);
fix: fetch via https://cdn.jsdelivr.net/gh/AsahiLinux/asahi-installer-data@prod/data/installer_data.json
and relaunch with: cd /private/tmp/asahi-install && caffeinate -dis sudo -E ./install.sh

## Glasspain UEFI environment install (2026-07-08, A2485)

Asahi installer "UEFI environment only" into 61.7GB free space, volume name Glasspain:
- APFS VGID: REDACTED-VGID
- EFI PARTUUID: REDACTED-PARTUUID

These identify the stub volume/ESP for kmutil configure-boot when swapping in
the custom m1n1_windows+UEFI payload (build/m1n1-uefi-j316s.bin).
