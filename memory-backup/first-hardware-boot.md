---
name: first-hardware-boot
description: "Status of first real-hardware boot on the M1 Pro j316s, and the AIC-vs-vGIC build fork"
metadata: 
  node_type: memory
  type: project
  originSessionId: e23a770d-0c2e-473f-b6b9-d2ced565710a
---

2026-07-08: First boot of our stack on the real A2485 (j316s/T6000). Achieved:
iBoot → our patched m1n1_windows (patches 0001-0006) boots fully (all 10 CPUs,
ISP, devicetree prep) → hands off to our from-source j316s Project Mu UEFI
(Platform/MacBookPro2021Pkg) → **Mu crashes in early SEC/PEI, reset loop**,
no display output. Diagnosed via slo-mo phone video of the screen (our only
console — no serial cable yet).

Fixes that got us here: FD base 0x830000000 (T8103 leftover) → 0x10030000000
(T6000 RAM base is 0x10000000000). Committed in apple_silicon_platforms_mu.

**Key architectural fork (non-obvious):** our Mu build has `AIC_BUILD = TRUE`,
so Mu drives the AIC directly and runs as a plain m1n1 *payload* — the vGIC
patches are NOT exercised, and this build **cannot boot Windows** (Windows
ARM64 has no AIC driver; it needs a GIC). Booting Windows requires
`AIC_BUILD = FALSE` (vGIC), where m1n1 runs Mu+Windows as a hypervisor GUEST
with the emulated GIC at 0x5000000000 — that path is what patches 0001-0006
target, and is a more involved m1n1 launch (guest, not direct payload).

Blocker: debugging Mu's early crash is blind without serial. Apple Silicon
UART needs a USB-C debug cable to another machine (the Windows PC); m1n1's USB
proxy only shows m1n1's own log, not Mu's (m1n1 has jumped away). See
[[serial-console-setup]] once that exists.

**vGIC/Windows path UNBLOCKED (same night):** the AIC_BUILD=FALSE failure was
a stale module-scoped override pointing at never-written ArmGicArchLib; modern
ArmPkg's ArmGicDxe folds v2/v3 dispatch in and consumes no such lib. Removing
the override (patches-mu/0007) produced the **first-ever build of NTASP's
Windows-capable (vGIC) firmware**. Full mu patch stack: patches-mu/0001-0008.
Guest launch turns out to be the standard Asahi pattern — guest = our patched
m1n1.macho + fd.gz + dtb via `run_guest.py -a` (no XNU glue needed); host m1n1
provides the vGIC (ENABLE_VGIC_MODULE confirmed on, hv_vgicv3_init at
hv.c:106, vGIC strings verified in our m1n1.bin). Tether kit staged at
build/glasspain-tether-kit.zip; PC guide at docs/pc-proxyclient-setup.md.
Remaining physical needs: USB-C data cable + the Windows PC (proxyclient is
pure pyserial, Windows-compatible), and one 1TR cycle to bless PLAIN m1n1.bin
(proxy mode — no payload appended). GICR_TYPER.Last/8-CPU consistency between
vGIC, MADT, and discovery range pre-verified. Do NOT direct-boot the vGIC fd
on bare hardware (no GIC without the HV).

**Runs #3-9 (2026-07-09/10): vGIC FULLY WORKS; now on the timer.** After the
raw-load fix (run3), a chain of host-side hv.py fixes (fill the guest low-RAM
gap by stealing MID-RAM pages — not top, which hits TZ carveouts + the fb —
and map the framebuffer 1:1; all in patches-host/), plus firmware fixes (8MB
FD instead of the bogus 257MB image_size; **ArmGicV3Dxe** instead of
auto-detecting ArmGicDxe, which picked GICv2 because Apple cores report
ID_AA64PFR0.GIC=0), got the Windows firmware to **fully initialize the vGIC
on real hardware: 7,056 register accesses, ZERO faults, logo drawn** (run8).
Patches 0001-0006 validated on hardware. Then it PARKS waiting on a timer IRQ.
Run9 root-caused it: on non-ECV chips (T6000), m1n1 sets CNTHCTL_EL1PTEN
(hv.c:124) giving the guest untrapped access to the PHYSICAL timer — the same
CNTP the HV rides for its own tick. NTASP's firmware used the physical timer
(AppleArmGenericTimerPhyCounterLib) and clobbered the HV tick -> everything
dead after GIC init. FIX (run10, in flight): switch firmware to
AppleArmGenericTimerVirtCounterLib (virtual timer, CNTV) — m1n1 virtualizes
CNTV for guests and hv_update_fiq already injects the CNTV PPI (INTID 18).
Instrumented m1n1 (GP_TIMER_DEBUG in hv_update_fiq) confirms tick liveness.
Debugging is a 3-way loop: this M1 (build+patch, runs Claude Code), a second
Mac (x86, runs proxyclient + its own Claude), files moved as zips via AirDrop.

**Tethered run #2 (2026-07-09): vGIC RAN ON HARDWARE.** Host = a second Mac
(not the Windows PC — proxyclient runs native). Host m1n1 HV init clean, PSCI
built the 10-core/3-cluster tree, and the vGIC set up + mapped distributor and
redistributors into guest space with NO unhandled/unimplemented warnings — the
first real exercise of patches 0001-0006. Then the GUEST crashed instantly
(before any firmware ran): NULL store in m1n1 _start_c (startup.c:167,
boot_args_addr = boot_args) — DABORT, FAR=0, EL1h. Root cause: the kit loaded
the guest as **m1n1.macho via load_macho**, which left guest globals
unrelocated for the (unaligned) load base. FIX (high-confidence, from NTASP's
own run_guest_kernel.sh): load the guest **RAW** — concatenated m1n1.bin +
vGIC fd.gz + dtb (same format as the direct-boot payload) via
`run_guest.py -r -E 2048 guest-raw.bin`. Kit + docs/mac-tether-setup.md
updated to guest-raw.bin. vGIC PIDR2/redist-walk checks still NOT exercised
(firmware never ran). Host proxyclient needed a capstone fallback in
proxyutils.disassemble_at (no cross-LLVM) to print traps — already patched
there. See run folder: ~/Downloads/glasspain-run2-results/.

**Tethered run #3 (2026-07-09): raw fix worked, got FAR.** guest-raw.bin
(m1n1.bin+fd.gz+dtb, run_guest.py -r -E 2048). No more NULL crash. Guest m1n1
ran a long stretch: chicken-reg MSR/MRS traps all Pass, PMGR/CPUSTART handled,
and **SMP came up under the vGIC — all 9 secondaries started and ran** (PSCI +
vGIC handling full multi-core bring-up on hardware). Then crashed: guest copies
the DTB (0x70000 B = devtree_size) from the loaded image to IPA 0x10002100000
→ "HV: Unmapped IPA". Root cause (deep): running m1n1-AS-GUEST, the inner
m1n1's Linux-style kboot places its payload's DTB at a phys_base-relative LOW
address, but the guest's boot_args phys_base (0x10002030000) points at the HOST
m1n1's own memory (correctly unmapped from the guest); the guest's real RAM is
the high guest_base region (~0x10040890000). XNU/macOS guests handle this HV
memory slide; our inner m1n1's kboot does not. NOT a vGIC bug — zero GIC
register traps yet; ArmGicDxe still unexercised. This is the NTASP guest-boot
integration problem — they boot UEFI+winload as a guest, so their Discord
(discord.gg/djXD4hXyYB) has the working recipe. Fix directions: (a) boot the fd
directly as guest instead of wrapping in m1n1 (needs HV to place Apple
boot_args at PcdBootArgsPointer 0x10A00000000 where Mu reads them), or (b) make
the inner m1n1 place its payload DTB in the mapped high guest region. Run
folder: ~/Downloads/glasspain-run3-results/. Milestone stands: vGIC + SMP
proven on real hardware.

The boot payload is staged as boot.bin inside Glasspain's "Finish
Installation.app"; re-blessing = re-arm .IAPhysicalMedia + hold-power → Glasspain
(runs step2 in paired 1TR). macOS stays default boot and unaffected.
