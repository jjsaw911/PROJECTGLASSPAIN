# Architecture: how Windows boots bare-metal on Apple Silicon

## The boot chain

```
Boot ROM (silicon, immutable)
  └─ iBoot2 (Apple firmware, signed — cannot be replaced)
       └─ m1n1 (custom kernel, locally signed under Permissive Security)
            │   runs at EL2 (VHE), owns stage-2 translation
            │   sets up: framebuffer, ADT parsing, trap hooks
            └─ [hypervisor mode] guest at EL1:
                 Project Mu UEFI firmware (apple_silicon_platforms_mu)
                   │   provides: UEFI boot/runtime services, ACPI tables,
                   │   GOP framebuffer, virtual TPM interface
                   └─ Windows Boot Manager (bootmgfw.efi)
                        └─ winload.efi
                             └─ ntoskrnl.exe + HAL
                                  └─ boot-critical drivers (test-signed)
```

Apple deliberately allows custom kernels: in Permissive Security mode, iBoot loads any
locally-signed Mach-O/raw image. That is m1n1's slot. Everything below iBoot is ours.

## Why the hypervisor layer exists (the GIC problem)

Windows ARM64's HAL hard-requires a GICv3 interrupt controller discovered via ACPI
(MADT). Apple SoCs use a proprietary interrupt controller (AIC) instead. The HAL cannot
be patched, and custom HAL extensions must be signed by Microsoft (NTASP has a HAL
extension for AIC in progress — see their `apple_silicon_nt_drivers` — but test-signing
is required either way).

The escape hatch, and the single most important hardware fact for this project:

> **Apple Silicon (M1+) implements the GICv3 *CPU interface* in hardware**
> (`ICC_*_EL1` system registers work for guests, 8 list registers, 5 priority bits,
> 16-bit INTIDs, GICv3 sysreg-only — no GICv2 legacy, no GICv4 direct injection).

So a thin EL2 shim (m1n1) only needs to **emulate the distributor and redistributors**
as trapped MMIO devices, and inject interrupts through the hardware list registers.
Physical AIC interrupts arrive at EL2, get translated, and are injected as virtual
IRQs the guest handles through real ICC registers. This is exactly what KVM does on
standard ARM hardware, and what NTASP's `hv_vgic.c` implements (~80KB, modeled on KVM's
vGIC).

Known wrinkles (from NTASP's code comments and README):
- AICv2 (M2 Pro/Max/Ultra era) can't set per-core IRQ affinities → route-to-any-vCPU.
- Pre-M3 errata: bad guest writes to GIC registers can raise a *host* SError —
  needs special handling.
- Distributor tentatively mapped at `0xF00000000` (36-bit PA platforms) or
  `0x5000000000` (42-bit), redistributors at a fixed offset above.

## What Windows requires vs. what the platform provides

| Windows requirement        | Provider in this stack                                  |
|----------------------------|---------------------------------------------------------|
| UEFI boot services         | Project Mu firmware (guest payload)                     |
| ACPI (MADT w/ GICC, GTDT…) | Project Mu, tables authored for Apple SoC               |
| GICv3                      | HW CPU interface + m1n1 vGIC (distributor/redist emu)   |
| Timers (arch generic)      | Apple implements standard ARM generic timers            |
| PSCI (CPU on/off, SMP)     | m1n1 `hv_psci.c` (SMC-trapped)                          |
| TPM 2.0 (Win11 req)        | vTPM shim (`hv_vtpm.c`, early)                          |
| Storage (NVMe)             | Windows driver needed — Apple NVMe is non-standard (NVMMU/SART); Asahi docs cover it |
| USB (XHCI/DWC3)            | Windows driver needed; DWC3 core is semi-standard       |
| Display                    | UEFI GOP framebuffer (m1n1 hands one off) — unaccelerated |
| GPU accel                  | Out of scope (AGX WDDM driver = multi-year project)     |
| Keyboard/trackpad          | SPI-HID driver needed (Asahi-documented protocol)       |
| Wi-Fi/Ethernet             | Broadcom PCIe / type-c ethernet — driver work           |

## Component repositories

| Repo | Role | State (2026-07) |
|------|------|-----------------|
| `NT-for-ASi/m1n1_windows` | m1n1 fork: vGIC, PSCI, vTPM, SMMU shims | Last commit 2025-12 ("Merge SMP and vGIC changes") |
| `NT-for-ASi/apple_silicon_platforms_mu` | Project Mu UEFI for Apple SoCs | Actively developed (updated 2026-07) |
| `NT-for-ASi/apple_silicon_nt_drivers` | Windows drivers + AIC HAL extension | Updated 2026-04 |
| `NT-for-ASi/arm-trusted-firmware-apple` | TF-A port (alternative EL3-ish layer) | Stale (2023) |
| `AsahiLinux/m1n1` | Upstream bootloader/hypervisor | Active |
| `AsahiLinux/docs` | Hardware reverse-engineering reference | Active |

## Debugging model

m1n1's hypervisor pairs with a **proxyclient** (Python, over USB-C gadget mode) on a
second machine: single-step the guest, trace MMIO/IRQs, hook registers. This is the
primary debug loop for vGIC work — you develop against traces of what Windows' HAL
actually pokes.
