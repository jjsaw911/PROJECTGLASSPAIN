# Project: Windows on Apple Silicon (bare metal)

Goal: boot Windows ARM64 bare-metal on an M1 Pro MacBook (no macOS running) by
contributing to the NT for Apple Silicon project (NTASP, github.com/NT-for-ASi).

**Read these before doing anything:**
- ROADMAP.md — current phase and checkboxes
- docs/status-and-gaps.md — what NTASP has, what's missing, contribution targets
- docs/vgic-gap-analysis.md — our detailed defect list for their vGIC (with line refs)
- docs/architecture.md — boot chain and why the vGIC approach works
- docs/dev-setup.md — per-machine toolchain and hardware notes

## Hard-won facts (don't re-derive)

- Target hardware: **A2485 16" MacBook Pro, M1 Pro** → chip `T6000`, devicetree
  `j316s`, 42-bit PA path (vGIC distributor at `0x5000000000`).
- Apple Silicon implements the GICv3 *CPU interface* in hardware; only
  distributor/redistributors need emulation (see hv_vgic.c header comment).
- NTASP status (2026-07): UEFI boots from USB-C, winload creates the RAMdisk,
  **hangs at bootloader→kernel handoff** — vGIC gaps are likely the blocker.
- The other dev machine is a Windows 11 PC (`C:\Users\Work\Boot`); it had no
  WSL/Docker/compiler as of 2026-07-08.

## Patches in flight

`patches/0001-*` (missing breaks in vGIC chip switch — T600x got num_cpus=24) and
`patches/0002-*` (per-CPU SW pending queue fixing silent vIRQ drop when all 8 list
registers are busy). Status: **written, never compiled** — verify with an
aarch64 cross-build of vendor/m1n1_windows before proposing upstream. Apply with
`git am ../../patches/*.patch` inside vendor/m1n1_windows after cloning.

## Repo conventions

- `vendor/` is gitignored; re-clone (see README.md) — shallow clones of
  AsahiLinux/m1n1, NT-for-ASi(AppleWOA)/m1n1_windows, AsahiLinux/docs.
- Local experiment commits go inside the vendor clones; exportable work lives as
  `git format-patch` files in `patches/`.
- Before starting new upstream-facing work, check the NTASP Discord
  (link on nt-for-asi.github.io) to avoid duplicating unpushed work.

## On the Mac specifically

- Building m1n1 is native and easy: `brew install llvm lld`, then `make` in the
  vendor clone (see vendor/m1n1/README.md).
- Do NOT install anything boot-related onto the machine itself without the user
  driving; the dev install (Asahi-style partitioning + `kmutil configure-boot`)
  is a user-run, interactive step. macOS must remain installed (stub is mandatory).
