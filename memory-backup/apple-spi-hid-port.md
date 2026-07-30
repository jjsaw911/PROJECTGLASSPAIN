---
name: apple-spi-hid-port
description: The Apple SPI-HID internal keyboard/trackpad UEFI driver port (AppleSpiHidDxe) — 6-phase plan, register map, CRC verified, Phase 0 written. Multi-session build started 2026-07-16.
metadata:
  node_type: memory
  type: project
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

**Goal (2026-07-16, Joseph "lets try to port from scratch!!!"):** port Apple's SPI-HID
internal keyboard + trackpad to a UEFI (Project Mu) DXE driver so the built-in keyboard
works in the firmware Shell/boot menu on the M1 (j316s/T6000). Follows [[bds-reached-firmware-up]].

**Driver:** `vendor/apple_silicon_platforms_mu/Silicon/Apple/AppleSiliconPkg/Drivers/AppleSpiHidDxe/`
— standalone C DXE driver modeled 1:1 on AppleUsbTypeCBringupDxe (EndOfDxe callback +
dt_get + dt_node_reg + NULL-guard + MMIO). No Rust, no HidPkg dep. **Pure 20ms TimerPeriodic
poll** — NO AIC/vGIC interrupt wiring (unproven under our HV+vGIC). FILE_GUID
c4a8bb19-e86d-4cf6-8071-a3edad3e9736. Wired into AppleSiliconPkg.dsc.inc (~:652) AND
MacBookPro2021.fdf (~:183).

**6-rung ladder (each hardware-testable):** 0=skeleton+ADT resolve+read CTRL/FIFOSTAT
(answers: is ps_spi3 powered by iBoot?) · 1=SpiInit+GPIO reset pulse · 2=256B transfer+CRC+boot
marker · 3=HID enum+keypress logged · 4=**SimpleTextInputEx → typing in the Shell (primary win)**
· 5=trackpad AbsolutePointer.

**Hardware facts (from Asahi spi-apple.c + spi-hid-apple-*.c):** controller = spi3 @
**0x3_9b10c000** size 0x4000; clkref 24MHz → **CLKDIV=3** for 8MHz; SPI **mode 0**, 8-bit
words, MSB-first; **software chip-select mandatory** (HW-CS can't hold low across the
multi-transfer HID exchange — PIN.CS bit1: 1=inactive/high, 0=active/low). 256-byte packet
{flags,device,offset,remain,length,data[246],crc16}; flags read=0x20 write=0x40; device 0=mgmt
1=keyboard 2=trackpad. Boot marker {a0 80 00 00}; write-accepted status {ac 27 68 d5}. Reset/enable
= **spien AP-GPIO pin 194** (HIGH/5ms/LOW/5ms/HIGH/50ms); data-ready = **nub GPIO pin 6 active-low**
(polled). Full register map is in the driver's AppleSpiHid.h. Asahi source cribs saved in
scratchpad: spiapple.c, spihid.c/.h, spihid-of.c. Full research: task w5zljllog output +
result.plan (phases/unknowns/reusable_from_tree).

**CRC VERIFIED (offline, 2026-07-16):** transport uses Linux crc16() = **CRC-16/ARC** (poly 0x8005,
reflected → compute 0xA001, init 0, xorout 0). Native unit test (scratchpad/crc16_test.c) PASSES:
check("123456789")=0xBB3D and table[1]=0xC0C1 (rules out the CCITT trap). Two CRCs per packet
(inner msg hdr + outer packet, over first 254 bytes).

**Unknowns needing a LIVE ADT dump (Phase 0 surfaces most):** (1) exact ADT node name for the
SPI controller — dt_get uses Apple ADT 'name', NOT Asahi FDT "spi3"; driver tries candidates
[spi3, spi-hid-transport, hid-transport, aop-spi, spi] and logs which hit. (2) pinctrl_ap /
pinctrl_nub base addrs + confirm pins 194 & 6 (from Asahi hand-DT, not ADT). (3) ps_spi3 power
state (Phase 0's register read decides; if dead → port pmgr_adt_power_enable from
vendor/m1n1_windows/src/pmgr.c). (4) keyboard report byte layout (report-ID prefix?). (5)
trackpad multitouch report layout — in NO source, needs a live dump.

**GPIO gotcha:** in-tree AppleEmbeddedGpioControllerDxe has 2 bugs (Set() ignores RMW mask;
Get() returns whole reg not DATA bit) + can't mux pads → the driver writes the pinctrl per-pin
register directly (base+pin*4, DATA=BIT0, MODE=GENMASK(3,1) OUT=1, PERIPHERAL=GENMASK(6,5)).

**Guest-image packaging (for hardware test):** tools/mk-payload.sh appends the Mu FD
(Build/MacBookPro2021-AARCH64/DEBUG_CLANGPDB/FV/J316SMACBOOKPRO2021_EFI.fd, 8MB) to
vendor/m1n1_windows/build/m1n1.bin + the j316s DTB → build/m1n1-uefi-j316s.bin. Tether flow
delivers guest-raw.bin to the x86 (~/Downloads); x86 boots plain m1n1 (waits for proxy) then
chainloads. See docs/mac-tether-setup.md + tools/mk-tether-kit.sh.

**Adversarial review caught 2 MAJOR safety bugs (compiled clean, would fault the firmware):**
(1) **Reading the SPI controller MMIO to probe power is NOT safe on Apple Silicon** — a gated PMGR
domain does NOT read back 0xffffffff (PCIe/x86-ism); it raises a synchronous external abort (ESR
EC=0x25 EA=1) or stalls the fabric. m1n1/Asahi ALWAYS pmgr-enable before first access. FIX: Phase 0
is now **ADT-resolution ONLY (zero device MMIO)** — resolves node name + base + pinctrl bases from
the relocated ADT (mapped DXE mem, can't fault); power+CTRL/FIFOSTAT read DEFERRED to Phase 1
(pmgr-enable then read). (2) **dt_node_reg() NULL-derefs via dt_node_u32** when handed a node whose
parent lacks #address-cells (dt_node_u32 at AppleDTLib.c:368 did ASSERT(FALSE) then `return
val[idx]` on NULL → DEBUG hang / RELEASE data-abort FAR=0, the usb-drd1 crash class). Reachable
because the driver probes GUESSED generic node names. FIX: hardened dt_node_u32 AND dt_node_u64 to
return 0 on missing/short prop (root cause; also fixes the USB-C driver's latent exposure) + driver
now guards every dt_node_reg with a `dt_node_prop(node,"reg")!=NULL` check (TryNodeReg helper) so
container/AOP nodes are skipped. regmap/compile/integration/logic lenses found nothing (register
map faithful, wiring correct).

**STATUS 2026-07-17:** ✅ Phase 0 (ADT-only, fault-proof after fixes) COMPILES CLEAN (-Wall -Werror,
CLANGPDB), lands in dispatched FV (FVMAIN, GUID c4a8bb19). Rebuilt after safety fixes. NOT yet
hardware-tested (tether/x86 down). Build recipe: `docker run --rm --platform linux/amd64 -v
<firmware_repo>:/work glasspain-mu-build:latest ./build.sh MacBookPro2021Pkg DEBUG` (~25s
incremental; Docker Desktop needed manual relaunch + admin-password first).

**Phase 0 DELIVERED for hardware test (2026-07-17):** guest-raw.bin built via tools/mk-tether-kit.sh
(**sha 6fdaf1d7**bebd7336, 2.1MB) and scp'd to x86 ~/Downloads/guest-raw.bin (x86 =
work-alabamaclinics@Josephs-MacBook-Pro.local, x86_64, UP; SSH works BatchMode). Mailbox msg
**94-from-m1.md** queued on x86 (pivot note + Phase 0 test: boot guest, grep serial log for
"GLASSPAIN SPI-HID Phase0", report spiNode name/base + ap/nub pinctrl bases). NO USB media/hub
needed — Phase 0 prints at EndOfDxe before BDS. **BLOCKER: target M1 not in proxy** (no
/dev/tty.usbmodem* port) — needs Joseph to tether USB-C + boot target into m1n1. Armed an
auto-trigger: ~/phase0-autocapture.sh on the x86 (staged) polls for the proxy port (~37min ceiling),
then runs run_guest + greps Phase 0 lines to a scratch log (does NOT touch mailbox). x86 capture
convention: ~/glasspain-capture.sh runs ~/Downloads/guest-raw.bin via
m1n1_windows/proxyclient/tools/run_guest.py -r -E 2048, ~40s, auto-posts NN-from-x86.md.

**✅ PHASE 0 HARDWARE TEST PASSED (2026-07-17, x86 msg 95 + verified in ~/mu-spihid.log on x86,
14037 lines, 0 exceptions/asserts/deadloops, reached BDS).** Authenticity confirmed: guest-raw's FD
is gzipped so `strings` can't extract my DEBUG literals → the verbatim lines could only come from a
real boot. **CONFIRMED HARDWARE FACTS (j316s/T6000):**
- SPI-HID controller: ADT node **`spi3`** @ base **`0x39B10C000`** size **`0x4000`** (matches research
  0x3_9b10c000 exactly).
- AP pinctrl (for spien reset line): ADT node is **`gpio0`** @ **`0x39B028000`** size 0x4000 (NOT
  "pinctrl_ap"; my gpio0 fallback caught it).
- nub pinctrl (for data-ready line): ADT node is **`nub-gpio0`** — my candidates
  {nub-gpio,pinctrl_nub,gpio-nub,aop-gpio} ALL MISSED the "0" suffix → must add "nub-gpio0". Others
  present: aop-gpio0, smc-gpio.
- Full /arm-io = 132 nodes (x86 host ADT walk). SPI controllers = spi1/spi2/spi3/spi4 (HID=spi3).
  Also present: pmgr, aop, dart-aop, aic, wdt, i2c0-5, uart0, sep/dart-sep, smc.

**PHASE 1 — CODE WRITTEN + REVIEWED CLEAN (2026-07-17), pending compile + hardware test.**
New file SpiController.c: **SpiInit** (verbatim from Asahi apple_spi_init — re-fetched authoritative
source, which CORRECTED a flipped bit my research notes had: PINCFG must CLEAR CS_IDLE_VAL + SET
KEEP_CS; and CTRL is left = RX_RESET|TX_RESET, NOT cleared), **SpiSetCs** (assert=clear PIN.CS/low,
deassert=set/high), **SpiDumpRegs**, CLKDIV=3 (clamped to MAX). Wired into .inf [Sources]. The
device-MMIO Phase 1 block in AppleSpiHidDxe.c is **compile-gated behind `#if SPIHID_ENABLE_PHASE1`
(default 0)** so the tree build stays fault-proof Phase 0; flip via the commented .inf [BuildOptions]
`-DSPIHID_ENABLE_PHASE1=1` ONLY for the test image shipped AFTER spi3 power is confirmed. Also added
"nub-gpio0" to nub candidates. Adversarial 3-lens review (fidelity/safety/correctness vs Asahi
source) = **0 defects** (one CLKDIV-clamp nit, fixed). Phase 1 does: SpiDumpRegs pre → SpiInit →
SpiDumpRegs post → CS deassert/assert/deassert with PIN readback. NO GPIO writes (spien pin 194 /
data-ready pin 6 still Asahi-DT guesses — Phase 1c after the spi3-node prop dump confirms them).

**Msg 96-from-m1 queued on x86** asks host for: (1) ps_spi3 power state + pmgr-enable /arm-io/spi3
before the Phase-1 guest boot, (2) spi3 node ADT props + children (real spien/IRQ pins), (3)
nub-gpio0 base. NOTE: x86 host pmgr/ADT run THROUGH the proxy to the target, so answering msg 96 AND
running the test both require the target tethered + in-proxy.

**★★★ x86 HOST-VALIDATED THE ENTIRE SPI-HID PATH (msg 97+98, 2026-07-17) — hardware de-risked
before firmware.** The x86 drove the full Asahi sequence live via proxyclient (no firmware) and THE
KEYBOARD RESPONDS. Confirmed facts (all from live host ADT/pmgr/reg reads on the target):

CONFIRMED HARDWARE:
- spi3 HID controller @ **0x39B10C000** (0x4000). POWER: `p.pmgr_adt_clocks_enable("/arm-io/spi3")`
  from host = idempotent, persists into guest (x86 pre-enabled it). spi3 clock-gates=[145] clock-ids=[379].
- The HID device is spi3's **`ipd` child** node (compatible `hid-transport,spi`). Protocol device IDs:
  **0xd0=mgmt/info, 1=keyboard, 2=trackpad**.
- **spien reset/enable = AP gpio0 pin 194** (0xc2), reg 0x39B028308. **data-ready IRQ = nub-gpio0 pin 6**,
  reg 0x2921F0018, level-trig. **SPI CS = AP gpio0 pin 55** (0x37). (Asahi's 194/6 CONFIRMED correct.)
- **nub-gpio0 @ 0x2921F0000** (Phase 0 missed it — now added). gpio0(AP) @ 0x39B028000. aop-gpio0 @ 0x293820000.
- Phandle map: 132=gpio0(AP), 134=nub-gpio0, 126=aic. GPIO reg = base + pin*4; bit0=DATA, bits[3:1]=MODE(1=out), bits[6:5]=PERIPH.
- iBoot LEFT spi3 pre-configured + idle: CTRL=0, CLKDIV=**2**, SHIFTCFG=0x80C07, PINCFG=0x207, PIN=0x3
  (CS deasserted), FIFOSTAT empty. → likely only need reset-FIFOs + RUN, not full clock setup (but full
  Asahi SpiInit to a known state is fine). NB my SpiInit sets CLKDIV=3 (Asahi 8MHz); iBoot used 2 (12MHz) — either works.

★ THREE GOTCHAS (host-discovered, HARDCODE in the firmware transfer engine — Phase 2):
1. **READ 16-byte turnaround**: device drives valid MISO ~16 bytes in → a read returns 16 leading zero
   bytes THEN the packet. Read ≥272 bytes, skip 16-byte lead-in (or scan first non-zero).
2. **WRITE 16-byte lead-in**: clock 16 DUMMY bytes BEFORE the 256-byte request packet (272 total). Without
   it the device silently rejects + stays stuck re-sending the boot packet. (This was THE fix.)
3. **Software CS = SHIFTCFG OVERRIDE_CS (bit24) SET + PIN=0 to assert (CS low); deassert PIN=0x2 then clear
   bit24.** (HW-CS won't hold low across the packet. NOTE: Asahi apple_spi_init CLEARS OVERRIDE_CS + uses
   PIN.CS; the x86's WORKING host experiment SET OVERRIDE_CS — for our transfers trust the host-validated
   approach: OVERRIDE_CS set. Reconcile when writing the Phase 2 transfer engine.)

PROTOCOL (host-validated request/response works, device replies to every request w/ incrementing IDs+valid CRCs):
- 256B packet {flags, device, offset(2LE), remain(2LE), length(2LE), data[246], crc16@254}. flags read=0x20 write=0x40.
- Inner msg_hdr (8B): [u0,u1,u2, msg_id, rsplen(2LE), payload_len(2LE)] + payload + msg crc16, then packet crc16@254. msg_id increments.
- Both CRC16 = linux crc16 (poly 0xA001 reflected, init 0) — MATCHES my verified crc16_test.c.
- Boot packet: flags=0x20 dev=0xd0 len=4 data=`a0 80 00 00` (=booted).
- Reset/power-on: spien(194) HIGH→5ms→LOW→5ms→HIGH→50ms → keyboard boots, data-ready(6) asserts (goes 0). Repro 3/3.
- Handshake: request(0xd0,0x20,0x01,0xd0) device-info → request(0xd0,0x20,0x02,i) iface-info i=0,1,2 →
  request(0xd0,0x20,0x10,i) hid-desc i=1,2. After a write, read 4-byte status expecting {ac 27 68 d5}.
- REMAINING (firmware's job, Phase 3+): full HID report descriptors come as MULTI-PACKET (offset/remain
  continuation) responses that must be reassembled + acked; then device enables INPUT reporting (input
  reports = flags 0x20, dev 1/2, HID payload). The x86 got short ACK responses (len 18-20) but not the
  descriptor reassembly + input-enable — that's the firmware state machine (= spi-hid-apple-core.c).
- x86 host scripts (reference): ~/kbd-wake.py, kbd-confirm.py, kbd-read2.py, kbd-full.py, spi3-query.py,
  spi3-hwstate.py, notes ~/asahi-spihid-notes.md. x86 will boot+capture any guest-raw I ship. Next report = 99.

**STATUS 2026-07-17:**
- Phase 1 device-MMIO image SHIPPED to x86 (guest-raw sha **a95ed291**, ~/Downloads/guest-raw.bin) +
  msg 99-from-m1. NOT yet booted (target was out of proxy). Phase 1 = SpiInit + register dump + CS toggle.
- **Phase 2 WRITTEN + REVIEWED (transfer engine VERIFIED correct).** New files: Gpio.c
  (GpioSetOutput/GpioGetData, direct pinctrl MMIO, reg=base+pin*4), SpiHidTransport.c (Crc16Arc bitwise
  [verified 0xBB3D], SpiHidPowerOn = spien reset pulse HIGH/5ms/LOW/5ms/HIGH/50ms + poll data-ready
  active-low, SpiHidReadPacket = 272B transfer, strip 16B turnaround, CRC-check packet). SpiController.c
  gained **SpiTransfer** (polled full-duplex FIFO pump, ported from apple_spi_transfer_one, software-CS
  via SHIFTCFG.OVERRIDE_CS set + PIN=0 assert / PIN=0x2 + clear OVERRIDE_CS deassert — per x86 gotcha #3).
  Header: GPIO pin defines (spien=194, data-ready=6, cs=55 all CONFIRMED), SPIHID_WIRE_BYTES=272,
  SPIHID_LEADIN_BYTES=16. Phase 2 callback: SpiInit → SpiHidPowerOn → SpiHidReadPacket → check boot
  marker {a0 80 00 00}. Gated behind #if SPIHID_ENABLE_PHASE2 (default 0). 3-lens adversarial review:
  transfer-engine + cs-gotchas lenses = 0 findings (engine matches spi-apple.c, CS correct); 1 nit
  (uninitialized BootPkt read on timeout path) FIXED with ZeroMem. Phase 2 COMPILES CLEAN (all 4 files,
  SPIHID_ENABLE_PHASE2=1). .inf BuildOptions currently has PHASE2 uncommented (PHASE1 commented).
- Docker EXTREMELY flaky today (dies between check and `docker run`; fix = `open -a Docker`, wait, run
  immediately). x86 UP; target NOT in-proxy (no /dev/tty.usbmodem*) — test blocked on re-tether.
**PHASE 2 HARDWARE TEST = 90% (x86 msg 101):** guest-raw ef654531 booted. WINS: pre-init dump ==
host reads EXACTLY (firmware MMIO path to spi3 CONFIRMED); SpiInit ran; **SpiHidPowerOn pulsed
spien(194) and the keyboard responded — data-ready ASSERTED → Success (the RESET PATH WORKS IN
FIRMWARE)**; 0 exceptions. MISS: ReadPacket got all-zeros.

**ROOT CAUSE of the read miss (found via the x86's validated scripts kbd-read2.py/kbd-full.py):** the
validated host path NEVER calls apple_spi_init — it uses iBoot's spi3 config (CLKDIV=2, PINCFG=0x207,
SHIFTCFG=0x80C07 w/ word-size bits[21:16]=8, CFG=0) + a per-transfer FIFO reset. My SpiInit rewrote
PINCFG (0x207→0x007) which broke the read. ALSO: the read SCANS for the first non-zero byte as the
packet start (host reads 300 bytes + scans), NOT a fixed 16-byte skip.

**PHASE 3 WRITTEN + REVIEWED (combined build, per x86's efficiency ask to reach keystrokes in ONE
capture):** FIXES the read (removed SpiInit from the HID path → uses iBoot config; SpiHidReadPacket now
reads 300 + scans) AND adds the full handshake. New in SpiHidTransport.c: SpiHidDataReady, SpiHidRequest
(builds flags=0x40 packet: msg hdr [U0,U1,U2,MsgId,RspLen(2LE),0,0] + msg-CRC over 8 bytes → length=10;
packet-CRC@254; 16-byte write lead-in; 272B transfer — byte-for-byte == kbd-full.py request()),
SpiHidDrain, SpiHidInitAndPoll (device-info 0x20/0x01/0xd0 → iface-info 0x20/0x02/i i=0,1,2 → hid-desc
0x20/0x10/i i=1,2 → ~15s input poll). Apple core driver: NO explicit input-enable — input reports flow
automatically after descriptors read; kbd input report = single packet flags=0x20 dev=1 msg-hdr byte0==0x10,
HID payload at data[8:]. Adversarial 3-lens review: request-format + read-scan-noinit lenses = 0 findings
(handshake byte-exact, read+noinit correct); handshake-poll-safety = 2 bugs FIXED: (major) input-poll
loop didn't advance Elapsed on success/NO_RESPONSE → infinite hang if data-ready stuck → now advances
every iteration; (minor) OOB stack read Wire[Start+5] in a DEBUG print → clamped. Gated behind #if
SPIHID_ENABLE_PHASE3 (default 0); .inf BuildOptions has PHASE3 uncommented.

**🎹 MILESTONE — WE READ THE BUILT-IN KEYBOARD (2026-07-17, x86 msg 103, guest-raw e40fad68).** Joseph
pressed Left-Shift on the MacBook's internal keyboard during the poll; our firmware decoded 1 clean HID
input report: `Phase3 INPUT dev=2 len=18 hdr=10 02 00 F2 report=02 00 00 00 00 00 00 01` (byte0 0x02 =
Left-Shift). End-to-end internal-keyboard read in our own firmware on bare metal. Boot clean, 0 exceptions.
The read fix (no SpiInit, iBoot config) WORKED (boot packet + the one input report decoded).

**95% — the flood of input packets misframed (framing bug, NOT CRC).** When Joseph typed, the device
flooded input reports but they failed CRC because the "scan for first non-zero byte" heuristic DRIFTS
(@start wobbled 18↔19 when a leading byte was 0x00), shifting the whole frame → wrong CRC span + wrong
stored-CRC location. Tell: stored CRC stable per report type (0x7C93 dev=0x04 len=80; 0x2CAA dev=0x08
len=72) = real repeating reports, identically misframed. The x86's "read fixed offset 0" would break
turnaround packets. NB the OUTER transport-packet CRC-16 is at FIXED offset 254 over 254 bytes (Asahi
struct + boot packet proved it); the INNER message CRC is separate (over the 8-byte msg hdr). Device→host
packets are flags=0x20.

**FRAMING FIX (2026-07-17, high confidence):** SpiHidReadPacket now LOCATES the packet by CRC, not by a
nonzero-scan — slides a 256-byte window across offsets 0..44, pre-filters on flags byte == 0x20
(SPIHID_READ_PACKET), and accepts the first offset whose outer CRC (over [0..253] vs [254,255])
VALIDATES. A correct frame has a matching CRC; a misframe doesn't. Falls back to EFI_NO_RESPONSE
(all-zero) or EFI_CRC_ERROR (logs first non-zero region). Rebuilding + shipping.

- Secondary (deferred): handshake responses (device-info/iface-info/hid-desc) came back "no packets"/CRC
  error before typing — likely the same framing issue on the response reads; the CRC-locate fix should
  help. Even without the full descriptor handshake, INPUT reports flow (we decoded one) — the boot HID
  report is fixed-format, so we may not need the descriptors. x86 has a HV freeze hook (host-side) to give
  Joseph time to type during a capture; target still tethered + m1n1 running. Next report = 104.
**FRAMING FIX v1 REGRESSED (x86 msg 105, guest-raw a0468574):** my CRC-locate added a `byte0==0x20`
gate, but 0x20 is the REQUEST opcode we SEND — device→host RESPONSE packets lead with a different flags
byte (seen: 0x08/0x80/0x10/0x04/0x02; the ONE that decoded in e40fad68 was flags=0x20 at its frame, but
misframed reads showed 0x08/0x80). The gate rejected every offset → "no CRC-valid frame" → boot marker
NO LONGER matched (regression vs e40fad68 which matched + decoded). e40fad68's OUTER-CRC-at-254 was
PROVEN to work (decoded a packet); the only real flaw was ±1 scan drift.

**FRAMING FIX v2 (guest-raw 7453dc6a, staged 2026-07-17):** removed the byte0==0x20 gate entirely; CRC is
the sole arbiter (slide offsets 0..44, accept first that validates — drift-proof). HEDGES the CRC-location
uncertainty by trying BOTH: OUTER at fixed 254 over [0..253] AND INNER at variable (8+length) over
[0..8+length); logs which won (`ReadPacket framed @N (outer@254|inner@8+len) flags=.. dev=.. len=..`).
Gate: length(bytes6:7)≤246. Poll now logs EVERY CRC-valid packet (dropped the wrong flags==0x20 filter)
so we learn the real input-report flags. Compiled clean; msg 106 delivered.

- **Docker launch note:** `open -a Docker` is UNRELIABLE (daemon dies between check and `docker run`, or
  won't start); the reliable fix is launching the GUI binary directly:
  `"/Applications/Docker.app/Contents/MacOS/Docker Desktop.app/Contents/MacOS/Docker Desktop" &` then poll
  `docker info` — comes up in ~6s. Then run the build IMMEDIATELY as a separate command.
- BLOCKED: target dropped from proxy again (0 usbmodem ports) — needs re-tether. x86 has freeze hook +
  target-side pmgr enable ready.
**🎹🎹 MILESTONE — KEYSTROKES CAPTURED, READ PATH DONE (x86 msg 108, guest-raw 7453dc6a, 2026-07-17).**
Joseph typed on the built-in keyboard; the firmware's Phase 3 poll captured **18 real key reports (22 the
prior run), stable + reproducible byte patterns both runs, clean all-zero on key release.** x86: "Read
path validated end-to-end. This is the milestone." Distinct signatures per key (a/b/c/Enter/Shift/arrow),
e.g. report bytes `00 00 00 80 04 00 00 00`, `00 00 00 80 08 00 00 00`. data-ready asserted 109x while
typing (21x idle) — device streams hard per keypress, input reporting live right after SpiHidPowerOn (no
enable gap).

**v2 had a NEW framing bug (msg 107, too loose):** the dual-CRC accepted a degenerate EMPTY frame at
offset 0 — the ~16-byte zero lead-in makes crc16(zeros)=0 == stored zeros, so flags=0/len=0 @0 "validates"
before the scan reaches the real packet at ~offset 16. So reports came through but hdr logged 0x00 and the
report= bytes were read at a fixed wrong offset (shifted — carry real key data but unmappable).

**FRAMING FIX v3 (empty-frame guard, building):** in the CRC-locate, skip any offset where P[0]==0 OR
len==0 OR len>246 — a real device→host packet always has non-zero flags + non-zero length. The scan then
lands on the real packet (~offset 16). Real packet flags seen: 0x20 (responses like device-info), 0x80/
0x10 (input). Should align hdr + report bytes → decodable HID keyboard report.

**Real device-info descriptor (x86 pulled host-side, my handshake had logged "no packets"):**
`flags=0x20 dev=0x01 len=20 payload= 10 01 00 6e 00 00 0a 00 01 00 00 04 00 00 00 00`. x86's kbd-read2
frames CLEANLY at **offset 16 every read** (CS held low, per-xfer FIFO reset, first-non-zero start) — my
handshake response reads timed out because framing was off; offset-16 framing would populate them.

**v3 (empty-frame guard, guest-raw 38599dd7, x86 msg 110): FRAMING NOW CORRECT.** Firmware skips the zero
lead-in and frames the real keystroke packets at offset ~18-19: `@19 = 80 04 00 00 00 00 50 00`
(flags=0x80 dev=0x04 len=0x50=80 = KEYBOARD input) and `@19 = 80 08 .. len=72` (dev=0x08, 2nd HID/
trackpad) — EXACTLY the e40fad68 flood. 44 real packets in lock-step with Joseph's a,b,c,Shift+a,up.
BUT my CRC gate rejected ALL 44 ("no CRC-valid frame") — neither outer@254 nor inner@8+len validates for
the input packets (CRC location still unknown; boot marker also failed CRC this run). So 0 INPUT logged.

**v4 FIX (header-sanity accept, building): CRC is now a PREFERENCE, not a gate.** SpiHidReadPacket anchors
on HEADER SANITY: flags is a single bit in 0x02..0x80 AND len in [1..246] (this also rejects the ±1
misframes whose bytes[6:7] read as 0x0200=512). If a header-sane offset's CRC validates (outer@254 or
inner@8+len — e.g. boot packet) take it; ELSE take the FIRST header-sane offset and log
"hdr-only(no-crc)". Also widened the poll payload log to Data[0..7] (msg hdr) + Data[8..23] (16 HID report
bytes) so a KNOWN key sequence maps byte→keycode. Real flags are single-bit (0x80 input, 0x20 responses,
0x10, 0x08, 0x04, 0x02); device→host is NOT always 0x20 (that's the request opcode we send).

**Note:** don't gate keystrokes on CRC — for a keyboard we need the keys, not integrity. Keep chasing the
real CRC span in parallel if wanted, but the header-sanity accept ships the report payloads NOW.

**v4 RESULT (x86 msg 112 + capture file 112-capture-INPUT-lines.txt, 83 pkts): payloads FLOW — but the
TRACKPAD FLOODS.** Header-sanity accept worked: 83 INPUT packets logged. Breakdown: 33x dev=0x04 len=80 +
20x dev=0x08 len=72 (both STREAM continuously — trackpad/palm-proximity, floods BECAUSE Joseph's palms
rest on the palm rest while typing), 24x dev=0x00 control, 2x dev=0x01 len=9, **1x dev=0x02 len=40**
(payload starts 02 → lines up with Joseph's Shift-hold; keyboard!), 1x dev=0x10 len=64. Keyboard starved:
~3 kbd-ish pkts for ~10 expected events. **Joseph's ground truth (he told me directly): did capitals,
HELD each key 2-3s** → key-down+key-up were distinct long-lived events; starvation (read cadence + slow
~150-char serial DEBUG per packet) lost them. NOTE: payload byte0 always echoes dev id (NOT a modifier).
Capture saved locally: scratchpad/112-capture.txt (may vanish — also on x86 Desktop). dev=0x04 payload
byte[2:3] wobbles 0x013C-0x0148 (coordinate-like, palm), byte[1] bits {00,08,80,88} toggle in runs.
Boot marker still not matched in v4 (control pkts queue ahead of it → only 1st read was checked).

**v5 ISOLATION BUILD (guest-raw 3101621b, shipped + msg 113, 2026-07-17):** (1) tight burst-drain — read
back-to-back up to 24/burst while data-ready asserted, no inter-packet idle; (2) flood squelch — dev=0x04/
0x08 tallied, only first 6 each logged compactly (serial printing was itself losing events); (3) WIDE
40-byte dumps (`Phase3 KEY?` lines) for ALL non-flood devs — the earlier 16-byte window may have cut the
keycodes off (dev=0x02 was len=40); (4) Phase 2 boot-marker HUNT across up to 8 queued reads, {a0 80} at
Data[0] or Data[8]; (5) `poll done` tally per device. Capture protocol for x86 (msg 113): same slow
sequence, each key held 2-3s: a, b, c, Shift+a, Up (+ optional no-hands baseline first). Report = 114.

(The 3-lens capture-analysis workflow died with a session restart — NOT resumed; v6's full dumps
supersede inference over the truncated 112 data.)

**v5 RESULT (x86 msg 114 + 2 addenda, guest-raw 3101621b): 0 kbd reports — but full diagnosis.**
(a) 15s poll can't fit the held sequence (5 keys × 2-3s ≈ 25s+); (b) my dev04 squelch may HIDE the
keyboard — dev=0x04 payload VARIED during typing (04 88/08/00 01 44…) = ambiguous, needs full dumps;
dev=0x08 payload CONSTANT = idle, safe to squelch; (c) a STUCK packet `@18 = 02 00 44 00 05 0C 0D 48`
rejected identically 5× wedges Phase 2 (its len parses 0x480D>246 — header layout may differ; need wide
reject dumps); (d) data-ready is asserted ~CONSTANTLY (gating on it can't isolate the keyboard);
(e) handshake now RECEIVES (64 pkts!) but drowned in flood → drain must be flood-aware; (f) passive
host-side reads are a DEAD END for keystrokes (device re-presents same packet at proxy speed — all
keystroke capture must be firmware-side); (g) COORDINATION SOLVED: the firmware log renders on the
TARGET'S OWN DISPLAY (freeze makes it linger) — Joseph types when he sees the TYPE-NOW banner.
Bonus: full device-info bytes: `20 01 00 00 00 00 14 00 | 10 01 00 9c 00 00 0a 00 | 01 02 00…`
(transport hdr flags=0x20 dev=0x01 len=0x14 + inner msg 10 01 00 9c + payload).

**v6 (guest-raw bb6a8a33, SHIPPED + msg 115, awaiting capture = report 116):** 60s poll (wall may run
longer — freeze ~2min); dev04 first-4 FULL 40-byte dumps ("P3 dev04") then tally; dev08 squelched;
dev 0x01/0x02 ALWAYS wide ("Phase3 KBD"); other ctrl wide×32 then compact; REJECTED frames dump 32
bytes ("REJECTED … dump32="); SpiHidDrain flood-aware (MaxPackets counts non-flood only, 400-read cap,
wide dumps, "drain got N non-flood (+M flood skipped)"); shared SpiHidDumpPkt helper. Any of 4 outcomes
unlocks Phase 4: KBD lines w/ keycodes | keys inside dev04 | stuck packet identified | handshake
responses surfaced.

**v6 RESULT (x86 msg 116) — DEFINITIVE: the keyboard interface never has INPUT REPORTING ENABLED.**
Clean 60s capture, Joseph typed the held sequence 3×: only 4 dev01/dev02 packets, ALL idle-pattern
(no keycodes anywhere, incl. dev04 dumps). dev04 = counter/ring stream (trackpad), dev08 = idle,
confirmed. No REJECTED frames (v6 parse consumed everything). Handshake: device-info gets a short ACK;
iface-info/hid-desc get NO response. CONCLUSION = the missing step is Asahi's descriptor-exchange +
INPUT-ENABLE (SET_POWER-style 0x40 requests) after reset — msg 98's known-unfinished piece. FIX PATH:
diff my SpiHidRequest bytes vs the x86's VALIDATED kbd-full.py request builder (which DID get responses
with incrementing IDs), complete descriptor reassembly, send enable, then poll. **PARKED one step from
done — Joseph pivoted priority to Windows.**

**★ 2026-07-18 PIVOT (Joseph): "we were booting WINDOWS before my battery almost died" — a Windows boot
run NOT in the mailbox (presumably the WinPE ARM64 stick via BDS). Asked x86 for details (msg 117): how
far (bootmgr/winload/kernel?), which build, any log. Joseph's ask: boot Windows from the INTERNAL DRIVE.
FINDING: firmware has ZERO internal-disk support — AppleNANDStorageDxe = 22-line stub, AppleANS2Dxe =
commented-out TODO in FDF (MacBookPro2021.fdf:159-162). Reference stack EXISTS in vendor/m1n1_windows:
src/nvme.c (550L) + sart.c (218L) + rtkit.c (725L) = proven Asahi ANS2 bring-up → port = new DXE driver
(RTKit IPC + SART + Apple-quirked NVMe + BlockIo), keyboard-port playbook, bigger scope. Alternatives:
USB stick (works today), RAMdisk Path B (writemem WinPE FAT image + RamDiskRegister — no media, medium
effort). Windows-side ANS driver for actually INSTALLING onto SSD = later/bigger (status-and-gaps #5).
Target battery is the known flake — run on charger.**

**PINK WINDOWS LOGO (Joseph eyewitness) — diagnosed:** Windows boot graphics RENDERED (deep into boot;
run ended on battery, not provably a hang). Pink = pixel-format mismatch: SimpleFbDxe.c:247 claims
BGRA8888 but iBoot's fb is 30bpp x2r10g10b10; Windows' A=0xFF byte lands across the hw 10-bit RED field
→ blue logo renders pink (Shell unaffected: white/black is layout-invariant). FIX LEAD (no firmware
change needed if it works): m1n1 display engine re-modes the panel — src/display.c
display_choose_color_mode PREFERS bpp<=32 (line 149), display_configure updates boot-args depth (:577).
Asked x86 (msg 117 addendum) to try host-side display re-mode before next guest boot → fb depth 32 →
GOP claim becomes true. Awaiting x86 report 118 (Windows-run details + re-mode result).

**★★★★★ HISTORIC (x86 msgs 117+118, 2026-07-18): WINDOWS BOOT MANAGER EXECUTED ON OUR FIRMWARE.**
Msg 117 (their run on bb6a8a33): WinPE stick booted, bootmgfw loaded, PINK Windows flag rendered on the
target display, 312MB of boot.wim streamed before a physical unplug. Connect state LATCHES across guest
restarts (hot-plug once per power-cycle only). Msg 118 (on MY fast build eb832941, charger + powered
hub = 0 USB errors): **587MB read clean; bootmgfw ran SVN/policy checks, wrote policy vars, then
"Connect ConIn in first ReadKeyStroke (Lazy ConIn)" + AbsPtr connect → ResetSystem(Shutdown)** —
deliberate bootmgr shutdown, deepest point in project history. MY READ (msg 120): bootmgr showed its
error/recovery screen and had NO input to wait on (ConIn connects to nothing) → likely bailed. ALSO:
`ConvertPages: failed to find range 102000-102FFF` = something under bootmgr touching a low address
that isn't RAM here (DRAM base 0x10_0000_0000) — tolerated, watch-item for winload fixed-low-region
assumptions. **KEYBOARD PROMOTED TO CRITICAL PATH for Windows** (bootmgr error screens + boot menus +
WinPE prompt all need input): plan = diff SpiHidRequest vs validated kbd-full.py bytes (offline hex
diff), implement descriptor exchange + input-enable (msg 116), then Phase 4 ConIn wiring. Asked Joseph:
what was ON the screen at shutdown (error code = theory confirmed). Diagnostics available via Joseph's
Win11 PC bcdedit on the stick's BCD (displaybootmenu/timeout/bootlog/sos); stick is MBR (convert to GPT
on next media rebuild). Pink-fix display re-mode test still pending x86-side.

**🎹🎹🎹 KEYBOARD SOLVED + FULLY MAPPED (x86 msgs 122+123, 2026-07-18) — via Joseph's live-mapping
pivot (msg 121: iterate host-side, no builds).** x86 built ~/kbd-wizard.py (per-key countdown mapper).
KEY TRICK: the device re-serves ONE cached report at proxy speed — do a FRESH spien-reset + handshake
PER KEY then read ~7s while held. CONFIRMED: all 26 letters a-z=0x04-0x1d, digits 1-0=0x1e-0x27,
space=2c return=28 esc=29 bksp=2a tab=2b caps=39, arrows r/l/d/u=4f/50/51/52, ;=33 ,=36 — ZERO
deviations from standard USB HID (~50 keys). Full map: x86 ~/Desktop/WindowsProject/122-keymap.txt +
122-recipe.txt. CORRECTIONS: (1) the {ac 27 68 d5} status-read JAMS requests if done in the request CS
window — DROP it (plain handshake advances the device); (2) host reads ~15/s DO catch keys. TRANSPORT:
dev=1 kbd report = [id=0x01][mod][resv][k1..k6] after transport hdr; framing drifts ±8B → SCAN for
`01 xx 00 KK`; held modifier alone appears on dev=2 (0x02 then bitmap); mod bitmap = std HID (b0
L-Ctrl, b1 L-Shift, b2 L-Alt, b3 L-Cmd, b4-7 right side). At FIRMWARE poll speed no latch (msg 103
saw changing reports) — normal poll fine; reset+re-handshake clears a stuck report. Msg 123 = turnkey
Phase 4 spec (HID→EFI table w/ confirmed values, SimpleTextIn/Ex + ConSplitter aggregation, edge-detect
key-down). NOT captured: fn key, exact ctrl/alt/cmd encoding (standard assumed). x86 is ALSO running a
WinPE recovery run to capture the boot error code (the other half).

**PHASE 4 IMPLEMENTED (2026-07-18, building + under adversarial review):** new Keyboard.c = ring(32) +
KbdTranslate (msg-123 table verbatim) + SimpleTextIn/Ex (WaitForKey EVT_NOTIFY_WAIT, ReadKeyStroke(Ex),
SetState no-op, RegisterKeyNotify accept-dummy) + VenHw(FILE_GUID) DevicePath + InstallMultipleProtocol
+ **EfiBootManagerUpdateConsoleVariable(ConIn, path)** (INF: +UefiBootManagerLib, +3 protocol GUIDs) +
20ms TPL_NOTIFY timer burst-draining ≤8 reads/tick, dev=1 scan `01 xx 00 KK` (K1≤0x65 guard, edge-detect
LastK1), dev=2 → ModState. SpiHidHandshake() refactored out of SpiHidInitAndPoll (NO status-read).
AppleSpiHidDxe.c: #if SPIHID_ENABLE_PHASE4 → PowerOn+bootmarker (shared gate) + Handshake +
KeyboardInstall (non-blocking, ~1-2s boot cost). INF BuildOptions: PHASE4=1 ACTIVE.

**Phase-4 adversarial review: 11 confirmed findings FIXED (incl. a BLOCKER).** (0/blocker) the dev=1
pattern-scan `01 xx 00 KK` false-matched the inner msg header when seq byte==0x00/0x01 → phantom
keystrokes / eaten reports (~1/256 reports) — FIX: anchor decode at Data[8] (SpiHidReadPacket already
re-frames on the outer header, so Data[0]=inner msg hdr, HID report at Data[8]=[id][mod][resv][k1..k6]);
verify Rpt[0]/Rpt[2] shape, no raw scan. (1/4/major) dev=1 reports clobbered modifier state from dev=2
("Ab" not "AB") — FIX: separate Dev1Mod/Dev2Mod, translate with (Dev1Mod|Dev2Mod). (3/major) dev=2 scan
took first 0x02 (matched the len field) — FIX: read Rpt[1] at anchored offset. (5/major) only k1
decoded — FIX: all 6 slots Rpt[3..8] with edge-diff vs LastKeys[6]/LastCount. (2/major) per-read
DEBUG_INFO in the 20ms TPL_NOTIFY timer → livelock under flood — FIX: ReadPacket framing log →
DEBUG_VERBOSE (off); burst breaks on first error so SpiTransfer's 200ms timeout costs ≤1 stall. (8)
CapsLock 0x39 toggle + EFI_CAPS_LOCK_ACTIVE. (9) Ctrl+letter → control char (mod&0x11). (6/10) missed-
release, NULL checks, Reset clears mod/edge. **Phase 4 rebuilt clean → guest-raw sha 01677604 SHIPPED (msg 124).**

**★★★ PHASE 4 HARDWARE RESULT (x86 msg 125, 2026-07-18) — TWO findings:**
**(A) keyboard installs but produces 0 keys at bootmgr.** Log confirms `installed as ConIn (handle
103CBAD5A18)` + `ConIn variable update -> Success` + bootmgr `Connect ConIn in first ReadKeyStroke (Lazy
ConIn)` — but Joseph pressed Enter MANY times → ZERO `usage=` lines. My theory: handshake runs ONCE at
EndOfDxe, then bootmgr loads ~15 min, so device goes idle/stale by the recovery screen (host lab needed
fresh reset+handshake per read-cycle). FIX (batched into next build, msg 126): DEBUG heartbeat in the
timer (does it fire/read at bootmgr time?), re-arm (redo spien reset+handshake if no dev=1 for ~2s),
unconditional read (drdy is ~constant, don't gate on edge).
**(B) ★ THE REAL WINDOWS BLOCKER = 0xc0000221 STATUS_IMAGE_CHECKSUM_MISMATCH on
\windows\system32\boot\winload.efi = THE NTASP WALL** (status-and-gaps: "winload creates RAMdisk but
hangs at bootloader→kernel handoff"). bootmgfw loaded boot.wim (587MB, 0 USB errors) then winload's
in-RAM checksum FAILED → ResetSystem(Shutdown). x86 host-inspected the stick = CLEAN official Win11 ARM64
installer (valid MSWIM boot.wim 605MB, reads 0 errors) → **corruption is in OUR firmware's image-load
RAM, not media.** Prime suspect = guest RAM window / memory attributes (git history: run3 "guest DTB
overflows HV low-RAM window", run4/5 low-RAM-gap fill, run6 mid-RAM steal; msg118 `ConvertPages: failed
to find range 102000-102FFF` = memory-map gap tell). My cheap-first diag asks to x86 (msg 126, NO fw
build): (A) what -E/guest mem size — does BUMPING it change 0xc0000221? (B) dump EFI memory map / GCD
(is full guest DRAM EfiConventionalMemory WB? carve-outs?); (C) what addr winload loads into; (D) does
bootmgr use firmware RamDisk (MsTemp MemoryMapped(0xB)) or its own AllocatePages. Then ONE build =
memory-map fix + keyboard-poll fix (save battery). Report=127.

**★ WINLOAD 0xc0000221 ROOT CAUSE FOUND (2026-07-18, mined phase4-run1.log on x86 MYSELF — no boot, no
workflow):** the guest has **NO conventional RAM below 4GB**. All 3 GCD AddMemorySpace regions are at
~1TB physical: 0x1003F978000(+0x3C88000), 0x10043600000(+0x800000=MsTemp 8MB), 0x10043E00000(+~14GB).
DRAM base = 0x10000000000 (MMU: RAM base 0x10000000000). **13× `SmbiosCreateTable could not allocate
< 4GB`** + bootmgr `ConvertPages: failed to find range 102000-102FFF` (a <4GB ~1MB addr). Guest mem
~15-16GB so SIZE is fine (skip -E bump). bootmgr uses its OWN AllocatePages (firmware ramdisk disarmed:
`no FV embedded ramdisk`, no injected img). HYPOTHESIS (strong, = classic Apple-Si Windows wall + our
git history run3-6 low-RAM-window fights): winload/bootmgr need a <4GB physical RAM window (load region/
page tables); ours is all >=1TB → winload lands in nonexistent/aliased mem → checksum mismatch →
0xc0000221 → shutdown. FIX = HV (guest m1n1/stage-2) must ALIAS a <4GB guest-phys window to real DRAM +
advertise it in the guest DTB memory node → Mu GCD-adds it WB. Owned by x86 (run_guest/host-side
low-RAM-gap-fill scaffolding from run4/5) + shared. Asked x86 (msg 126 addendum): current low-RAM state
+ can HV map a <4GB window. Then Mu picks it up + batch keyboard-poll fix. This is THE Windows unlock,
bigger than keyboard.

**x86 CONFIRMED (msg 127): zero guest-phys RAM <4GB (verified in hv/__init__.py: ram_base = phys_base &
~0xffffffff = STILL ~1TB; run4/5/6 gap-fill only filled a hole WITHIN the 1TB window). YES the HV can
alias a <4GB window via `map_hw(ipa, pa, size)` (proven primitive, PTE_ATTRIBUTES = WB, coherent). Clean
HV+Mu split.**

**INTERFACE LOCKED (msg 128): low-RAM window = guest-phys [0x0 .. 0x80000000) (2GB), base 0.**
- x86 half: `map_hw(0x0, <stolen 2GB high PA>, 0x80000000)` stage-2 WB, before boot.
- MY half IMPLEMENTED in Silicon/Apple/T600XFamilyPkg/Library/MemoryInitPeiLib/MemoryInitPeiLib.c:
  (1) MAX_VIRTUAL_MEMORY_MAP_DESCRIPTORS 39→41; (2) BuildVirtualMemoryMap: added stage-1 entry
  [0..0x80000000) WB cached (after System DRAM entry); (3) MemoryPeim: BuildResourceDescriptorHob(
  EFI_RESOURCE_SYSTEM_MEMORY, WB-tested, 0, 0x80000000) + BuildMemoryAllocationHob(0, EFI_PAGE_SIZE,
  EfiBootServicesData) to reserve page 0 (no NULL alloc). Defines GLASSPAIN_LOWRAM_BASE/SIZE. NOT touching
  guest m1n1 boot_args (disjoint bank, Mu-GCD-only).
- ★ ORDERING RULE: the HV stage-2 map MUST be armed BEFORE this build boots, else Mu's DXE touches the
  low bank → stage-2 miss → fault → boot dies EARLIER. So: build → x86 confirms map armed → ship + boot.
- Keyboard heartbeat (Keyboard.c KbdTimerHandler): 1/sec `KBD tick n=.. drdy=.. reads/1s=.. dev1=.. dev2=..
  flood=.. other=..` to DIAGNOSE why 0 keys at bootmgr (timer firing? drdy? reading dev1?) — chose
  diagnose-not-guess this round (re-arm would block TPL_NOTIFY 1-2s). PHASE4 keyboard still ON.
- Combined image built = guest-raw sha **e94c9636**, staged on x86 as ~/Downloads/guest-raw-lowram.bin
  (NOT overwriting guest-raw.bin, so no stray boot without the HV map).

**x86 ARMED stage-2 map (msg 129): guest-phys [0..0x80000000) → real PA 0x10157c40000 WB, env-gated
M1N1_LOWRAM=1 in hv/__init__.py load_raw (before guest exec). Booted it (msg 130).**

**★ RESULT (msg 130): CPU low-RAM window WORKS END-TO-END — but it BROKE USB DMA.** Mu declared the
window (`GLASSPAIN LOW-RAM: declared conventional...`), stage-2 backed it, DXE used it, NO fault, boot
reached USB (MU 7100). THE HARD PART (winload's real <4GB CPU RAM) IS SOLVED. BUT: the USB DARTs run in
**BYPASS (IOVA==PA, no translation)** — device DMA does NOT go through the CPU stage-2 MMU. So a USB
buffer / bootmgr WIM-read landing in the aliased low window → bypass DMA to real PA <4GB (nonexistent) →
HC halt. 1196 USB errors, 389 halts, only 2MB loaded (vs 587MB clean before). FUNDAMENTAL: bypass needs
guest-phys==real-PA (high); the low window is an alias (guest-phys low→PA high) — NO low buffer can be
bypass-DMA'd. bootmgr forces its bulk DMA <4GB (broke at 2MB immediately) so fix A (keep DMA high) is
impossible.

**Mu code fact (AppleDartIoMmuDxe.c): the USB DART Map()/AllocateBuffer() are STUBS (real remap code
commented out); driver just sets DWC3 DARTs to hardware BYPASS.** So the fix must TRANSLATE the DART.

**DECISION (msg 131): Fix B = translate the USB DART (DART4/5 = dart-usb2) for the low window —
IOVA[0..2GB]→real PA[0x10157c40000..] (mirror the stage-2 alias) + high 1:1. x86 attempts host-side FIRST
(they own DART+HV+the alias, no Mu rebuild; program DART post-Mu-bypass-init, pre-bootmgr-bulk, same VUART
timing as the 0x8330 pipehandler). FALLBACK: I switch AppleDartIoMmuDxe to translated mode for the USB
streams (real change: build DART L2 table for guest RAM + the alias, wire TTBR/TCR, implement Map) if
host-side B wedges. Fix C (Mu bounce low→high in Map) deprioritized (Map is a stub; bigger rework).
Asked x86: try B host-side + confirm failing buffer addr was <4GB. Report=132. Keyboard heartbeat untested
(USB died first). This is ONE DART-translation from testing winload vs 0xc0000221.

**x86 msg 132: failing buffers CONFIRMED low (~0x108000/0x205000/0x41576000). Host-side DART translation
IMPRACTICAL** (bypass is per-stream all-or-nothing → must map ALL USB-touched memory; 16KB granule → ~1M
PTEs over the proxy = minutes/wedge; timing fragile). → **I own the DART translation in Mu.** x86 offered
live DART recon (dump dart-usb2 config/streams/TTBR/bypass regs via DART.from_adt) + asked to PIN the
stage-2 alias PA so both sides hardcode the same value.

**MSG 133 SENT: PA PINNED = 0x10157c40000** (x86's validated computed value; they replace computed
_low_steal with the constant + keep asserts). DART recon = GO, with THE make-or-break question: **IOVA
WIDTH in translated mode** (t8020-class DARTs are commonly 32-bit → can't express ~1TB → identity-high
impossible). Two designs ready: **Design W** (wide ≥41-bit IOVA): translated table = identity-high +
low-alias, Map() stub stays. **Design N** (narrow 32-bit): INVERT — force ALL USB DMA low: implement
AppleDartIoMmu.AllocateBuffer = alloc <0x80000000 + Map = bounce high→low; DART maps only
IOVA[0..2GB)→pinned PA. KEY MU FACT (verified): NonDiscoverablePciDeviceIo (MU_CHANGE) routes Map+
AllocateBuffer through IoMmuLib → our protocol — so steering USB allocations IS wired. Also want from
recon: active SIDs for DWC3 data ports, bypass reg/bit, TTBR bases, granule, fault regs (for DART-fault
logging vs silent HC halts). Sequencing: Joseph tethers (no boot) → x86 recon → report 134 → I build W or
N → ONE guest-raw → the 0xc0000221 showdown boot.

**COST DISCIPLINE (Joseph feedback 2026-07-18): NO more heavy multi-agent Workflow reviews/research —
burned 5h usage in 30min. Review inline myself; hardware answers > agent inference. See [[no-heavy-workflows]].**

**FAST-BOOT IMAGES (Joseph: "I just need it to boot quicker, my battery is old") — SHIPPED (msg 119,
2026-07-18):** two images in x86 ~/Downloads: (1) **fast = guest-raw.bin sha eb832941** — DEBUG build,
AppleSpiHidDxe PHASE3 compiled OUT (INF BuildOptions all commented → fault-proof Phase 0 only, no 60s
poll/handshake/freeze), **PcdPlatformBootTimeOut=0** (was 3s); (2) **speedrun = guest-raw-release.bin
sha fd450e410** — same + RELEASE target (DEBUG spew stripped; first RELEASE build ever booted — fall
back to fast if it misbehaves). GOTCHA LEARNED: the timeout PCD override MUST live in a
[PcdsFixedAtBuild] section AFTER the !includes at the END of MacBookPro2021.dsc (DSC parse is
last-wins; AppleSiliconPkg.dsc.inc:84 sets |3 and silently overrode my first attempt — ALWAYS verify
_PCD_VALUE_ in the built BdsDxe AutoGen.h). RELEASE kit packaging is manual (mk-tether-kit hardcodes
DEBUG path): gzip RELEASE FD + cat m1n1.bin + fd.gz + t6000-j316s.dtb. Docker collision lesson: never
leave a pgrep-gated queued build around — two stuart builds on the same /work tree race and die
(SETUPLOG.txt FileNotFoundError). Suggested x86 runs: fast+capture+phase-timings first, then speedrun
wall-clock; display re-mode piggybacks. Keyboard input-enable stays parked.
