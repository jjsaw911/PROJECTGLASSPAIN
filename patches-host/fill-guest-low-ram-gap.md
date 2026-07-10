# Host-side patch: fill the guest's low-RAM gap (run 5)

Apply on the **x86** proxy host, in the m1n1_windows clone. No target re-bless,
no firmware rebuild, no new guest-raw.bin — this is purely proxyclient-side.

## Why
The guest (m1n1 + UEFI firmware) assumes RAM is contiguous from `ram_base`
(0x10000000000). But `hv.load_raw` maps only:
- RAM-LOW  `[ram_base, ba.phys_base)`  = 32MB
- RAM-HIGH `[phys_base, top)`
leaving a **gap** `[ba.phys_base, phys_base)` unmapped (that's the host m1n1's
own memory). The UEFI firmware copies the FDT to `ram_base + 33MB`, which is 1MB
into that gap → `Unmapped IPA 0x10002100000` → the crash we keep hitting.

Fix: fill the gap by stealing physical pages from the **top** of RAM-HIGH
(which the small guest never touches) and mapping them into the low gap, so the
guest sees contiguous low RAM.

## Edit
File: `proxyclient/m1n1/hv/__init__.py`, function `load_raw`.
Find this line (~2086):

```python
        self.unmap_carveouts()
```

Insert immediately **after** it:

```python
        # GLASSPAIN run5: the guest assumes contiguous RAM from ram_base, but
        # the HV leaves a gap [ba.phys_base, phys_base) (the host m1n1's memory).
        # Fill it with physical pages stolen from the top of RAM-HIGH so guest
        # low-RAM allocations (UEFI FDT copy at ram_base+33MB) are backed.
        _gap_base = self.u.ba.phys_base
        _gap_size = phys_base - self.u.ba.phys_base
        _steal_pa = align_down(self.ram_base + self.u.ba.mem_size_actual - _gap_size)
        print(f"GLASSPAIN: filling low-RAM gap [{_gap_base:#x}..{_gap_base+_gap_size:#x}) "
              f"<- stolen phys {_steal_pa:#x}")
        self.del_tracer(irange(_steal_pa, _gap_size), "RAM-HIGH")
        self.map_hw(_gap_base, _steal_pa, _gap_size)
```

`align_down` and `irange` are already imported/used in this file, so no new
imports are needed.

## Then
Re-run exactly as before (no other change):
```sh
M1N1DEVICE=/dev/tty.usbmodemXXXX python3 tools/run_guest.py -r -E 2048 \
    -l guest.log ~/Downloads/guest-raw.bin
```
(m1 must be booted into Glasspain, "waiting for connection".)

## What success looks like
- Console prints the `GLASSPAIN: filling low-RAM gap ...` line during setup.
- The guest gets **past** `0x10002100000` (no more Unmapped IPA there) and
  reaches the UEFI firmware — i.e. Project Mu / TianoCore banner, then
  hopefully the first `GICD_*`/`GICR_*` (vGIC) accesses.
- If a NEW unmapped-IPA appears at a different address, note it — it means the
  guest needs more low RAM than the gap (unlikely) or touches the stolen top
  region; send the new fault and we adjust the steal size.

Send `guest.log` back either way.
