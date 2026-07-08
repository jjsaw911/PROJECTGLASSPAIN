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

## Stage 2 — replay against hv_vgic.c (working)

`replay/` compiles the NTASP `hv_vgic.c` **unmodified** from
`vendor/m1n1_windows` as a host binary: `shim-include/` fakes the m1n1
headers (mrs/msr become calls into a sysreg store keyed by register
name, with ICH_ELRSR computed from LR state; heapblock→calloc;
hv_map_hook captures the handler pointers), and `replay.c` feeds the
trace line-by-line, diffing every read. ICC_* lines map to the trap
handlers NTASP uses (IAR1→`do_iar1`, EOIR1→`do_eoir1`,
IGRPEN1→`set_igrpen1`, SGI1R→inject like their hv_exc.c trap does);
other ICC regs are hardware on Apple Silicon and are skipped.

```
cd replay && make && ./build/replay ../traces/reference.log
```

Result 2026-07-08 (NTASP main + our patches 0001-0003): 52 checks,
**9 failures** — all verified in their source and written up as gaps
#6-#10 in docs/vgic-gap-analysis.md. Highlights: the GICR_WAKER
handshake can never complete (likely boot-hang), ISENABLER0 writes
clobber enable + corrupt active state, empty-ack returns 0 instead of
0x3FF spurious. IIDR/TYPER/PIDR-class mismatches report as INFO
(implementation-defined), not failures.

Growth areas for the guest: SMP (multiple redistributors, SGI routing,
IROUTER targeting), LPIs/ITS (NTASP stubs these), priority grouping
(BPR), EOImode=1 split priority-drop/deactivate.
