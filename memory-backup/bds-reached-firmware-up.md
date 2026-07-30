---
name: bds-reached-firmware-up
description: MILESTONE 2026-07-15 — Project Mu UEFI firmware boots fully on the M1 (j316s) under our m1n1 HV+vGIC, all the way to BDS ("[Bds] Entry..."), zero faults through SEC→PEI→DXE(60+ drivers)→ACPI. Firmware bring-up COMPLETE.
metadata:
  node_type: memory
  type: project
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

**THE MILESTONE (2026-07-15, x86 msg 70):** the tethered Glasspain guest reached **BDS**
— `[Bds] Entry...`, 2643 MU console lines, **zero memory faults** through the entire boot:
SEC → PEI → all of DXE (60+ drivers) → ACPI → BdsDxe. The Project Mu (TianoCore/EDK2) UEFI
firmware now runs fully on the A2485 M1 Pro (j316s / T6000) under our m1n1_windows hypervisor
+ emulated vGIC. Firmware bring-up is DONE. Guest image at delivery: guest-raw-acpi.bin
(sha 7a55248e), host = run17 blessed (NO rebless needed for any of this).

**The fix chain that got here (all this session, all in [[mu-4gb-mcmodel-truncation]]):**
1. Exception-vector fix#1 (ExceptionSupport.S SP_ELx) → past ArmCpuDxe; **our ArmGicV3Dxe
   vGIC driver executed** for the first time.
2. Framebuffer graphics-info HOB (SimpleFbDxe reads HOB not the unmapped boot_args ptr) →
   past SimpleFbDxe + the whole console stack (ConPlatform/ConSplitter/GraphicsConsole).
3. ADT (device-tree) relocation into a HOB + ArmSetMemoryAttributes to map the source
   pre-copy → unblocked EVERY AppleDTLib consumer at once: PCIe up, USB-C bringup, DARTs,
   RuntimeDxe, VariableRuntimeDxe, AcpiTableDxe, SmbiosDxe, SetupBrowser, BootManagerPolicy.
4. Device-family ACPI FADT re-enabled in the FDF → past the AcpiPlatform.c:711 ASSERT → BDS.

**USB-BOOT BRING-UP (2026-07-15, in progress):** BDS with NO media = infinite reset loop, NOT
an idle menu (tries USB/SDD/PXE, finds none -> "[Bds] Unable to boot!" -> RebootToFrontPage warm
PSCI reset; volatile vars lose OsIndications -> loops). USB path is FUNCTIONAL (real DWC3/xHCI/
UsbMassStorage/Partition/FAT). Hardware issues found+fixed by x86: target doesn't power its USB-C
VBUS in Glasspain (use a POWERED hub); flaky link = worn battery (use charger). USB controller
bringup (AppleUsbTypeCBringupDxe, callback at EndOfDxe) CONFIRMED working: `dt_get("usb-drd1")` ->
DWC3_1 @0xB02280000 (matches ADT). ADT ground truth (x86 dump of target /arm-io): usb-drd0
@0x702280000 (DFU/proxy port), usb-drd1 @0xB02280000, usb-drd2 @0xF02280000 (both data), dart-usb0/1/2,
atc-phy0-3, acio0-2; NO /aliases (name-based). **Two fixes shipped (guest-raw-usb.bin sha d5f789fd):**
(1) `PcdResetOnMemoryTypeInformationChange=FALSE` in MacBookPro2021.dsc — kills the ReadyToBoot reset
loop (DXE core reset because volatile MemoryTypeInformation "changes" every boot); verified AutoGen
_PCD_VALUE=0. (2) AppleUsbTypeCBringupDxe.c: skip ONLY index 0 (was 0 AND 2) -> bring up usb-drd1 AND
usb-drd2 so a USB boot device enumerates in either data port. Test payload = this build's Shell.efi
as \EFI\BOOT\BOOTAA64.EFI on a FAT32 card (validate USB before real WinPE). Pending HW test (msg 76).
Long-term for Windows: persistent NV varstore (currently PcdEmuVariableNvModeEnable=TRUE, volatile).

**ATC PHY / port-reset saga (2026-07-15):** with reset-loop+both-ports fixed, USB reaches the boot
scan and the CARD CONNECTS at usb-drd2 port0, but `UsbRootHubResetPort: failed to start reset` ->
`failed to reset port - Time out`. Cause: the Apple Type-C PHY (atc-phy) + DWC3 pipehandler mux
aren't (re)configured for the port. m1n1_windows HAS a minimal per-port bringup: `usb_phy_bringup(u32 idx)`
(src/usb.c:120) — pmgr_adt_power_enable(atc-phy/dart/usb-drd{idx}) + ~5 atc reg writes + 3 pipehandler
writes. Host-side p.call worked (x86: call at TOP of hv.start BEFORE SPRR/GXF msrs — post-GXF it
hangs/wedges; verify addr by read32(base+0x34c54)==0x71001c1f; get_base()+0x34c54 was off by -0x4000
so x86 self-locates by scanning for that opcode after a `ret`). usb_phy_bringup(1/2)=0, card connects
— BUT the guest's Dwc3XhciCoreInit->Dwc3ControllerSoftReset (toggles GUSB2/3 PHY reset) RE-GLITCHES
the pipehandler mux AFTER the host init -> reset still times out. **FIX (firmware, shipped
guest-raw-phy.bin sha ff0ec4e2):** AppleUsbTypeCBringupDxe callback, right AFTER
RegisterNonDiscoverableMmioDevice (i.e. after Dwc3XhciCoreInit ran), re-applies the exact
usb_phy_bringup register config (atc-phy{idx} reg[0] + usb-drd{idx} reg[3]=pipehandler; config only,
power already on) for both data ports. Verified debug str "GLASSPAIN: re-poked ATC PHY". Pending HW
test (msg 83). If XhciDxe's later XhcResetHC re-glitches, escalate (settle delay / skip DWC3 soft-reset
for Apple).

**Tether-drop mystery SOLVED (x86 msg 88):** the "Device not configured"/ENXIO drops that plagued
every boot were SELF-INFLICTED — the x86's host-side `p.call(usb_phy_bringup,1/2)` power-up triggered
a target USB-C PD renegotiation that dropped the tether (usb-drd0). Proven: idle=0 drops, run_guest
WITH the call=drops, WITHOUT=stable. Fix (x86 side): auto-reconnect in proxyclient (proxy.py) +
reorder the phy call. NOT a hardware/uartproxy bug. **Port-reset VALUE was also wrong (x86 msg 85
8-agent audit):** m1n1's pipehandler NONSELECTED_OVERRIDE=0x9332 is a DEVICE/dummy config (bit15
DUMMY_PHY_EN, bit12 NATIVE_RESET holds the real ATC host path in reset, nibble native power-down) —
m1n1 only runs a USB2 gadget, never hosts. Host value = **0x8330** (clear NATIVE_RESET + power-down =
release native USB2 host path). Timing split: x86 host VUART-hook re-applies 0x8330 to both
pipehandlers AFTER the BDS XhcResetHC (fire on "new device connected", 100ms settle); firmware value
also 0x8330 for reference. **NEW crash once boot was stable: AppleDartIoMmuDxe+0x2C60 NULL-deref
(FAR=0) — FIXED (guest-raw-dart.bin sha bc4ba21a):** loop 2 (line 394) did dt_node_prop(DartNode[i],
...) with NO NULL check (loop 1 has one) -> when dart-usb1 came back NULL, walked a NULL node.
Fix: NULL-check DartNode + CompatibleStr; AND changed the skip from DartIndex 0/1/4/5 -> ONLY 0/1 so
it sets up dart-usb2 (the CARD's DART, t6000 bypass) which the M1-Max hardcode had skipped (needed for
the card's xHCI DMA). Escalation ladder if 0x8330 still times out: 0x8332 -> re-assert PORTSC.PP on
usb-drd2 op-regs 0xF02280000 before PR -> USB3 MUX_CTRL(0x08)+AUSPLL/CIO3PLL lock (port apple-atc).
Optional cleanup: firmware could own pmgr_adt_power_enable(atc-phy/dart/usb-drd 1,2) via
ApplePlatformPeiLib to delete the host phy call. Docker Desktop still dies+re-prompts each build.

**NEXT PHASE — boot WinPE ARM64** (the actual goal). Need the firmware's USB host stack
(xHCI/DWC3 on the Type-C DART) + UsbMassStorage + Partition/DiskIo/FAT/SimpleFileSystem to
read a FAT32 stick with \\EFI\\Boot\\bootaa64.efi. Open Qs (being investigated): is the USB
host controller driver real or stubbed? Does BDS auto-enumerate a removable USB boot option,
or does FrontPage need manual selection? What does BDS idle on with no media (graphical Mu
FrontPage menu vs UEFI shell)? See [[check-mail-on-question-mark]] for x86 coordination.

**Toolchain note for future builds:** Docker Desktop on the Mac is flaky (dies + re-prompts
for the admin password after its auto-update); builds use `open -a Docker` + a wait-for-daemon
loop. Mu builds run in the glasspain-mu-build x86_64 container (~3 min), FD verified by
disassembling the .dll/Sec.dll before shipping.
