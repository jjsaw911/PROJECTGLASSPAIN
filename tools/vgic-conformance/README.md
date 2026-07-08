# vGIC conformance harness

Captures reference GICv3 behavior from QEMU's model (`-M virt,gic-version=3`)
to test `m1n1_windows`' vGIC emulation against, per ROADMAP Phase 1.

## Stage 1 — reference trace capture (working)

`guest/` is a bare-metal aarch64 payload that probes the distributor,
redistributor, and CPU-interface paths our vGIC emulates and logs every
access over the PL011 UART:

```
R  <name> <addr> = <value>    MMIO read
W  <name> <addr> := <value>   MMIO write
RS/WS <sysreg-encoding> ...   ICC_* system register access
```

Run `./run.sh` (needs `brew install qemu lld`; uses the host clang).
Output lands in `traces/reference.log` — commit it; it *is* the reference.

Covered so far: reset values (CTLR/TYPER/IIDR/PIDR2), WAKER handshake,
priority-bit width probe, ISENABLER/ICENABLER set/clear semantics,
IGROUPR, ICFGR RO behavior for SGIs, ITARGETSR RAZ/WI under ARE,
IROUTER, GICD_CTLR RWP/DS readback, full SGI pending→ack→active→EOI
cycle (spurious 0x3FF checks before/during/after), RPR transitions,
MMIO ISPENDR/ICPENDR on a PPI.

Notable reference facts (QEMU 11.0.1):
- `ICC_IAR1_EL1` with nothing pending → `0x3FF` (NTASP's `do_iar1` gets
  this wrong today — see docs/vgic-gap-analysis.md)
- QEMU implements 5 priority bits at the CPU interface (PMR `0xFF` reads
  back `0xF8`) but 8 at the redistributor IPRIORITYR
- `GICD_CTLR.DS` reads-as-one with `secure=off`; write-0 ignored

## Stage 2 — replay against hv_vgic.c (not built yet)

Plan: compile `hv_vgic.c`'s MMIO handlers host-side with stubbed
`mrs`/`msr`/`smp_id`/AIC calls, feed it the same access sequence, and
diff the values. The trace format above is designed to be replayed
line-by-line. The ICC_* (RS/WS) lines can't be replayed directly —
NTASP traps those to `do_iar1`/`do_eoir1`, so the replay tool maps them
to the corresponding handler calls.

Growth areas for the guest: SMP (multiple redistributors, SGI routing,
IROUTER targeting), LPIs/ITS (NTASP stubs these), priority grouping
(BPR), EOImode=1 split priority-drop/deactivate.
