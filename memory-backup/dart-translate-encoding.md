---
name: dart-translate-encoding
description: "Apple DART (t6000) page-table encoding for translate mode — the exact PTE format, verified against m1n1"
metadata: 
  node_type: memory
  type: reference
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

Design N puts the j316s USB DARTs (t6000/dart,t6000) into TRANSLATE mode to route USB DMA
through the winload low-RAM window. The DART page-table (PTE) encoding, verified against
`vendor/m1n1_windows/src/dart.c` (authoritative — m1n1 is the HV running underneath):

- **Geometry** (16K pages): `l2_index=(iova>>14)&0x7ff` (2048/table = 32MB), `l1_index=(iova>>25)&0x1fff`
  (L1-local `& 0x7ff` = 2048 ptrs/table), `ttbr=(iova>>36)&3` (4 TTBRs). Our IOVA[0..2GB) => TTBR0
  only, 64 L1 entries (idx 0..63), 64 L2 tables. 1 L1 page + 64 L2 pages ≈ 1MB, built once, shared
  by all USB DARTs.
- **FLAT format — both L1 and L2 entries use the SAME encoding**: `(phys >> Shift) | flags`.
  - L1 (table ptr): `(l2_phys >> Shift) | DART_PTE_VALID`  — **bit0 ONLY**. The dead u-boot-derived
    Mu code used `DART_L1_TABLE (0x3)`; bit1 on t6000 is REALTIME, not a table-type bit, and that
    was almost certainly why "USB-A DARTs never worked". Match m1n1: bit0 only.
  - L2 (page): `(phys >> Shift) | VALID | SP_START(0) | SP_END(0xfff)` = `(phys>>4) | 1 | (0xFFF<<40)`.
- **Shift=4 for t6000** is EXACTLY equivalent to m1n1's `FIELD_PREP(GENMASK(39,10), phys>>14)` for
  16K-aligned phys: `(phys>>14)<<10 == phys>>4`. (t8020 uses field GENMASK(39,14) => Shift=0 => `phys`.)
- **TTBR**: `(l1_phys >> 12) | BIT(31)` (DART_TTBR_SHIFT=12, T8020_TTBR_VALID=BIT31).
- **TCR bits (t8020/t6000)**: `TRANSLATE_ENABLE=BIT(7)`, `BYPASS_DART=BIT(8)`, `BYPASS_DAPF=BIT(12)`.
  A recon msg once mislabeled bit7 as "bypass" — WRONG; bit7 is translate. (dart8020.py confirms.)
- **Table memory must be in HIGH 1:1 guest RAM** (guest-phys == host-PA). The DART walks tables by
  physical DMA, NOT via the CPU stage-2, so a table that lands in the aliased low window would be
  read at the wrong host-PA. DXE allocates top-down (high), and BuildLowRamDartTable sanity-checks
  `addr >= 2GB` and aborts otherwise. L2 entries point at the PINNED host-PA 0x10157c40000 (the low
  window's real location — see [[apple-spi-hid-port]], msg 133).

Cache: WriteBackInvalidateDataCacheRange the tables after building (DART walk may be non-coherent).
