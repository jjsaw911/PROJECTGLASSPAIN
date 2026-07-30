---
name: run14-hv-timer-diagnosis
description: run14 (2026-07-11) — first verified instrumented-HV boot; guest hang root-caused to a masked guest timer never being injected.
metadata: 
  node_type: memory
  type: project
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

On 2026-07-11 the instrumented m1n1_windows host (`1e1c7e8-dirty`, sha `2f6d9462`)
was re-blessed as the Glasspain boot object on the target M1 and booted to proxy;
the x86 captured **run14** — VERIFIED against the real logs in
`~/glasspain-run14-results/` on the x86 (banner `m1n1 1e1c7e8-dirty`,
`GP: GLASSPAIN host build ALIVE`, `GP:hvinit`, `GP:gicd_ctlr`, 2310 `GP[fiq]`).

**HV is healthy** — 2310 GP[fiq] ticks, PCT advances monotonically. run9's
"dead tick" was the old-m1n1 (7844aaf) artifact.

**Guest hang root cause (grounded in trace + source):**
`src/hv_exc.c` injects the timer vIRQ ONLY when the guest timer control reads
exactly `(ISTATUS|ENABLE)` = 5 (i.e. IMASK=0):
- line ~213: `CNTP_CTL_EL02 == 5` → inject vINTID **17**
- line ~245: `CNTV_CTL_EL02 == 5` → inject vINTID **18**

But the captured trace shows guest `CNTP_CTL_EL02 = CNTV_CTL_EL02 = 7` (IMASK=1)
for ALL 2310 ticks → condition never true → `free_lr` stays 0 → no vIRQ ever
injected → guest waits forever, parked at `GICD_CTLR=0x80000053` after its
ISENABLER0 timer-PPI writes. No DXE/firmware progress.

**Open questions for the fix (next probe = run15):**
1. WHY does the guest timer stay masked (IMASK=1)? Does the guest ever write
   CNTx_CTL with IMASK=0 (trap path drops it?), or is it stuck earlier and never
   configures the timer for interrupts? → instrument the guest CNTV_CTL/CNTP_CTL
   *write* trap (SYSREG_MAP at hv_exc.c ~320) to log every guest write.
2. Do the injected vINTIDs 17/18 match what the guest's DT (`arm,armv8-timer`)
   + vGIC actually expect? (standard virt-timer PPI is INTID 27.) Verify the
   guest ISENABLER0 bits vs the injected INTIDs.
3. GICD_CTLR reads back `0x80000053` (bit31 RWP set) — check the vGIC clears RWP.

**Hardware constraints:** bless is recovery-mode-only; target's built-in screen
is failing (works intermittently in clamshell/lid-shut); the instrumented image
boots FLAKILY ("turns off" on some attempts — booted once for run14). Known-good
`7844aaf` backup saved at `.../boot.bin.7844aaf.bak`. See [[first-hardware-boot]].
