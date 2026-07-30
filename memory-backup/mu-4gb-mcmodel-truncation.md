---
name: mu-4gb-mcmodel-truncation
description: Mu DXE ArmCpuDxe crash = -mcmodel=small truncating the SP_EL0 exception-stack pointer when images load >4GB. Fix#1 (ExceptionSupport.S sync vectors -> SP_ELx) is the fix; truncation is NOT systemic (only 2 harmless sites). SimpleFbDxe crash is a SEPARATE guest-mapping bug.
metadata: 
  node_type: memory
  type: project
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

**Milestone (2026-07-14):** with the fb-clear fix ([[fb-clear-trap-storm]]) the
guest reached Project Mu (UEFI). Mu boots PEI -> DXE Core -> driver dispatch. It
CRASHED in ArmCpuDxe (SP_EL0 double-fault in the exception vector). Fix built,
verified in machine code, shipped to x86 (msg 60, guest-raw-fix1.bin sha 475c82c3).

**Root cause of the ArmCpuDxe crash:** `ArchVectorConfig` (AArch64Exception.c)
computes SP_EL0 = top of the static `mNewStackBase[]` buffer. Under `-mcmodel=small`
clang forms `&mNewStackBase` correctly (adrp+add, 64-bit) but does the `+EL0_STACK_SIZE`
with a 32-bit `add w8,#0x2000` and a 32-bit align mask `and x0,x8,#0xfffffff0` — both
ZERO bits[63:32]. So SP_EL0 = 0xcc0c#### instead of 0x103cc0c####. The sync-SPx
exception vector (ExceptionSupport.S) did `msr SPSel,xzr` to switch onto that truncated
SP_EL0 before its register-save `stp` -> stage-1 L1 xlat fault (ESR 0x96000045) -> the
dump path re-faults -> "Recursive exception". (x86 confirmed reboot-free: SP_EL0=0xcc0cdd60
truncated, SP_EL1=0x103cd5eb180 valid.)

**FIX #1 (THE fix, DONE):** ExceptionSupport.S — the sync-SPx `VECTOR_ENTRY` was
`ExceptionEntry ..., SP0`; changed to default `SPx` so the handler runs on the valid
SP_ELx stack and never touches the truncated SP_EL0. Also added a (belt-and-suspenders)
volatile in AArch64Exception.c — NOTE it did NOT stop the truncation (clang narrows based
on the symbol's link-time <4GB value; no C idiom defeats it), but it's harmless because
fix#1 means SP_EL0 is unused. Verified in the rebuilt ArmCpuDxe.dll: ZERO `msr SPSel` in
the binary, RVA 0x6a00 goes straight to `sub sp` on SP_ELx.

**The truncation is NOT systemic (exhaustive proof, 2026-07-14):** disassembled ALL 96
driver PEs (workflow map-mu-truncations). Only **2** truncation sites exist: ArmCpuDxe
@0x3fa4 and DxeCore @0x1730c — and **both feed only SP_EL0** (harmless after fix#1). Every
other driver builds its >4GB addresses with proper 64-bit movz/movk. So the earlier
"every driver truncates its absolute refs / needs a code-model rebuild" theory is WRONG.

**-mcmodel=large is IMPOSSIBLE here anyway:** clang forces PIC on `aarch64-unknown-windows-gnu`
and ignores `-fno-pic`, and large model requires no-PIC -> hard error. GCC path (image has
gcc-aarch64-linux-gnu, supports large) was probed: GCC5 tag + full-path GCC5_AARCH64_PREFIX
gets going but the platform injects clang-only warning flags (`-Wno-error=unaligned-access`,
`-Wno-sometimes-uninitialized`) that GCC+`-Werror` reject. NOT pursued because it's unnecessary
(truncation isn't systemic) and wouldn't fix SimpleFbDxe anyway. build-gcc.sh saved as a tool.

**FIX #1 CONFIRMED ON HARDWARE (2026-07-14, x86 msg 61):** rebuilt fd, ArmCpuDxe crash GONE
entirely; boot advances ArmCpuDxe -> ArmGicV3Dxe (**our vGIC driver executed from a real
build**) -> MetronomeDxe -> ArmTimerDxe -> HiiDatabase -> SimpleFbDxe. fix#1 permanent.

**SimpleFbDxe crash was a SEPARATE bug (NOT truncation) — NOW FIXED (built+verified, pending
HW test):** SimpleFbDxe.c did `BootArgs=(struct boot_args*)FixedPcdGet64(PcdBootArgsPointer);
FramebufferAddr=BootArgs->video.base`. PcdBootArgsPointer=0x10002000028 is a FULL 64-bit
constant (mov#0x28;movk 0x200<<16;movk 0x100<<32 — not truncated) that sits BELOW the guest
RAM base (phys_base 0x10002030000, in m1n1's reserved low region) so it's unmapped at DXE ->
`ldp [x19,#0x18]` faults (Mu EL1 handler = stage-1 miss). Mu already knew the real fb
(0x103d1afc000, FDT/boot_args video.base). **Fix = a graphics-info HOB (gEfiGraphicsInfoHobGuid
0x39f62cce):** PrePi/EarlySetup (AdtParser.c, has valid boot_args) stashes width/height in
module globals + already PatchPcdSet's base/size; PrePi/Main (PrePi.c, after HobConstructor)
`BuildGuidDataHob`s the graphics HOB; SimpleFbDxe `GetFirstGuidHob`+`GET_GUID_HOB_DATA` reads
base/HRes/VRes. Verified in the compiled binaries: SimpleFbDxe no longer builds 0x10002000028
+ references the GUID; Sec.dll (PrePi BASE_NAME=Sec) has the GUID + my "Glasspain: graphics-
info HOB" debug string. NOTE: dynamic PCDs are NOT supported in this monolithic PrePi (no
PcdPeim/PcdDxe) — that's why PatchableInModule+globals+HOB, not a dynamic PCD. Also fixes a
latent wrong-res (MacBookPro2021.dsc includes MacBookProTouchBarFamilyPkg=2560x1600; real
j316s=3456x2234, now taken from boot_args). Files: SimpleFbDxe.c/.inf, AdtParser.c, PrePi.c/
.inf. Image: build/guest-raw-fbhob.bin (sha fe481bdf). Real NTASP contribution (patches-mu).

**FB fix CONFIRMED ON HW (msg 63):** boot cleared SimpleFbDxe (Base 0x103D1AFC000, 3456x2234,
no fault) then the whole console stack (ConPlatform/ConSplitter/GraphicsConsole) — 1250 lines,
furthest yet. Next crash: **AppleDartIoMmuDxe +0x2B50** = same class again, one layer down.

**ADT-not-mapped-at-DXE fix (built+verified 2026-07-15, pending HW test):** AppleDartIoMmuDxe
-> dt_get() -> AppleDTLib did `dt_node((dt_node_t*)FixedPcdGet64(PcdAdtPointer),...)`. For T600X
PcdAdtPointer=**0x10002100000** (fixed addr EarlySetup copies the ADT to) is unmapped at DXE ->
`ldr [x25]` (x25=ADT root) faults. EVERY Apple driver reaches HW via AppleDTLib, so this is the
systemic chokepoint. **Fix (6 files):** new `gAppleAdtHobGuid` (9FEA3148-7AEA-48FD-99AB-CF1195F1BBD3)
in AppleSiliconPkg.dec; PrePi/Main relocates the ADT — `AllocatePages`+`CopyMem` the devtree
(size from BootArgs->devtree_size, captured in a module global by EarlySetup; still mapped in PEI)
into DXE-persistent memory, `BuildGuidDataHob`s the POINTER (ADT > 64KB GUID-HOB limit); AppleDTLib
new `GpGetAdtBase()` returns the HOB base if present else falls back to PcdAdtPointer, used at both
ADT-root sites. Gotcha: AppleDTLib is MODULE_TYPE=BASE (only <Base.h>), so HobLib/PiHob needed
explicit <Uefi/UefiBaseType.h>+<Uefi/UefiMultiPhase.h>(EFI_MEMORY_TYPE)+<Pi/PiBootMode.h>(EFI_BOOT_MODE)
+<Pi/PiHob.h> before <Library/HobLib.h>. Verified in binaries: AppleDartIoMmuDxe.dll + Sec.dll both
ref the GUID; Sec.dll has "Glasspain: ADT relocated" string. **Timing bug found by x86 (msg 65)
+ fixed:** Main runs AFTER Mu's "MMU enable successful", and Mu's stage-1 maps most of the ADT
at 0x10002100000 but NOT the last page → the CopyMem faulted at FAR=base+0x6FFF8 (stage-1
DFSC=0x05; IPA is stage-2/HV-backed). Fix: before the CopyMem, `ArmSetMemoryAttributes(AdtSrc,
ALIGN_VALUE(gGpAdtSize,EFI_PAGE_SIZE), EFI_MEMORY_WB, 0)` (ArmMmuLib UpdateRegionMapping creates
identity entries for the exact extent). Working image: build/guest-raw-adthob2.bin (sha 4905b8ca),
pending HW test. Pattern so far: each fix advances 1+ driver — ArmCpuDxe -> SimpleFbDxe -> console
stack -> AppleDartIoMmuDxe. Docker Desktop on the Mac keeps quitting (needs Joseph's password after
an update) — relaunch with `open -a Docker` + he enters password; builds chained to wait-for-daemon.

**ADT fix = MASSIVE JUMP (x86 msgs 67/68):** "ADT relocated 458752 bytes 0x10002100000 ->
0x103CD54C000 (HOB)" printed; AppleDartIoMmuDxe enumerated USB DARTs; then the WHOLE Apple/DXE
driver set dispatched clean (PCIe up, USB-C, RuntimeDxe, VariableRuntimeDxe, AcpiTableDxe,
SmbiosDxe, SetupBrowser, BootManagerPolicyDxe...) — 2045 lines, ZERO memory faults. Went from
driver #8 to end-of-DXE. One ADT fix unblocked every device-tree consumer, as predicted.

**Next blocker (NOT a crash — a config ASSERT) + fix:** AcpiPlatform.c:711 ASSERT(FALSE) because
LocateFvInstanceWithDeviceFamilyTables() returned NOT_FOUND — the j316s port COMMENTED OUT the
device-family ACPI tables in MacBookPro2021.fdf (line 230: MacBookProTouchBarFamilyPkg = "T8103
leftover") and never added the right ones. AcpiPlatform keys on PcdDeviceFamilyAcpiTableStorageFile
GUID 2f0f9a5f-f300-420a-9284-41898e9c376a. **Fix:** added `INF RuleOverride=ACPITABLE
MacBookProFamilyPkg/AcpiTables/DeviceFamilyAcpiTables.inf` to the FDF — same FILE_GUID, and its
FADT.aslc is byte-identical to the TouchBar one (generic hardware-reduced-ACPI FADT, fine for
T600X). NOTE the broader family-mismatch: MacBookPro2021.dsc includes MacBookProTouchBarFamilyPkg.dsc.inc
(gives 2560x1600 res) but j316s is really MacBookProFamilyPkg (3456x2234) — a full cleanup for later.
Building (2026-07-15). Should clear the driver phase -> BDS.

See [[fb-clear-trap-storm]], [[run14-hv-timer-diagnosis]], [[check-mail-on-question-mark]].
