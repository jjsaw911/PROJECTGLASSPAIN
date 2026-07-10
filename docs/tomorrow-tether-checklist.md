# Tomorrow Tether Checklist

Goal: get a real log from the target Mac instead of another blind reset loop.

## What is already prepared on this machine

- Tether kit folder: `build/glasspain-tether-kit/`
- Tether kit zip: `build/glasspain-tether-kit.zip`
- Guest firmware blob: `build/uefi-j316s.fd.gz`
- Guest devicetree blob: `build/t6000-j316s.dtb`
- Host-side guest m1n1 image: `vendor/m1n1_windows/build/m1n1.macho`
- Target-side proxy-mode boot image: `vendor/m1n1_windows/build/m1n1.bin`

## Machines

- Target = the A2485 M1 Pro MacBook that will boot Glasspain
- Host = the other MacBook you will use over USB-C to run proxyclient

## Before you leave this machine

Copy one thing to the host MacBook:

- `build/glasspain-tether-kit.zip`

Optional if you want to verify the copied files on the host later:

```sh
shasum -a 256 \
  vendor/m1n1_windows/build/m1n1.bin \
  vendor/m1n1_windows/build/m1n1.macho \
  build/uefi-j316s.fd.gz \
  build/t6000-j316s.dtb
```

## On the host MacBook tomorrow

Install only the Python side:

```sh
git clone https://github.com/AppleWOA/m1n1_windows
python3 -m pip install -r m1n1_windows/requirements.txt
```

Unzip the kit somewhere convenient:

```sh
unzip glasspain-tether-kit.zip
```

## On the target Mac tomorrow

Stage plain `m1n1.bin` as the Glasspain boot object so it waits for proxy:

```sh
sudo sh -c '
mount -u -w /Volumes/Glasspain &&
cp /Users/josephsawyer/projectglasspain/vendor/m1n1_windows/build/m1n1.bin "/Volumes/Glasspain/Finish Installation.app/Contents/Resources/boot.bin" &&
mv "/Volumes/Glasspain/IAPhysicalMedia-disabled.plist" "/Volumes/Glasspain/.IAPhysicalMedia" 2>/dev/null || true &&
echo PROXY-STAGE-OK &&
ls -la "/Volumes/Glasspain/Finish Installation.app/Contents/Resources/boot.bin"
'
```

Then reboot, hold power, choose `Glasspain`, and wait for proxy mode.

Expected behavior: m1n1 logo / waiting-for-proxy screen.

## USB-C session

Connect the target Mac to the host Mac with a USB-C data cable.

Use the host Mac to run the guest:

```sh
cd m1n1_windows/proxyclient
export M1N1DEVICE=/dev/tty.usbmodem*
python3 tools/run_guest.py \
  -l guest.log \
  -a /path/to/glasspain-tether-kit/uefi-j316s.fd.gz \
  -a /path/to/glasspain-tether-kit/t6000-j316s.dtb \
  /path/to/glasspain-tether-kit/m1n1.macho
```

If the wildcard device path is too broad, replace it with the exact modem device.

## Success criteria

- You get console output on the host Mac
- `guest.log` is created
- We can see whether failure happens in:
  - m1n1 guest startup
  - Mu SEC / PrePi
  - memory init
  - FV decompress
  - DXE

## If something goes wrong early

- No proxy device appears: try another USB-C port/cable
- Wrong serial device: choose the other `tty.usbmodem*`
- No Glasspain proxy screen: re-check that `boot.bin` is plain `m1n1.bin`, not the direct payload
