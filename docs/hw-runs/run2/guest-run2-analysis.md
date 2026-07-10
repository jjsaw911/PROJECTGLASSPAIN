# Tethered run #2 — first guest launch under the vGIC hypervisor (2026-07-09)

Host: MacBook (this Mac), m1n1_windows @ b791225, proxy over /dev/tty.usbmodemXTN4FMF4771.
Kit: glasspain-tether-kit (m1n1.macho 819200 B, uefi-j316s.fd.gz, t6000-j316s.dtb).
Full console log: guest-run2-console.log. UART (-l) log: guest.log.

## How far it got

1. Host m1n1 HV init: clean. PSCI power-domain tree built (10 cores / 3 clusters).
   vGIC DEBUG: "setting up distributor", "mapping distributor into guest space",
   "setting up redistributors", "mapping redistributors into guest space" — no
   errors, no unhandled/unimplemented warnings. "HV: No ECV supported" (only note).
2. MMIO remaps, ADT upload (0x67da8 B), SPRR + GXF enabled.
3. "Jumping to entrypoint at 0x10041a36e80" — guest m1n1 launched.
4. Guest crashed IMMEDIATELY — zero console output from guest m1n1.
   UEFI/Project Mu never reached. No vGIC register access ever happened.

## The crash

    TTY> HV: stage 1 translation failed at VA 0x0
    [cpu0] Guest exception: EXCEPTION_LOWER/SYNC
    SPSR = 0x40000005 (EL1h)
    ELR  = 0x10041a65460   (= guest entry + 0x2E5E0; macho vmoffset 0x32DE0,
                             i.e. vmaddr 0xfffffe0007036DE0 in m1n1.macho)
    SP_EL1 = 0x10041b41fb0
    ESR  = 0x93d38046  EC=0x24 DABORT_LOWER, ISV=1, 64-bit store, SRT=x19,
                       WnR=1 (write), DFSC=0x06 (translation fault, level 2)
    FAR  = 0x0         <-- NULL write

    x0-x3  = 0000000000000000 0000010042202680 0000000000000480 0000000000000000
    x4-x7  = 0000010041a36e80 0000000000000000 0000000000000005 0000000000000000
    x8-x11 = 0000000000000000 00000000000c55b8 00000100052a4830 0000000000003f02
    x12-x15= 0000000080000000 0000000080003f02 000000000000001f 00000100052a45d8
    x16-x19= 0000010005be8030 00000100052a45d8 0000010005be0000 0000010042202680
    x20-x23= 0000010041af8000 0000010041a36e80 00000100052cff00 000001000528c370
    x24-x27= 0000010005284298 0000000000aa55ff 00000100052a0a9c 00000100052cfee8
    x28-x30= 00000000addedbad 0000010041b41fb0 0000010041a6544c

## Crash-site disassembly (from m1n1.macho, capstone, runtime addresses)

Function prologue at 0x10041a65410, x19 = incoming x0 (= 0x10042202680,
likely boot-args pointer; note x21 = guest entry addr).

    10041a6542c: adrp x0, #0x10041af8000
    10041a65430: adrp x8, #0x10041af8000
    10041a65434: ldr  x0, [x0, #0x558]      ; region start (global)
    10041a65438: ldr  x8, [x8, #0x560]      ; region end   (global)
    10041a6543c: mov  x1, xzr
    10041a65444: sub  x2, x8, x0
    10041a65448: bl   0x10041a3d958         ; memset(start, 0, end-start) — BSS clear
    10041a6544c: adrp x8, #0x10041af8000
    10041a65450: adrp x20, #0x10041af8000
    10041a65454: mov  x1, x19
    10041a65458: ldr  x8, [x8, #0x280]      ; load POINTER from global — reads 0
    10041a6545c: mov  w2, #0x480
  * 10041a65460: str  x19, [x8]             ; <-- store through NULL. CRASH.
    10041a65464: ldr  x20, [x20, #0x1f0]
    10041a65468: mov  x0, x20
    10041a6546c: bl   0x10041a65708

So: right after (or as part of) early C init that memsets a globals region, the
code loads a pointer-sized global at data_base(0x10041af8000)+0x280, gets 0, and
stores the boot-args pointer through it.

## Hypotheses (unverified — for the session with the vGIC/m1n1 source)

1. Self-relocation/base-alignment problem: the HV loaded the guest at base
   0x10041a32680 (entry 0x10041a36e80 − macho entry offset 0x4800) — NOT
   16K-aligned (ends in 0x680; the RAM-HIGH map also starts at ...96a680).
   If guest m1n1's early boot assumes an aligned load base for relocation,
   pointer globals could end up unrelocated/zero.
2. Init-order bug in the patched guest m1n1: the global at +0x280 may live
   inside the region the memset just cleared, so any pointer stashed there
   pre-clear is wiped before this store. Would be a patch-introduced ordering
   issue (upstream m1n1 runs fine as an HV guest in the standard Asahi flow).
3. x25 = 0x00aa55ff (m1n1 logo purple) and x28 = 0xaddedbad are conspicuous
   marker values; possibly just leftovers from the host->guest handoff.

## Host-side notes

- Proxyclient exception printing needed a cross-LLVM toolchain (Homebrew,
  broken on this Mac); patched proxyclient/m1n1/proxyutils.py disassemble_at
  to fall back to capstone (installed, 5.0.7) — future traps will print fully
  without crashing the client.
- vGIC PIDR2/redistributor-walk checks: NOT yet exercised — firmware never ran.
  The blocker is the guest m1n1 NULL write above.
