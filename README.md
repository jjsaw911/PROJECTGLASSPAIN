# Boot — Windows on Apple Silicon (bare metal)

Working repo for getting Windows ARM64 to boot bare-metal on Apple Silicon (M1-family first),
without running macOS. We build on the existing open-source ecosystem rather than starting
from scratch:

- **[Asahi Linux / m1n1](https://github.com/AsahiLinux/m1n1)** — the bootloader + EL2
  hypervisor that all third-party OSes on Apple Silicon boot through.
- **[NT for Apple Silicon (NTASP)](https://github.com/NT-for-ASi)** — the active project
  doing exactly this. Their `m1n1_windows` fork already has a vGIC emulator, PSCI, vTPM,
  and SMMU shims; `apple_silicon_platforms_mu` is the Project Mu (EDK2) UEFI firmware;
  `apple_silicon_nt_drivers` holds the Windows HAL extension and drivers.

Our strategy: **contribute to NTASP's open gaps** instead of duplicating their work.
See [docs/status-and-gaps.md](docs/status-and-gaps.md) for the concrete target list.

## Repo layout

```
docs/               Design notes, status assessments, dev setup
vendor/m1n1         Upstream Asahi m1n1 (reference, shallow clone)
vendor/m1n1_windows NTASP fork with vGIC/PSCI/vTPM (reference, shallow clone)
vendor/asahi-docs   Asahi hardware reverse-engineering docs (reference)
```

`vendor/` is gitignored — re-clone with:

```
git clone --depth 1 https://github.com/AsahiLinux/m1n1 vendor/m1n1
git clone --depth 1 https://github.com/AppleWOA/m1n1_windows vendor/m1n1_windows
git clone --depth 1 https://github.com/AsahiLinux/docs vendor/asahi-docs
```

## Key documents

- [docs/architecture.md](docs/architecture.md) — how the boot chain works, why a vGIC
  makes Windows possible, component map
- [docs/status-and-gaps.md](docs/status-and-gaps.md) — what NTASP has working, what's
  missing, where we can contribute
- [docs/dev-setup.md](docs/dev-setup.md) — hardware and toolchain requirements
- [ROADMAP.md](ROADMAP.md) — phased plan

## Non-negotiable constraints

1. A macOS **stub partition** always remains on disk — iBoot is in silicon and boot
   policy lives in a paired System volume. "Without macOS" means macOS never *runs*.
2. Boot-critical Windows drivers must be test-signed (`testsigning` mode) unless/until
   Microsoft attests them.
3. Windows licensing on this hardware is a gray area; this is a research/hobby project.
