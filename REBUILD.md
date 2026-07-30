# REBUILD — restore GLASSPAIN on fresh machines

Everything needed to continue after a clean format lives in THIS repo
(`github.com/jjsaw911/PROJECTGLASSPAIN`). The `vendor/` clones are gitignored;
our work survives as the **patch files** in `patches/`, `patches-mu/`,
`patches-host/`, plus `prebuilt/` (last-known-good binaries) and `docs/`.

## Roles (unchanged)
- **M1** = the target (MacBook Pro 16" 2021, j316s/T6000). Builds everything;
  runs Claude Code; holds the repo + Docker + toolchain. Also the machine that
  boots the firmware under test.
- **x86** = the debug host (an Intel Mac). Runs the m1n1 **proxyclient** over
  USB-C to drive/observe the M1. Runs its own Claude Code.
- The two are also linked by **SSH** (M1 → x86) — used to stage binaries and
  read logs directly. Re-enable Remote Login on x86 after reformat.

## 0. Current status (as of run 13)
The vGIC WORKS on real hardware (7,056 accesses, 0 faults, firmware drew its
logo and reached BDS/UEFI Shell). Open problem: the HV's periodic FIQ tick
dies after the firmware enables the GIC + its timer PPIs, so timer interrupts
never deliver and the firmware parks. Instrumented host build (GP: probes,
tag 1e1c7e8+) is the current diagnostic vehicle. See docs/hw-runs/ and the
[[first-hardware-boot]] memory.

## 1. Re-clone the vendor trees (both machines that build)
```sh
git clone --depth 1 https://github.com/AsahiLinux/m1n1 vendor/m1n1
git clone https://github.com/AppleWOA/m1n1_windows vendor/m1n1_windows
git clone https://github.com/AppleWOA/apple_silicon_platforms_mu vendor/apple_silicon_platforms_mu
git clone --depth 1 https://github.com/AsahiLinux/docs vendor/asahi-docs
```

## 2. Restore our vendor changes

Two independent copies, either restores fully:

**A) `source-snapshot/` — exact source tarballs (simplest, no git needed).**
```sh
git clone https://github.com/AppleWOA/m1n1_windows vendor/m1n1_windows
tar xzf source-snapshot/m1n1_windows-src.tgz -C vendor/m1n1_windows      # overwrites src/, proxyclient/, etc.
git clone https://github.com/AppleWOA/apple_silicon_platforms_mu vendor/apple_silicon_platforms_mu
cd vendor/apple_silicon_platforms_mu && git submodule update --init --recursive && cd ../..
tar xzf source-snapshot/mu-apple-src.tgz -C vendor/apple_silicon_platforms_mu  # Silicon/Apple, Platform, Docs
```
These tarballs are the EXACT source built through run 13/14 (our vGIC fixes,
timer instrumentation, SPI-HID driver, DART/DTLib work — committed AND the
run14+ wip).

**B) `patches/` + `patches-mu/` — full patch history onto fresh upstream:**
```sh
cd vendor/m1n1_windows && git checkout b791225 -b glasspain && git am ../../patches/*.patch && cd ../..
cd vendor/apple_silicon_platforms_mu && git checkout f5a1b5d -b glasspain && git am ../../patches-mu/*.patch && cd ../..
```
patches/ = 11 (vGIC 0001-0006 + timer instrumentation 0007-0010 + run14 wip).
patches-mu/ = 14 (j316s port + all bring-up + run14 wip).

**Submodule fixes (needed for BOTH A and B):**
```sh
# the one EDK2-base change (a NonDiscoverablePci fix):
cd vendor/apple_silicon_platforms_mu/MU_BASECORE && git apply ../../../../patches-submodule/MU_BASECORE.diff && cd -
# exact submodule commit pins are in patches-submodule/apple_silicon-submodule-status.txt
```

*(Original patch-apply-onto-upstream steps below still work; `patches-mu/`
includes the ArmExceptionLib SP_ELx fix.)*
```sh
# m1n1_windows: our vGIC fixes (0001-0006) + timer instrumentation (0007-0010)
cd vendor/m1n1_windows && git checkout b791225 -b glasspain && git am ../../patches/*.patch && cd ../..
# Project Mu firmware: j316s port + all bring-up fixes (0001-0013)
cd vendor/apple_silicon_platforms_mu && git checkout f5a1b5d -b glasspain && git am ../../patches-mu/*.patch && cd ../..
git -C vendor/m1n1_windows submodule update --init   # rust-fatfs
```
(If a base SHA has moved upstream, `git log` for the "Merge ... vGIC/SMP" or
NTASP merge commit and branch from there.)

## 3. Toolchains
- **M1n1 (native, on either Mac):** `brew install llvm lld rustup-init && rustup-init`;
  `rustup target add aarch64-unknown-none-softfloat`. Build:
  `cd vendor/m1n1_windows && PATH="/opt/homebrew/opt/rustup/bin:$PATH" make -j8`
  (Intel x86 host: same, adjust the brew prefix to /usr/local.)
- **Firmware (Docker):** `tools/uefi-build/` has the Dockerfile + build.sh.
  Build image once, then `sh tools/uefi-build/build-all.sh` (image is x86_64;
  runs under Rosetta on the M1, NATIVELY on the Intel x86 — much faster there).

## 4. Assemble the guest image
`sh tools/mk-tether-kit.sh` → `build/glasspain-tether-kit/guest-raw.bin`
(= patched m1n1.bin + gz(vGIC .fd) + j316s.dtb; loaded raw, entry 0x800).
For a quick start without building, `prebuilt/` has the last-known-good
`host-m1n1.bin`, `guest-raw.bin`, `m1n1.macho` (see SHA256SUMS.txt).

## 5. Hardware setup on the M1 (one-time, interactive — SEE docs/dev-setup.md)
Reformatting the M1 WIPES the Asahi stub + the blessed proxy m1n1. To redo:
1. Run the Asahi installer (`curl https://alx.sh | sh`), "UEFI environment
   only", ~60GB. **Delete Time Machine snapshots FIRST** (docs/dev-setup.md —
   they make the resize take ~hours). GitHub 429 can corrupt installer_data.json;
   fetch via the jsDelivr mirror (docs/dev-setup.md).
2. Bless **plain** `m1n1.bin` (proxy mode, no payload) as the stub's boot
   object via the "Finish Installation" 1TR flow (stage boot.bin in
   `Finish Installation.app/Contents/Resources/`, re-arm `.IAPhysicalMedia`,
   hold-power → the volume). See the run-1..8 history in docs/hw-runs/.
3. (Optional) System Settings → Startup Disk → the Asahi volume, for hands-free
   reboots driven by the x86 proxyclient.

## 6. x86 proxyclient setup + the patch it needs
```sh
pip3 install --user pyserial construct
git clone https://github.com/AppleWOA/m1n1_windows ~/m1n1_windows   # proxyclient only
```
Apply `patches-host/`:
- `hv__init__.py.patched` → replace `proxyclient/m1n1/hv/__init__.py` (the
  mid-RAM gap fill + framebuffer 1:1 map; see fill-guest-low-ram-gap.md).
- **chainload.py keystone fallback** — the x86 patched `tools/chainload.py` to
  assemble the stub with `keystone` when the LLVM cross-toolchain is missing
  (`pip3 install keystone-engine`). That patch lives ONLY on the x86; after
  reformat, have the x86 Claude re-derive it (or `brew install lld llvm` so the
  stock ARMAsm path works and no patch is needed).

## 7. The iteration loop (fast path, no re-bless)
1. Boot M1 into the Asahi/Glasspain volume → plain m1n1 shows "waiting for
   connection".
2. x86: `python3 tools/chainload.py -r host-m1n1.bin` (loads our host m1n1 into
   RAM over USB — no disk write), then
   `python3 tools/run_guest.py -r -E 2048 -l guest.log guest-raw.bin`.
3. Iterate: new host builds only need a re-chainload (RAM), no reboot. Files
   move M1→x86 via AirDrop or SSH/scp.

## Where the design notes live
ROADMAP.md, docs/status-and-gaps.md, docs/vgic-gap-analysis.md,
docs/architecture.md, docs/dev-setup.md, docs/hw-runs/*, RUN13-GO.txt.
