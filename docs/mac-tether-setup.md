# Tethering the M1 Pro to a second Mac (the debug host)

The "other MacBook" runs m1n1's proxyclient over USB-C. When the target
(j316s) boots plain m1n1 in proxy mode, the host drives it: starts the
hypervisor (our vGIC goes live), loads our patched m1n1 + the vGIC UEFI
firmware as a **guest**, and streams all output back over USB. This is the
real path to Windows — and, unlike the Windows PC plan, everything runs
natively on macOS.

Two roles:
- **TARGET** = the M1 Pro (j316s), the machine we're booting. Currently has the
  repo + all builds.
- **HOST** = the second MacBook, connected by USB-C.

## One-time HOST setup

```sh
# 1. proxyclient deps (macOS ships python3)
pip3 install --user pyserial construct

# 2. the proxyclient code (pure python; the C patches don't matter here)
git clone https://github.com/AppleWOA/m1n1_windows ~/m1n1_windows

# 3. the guest kit — AirDrop build/glasspain-tether-kit.zip from the TARGET,
#    unzip it, note the folder (e.g. ~/Downloads/glasspain-tether-kit/)
```

The kit holds: `guest-raw.bin` — a single raw guest image (our patched
`m1n1.bin` + the vGIC firmware + the j316s devicetree, concatenated). It is
loaded RAW (`run_guest.py -r`), the same way NTASP's own `run_guest_kernel.sh`
boots a guest. (We do **not** use `m1n1.macho`: `load_macho` left the guest's
globals unrelocated for its load base, causing a NULL store in `_start_c` —
run #2.)

## TARGET setup (one 1TR cycle)

The target must boot **plain** m1n1 (no payload appended) so it waits for the
proxy instead of auto-booting the firmware. Re-stage `m1n1.bin` as boot.bin
(the Mac will give you the exact command), then run the Finish Installation
1TR cycle as before.

## Each session

1. Connect USB-C: TARGET ⟷ HOST. On the target, use a **left-side** port.
2. Boot the TARGET into Glasspain (hold power → Glasspain). It shows the m1n1
   logo and "waiting for connection" — it's now a USB device.
3. On the HOST, find the serial device:
   ```sh
   ls /dev/tty.usbmodem*        # e.g. /dev/tty.usbmodem01234
   ```
4. Launch the guest (host, from the proxyclient dir) — note `-r` (raw):
   ```sh
   cd ~/m1n1_windows/proxyclient
   export M1N1DEVICE=/dev/tty.usbmodemXXXX
   python3 tools/run_guest.py -r -E 2048 -l guest.log \
       ~/Downloads/glasspain-tether-kit/guest-raw.bin
   ```
   `hv.init()` starts the hypervisor (vGIC active); the guest m1n1 boots the
   firmware exactly like the direct-boot path did, but now the GIC exists at
   0x5000000000. `-l guest.log` captures everything — **keep every log**.

## What to watch for

- Host console prints the host m1n1's HV log, then the guest's output: guest
  m1n1 boot, then Project Mu / TianoCore (SEC → PEI → DXE). This is the first
  time our vGIC patches 0001-0006 are exercised on hardware.
- If the firmware touches a vGIC register we mishandle, the HV log shows the
  trap (or an "unhandled" warning from hv_vgic.c) — that's gold, exactly what
  we couldn't see before.
- The target screen also shows the FbConsole (green text) as a backup channel.
- Type `^D` in any `run_guest` shell prompt to continue; Ctrl-C to drop to the
  hypervisor shell for inspection.

## If run_guest can't connect

- Wrong `/dev/tty.usbmodem*` — try the other one if two appear.
- Target not in proxy mode (it auto-booted the firmware) — it still has a
  payload-appended m1n1 blessed; re-stage plain m1n1.bin.
- Cable is charge-only — use a known data cable.
