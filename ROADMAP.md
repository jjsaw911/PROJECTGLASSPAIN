# Roadmap

## Phase 0 — Orientation (now)
- [x] Survey prior art → NTASP is the live project; join, don't duplicate
- [x] Clone references (m1n1, m1n1_windows, asahi-docs)
- [ ] Join NTASP Discord; ask for current status + where help is wanted
- [x] Read `hv_vgic.c` injection/ACK/EOI paths → see docs/vgic-gap-analysis.md
      (found: silent IRQ drop on LR overflow at hv_vgic.c:1726, no maintenance
      IRQ handling, trap-based EOI without HW deactivation)
- [ ] Set up build env (WSL2 or Docker) and get `m1n1_windows` compiling

## Phase 1 — First contributions (software-only, no Mac required)
- [x] Patch 1 (patches/0001): missing `break`s in vGIC chip switch — T600x chips
      all got num_cpus=24 (written, NOT yet compiled — needs WSL toolchain)
- [x] Patch 2 (patches/0002): per-CPU SW pending queue fixes silent vIRQ drop
      when all 8 LRs busy; drains on trapped EOI (written, NOT yet compiled)
- [ ] Build env: WSL2 + aarch64-linux-gnu-gcc → compile-verify both patches
- [ ] vGIC: implement maintenance interrupt handling (move queue drain to
      underflow maintenance IRQ; ICH_HCR_EL2.LRENPIE is already set at line 1608)
- [ ] vGIC: hardware interrupt deactivation path
- [ ] vGIC: harden guest-bad-write handling (pre-M3 host SError errata)
- [ ] Conformance harness: trace GICv3 register behavior under QEMU
      (`-M virt,gic-version=3`) as reference; replay against vGIC logic
- [ ] vTPM: TPM 2.0 CRB interface backed by ms-tpm-20-ref (Win11 requirement)

## Phase 2 — Hardware in hand (M1 Mac available ✓ — this PC is the debug host)
- [ ] Prep the M1: confirm model + macOS version, free ~15GB, Asahi-style dev
      install; bless custom m1n1_windows build (macOS stays dual-bootable)
- [ ] Boot Project Mu firmware as guest payload; UEFI shell over serial/framebuffer
- [ ] Capture what Windows bootmgr/winload/HAL actually touch (proxyclient traces)
- [ ] **Milestone: WinPE ARM64 reaches a desktop on M1**

## Phase 3 — Toward installable Windows
- [ ] Apple NVMe Windows driver (ANS2/NVMMU — port knowledge from Asahi's driver)
- [ ] USB (DWC3) + SPI-HID keyboard/trackpad drivers
- [ ] Full Windows 11 ARM64 install boots; storage + input usable
- [ ] **Milestone: self-hosting — the M1 runs Windows daily without macOS running**

## Explicit non-goals (for now)
- GPU acceleration (AGX WDDM driver — revisit only after Phase 3)
- Signed/production drivers, licensing questions
- M3/M4 support (boot security + AIC differences; M1 first)
