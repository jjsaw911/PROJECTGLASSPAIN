# Roadmap

## Phase 0 — Orientation (now)
- [x] Survey prior art → NTASP is the live project; join, don't duplicate
- [x] Clone references (m1n1, m1n1_windows, asahi-docs)
- [ ] Join NTASP Discord; ask for current status + where help is wanted
- [x] Read `hv_vgic.c` injection/ACK/EOI paths → see docs/vgic-gap-analysis.md
      (found: silent IRQ drop on LR overflow at hv_vgic.c:1726, no maintenance
      IRQ handling, trap-based EOI without HW deactivation)
- [x] Set up build env and get `m1n1_windows` compiling (done natively on the
      Mac 2026-07-08: brew llvm+lld, rustup w/ aarch64-unknown-none-softfloat,
      `git submodule update --init`; WSL2 on the PC still open if needed)

## Phase 1 — First contributions (software-only, no Mac required)
- [x] Patch 1 (patches/0001): missing `break`s in vGIC chip switch — T600x chips
      all got num_cpus=24 (compile-verified on Mac 2026-07-08)
- [x] Patch 2 (patches/0002): per-CPU SW pending queue fixes silent vIRQ drop
      when all 8 LRs busy; drains on trapped EOI (compile-verified on Mac 2026-07-08)
- [x] Compile-verify both patches (done — native Mac build; warnings in patched
      regions: none. Pre-existing bug spotted: do_iar1 `u8 found_lr = -1`
      tautological compare → bogus INTID instead of 0x3FF spurious; patch 0003 TBD)
- [x] vGIC: maintenance interrupt handling (patches/0003, 2026-07-08): UIE set
      while SW queue non-empty, maintenance handler drains queue into freed LRs,
      UIE cleared when empty. Compile-verified. EOIcount/LRENPIE bookkeeping for
      deactivation still open — belongs with the HW deactivation work below
- [ ] vGIC: hardware interrupt deactivation path
- [ ] vGIC: harden guest-bad-write handling (pre-M3 host SError errata)
- [x] Conformance harness (tools/vgic-conformance, 2026-07-08): QEMU GICv3
      reference trace + host-side replay through NTASP's actual hv_vgic.c.
      52 checks, 9 confirmed failures → gap-analysis #6-#10. Standouts:
      GICR_WAKER handshake never completes (boot-hang candidate!),
      ISENABLER0 write clobbers enables and corrupts active state.
      Grow coverage: SMP/IROUTER, BPR grouping, EOImode=1, LPI stubs
- [x] Fix conformance failures (2026-07-08): patches/0004 (do_iar1 spurious,
      #8), 0005 (WAKER handshake, #6 — the boot-hang candidate), 0006
      (ISENABLER semantics + active-state corruption, #7). Replay: 9 → 4
      failures; all compile-verified for target
- [ ] Remaining conformance failures (need design discussion with NTASP):
      redist pending/active MMIO linkage to LR state (#9), GICR ID
      registers (#10)
- [ ] vTPM: TPM 2.0 CRB interface backed by ms-tpm-20-ref (Win11 requirement)

## Phase 1.5 — Firmware unblocked (2026-07-08, late night)
- [x] **First-ever build of NTASP's Windows-capable (vGIC) firmware**: the
      AIC_BUILD=FALSE path was broken tree-wide by a stale ArmGicArchLib
      override (nonexistent INF); modern ArmGicDxe needs no such lib. Fixed
      (patches-mu/0007), MacBookPro2021Pkg flipped to vGIC (patches-mu/0008).
      Full j316s port stack exported as patches-mu/0001-0008
- [x] Tether kit assembled (build/glasspain-tether-kit.zip): patched
      m1n1.macho + vGIC fd.gz + j316s dtb + PC guide
      (docs/pc-proxyclient-setup.md). Guest launch = standard Asahi pattern
      (run_guest.py -a fd.gz -a dtb m1n1.macho); vGIC confirmed compiled into
      our m1n1 (ENABLE_VGIC_MODULE, hv.c:106)

## Phase 2 — Hardware in hand (M1 Mac available ✓ — this PC is the debug host)
- [x] UEFI firmware builds (2026-07-08): tools/uefi-build Docker recipe (x86_64
      container; Mu has no macOS/ARM64 BaseTools, mono NuGet crashes under
      Rosetta — nasm extdep provisioned by hand, cibuild scope dropped).
      Found+fixed T600X MemoryInitPeiLib referencing T602X dec (nobody had
      built T600X at HEAD). patches-mu/0001
- [x] j316s platform port (2026-07-08, patches-mu/0002-0004): new
      MacBookPro2021Pkg, T600X static MADT matching the vGIC's GIC layout
      (8 cores, 0x50/0x51/0x5200000000), j316s device tree (Asahi-derived,
      trimmed like j375d) → J316SMacBookPro2021_EFI.fd builds
- [ ] Prep the M1: Asahi-style dev install (**in progress** — installer run
      by user 2026-07-08); bless custom payload (macOS stays dual-bootable)
- [ ] Boot Project Mu firmware as guest payload (tools/mk-payload.sh builds
      m1n1+fd.gz+dtb image); UEFI shell over serial/framebuffer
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
