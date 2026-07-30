---
name: fb-clear-trap-storm
description: "The tethered-guest \"memset hang\" is the guest m1n1's own 30MB framebuffer clear trapping per-store at stage-2 — not a timer/vGIC/Mu bug."
metadata: 
  node_type: memory
  type: project
  originSessionId: 37af0f8a-fc79-42b2-b5e5-accca3b4a158
---

Root cause of the Glasspain guest "park"/hang (verified 2026-07-13 by a 5-agent
investigation + adversarial cross-check; also see the direct-boot crash we fixed
same night in [[run14-hv-timer-diagnosis]]):

**The guest CPU pins at PC offset 0x7314 = m1n1's `memset32` (utils_asm.S:56).**
It is the GUEST m1n1's OWN framebuffer init, running BEFORE the Mu handoff:
`m1n1_main -> fb_init(!is_mac)` (src/main.c:173). `fb_init` (src/fb.c) does two
~30MB ops on a malloc'd shadow at 3456x2234x4: `memcpy(fb.ptr,fb.hwptr,fb.size)`
(fb.c:421) then `memset32(fb.ptr,0,fb.size)` (fb.c:481). This is BEFORE
"Checking for payloads" and `next_stage.entry()` — so it is NOT Mu, NOT the
timer, NOT the vGIC. The earlier timer/IMASK investigation was a red herring
(the guest m1n1's exc_fiq masks its own timers by design).

**Mechanism:** a guest store is native only if its stage-2 PTE has PTE_VALID set
(src/hv_vm.c:68). A "software"-mapped region — even a plain pass-through
SPTE_MAP — data-aborts to EL2 on EVERY access and is emulated one instruction at
a time (~us each). ~7.5M accesses for 30MB => effectively infinite hang. So the
guest's shadow-fb RAM lands on a SW (PTE_VALID-clear) stage-2 mapping. The host
maps the HW fb window 1:1 via map_hw in proxyclient/m1n1/hv/__init__.py (~2123)
but it's a bare side-channel map that `pt_update()` (~2311) can UNMAP (not a
tracer entry), and the shadow is separate RAM anyway.

**RESOLVED — FIX #1 WORKED (milestone 2026-07-13/14):** the guest fb_init skip
got the guest PAST m1n1 and INTO Project Mu (the UEFI firmware) for the first
time ever. The "still hangs" reports (x86 msgs 39-41) were an ILLUSION: Mu runs
but its console goes to guest uart0 (0x39b200020) which m1n1 doesn't route to the
cable. run16 (GP[pc] per-tick sampler, NO break-in — break-in = reset =
power-off on this faulty HW, so it's banned) proved the boot CPU moves through Mu
code with x2=0 (no memset). x86 then added a proxyclient HOOK tracer on uart0
(UTXH->"MU>" capture, UTRSTAT->0x06 TX-ready; TXBE=BIT1|TXE=BIT2 confirmed from
uart_regs.h/uart.c) and captured **357 lines of Mu console** incl. banner
"Apple Silicon Project Mu Firmware (arm64/arm64e)". At capture end Mu was in DXE
ArmMmuLib UpdateRegionMappingRecursive (progressing). Also: POWER was the
all-night flakiness (worn battery, no charger) — SOLVED with a charger; only
break-ins still reset. Next: longer capture to reach DXE dispatch/BDS/UEFI shell.

**FIX #1 image (the fb-skip patch that worked):** `build/guest-raw-fbfix.bin`
(sha 3063b964…), on x86 as ~/Downloads/guest-raw.bin. Host = run16 blessed.
NO re-bless needed — host stays run15b; just `run_guest` this guest image.
Delivered to x86 as mailbox msg 37 + `~/Downloads/guest-raw-fbfix.bin` (PENDING —
x86 was asleep 2026-07-13; push on reconnect; note also lives in build/37-from-m1.md).

**FIX #2 (root, if Mu then hangs on its own big memset):** host-side python in
hv/__init__.py — register the fb/guest-DRAM as `add_tracer(irange(base,size),
'FB',TraceMode.OFF)` before `pt_update`, or map_hw the guest DRAM range, so
pt_update re-emits VALID HW stage-2 PTEs. Testable in proxyclient, no re-bless.

Also fixed same night: direct-boot ADT crash in `kboot_prepare_adt`
(src/kboot.c) — uninitialized adt_el2 buffer + backwards ADT_EL2 alias mapping
caused a synchronous external abort; now memcpy the real ADT and map only the
alias VA. Plus a halt-on-panic build (freezes the crash dump on screen instead
of rebooting) — that's how we photographed the direct-boot crash.
