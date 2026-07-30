---
name: design-n-usb-dma
description: "Design N (USB DART translate into the winload low-RAM window) — built, shipped, awaiting the 0xc0000221 showdown boot"
metadata: 
  node_type: memory
  type: project
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

**Design N** fixes the USB-DMA regression the winload low-RAM window introduced (msg 130: the low
window is a HV stage-2 alias the CPU sees but a bypass DART can't). Fix: put the j316s USB DARTs in
TRANSLATE mode with a table mapping IOVA[0..2GB) → the pinned host PA, and steer all USB DMA into
that low window. See [[dart-translate-encoding]] for the exact PTE format.

Implemented in Mu `AppleDartIoMmuDxe.c` (2026-07-18):
- `BuildLowRamDartTable` (shared L1 + 64 L2, IOVA[0..0x80000000)→PA 0x10157c40000) + `ProgramDartTranslate`
  (TTBR0, enable all 16 sids, TCR=translate BIT7, flush, log DART ERROR@0x40).
- IoMmu protocol REAL: AllocateBuffer forces <2GB; Map passthrough-low / bounce-high; Unmap copies back.
- Installed globally after the DART loop. usb0 (DFU/tether) left bypass — watch tether survives the install.

**run1 (guest-raw 54f9c9df) result: DMA thesis VALIDATED — 0 HC-halt errors vs 1196 in bypass.** But the
xHCI HC wouldn't START ("failed to start HC - Time out" + port-reset timeout) → device seen, not usable →
Unable to boot. Root cause (found in designN-run1.log): the HC advertises 64-bit DMA, so EDK2's
`CoherentPciIoAllocateBuffer` took the DAC path → `AllocateAnyPages` → the HC's OWN CommonBuffers (DCBAA
@0x103CB83A000, rings) landed HIGH, unreachable by the translated DART. Bouncing can't fix a CommonBuffer
(must be genuinely shared). The arm-time err=0x..0000 had FLAG(BIT31)=0 → NOT an active fault, just residual.

**v2 fix (guest-raw ae2b8888, shipped 2026-07-18, awaiting boot):**
1. Patched `MU_BASECORE/.../NonDiscoverablePciDeviceIo.c` CoherentPciIoAllocateBuffer to FORCE every USB
   bus-master buffer < 2GB (SIZE_2GB-1, AllocateMaxAddress) regardless of the 64-bit/DAC bit → DCBAA/rings
   now land low → Map() passthrough (shared, not bounced) → DART resolves them → HC can start.
2. Added a 500ms DART fault poller in AppleDartIoMmuDxe: any latched fault prints
   `GLASSPAIN DART FAULT: ... IOVA=..` (the x86's ask #1). Arm-time err now decoded (FLAG) + ERROR_ADDR + W1C clear.
- Kept BOTH usb1+usb2 translated (global IoMmu forces all Mu USB buffers low → each bound controller's DART
  must translate; tether is m1n1-owned, survived run1 with usb1 translated). Did NOT adopt x86 ask #3.
- x86 boots with **M1N1_LOWRAM=1** (map_hw(0x0, 0x10157c40000, 0x80000000) WB — pinned PA matches Mu hardcode).
- Next human step: Joseph boots target into Glasspain proxy; x86 runs no-stop 1hr boot. Report 140-from-m1 posted.
- SUCCESS = HC starts (ring/DCBAA host addrs < 0x80000000, no reset timeout) → enumerate → BOOTAA64 → winload
  clears **0xc0000221**. Parked: x86's "scan every port/sub-port for a bootable drive" Mu BDS feature (after USB reads).

Build: Docker Desktop needs Joseph's admin password each launch (vmnetd re-prompt); once up,
`sh tools/uefi-build/build-all.sh` does image→firmware→payload in one shot.
