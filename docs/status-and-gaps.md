# Status and gaps (assessed 2026-07-08)

## First real-hardware boot (2026-07-08, A2485 j316s/T6000)

iBoot → our patched m1n1_windows (patches 0001-0006) boots fully on the real
M1 Pro (all 10 CPUs, ISP, FDT prep) → hands off to our from-source j316s
Project Mu UEFI (`Platform/MacBookPro2021Pkg`, AIC build). The **AIC build**
(`AIC_BUILD=TRUE`) crashes in early SEC/PEI (reset loop, no display output;
diagnosed via slo-mo video — no serial cable yet). Fixed en route: FD base
`0x830000000`→`0x10030000000` (was a T8103 leftover; T6000 RAM base is
`0x10000000000`), which took us from instant-reset to a full m1n1 boot + handoff.

**Two hard blockers found on the path to Windows:**

1. **The vGIC firmware build is incomplete upstream.** `AIC_BUILD=FALSE` (the
   only path that presents Windows a GIC and exercises our vGIC patches)
   references `AppleSiliconPkg/Library/ArmGicArchLib/ArmGicArchLib.inf`, which
   **does not exist** in NTASP's tree (see `AppleSiliconPkg.dsc.inc:591`; the
   `:208` comment marks it as in-flux TODO). So NTASP's Windows-capable firmware
   has never been built. Contribution target: provide `ArmGicArchLib` (or adapt
   to modern `ArmGicDxe` which folds it in), pointed at the vGIC PCD bases.
2. **Guest-boot is Apple/XNU-oriented in the proxyclient.** `run_guest.py` +
   `hv.load_raw` set up SEPFW/TrustCache/ADT/bootargs (XNU protocol); there is no
   turnkey UEFI-guest launch. Booting Mu as an HV guest with the vGIC needs
   NTASP-specific glue (best sourced from their Discord). Also requires the
   Windows PC as a tethered proxyclient host (USB-C) — the vGIC path can only be
   driven/observed that way, which also solves the no-serial blindness.

## What exists today (NTASP)

From their repos and site (nt-for-asi.github.io):

- **Overall**: project self-describes as *early stages, not installable* on real devices yet.
- **vGIC** (`m1n1_windows/src/hv_vgic.c`): substantial implementation (distributor +
  redistributor emulation, injection via HW list registers). Known limitations stated
  in their README/code:
  - no hardware interrupt **deactivation** support
  - no **maintenance interrupt** support (needed when >8 pending vIRQs overflow the
    list registers — without it, interrupt storms or lost IRQs under load)
  - guest writes of invalid data can fire a **host SError** (pre-M3 errata handling
    incomplete)
- **PSCI** (`hv_psci.c`, ~59KB): CPU power management for SMP bring-up. A Dec 2025
  merge landed "SMP and vGIC changes".
- **vTPM** (`hv_vtpm.c`): stub (~600 bytes) — Windows 11's TPM requirement is
  unresolved.
- **UEFI** (`apple_silicon_platforms_mu`): most active repo (commits as of 2026-07).
  Per its README the stack is further along than the project site suggests: UEFI
  boots from USB-C mass storage ("not without hacks"), and **winload initializes
  and creates the RAMdisk but hangs at the bootloader→kernel handoff**. That hang
  is plausibly interrupt/timer related — i.e., the vGIC gaps below are likely the
  critical path to first kernel boot.
- **NT drivers** (`apple_silicon_nt_drivers`): AIC HAL extension focus; updated 2026-04.

## Open gaps = contribution targets

Ranked by (impact × tractability for us):

1. **vGIC maintenance interrupt + deactivation** — well-specified (GICv3 spec +
   KVM reference implementation), self-contained in `hv_vgic.c`, and blocking
   real-workload stability. Best first target.
2. **SError-on-bad-write hardening** — defensive trap handling; smaller, good
   second patch.
3. **vTPM** — implement TPM 2.0 CRB interface backed by software TPM (ms-tpm-20-ref);
   clean-room, spec-driven, no Apple hardware knowledge needed. Could be developed
   almost entirely in QEMU first.
4. **ACPI tables** — MADT/GTDT/DBG2/FADT authoring in the Mu firmware for specific
   board models (each Mac model needs its own tables, like Asahi's per-model DTBs).
5. **Windows drivers** (later, bigger): Apple NVMe (ANS2 coprocessor + NVMMU/SART),
   SPI-HID input, USB. Asahi's Linux drivers + docs are the reference.

## What we can do without an M1 Mac in hand

- vGIC logic can be unit-tested against the GICv3 spec and diffed against KVM behavior.
- vTPM can be developed under QEMU (arm64 guest w/ CRB-mapped TPM).
- ACPI tables can be validated with `iasl`/`acpica` tooling.
- Windows driver skeletons build with the WDK on this very machine (x64 → ARM64 cross).

## What requires hardware

- Any actual boot test (m1n1 → Mu → bootmgr) — needs an M1-family Mac we're willing
  to put in Permissive Security mode, plus a second machine + USB-C cable for the
  m1n1 proxyclient debug loop.
- IRQ trace captures of what the Windows HAL really does to the GIC.

## Community

NTASP has a Discord (link on nt-for-asi.github.io) — before building any of the above,
sync with them there to avoid duplicate work and get current status beyond what's
public in the repos. Project leads: Arminder Singh (amarioguy), graphine27, zx.

## First real-hardware boot of custom payload (2026-07-08)

Blessed build/m1n1-uefi-j316s.bin on the A2485 (j316s) via the Asahi stub's
step2/kmutil. Captured the m1n1 log by slow-mo video (docs/first-boot-m1n1-log-2026-07-08.jpg).

**Works on bare metal:** our patched m1n1 (commit 7844aaf = patch 0006, all
0001-0006 vGIC fixes in), Running in EL2, T6000 NCC/MMU/AIC2 init, display
3456x2234, `Devicetree compatible value: apple,j316s` (our DTB matched),
`Found a gzip compressed payload ... Uncompressing...` (our Project Mu FD).

**Fails:** immediately after m1n1 uncompresses and hands off to the Project Mu
payload - no firmware output, machine resets → boot loop. Failure is isolated
to Project Mu's earliest execution (SEC/PEI) or the m1n1→Mu handoff.

Next-debug candidates: FD/FV base-address vs m1n1 load address (position
dependence), exception-level expectation at SEC entry (m1n1 is EL2), UART base
for early DEBUG output. Real fix needs Mu serial output - m1n1 USB proxyclient
from this Mac, or boot Mu under m1n1 HV mode so the guest console is trapped
and forwarded over USB. AIC_BUILD=TRUE (default) so this FD targets the AIC,
not the vGIC - vGIC patches not yet exercised by this specific boot.

**Update, same night:** blocker #1 is FIXED — the ArmGicArchLib override was
stale (modern ArmGicDxe folds the lib in); removing it un-breaks the vGIC
build tree-wide (also fixes MacBookProEarly2023 which defaults to FALSE).
First vGIC firmware built: patches-mu/0007. Blocker #2 shrank: the guest
launch is the standard Asahi m1n1-under-HV pattern (guest = m1n1.macho + fd +
dtb via run_guest.py), no XNU glue needed. See docs/pc-proxyclient-setup.md.
