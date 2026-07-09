# Windows PC as m1n1 proxyclient host (the tether)

Goal: drive the M1 from the Windows 11 PC over USB-C — full console for both
m1n1 and anything it runs, chainload experimental builds without re-blessing,
and launch the UEFI firmware as a **hypervisor guest** so the vGIC (patches
0001-0006) is actually exercised. This ends the film-the-screen debugging.

## One-time PC setup (no WSL/compiler needed)

1. Install **Python 3.12+** from python.org (check "Add to PATH").
2. `git clone https://github.com/AppleWOA/m1n1_windows` (proxyclient is pure
   Python; our C patches don't matter on the PC side).
3. `pip install -r m1n1_windows\requirements.txt` (pyserial, construct, ...).
4. Copy the **tether kit** (`build/glasspain-tether-kit/` from the Mac repo)
   onto the PC — it has our patched `m1n1.macho`, the vGIC UEFI `fd.gz`, and
   the `t6000-j316s.dtb`.

## Mac side (one 1TR cycle, when ready)

The currently blessed Glasspain boot object is the *direct-boot* payload
(m1n1+fd+dtb). For tethered work, bless our **plain** patched `m1n1.bin`
(no payload appended) instead — with no payload, m1n1 waits in **proxy mode**
on USB. Same swap procedure as before: stage `vendor/m1n1_windows/build/m1n1.bin`
as `boot.bin` in "Finish Installation.app", re-arm `.IAPhysicalMedia`, run the
1TR Finish Installation cycle.

## Session flow (each experiment)

1. Boot the Mac into Glasspain (hold-power → Glasspain). Screen shows m1n1
   logo + "waiting for proxy connection".
2. Connect USB-C cable (Mac left-rear port recommended) to the PC. Windows
   enumerates two serial ports (Device Manager → Ports; the m1n1 CDC pair).
3. On the PC (adjust COM numbers; proxy is usually the FIRST of the pair):
   ```bat
   set M1N1DEVICE=COM3
   cd m1n1_windows\proxyclient
   python tools\run_guest.py -a ..\..\kit\uefi-j316s.fd.gz -a ..\..\kit\t6000-j316s.dtb ..\..\kit\m1n1.macho
   ```
   This loads our patched m1n1 as the GUEST (standard Asahi pattern: the host
   m1n1 stays resident as hypervisor with the vGIC; the guest m1n1 boots the
   FD exactly like the direct-boot path did, but under virtualization, with
   the GIC frames at 0x5000000000 visible).
4. Everything both m1n1s and the firmware print streams to the PC console.
   `-l guest.log` captures to a file worth saving for every run.

## Notes / unknowns

- run_guest.py sets up an Apple/XNU-style entry for the guest, which is what
  m1n1-as-guest expects — that's why the guest is m1n1.macho, not the FD
  directly.
- If the two CDC ports confuse run_guest, set `M1N1DEVICE` to the other COM.
- First tethered run is a milestone regardless of outcome: whatever the vGIC
  path does, we finally SEE it. Save logs.
- NTASP Discord (discord.gg/djXD4hXyYB) likely has refinements to this flow —
  worth asking once we have our first log.
