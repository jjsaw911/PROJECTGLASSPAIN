# Memory index

- [First hardware boot](first-hardware-boot.md) — m1n1 boots, our j316s Mu crashes early (AIC build); vGIC/Windows path needs AIC_BUILD=FALSE
- [run14 HV timer diagnosis](run14-hv-timer-diagnosis.md) — 2026-07-11 instrumented HV boots (verified); guest hangs because its timer stays masked (IMASK=1) so the HV never injects the timer vIRQ
- [Check mail on "?"](check-mail-on-question-mark.md) — a bare "?" from Joseph means: check the x86 WindowsProject mailbox now
- [FB clear trap-storm](fb-clear-trap-storm.md) — 2026-07-13 root cause of the guest hang: guest m1n1's own 30MB framebuffer clear traps per-store at stage-2; fix built (guest-raw-fbfix.bin), pending x86 test
- [Mu DXE crash chain (fixed)](mu-4gb-mcmodel-truncation.md) — 2026-07-14/15 the DXE crash sequence + fixes: exception-vector SP_ELx, framebuffer HOB, ADT relocation HOB, ACPI FADT. NOT -mcmodel-large (impossible on CLANGPDB). All fixed → BDS.
- [BDS reached — firmware up](bds-reached-firmware-up.md) — 🏔️ MILESTONE 2026-07-15: Mu UEFI boots fully to BDS on the M1 under our HV+vGIC, zero faults through SEC→PEI→DXE(60+)→ACPI. Firmware bring-up DONE. Next: boot WinPE (USB/storage path)
- [No heavy workflows](no-heavy-workflows.md) — ⚠️ usage-constrained: do NOT launch multi-agent Workflow/review/research fleets (burned 5h in 30min); review inline instead
- [Apple SPI-HID port](apple-spi-hid-port.md) — 🎹 keyboard read on bare metal + ★★★★★ WINDOWS BOOT MANAGER EXECUTED (msg 118: 587MB clean, bootmgr ran policy, connected ConIn, then Shutdown — likely error screen w/ no input). Keyboard input-enable = critical path; fast-boot images shipped; pink logo = fb format (diagnosed)
- [DART translate encoding](dart-translate-encoding.md) — 📐 exact t6000 DART PTE format (Design N): FLAT L1/L2, bit0-only L1 ptr, Shift=4==m1n1's (phys>>14)<<10, TCR bit7=translate, tables in high 1:1 RAM
- [Design N USB DMA](design-n-usb-dma.md) — 🚀 USB DART translate into the low-RAM window: BUILT+SHIPPED 2026-07-18 (guest-raw 54f9c9df), awaiting x86 boot for the winload 0xc0000221 showdown
