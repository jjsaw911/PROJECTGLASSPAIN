# For NTASP: guest m1n1 DTB placement overflows the HV low-RAM window

## Context
Booting our j316s (T6000) Project Mu vGIC firmware as an m1n1 HV guest, driven
from a second Mac via `run_guest.py -r -E 2048 guest-raw.bin`, where
`guest-raw.bin = m1n1.bin (our patched build) + gz(UEFI .fd, ~30MB) + j316s.dtb`.

The HV comes up perfectly: vGIC distributor/redistributors map with no warnings,
PSCI builds the 10-core tree, and **all 9 guest secondaries start under the vGIC**.
Then the guest faults before any GICD/GICR access.

## The fault (reproducible)
    HV: Unmapped IPA 0x10002100000
    [cpu0] EXCEPTION_LOWER/SYNC, EL1h
    ESR 0x92000047 (DABORT_LOWER, WnR=1, DFSC=0x07 translation L3), FAR 0x10002100000
    Copy loop: str x10,[x8],#8 ; x8=0x10002100000 (dst), x2=0x70000 (=devtree_size),
      src 0x10041890000. i.e. copying the DTB into a buffer at 0x10002100000.

The buffer is `dt = memalign(DT_ALIGN, dt_bufsize)` in `kboot_prepare_dt()`
(dlmalloc → sbrk → heapblock).

## The memory picture
- Host m1n1 boot_args: phys_base 0x10002030000, heap base 0x100058f8000; host
  heap grows to ~0x10040890000 (proxyutils heap_size 768MB).
- HV stage-2 (from the PT dump): RAM-LOW [0x10000000000, 0x10002030000) = 32MB;
  RAM-HIGH [0x10040890000, ...]. The gap in between is the host m1n1's own memory,
  correctly unmapped from the guest.
- The guest's DTB destination 0x10002100000 = ram_base + 33MB — 1MB past the
  32MB RAM-LOW window, inside the host m1n1 region.

## Question
How do you place the guest's payload DTB/kernel so it stays inside the mapped
guest RAM? Options we see:
1. Have the inner m1n1 allocate the DT buffer in the high guest region rather
   than low RAM (adjust heapblock/top_of_kernel_data handling for the guest case?).
2. Have the HV map a larger low-RAM window for the guest.
3. A run_guest flag / m1n1 build option we're missing for the UEFI-guest case.

Our m1n1 carries local vGIC patches (missing-break chip fix; SW pending queue +
maintenance-IRQ drain; do_iar1 spurious; GICR_WAKER handshake; ISENABLER
semantics) — happy to PR those, plus a fix that unbreaks the AIC_BUILD=FALSE
firmware build (stale ArmGicArchLib override; modern ArmGicDxe folds it in).
