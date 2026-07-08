# vGIC gap analysis — `m1n1_windows/src/hv_vgic.c`

Assessed 2026-07-08 against the NTASP fork (commit "Merge SMP and vGIC changes to main",
2025-12-16). Line numbers refer to `vendor/m1n1_windows/src/hv_vgic.c` unless noted.

## How their vGIC currently works

- Distributor + redistributor emulated as trapped MMIO (large switch tables, lines
  ~200–1450). Distributor at `0xF00000000` (36-bit PA chips: T8103/T8112) or
  `0x5000000000` (42-bit: T600x).
- Interrupt injection writes hardware **list registers** (`ICH_LR0..7_EL2`) —
  `hv_vgic3_inject_irq()` (line 1707).
- Guest ACK/EOI is **software-emulated via traps**: `hv_exc.c` traps `ICC_IAR1_EL1`
  reads and `ICC_EOIR1_EL1` writes (hv_exc.c:408–416) and calls
  `hv_vgic3_do_iar1()`/`hv_vgic3_do_eoir1()` (lines 1731, 1757), which linearly scan
  the 8 LRs. So every interrupt costs at least two EL2 traps beyond the injection
  itself, and hardware priority/active-state tracking in the CPU interface is bypassed.

## Confirmed defects / gaps

### 0. Missing `break`s: all T600x chips get `num_cpus = 24` (critical on our hardware)
In `hv_vgicv3_init()`'s chip switch (lines 1807–1864), the `T8103/T8112` case ends
with `break` but **none of the 42-bit cases do**: `T6000` (M1 Pro) falls through
`T6001`, `T6002`, `T6020`, `T6021`, `T6022`, so every M1 Pro/Max/Ultra and M2
Pro/Max ends up with `num_cpus = 24` (the T6022 value). On our target (A2485,
T6000, 10 cores) the vGIC would emulate redistributors for 24 nonexistent CPUs and
disagree with the firmware's MADT. Fix: add the missing `break`s (five one-line
changes). Ideal first PR — mechanical, obviously correct.

### 1. LR overflow silently drops interrupts (critical)
`hv_vgic3_get_free_lr()` returns **-1 when all 8 LRs are in use** (line 1639–1645).
`hv_vgic3_inject_irq()` does not check: `hv_vgic3_write_lr(-1, val)` (line 1726–1727)
matches no case in the switch and the IRQ vanishes. Any burst of >8 concurrent
virtual interrupts = lost interrupts = device timeouts/hangs.

**Fix**: per-vCPU software pending queue (KVM: `vgic_cpu->ap_list`). On inject with no
free LR, queue the IRQ and enable underflow notification; drain queue → LRs when
slots free up.

### 2. No maintenance interrupt handling (the stated gap)
`ICH_LR_MAINTENANCE_IRQ` (bit 41, the LR "EOI notify" bit) is set for SW interrupts
(line 1722), but nothing configures `ICH_HCR_EL2` (UIE/LRENPIE/EOIcount) or handles
the resulting maintenance IRQ; `hv_exc.c:1194` has a stub comment `//maintenance IRQ?`.
Without it there is no event to trigger draining a software pending queue — which is
why gap #1 can't be fixed properly without this.

**Fix**: enable `ICH_HCR_EL2.UIE` when the SW queue is non-empty; handle the
maintenance IRQ at EL2 (it arrives as a FIQ/IRQ while in guest); on underflow,
refill LRs from the queue; also process `EOIcount` for deactivation bookkeeping.

### 3. Trap-based ACK/EOI is slow and incomplete
Trapping IAR/EOIR (hv_exc.c:408) works but:
- `hv_vgic3_do_eoir1()` (line 1757) zeroes the whole LR on EOI — it doesn't split
  priority-drop from deactivation (no `ICC_DIR_EL1`/EOImode=1 support), and never
  deactivates the *physical* AIC interrupt for HW-mapped IRQs (their README's
  "no HW deactivation" limitation).
- `hv_vgic3_do_iar1()` re-implements priority selection in software, ignoring the
  hardware virtual CPU interface's own priority logic.

**Fix (staged)**: first add HW deactivation (on EOI of an `ICH_LR_HW` entry, write
the physical INTID's deactivation to AIC); longer-term, stop trapping IAR/EOI
entirely and let the hardware CPU interface + maintenance IRQ do the work (KVM
model) — that removes 2 traps per interrupt.

### 4. Robustness: guest register writes
- `hv_vgic3_read_lr()` (line 1647) has no `default:` — an out-of-range LR index is
  undefined behavior (returns garbage / falls off the function).
- Their README: malformed guest writes to GIC registers can raise a **host SError**
  on pre-M3 chips (errata); handling marked incomplete. Header comment at line 53
  says special handling exists — verify coverage, add register-write validation.

### 5. Distributor emulation TODO debt
~25 TODOs in the MMIO switch: enable/disable propagation to the physical AIC
(lines 1082–1224 "do the AIC operation associated with this"), `GICD_IGROUPR0`
banking for SMP (line 368/708 — "booting with 1 core atm"), RWP semantics
(line 271/947), `GICR_ISENABLER0` mirroring (line 1088). Fine for getting the
timer interrupt working single-core; insufficient for real device interrupts.

## Conformance replay results (2026-07-08)

tools/vgic-conformance replays a QEMU GICv3 trace through their handlers
(52 checks): **9 failures**, each verified in source. New confirmed defects:

### 6. GICR_WAKER handshake can never complete (boot-hang candidate)
WAKER is modeled as plain storage (write at hv_vgic.c ~994, read ~1312, reset
value ChildrenAsleep|ProcessorSleep). When the guest clears ProcessorSleep,
real hardware clears ChildrenAsleep in response; their emulation just stores
the written value, so **ChildrenAsleep reads back 1 forever**. Every
spec-following GIC driver (Linux `gic_enable_redist`, and presumably the
Windows HAL) polls ChildrenAsleep until it clears → infinite loop. This is a
plausible direct cause of the bootloader→kernel handoff hang and probably the
highest-value small fix available.

### 7. GICR_ISENABLER0 write clobbers instead of setting bits — and corrupts ACTIVE state
The redistributor ISENABLER0 write path stores `*val` directly (~1089), so
writing 0 disables everything (spec: write-0 is a no-op; ICENABLER clears).
Worse, the same case copies enabler-derived values into `gicr_isactiver0` /
`gicr_icactiver0` (~1086) — an interrupt-enable write corrupts active state.
The distributor path (~376) has the set-bits logic; the redistributor doesn't.

### 8. do_iar1 returns garbage instead of 0x3FF spurious — **confirmed vs QEMU**
(See task/patch 0004.) QEMU returns 0x3FF on empty-ack; theirs returned 0.

### 9. Redistributor pending/active MMIO state is disconnected from injection
ISPENDR0 never reflects injected SGIs (QEMU: pending bit visible) and
ISPENDR writes don't read back. Consequence of register-storage-only
emulation (gap #5), now concrete and testable.

### 10. GICR ID-register space unhandled → guest fault
GICR_PIDR2 (offset 0xFFE8) read makes the handler return false → data abort
into the guest on a standard ID probe. QEMU returns 0x3B (GICv3 arch rev).

## Suggested contribution order

1. **Bounds-check + pending queue** (fixes silent drop even before maintenance IRQ
   works — small, reviewable, obviously correct).
2. **Maintenance interrupt** (UIE-driven queue drain). Testable by flooding >8
   simultaneous vIRQs from a proxyclient script.
3. **HW deactivation** for `ICH_LR_HW` entries (unblocks real passthrough IRQs —
   storage/USB).
4. **SError hardening / register validation.**
5. (Discuss with NTASP first) migrate off trapped IAR/EOI to full HW CPU-interface
   operation.

## References

- GICv3/v4 architecture spec: ARM IHI 0069 (ICH_* register semantics, maintenance
  interrupt causes: ICH_MISR_EL2)
- KVM's vGICv3: `linux/arch/arm64/kvm/vgic/` — esp. `vgic.c` (ap_list handling),
  `vgic-v3.c` (LR fold/flush), the model to mirror
- Apple vGIC CPU interface quirks: header comment block, lines 40–75
