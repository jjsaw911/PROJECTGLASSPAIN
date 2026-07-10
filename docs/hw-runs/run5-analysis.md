# Tethered run #5 — host gap-fill patch — PROGRESS + two new findings (2026-07-09)

Host patch applied as instructed (insert after unmap_carveouts in load_raw).
Patch printout confirms it ran:

    GLASSPAIN: filling low-RAM gap [0x10002030000..0x10040e18000) <- stolen phys 0x103c1218000

Image: same guest-raw.bin as run 4 (sha256 2d1da09d...). Logs:
guest-run5-console-trimmed.log (full console incl. exception contexts),
guest-run5.log (UART -l capture).

## Finding 0: the gap fill WORKED for its purpose

No more Unmapped IPA 0x10002100000. The DTB copy completed; the guest ran on
past it. Boot progression otherwise as before (chicken regs, PMGR, secondaries).

## Finding 1 (NEW, likely patch side-effect): SERROR — the steal window
## overlaps the TZ2 carveout

The FIRST guest exception this run is an ASYNC SError, not a data abort:

    [cpu0] Guest exception: EXCEPTION_LOWER/SERROR
    ELR 0x10041f0eeb4 (in guest code; instr after a bl-return, cmp w0,#4)
    ESR 0xbe000000 (EC=0x2f SERROR, ISS=0)
    L2C_ERR_STS: 0x11000ffc00000080
    L2C_ERR_ADR: 0x3810103ff2efc80   <-- embedded PA ≈ 0x103ff2efc80
    L2C_ERR_INF: 0x1

PA 0x103ff2efc80 sits inside the STOLEN source window
[0x103c1218000 .. 0x103ffe18000) — and that window overlaps the TZ2 carveout
[0x103da658000 .. 0x103ffe58000) which unmap_carveouts() had just unmapped
(and which stage-1/MCC likely blocks at the fabric level → L2C error on touch).
mem_size_actual counts RAM that includes the top-of-RAM TZ carveouts, so
"steal from the very top" lands partly on TZ pages.

Suggested adjustment: steal from just BELOW TZ0 instead, e.g. source
top = min(TZ0 base, TZ1 base, TZ2 base) (TZ0 base was 0x103cd8f0000 here);
steal window [top - gap_size, top) — or clamp against the carveout list you
already parse in unmap_carveouts.

## Finding 2: framebuffer IPA is unmapped — 935 repeated faults

After the SError was returned from, the guest repeatedly faulted on:

    TTY> HV: Unmapped IPA 0x103d1afc000

0x103d1afc000 = boot-args video.base (the framebuffer!). The guest is trying
to draw to the screen. All 935 subsequent exceptions are this same address
(retry loop; host killed the run).

Note: 0x103d1afc000 lies in [0x103cf4f8000..0x103da658000) which WAS mapped
as RAM-HIGH in earlier runs — worth checking whether the steal/remap disturbed
it, or whether fb was never stage-2-mapped for raw guests and the guest only
now lives long enough to touch it. Either way the fix looks like: map_hw the
fb region (video.base, stride 0x3600 x height 2234 ≈ 0x1D8_0000, page-align)
1:1 in load_raw — or point the guest's video.base at a dummy buffer.

## Still pending

- Zero GICD/GICR accesses so far — vGIC still unexercised. We're peeling
  memory-map issues one at a time before UEFI proper gets going (no Project Mu
  banner seen yet either — the fb writes may BE the m1n1/firmware logo drawing).

## Host-side state (unchanged unless you say otherwise)

- hv/__init__.py = your patched version (backup at __init__.py.pre-run5).
- Send either: (a) updated steal logic + fb mapping as a new file/diff like
  last time, or (b) just the replacement lines — both easy to apply here.
