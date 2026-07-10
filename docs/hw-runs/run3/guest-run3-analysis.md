# Tethered run #3 — guest-raw.bin (-r -E 2048) — 2026-07-09

Host: same setup as run 2. Image: guest-raw.bin (2,165,501 B,
sha256 5bc52cbf5d1d772e6ca425306af1086f96a9865d9f44c9e7aeef5bb7f8fb9bdd).
Full console: guest-run3-console.log. UART (-l): guest-run3.log.

## Verdict: the raw-image fix WORKED. Boot got dramatically further.

Progression this run:
1. Guest launched at 0x10041958800 (raw entry +0x800). No NULL write —
   run 2's crash is gone.
2. Guest ran a long stretch under the HV: chicken-register MSR/MRS traps all
   "Pass" (HID5, EHID9/10/20, ACC_CFG), dozens of PMGR MMIO reads traced,
   CPUSTART writes handled.
3. SMP under the vGIC HV works: guest started secondary CPUs 1..9; host
   handled "Starting guest secondary 0:0:1" ... all cores entered at RVBAR
   0x10041958000 and ran their own chicken-reg init cleanly.
4. Guest code then executed from a NEW region around 0x10044400000-0x10044415000
   (relocated stage — likely UEFI SEC copied itself out; entry image spans
   0x10041958800 + ~2.1 MB so 0x100444xxxxx is beyond the loaded image).
5. Crash: a copy loop faulted writing to UNMAPPED IPA 0x10002100000.

## The fault (repeated identically twice — guest retries after shell return)

    TTY> HV: Unmapped IPA 0x10002100000
    [cpu0] Guest exception: EXCEPTION_LOWER/SYNC
    SPSR = 0x20000105 (EL1h, SError masked)
    ELR  = 0x1004440ca50
    SP_EL1 = 0x10044407fa0
    ESR  = 0x92000047  EC=0x24 DABORT_LOWER, ISV=0 (no syndrome),
                       ISS=0x47: WnR=1 (write), DFSC=0x07 (translation, L3)
    FAR  = 0x10002100000

    Copy loop (disassembled at trap time via capstone fallback):
      1004440ca40: cmp  x9, #7
      1004440ca44: b.ls #0x1004440cb04
      1004440ca48: ldr  x10, [x21], #8
      1004440ca4c: sub  x9, x9, #8
    * 1004440ca50: str  x10, [x8], #8     <-- faults on FIRST write
      1004440ca54: b    #0x1004440ca40

    Key registers:
      x0 = x4 = x8 = x19 = 0x10002100000   (dest, just started)
      x2 = x20 = 0x70000                   (length = devtree_size!)
      x21 = 0x10041890008                  (src+8 → src 0x10041890000)
      x9  = 0x6fff8                        (remaining = len - first ldr)
      x3  = 0x10002000000, x18 = 0x3fc00000
      x26 = 0x10044400000 (relocated code base), x27 = 0x10054598000

## Reading

The guest is copying a 0x70000-byte blob — exactly devtree_size (the DTB) —
from 0x10041890000 (inside the originally-loaded image area) to IPA
0x10002100000. Stage-2 maps RAM-LOW only up to 0x10002030000
(PT: 10000000000:10002030000 -> HW:RAM-LOW), so 0x10002100000 has no mapping
→ HV reports "Unmapped IPA" and punts.

So this is a GUEST/HOST MEMORY-MAP disagreement, not a vGIC issue: whatever
picked 0x10002100000 as the DTB destination (hardcoded load address in the
patched m1n1 / UEFI glue?) chose an address outside the stage-2 RAM windows.
Options visible from here: (a) have the guest place the DTB inside a mapped
window, or (b) have run_guest/HV map more low RAM (the gap 0x10002030000..
0x10002100000+0x70000 would need covering).

Still NOT reached: any GICD/GICR access — zero vGIC register traps in the
log. ArmGicDxe remains unexercised.

## Housekeeping

- The trap printer now works fully on this host (capstone fallback) — the
  "/usr/local/opt/llvm/bin/clang: No such file or directory" lines are
  harmless noise from the first attempt.
- Fixed a proxyclient crash when entering the HV shell in a sandboxed session
  (readline history PermissionError → now tolerated; shell.py catches OSError).
- The run ends with the guest stuck retrying the faulting store (shell gets
  EOF in background mode → "Returning from exception" → same fault). Target
  needs a reboot before the next experiment, as usual.
