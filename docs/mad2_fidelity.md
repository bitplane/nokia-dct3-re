# MAD2 fidelity ledger

This ledger describes what the driver implements, the evidence behind it, and
the next observation needed before behavior is promoted into a reusable MAD2
device. It deliberately distinguishes a working boot approximation from a
faithful hardware contract.

Confidence labels:

- **Observed:** firmware accesses and resulting state transitions have been
  traced or established from disassembly.
- **Inferred:** behavior fits the firmware but lacks independent hardware
  documentation or a second ROM.
- **Placeholder:** a constant, shortcut or incomplete peer used to keep the
  firmware running.

The extracted `nokia_mad2_device` owns the CTSI core at offsets `0x00..0x16`:
reset/clock/watchdog latches, timer state, interrupt pending/masks and CPU-line
routing. Keypad, PUP, UIF and other board peripherals remain outside that core;
GENSIO, MBUS and SIMI are separate devices. Timer-1 terminal-count behavior,
MCU-reset extent, the SIMI clock gate and the ARM clock-stop/wake contract are
modeled. FIQ8 is the firmware's 100 Hz centisecond source. The timer divider
tree, clock-gate bits without an attached consumer and several SELECT/UIF banks
remain calibrated or mapped-only.
Address-map coverage therefore must not be read as peripheral completeness.

## Address-space boundary

| Boundary | Implementation | Fidelity | Evidence / missing proof |
| --- | --- | --- | --- |
| ARM7TDMI, big-endian | MAME ARM7 core at 13 MHz, suspended by MAD2's clock-stop request and resumed by a routed interrupt | Cross-ROM partial | The task-0 and shutdown callers, auto-clearing request bit, timer wake, external-key wake and save-state behavior are established. The present boot profile does not organically reach the task-0 idle request, and physical clock-transition latency is unknown. |
| Internal boot ROM | one-instruction reset-vector HLE | Undumped HLE boundary | The available `boot_rom` files are uniform erased fill, not dumps. Supported MAD2 profiles execute an ARM branch from reset vector 0 to the established flash entry at `0x200040`; CPU state is not forced. Clock/power/flashing-mode work performed by real mask ROM remains absent. NSE-3 retains `NO_DUMP` ROM3/ROM4 frontiers rather than borrowing this contract. |
| Main RAM | 512 KiB backing store | Inferred | Firmware layout works; physical decode and model-specific sizes need cross-ROM proof. |
| DSP shared RAM | 4 KiB backing store plus selected-backend writes | Cross-ROM partial | MCU RAM tests use ordinary storage. HLE profiles publish bootstrap/busy/ready state; the 5110 independently uses the native C54x backend. Physical response latency and native RF/speech remain separate unknowns. |
| DSPIF `0x30000` | extracted four-byte transport register; command-4 doorbell callback | Cross-ROM partial | Focused v6.00/v5.01 runs cover doorbells, service-pending completion and IRQ4; v6.00 additionally covers complete TX consumption, RX publication and FIQ0. Controller fixtures cover wrap/full/partial handling; fault reporting remains open. |
| MCUIF `0x40000` | retained four-byte configuration register | Mapped latch | Boot writes `6a 0f 61 20` once and never reads it in the coherent run. Decode fields before applying window side effects. |
| ROM2 window | modulo mirror of flash | Inferred | Matches current reads; decode/mirroring needs boot-ROM or second-ROM confirmation. |
| EEPROMSelX | unmapped | Mapped absence | Five supported ROMs contain no executable direct literal-derived consumer of the removed immutable-input alias. Dynamic accesses and future products remain outside coverage; serial EEPROMs attach through PUP. |

## CTSI registers

| Offsets | Current behavior | Fidelity | Required next evidence |
| --- | --- | --- | --- |
| `00` ASIC version | constant `0x40` | Inferred | Compare MAD2 revisions across phone service manuals/ROM checks. |
| `01` MCU reset | bit 2 requests a deferred warm digital-baseband reset with SRAM retained; cold-power bit 0 clears in software-reset status `04` | Cross-ROM partial | Matching 3210/6210 readers distinguish cold bit 0 from software bit 2. The 6210 physical post-alarm Yes fixture proves reason retention and registered-idle restart; mapped-MMIO gates prove reset extent. Silicon encoding and exact rail timing remain unmeasured. |
| `02` DSP reset | ordinary latch by default; an atomic product wiring contract may select a release mask and running-status readback | Product-specific partial | NHM-2 releases through bit 2 and then observes `0x53`; reset reassertion clears ready bit 4. Recover the physical clock/ready timing and validate another MAD2/DSP combination before generalizing the values. |
| `03` watchdog | nonzero writes reload an eight-bit seconds counter; expiry resets the digital baseband and retains cause `0x03` | Focus-tested partial | The mapped-MMIO fixture proves reload, expiry and reset extent. Determine the physical tick source and exact rail timing. |
| `04..07` timer 1 | current counter wrapping after fixed terminal count `0x7fff`; FIQ5 at the terminal; continues while ARM clock is stopped | Cross-ROM partial | Both 3210 ROMs use identical stable-read and FIQ5 race handling, and convert the unsigned terminal-minus-current interval by rounded division by 8 before comparing it with Timer 0. A 16-bit free-running model breaks organic shutdown timing. NAM-2's sleep-accounting stores target RAM, not this register window; see its product contract. Absolute input/divider provenance remains calibrated. |
| `08..0b` FIQ/IRQ status and masks | latched bitfields | Focus-tested partial | Timer-0 FIQ4, simultaneous keypad IRQ0/CCONT IRQ2, masked-pending retention and acknowledgement have focused regressions. The overlap fixture briefly gates CPU delivery through MAD2 MMIO so two physical input callbacks compose deterministically. Other source assignments still need independent evidence. |
| `0c` IRQ control | gates CPU lines; bit 5 projects the ninth IRQ pending state and write-only bit 6 acknowledges it | Cross-ROM partial | Both 3210 dispatchers implement the same bit-5/read and `0x40`/write contract. The ninth IRQ source and owner remain unidentified. |
| `0d` clock control | stored gates; bit 1 is an auto-clearing ARM clock-stop request; bit 5 drives the extracted SIMI clock input | Cross-ROM partial | Both ROMs have instruction-equivalent RMW sites: boot sets bits 2--3 once, SIMI code exclusively manages bits 5--6, and the task-0/shutdown helper writes `(old | 0x02) & 0xfe`. Bit 6 is SIMI-owned but its hardware effect is not established; bit 4 has no recovered writer. |
| `0e` external status | read-only three-bit input bank | Five-ROM mapped surface; own NSB-3 and NSE-1 accessory comparisons | The conservative census finds reads and zero writes in all five ROMs; the 3210 power/control state machine independently tests bits 0, 1 and 2. NSB-3 additionally tests bit1 before accessory-state selection: explicit analog/status input contrasts distinguish Headset, Car and neither. NSE-1 v5.30 makes the same decision at `25ab2c..25ab72`; its product default now presents the unattached pair (selector 0 high, bit 1 high), see [ROM4 DSP loader](rom4_dsp_loader.md). Exact PCB pin ownership remains unknown; research inputs drive the existing input API without changing board defaults. See `6190_bringup.md`. |
| `0f..13` timer 0 | live source divider/counter/compare model with FIQ line 4 (`0x10`) | Focus-tested cross-ROM semantics, calibrated input clock | Both 3210 ROMs program `0xf9`, observe the live divider reach `0xea`, schedule compare=`counter+2`, and acknowledge status bit `0x10`. The register divides source ticks by `data+1`; paired timeout arithmetic proves the resulting Timer-0 interval is compared with `round(Timer1_remaining/8)`. Which documented MAD2 clock feeds the divider remains unproven. |

## PUP, GPIO and serial blocks

| Block | Current behavior | Fidelity | Required next evidence |
| --- | --- | --- | --- |
| FIQ8 `16` | 100 Hz centisecond timer when enabled; extended pending/status/mask routing; routed wake from ARM clock-stop | Cross-ROM firmware contract; partial low-power validation | Register-level tests establish ninth-bit projection, local masking, global delivery, acknowledgement and wake. Observe an organic countdown overlapping idle sleep before claiming that its oscillator remains active in every low-power state. |
| MBUS `18..1a` | extracted byte controller, status, RX/TX attachment, physical single-wire TX echo, sampled peer-byte occupancy, FIQ2 byte events and 423.1 Hz FIQ3 MBUSTIM source | Cross-ROM partial, physical character and timer rates | Both 3210 ROMs share initialization and idle behavior; focused RX proves status-bit-5/control-bit-6/FIQ2 delivery, while NAM-2 exercises FIQ3 transaction start and the complete request/terminal exchange. Recover differing-bit collision and error behavior. |
| Buzzer `15/1c/1d/1e` | extracted PUP bit-5 enable and 13 MHz divider drive a MAME beeper; `make verify-buzzer` validates mapped MMIO and `make verify-alarm` validates the organic keypad-to-CCONT-to-ringtone path | Partial hardware | Recover volume/acoustic transfer; keypad tones are DSP/COBBA-owned and the MZT-03C acoustic response is not modeled. |
| Vibrator `15/1b` | extracted PUP bit-4 enable drives the named MAME `vibration` output; `0x1b.bits6..5` select modes `00/20/40/60` and bits `4..0` carry the mode parameter | Partial hardware | Exercise the optional vibra battery pack organically and determine the electrical waveform represented by each mode/parameter combination. |
| GenIO `20/22/24` | extracted register family plus open-drain 24C128 SDA/SCL; `0x22` is an uninterpreted latch | Partial | EEPROM line mapping is firmware-proven. Neither v5.01 nor v6.00 corroborates the proposed backlight bit 6. |
| Key GPIO `28..2b/68..6b/a8..ab` | extracted sparse block with 4x5/5x5 active-low matrices, row direction/drive, mask, cold-boot latch and unmasked press/release transitions on IRQ0; firmware masks all five columns during row changes; unknown neighbors remain plain latches | Cross-ROM contract | Confirm electrical debounce and transition timing on hardware. |
| GENSIO `2c..2e`, `6c..6f` | extracted CCONT/LCD controller; status `0x03` idle/TX-ready and `0x07` CCONT RX-ready; selecting CCONT starts command phase | Cross-ROM partial | Confirm physical busy timing and remaining control bits. |
| SELECT aliases `6f/ad..af/ed..ef` | extracted saved latches; direct static accesses are product-specific: 3210 uses `6f/af`, 3410 writes `ad/ae/ed/ee`, and none resolve in 3310/3330 | Mapped | Identify attached companion devices and alias/decode behavior. |
| SIMI `36..3f` | stateful SIM UART, 16-byte TX FIFO, one-character RX holding state, IIR/control registers and FIQ6 delivery | Partial hardware | ATR, PPS and validated T=0 use the organic 9,600-bit/s path; larger card replies remain private serialization state. TX control `0x04`/`0x00`, live fill and multi-chunk TX-empty progression are modeled. All IIR causes are decoded; WWT and framing/error causes have a typed inactive ingress but remain unexercised until their physical sources are recovered. |
| UIF control pins `30..33/70..73/b0..b3/f0..f3` | extracted neutral saved-latch device; `0x31.bit1` is power-duty-cycle owned | Mapped | `0x31` has six exhaustive RMW sites and no external-input consumer; map physical pin nets before adding callbacks or side effects. |

NSM-1's explicit native-compatibility composition demonstrates an observable
cost of the calibrated Timer1 input1057Hz/terminal7fff: its250-tick PLAY TONE
deadline is serviced at the natural FIQ5 event near93s, rather than within
the original92s fixture. An extended no-key gate proves organic completion
and unchanged storage, not requested-duration accuracy or an independently
measured physical clock. See [6150 bring-up](6150_bringup.md). Reconcile the
source/divider with the paired shutdown contracts before changing shared rates.

## Interrupt ownership

MAD2 owns aggregation and CPU-line assertion. Component devices expose level
callbacks and do not write MAD2 pending registers directly. The extracted
CCONT, DSP peer, MBUS and KBGPIO devices follow this rule. Current line assignments are DSP service IRQ4, keypad IRQ0, CCONT IRQ2,
DSP receive FIQ0, SIMI FIQ6, timer compare FIQ4, and MBUS FIQ2/FIQ3, with line
8 represented by the extended pending bit. The keypad edge latch and CCONT
level are independent sources; acknowledging IRQ0 cannot discard an active
CCONT IRQ2. A physical overlap fixture observes pending status `0x05`; firmware
acknowledges IRQ0 first and leaves IRQ2 pending. This is observed firmware
service order, not a claimed MAD2 priority encoder. A separate fixture proves
that a masked IRQ0 remains pending and is delivered immediately when its mask
and global gate permit it. The v5.01/v6.00 keypad and CCONT firmware paths
support those two IRQ assignments. The remaining assignments still need a
second runtime oracle or hardware documentation.

Level inputs supplied through `set_irq_line` remain pending across MAD2
acknowledgement while the component holds its indication. Edge events supplied
through `assert_irq` retain their write-one-clear semantics. The external
level bitmap is reset and saved separately from pending status. NPE-3 physical
Snooze exposes why this distinction matters: firmware may acknowledge MAD2
before an exposed RTC minute source is cleared, and must receive that held
source again before a later alarm can arrive. See the
[Snooze contract](6210_bringup.md#snooze-delivery-contract).
The overlap fixture masks IRQ0/IRQ2 across the charger field's next input frame;
global gating alone is insufficient because running firmware can reopen it.
This remains a mapped-MMIO controller fixture, not an organic boot condition.

FIQ8 uses the ninth internal pending bit (`0x100`). Register `0x16.bit1`
projects that pending state, bit 2 masks its CPU delivery, and writing bit 1
acknowledges it. `make verify-mad2-interrupts` exercises this routing while the
periodic source is explicitly enabled through the mapped register. Firmware
helper `0x2a1388` loads a 16-bit software countdown and enables the source;
the FIQ dispatcher decrements it and calls expiry helper `0x2a13e0` at zero.
The three callers supply either `0xffff` or application-owned countdown data.
The interrupt handler advances the firmware's centisecond state, establishing
a 100 Hz source rather than the former 1 kHz placeholder. The
clock-stop helper does not mask or disable FIQ8. A phase-separated mapped-MMIO
fixture enters sleep with FIQ8 enabled and unmasked, then observes extended
pending bit `0x100` wake the ARM on the next tick. This validates the current
routed-wake behavior, but ordinary boot does not organically overlap an active
countdown with task-0 sleep, so it does not establish whether the physical
source oscillator continues in every low-power state.

The separate ninth IRQ uses the same internal bit but a different register
contract. Both v6.00 (`0x2af3f8..0x2af400`) and v5.01
(`0x2ac824..0x2ac82c`) read `0x0c.bit5` as pending and write `0x40` to
acknowledge it. The old model incorrectly treated bit 6 as a local mask and
mapped acknowledgement to bit 5; the cross-ROM dispatcher decode corrects
both errors. No recovered component asserts IRQ line 8, and no ordinary or
focused run observes it, so this establishes register semantics but not the
physical source, ownership, or delivery timing.

That dispatcher arm is the firmware's whole consumer (checked 2026-12-20).
In both ROMs it reads `0x0c`, acknowledges with `0x40` when bit 5 is set,
and branches straight back to the dispatch loop: no handler call, no other
register access, no RAM state. Every other IRQ line calls a service routine
(v6.00 `0x2b3084`, `0x2afbd2`, `0x2b5732`, `0x291068`, `0x2b5e50`,
`0x2b5da0`) or acknowledges a specific bit in `0x09`. The firmware therefore
carries no evidence of the source; only a board trace or a capture can name
it, and an emulated source would have no observable effect beyond the
acknowledgement.

## Extraction gate

The CTSI core was extracted only after satisfying this gate. It does not imply
that the remaining MAD2 peripheral windows are ready to move. Each block needs:

1. reset values and read/write semantics separated from phone scenarios;
2. callbacks for attached components and CPU interrupt lines;
3. no firmware-PC checks in hardware behavior;
4. a 3210 oracle plus at least one second-ROM execution trace; and
5. a focused regression for timers, interrupt masking and serial selection.

GENSIO selection, CCONT IRQ2, timer 0, simultaneous IRQ aggregation,
masked-pending delivery and extended FIQ routing have focused regressions.
The extracted core contains no firmware addresses and exposes callbacks for
CPU routing and attached interrupt sources. Other unresolved windows remain in
the phone until their own contracts meet the same standard. GENSIO now meets
the gate through separate callbacks, two-ROM traces and focused regression.

`make verify-mad2-clocks` provides the paired-ROM boot contract. v6.00 and
v5.01 read reset cause `0x01` and complete the peripheral clock-gate lifecycle
`0x00 -> 0x0c -> 0x2c -> 0x0c`. Bit 5 is the SIMI clock gate, not an ARM sleep
selector; MAD2 now exposes it as a device callback, and the gated controller
freezes delivery while retaining protocol and FIFO state. The callback is
replayed after save-state restore so the attached clock line cannot diverge
from the retained MAD2 latch. Bits 2--3 are enabled together by the common
peripheral initializer and are never cleared by either ROM. Bit 6 occurs only
inside a SIMI variant-control helper; this establishes ownership but not an
effect worth synthesizing. Bit 4 has no writer in the complete direct census.
Ordinary boot does not execute the Timer-1 readers, so their
contract is established by paired static decode and the focused accelerated
controller test rather than the boot trace. It also performs no MAD2-watchdog
write in the bounded run; recovered `0x31` service sites are conditional, not a
periodic startup requirement.

### Active-peripheral digital reset

`tools/mad2_active_reset.lua` seeds only mapped controller registers: a UIF
latch, pending SIM TX/ATR delivery, an MBUS byte and GENSIO selection. It then
requests the existing MCU warm reset. Both 3210 BIOSes clear UIF, SIM queues
and causes, MBUS pending state and GENSIO status while preserving all sixteen
CCONT register bytes and publishing software-reset cause `04`. UIF is inside
MAD2; omitting its extracted device from the board's digital reset walk left
its latches incorrectly retained. This is consistency with the established
digital-domain model, not measured UIF silicon reset values.

Run the fixture with `make run-prebuilt BIOS=600 RUN_DIR=tmp/active-reset
SECONDS=1 RUN_EXTRA_ARGS='-autoboot_script /absolute/path/to/tools/mad2_active_reset.lua'`,
capture console output, then require `tools/mad2_active_reset_check.py` on both
the isolated `error.log` and console. Repeat with BIOS `501` and its own ROM.
Lua assertion failures can leave MAME's exit status zero, so a process exit
alone is not acceptance. The one-nanosecond observation delay is a scheduler
boundary before firmware reconfiguration, not hardware propagation evidence.
The separate sleep/reset gates retain timer/keypad/FIQ8 wake, sleep restore,
CCONT/MAD2 watchdog and external-state persistence coverage. Physical rail
sequencing, interrupted flash cells and complete peripheral sleep-clock
ownership remain unmeasured or explicitly incomplete.

The same paired-ROM census resolves the separate ARM clock-stop path. The
helper at v6.00 `0x2b4e7a` / v5.01 `0x2b222e` clears bit 0 and, for a nonzero
argument, pulses bit 1. Its callers are the task-0 idle-supervisor loop and the
masked shutdown path. The device therefore stores `0x0d` without bit 1 and
suspends the ARM only when no locally unmasked IRQ/FIQ is pending.
A locally unmasked source resumes it independently of global CPU interrupt
delivery; locally masked sources do not. Global control still gates the CPU
lines and is not rewritten by wake. NAM-2 v5.21's ordinary supervisor makes
the distinction observable: `2f868c -> 2fad22`, then `r0=1` at `2f8690`
branches directly to the call at `2f85f6`, bypassing the adjacent `r0=0` at
`2f85f4`. Its clock-stop helper `304c2e` runs with control `0a`, FIQ mask
`08` and IRQ mask `a2`. The source masks are active-low: IRQ0 is eligible,
not masked. Qualifying wake only through the globally gated CPU line
incorrectly prevented any local source from restarting that clock.
This is a firmware-derived clock-stop model, not a complete power-rail or oscillator-startup
model.

`make verify-mad2-wake-gates` separately covers an eligible physical keypad
edge, a masked edge retained until local unmask, and extended FIQ8, all with
global control `0a`. The controller must wake without asserting a globally
disabled CPU interrupt; the fixtures do not enable the global gate to make
the wake happen. These are MMIO conformance tests, not proof of measured
silicon timing. In NAM-2, restarting the clock alone still leaves global
delivery disabled and does not make its security editor consume keys.
The firmware's subsequent interrupt-restoration contract remains open;
the device must not silently write control `05` as a boot workaround.
The opt-in sibling contract below is a product-scoped exception with its own
firmware evidence and runtime tests, not a default.

### ROM4 sibling wake delivery (opt-in)

`mad2_sleep_wake_enable` makes leaving clock stop set both global enables,
exactly as a firmware write of control `05` would. A clock-stop request
refused because a locally unmasked source is already pending is treated as a
zero-length stop and restores delivery the same way. It does not raise the
separate IRQ3 wake report, so the 3310/3330 notification contract is
unchanged. A clock-control write without the stop bit (the idle helper's
light stop, taken when the deadline guard declines to sleep) is likewise a
zero-length stop when a locally unmasked source is pending, and restores
delivery. Without it, a Timer 0 compare that arrives after the loop top's
`0a` write is never serviced, so the deadline never passes and the loop
spins awake with delivery disabled. Every other `0d` writer in NPE-3 updates
its gate inside a critical section; that update completes before the
restore, and the section's exit rewrites its saved control. Only the NSE-1
(all 5110 machines), NSE-2 (`nse2r4v`), NSB-1 (`nsb1r4t`), NSM-1
(`nsm1r4t`), NSB-3 (`nsb3r4t`), NSK-3 (`nsk3r4t`) and NSK-1 (`nsk1r4t`) research configurations,
their `*ap5` laboratory machines, the clock-enabled NPE-3 `npe3mbus` and
the own-ROM NAM-2 `nam2c3` select it. Every other product, including the
`noki2100` candidate composition, keeps wake without service.
With the light stop, the three ROM4 `*ap5` machines still run 120 s without
a restart (2026-11-27).

Firmware evidence. The three task-0 idle loops share one shape. The loop top
writes control `0a` and evaluates the idle predicates. The normal-idle arm
writes `05` and spins until an interrupt clears its flag. The sleep arm acks
IRQ3 (`09 = 08`), unmasks it (`0b &= f7`) and requests clock stop, then
returns to the loop top without writing `05`. The only clock-stop writer
observed in each 45-120 s laboratory run is that arm:

| Product | Loop top | Normal idle (`05`) | Sleep arm | Stop helper |
| --- | --- | --- | --- | --- |
| NSB-3 6190 v6.13 | `2a8a76` | `2a8abc` | `2a8ace` | `2b4c0c(1)` |
| NSK-3 6130 v5.61 | `2a02a6` | `2a02ec` | `2a02fe` | `2ac704(1)` |
| NSK-1 5130 v5.61 | `2893b2` | `2893f8` | `28940a` | `2951dc(1)` |

Any FIQ that arrives between the `0a` write and the stop request, such as a
Timer 0 compare, would otherwise stay pending under disabled delivery. With
the predicates unchanged, the loop would re-enter the sleep arm indefinitely.
The arm's own IRQ3 preparation is only useful if the wake is later serviced.
This is a firmware-derived inference, not a silicon measurement of control
readback after wake; that remains a hardware capture item.

Runtime evidence. Without the contract, all three laboratory machines spin
in the sleep arm with control `0a`. Starved OS timers stop the supervisor's
CCONT reload, so the watchdog resets the phone at 49 s (6190/5130) or 80 s
(6130). The 5130 shows the refused-request case directly: from about 30 s
every request finds FIQ `13` pending with FIQ mask `02` and control `0a`. A
wake-only variant still reset the 5130 at 80 s. With the contract, all three
run 120 s without a restart. The 6190 accepts its physical phone code and
renders the Messages menu, matching a guest-write diagnostic that was used
only to confirm the cause. The `*r4t` baselines never take the sleep arm and
reproduce their reason-68 requests at 93.977/93.975/93.974 s.

The other four (2026-12-30). NSE-1, NSE-2, NSB-1 and NSM-1 never took the
sleep arm in runs with a cell, so they were left out. With no signal they do:
the 5190 and 5110i by 20 s, the 6150 by 22 s and the 5110 by 36 s. From then
every one of 300 samples per interval reads control `0a` with FIQ `13` pending
under mask `02`, the NSK-1 signature above, and the watchdog resets the phone
at 49 s (5110: 80 s) and every 49 s after. With the contract (and, for the
5110, clock stop itself) all four pass `make verify-lab-coverage`.

NAM-2 cross-check. Enabling the flag on `noki2100 -bios 521sharp` restores
delivery at its 12.0 s and 12.2 s wakes. Its deep-sleep guard then declines,
however, and the ordinary loop never requests another stop. The late-input
security fixture therefore still renders no digits. NAM-2's open boundary is
the guard-declined arm (`304c2e(0)`, no `05`), not clock-stop wake. NPE-3's
late no-sleep loop has the same shape. The light-stop rule above resolves
both: `npe3mbus` decodes End and answers MBUS after sleep
([MBUS controller](mbus_controller.md)), and `nam2c3` services the pending
keypad IRQ0 and renders late digits (`make verify-2100-late-input`).

### Archived interrupt reference

Wumpus and the Project Blacksphere contributors' original
[331x interrupt notes](https://web.archive.org/web/20160119231543/http://nokix.sourceforge.net/help/blacksphere/sub_100hardware/sub_331x/sub_interrupts.htm)
identify IRQ3 as wake from sleep. The companion
[primary I/O table](https://web.archive.org/web/20160119231739/http://nokix.sourceforge.net/help/blacksphere/sub_100hardware/sub_331x/sub_iomap/sub_00.htm)
names control-register bits `01/02` FIQ enable/disable and `04/08` IRQ
enable/disable. These are firsthand reverse-engineering notes for 331x/3330,
not a manufacturer specification or independent NAM-2 hardware measurement.
They corroborate interrupt roles but do not establish command-vs-state
readback, write-zero behavior, automatic global enable on wake, or IRQ3's
precise generating edge/latency. Clock bit 1 is explicitly uncertain there.
The 3310 and 3330 product configurations now select a logical IRQ3 wake
notification: leaving an actual clock-stop state latches this source without
changing global delivery enables. Other products retain their existing model;
this qualification scope does not establish that their silicon lacks IRQ3.
The generating transition is a model interpretation of the documented role,
not a measured oscillator-startup delay.

`tools/mad2_wake_report_fixture.lua` is a dedicated MMIO conformance test,
not a firmware startup fixture. It configures matrix pins and samples a physical
Up contact synchronously, then tests a real clock-stop interval. IRQ3 latches
even while locally masked; acknowledging it preserves keypad IRQ0. An awake
keypress and a sleep request rejected because IRQ0 is pending do not produce
another notification. The global control remains `0a` throughout. The checker
`tools/mad2_wake_report_check.py LOG --product PRODUCT` accepts the 3310/3330
notification and the unchanged 3210 control separately. This tests the selected
device contract, not physical timing or the NAM-2 restoration problem.
Run it in an isolated working directory with the acquired BIOS selected, e.g.:

```sh
.venv/bin/python tools/run_mame_isolated.py --mame-dir mame \
  --run-dir tmp/3310-wake-report -- noki3310 -bios 639 -rompath ../roms \
  -video none -sound none -nothrottle -seconds_to_run 1 -log \
  -autoboot_delay 0 -autoboot_script ../tools/mad2_wake_report_fixture.lua
.venv/bin/python tools/mad2_wake_report_check.py \
  tmp/3310-wake-report/error.log --product noki3310
```

Use `noki3330 -bios 450e` for the second notification profile and `noki3210`
without a BIOS override for the unchanged control. Normal graphical acceptance
remains `verify-3310-frontier`, `verify-3330-frontier`, `verify`, and
`verify-frontier`; the conformance fixture is not a substitute for those gates.

The table calls IRQ8 bit `40` a mask, whereas the paired 3210 dispatcher
evidence above assigns acknowledgement behavior; retain that discrepancy
rather than silently importing the older table as a universal register model.

Original HTML is retained in ignored `roms/reference-docs/blacksphere-ctsi/`:

| File | SHA256 |
| --- | --- |
| `interrupts-20160119.html` | `b56ff51dc1f027f59c8ed62014cbc0afdedc9e190aefc72716d7b6762da40b30` |
| `iomap-00-20160119.html` | `1c9b6f28b9f9f1af1453a787a636be3c9e09260e29abf1f01b59208bf91ca26c` |

The archive index timestamps are `20160119231543` and `20160119231739`;
both source pages identify their own update as 2005-02-21. Reference names
do not justify enabling a new controller behavior without a matched consumer
and runtime test. The current NAM-2 boundary remains wake without service.

NPE-3 v5.56 independently reaches the same late no-sleep loop as NAM-2 v5.21:
the guard declines deep sleep, both clock-helper arms clear CTSI`0d` bit0,
and neither arm traverses the separate control-`05` write. The original
Blacksphere table labels bit0 **ARM clock** but specifies no polarity,
transition latency or relationship to global delivery. This is a shared
unresolved clock/interrupt boundary, not evidence for automatic enable.
`tools/noki6210_idle_contract.py` hash-pins the complete NPE-3 exit/helper
blocks and resolves both MMIO literals; its tests compare only the established
conclusions against NAM-2's separately decoded `idle_control_contract`, never
their addresses or product profiles. Runtime scope remains in
`mbus_controller.md` and `2100_bringup.md`.

`make verify-mad2-sleep` validates this contract on both ROMs with an MMIO
controller fixture: Timer 1 continues while the ARM is suspended, reaches
destination `0x7fff`, raises FIQ5 and wakes the CPU. Each run saves and reloads
while asleep and reproduces the same wake. Separate v6.00 cases prove external
IRQ0 wake from a physical Up-key edge and extended-FIQ wake from an enabled
FIQ8 tick. These fixtures manipulate only mapped controller registers and
physical inputs; they do not write firmware RAM or messages. The current
normalized boot does not naturally execute task 0's stop request, so this gate
proves controller semantics rather than claiming an observed idle duty cycle.

ROM4 NSE-1 is outside that projection for now. A focused 35-second unattended
trace corrected the former `0x0e`-at-idle claim: the ordinary clock-control
sequence uses `0x2c`/`0x0c`, with clock-stop bit 1 clear. The distinct bit-1
setter at `0x29284c` is directly called from a teardown branch; its wake
contract is not established. The NSE-1 profile therefore leaves ARM clock
stop disabled. `make verify-5110-late-input` confirms a physical Menu press
after the earlier alleged idle-stop time reaches the same menu frame, but
that is awake-state responsiveness, not proof of a suspended-ARM wake.

`make verify-mad2-timer1` proves destination `0x7fff`, FIQ5/status `0x020` and
firmware acknowledgement. `make verify-mad2-reset` runs two mapped-MMIO
fixtures. Reset-control bit 2 causes a complete digital-baseband restart and
retains software reset status `0x04` with SRAM preserved; cold rail-on
initialization instead starts at `0x01`. Matching 3210/6210 readers select the saved software reason
with bit 1 clear and bit 2 set. A proposed `0x07` correction was falsified:
`BHS` after `LSRS #2` selects cold reason when bit 1 is set, not clear.
Bit 0 must also clear so the second startup reader does not initialize cold
history. The 6210 post-alarm Yes acceptance proves the resulting registered
idle restart; this remains inferred reset behavior, not measured silicon.
MAD2-watchdog expiry resets the same domain and
retains cause `0x03`. Flash, EEPROM and CCONT remain outside that domain.
CCONT watchdog expiry uses the same reset extent with its own retained cause.
Exact rail sequencing, oscillator start latency, the SIMI bit-6 effect and the
peripherals fed by the boot-only bit-2/bit-3 pair remain unresolved.

The CCONT power-domain gate establishes one reset boundary separately from the
reset-control register. Watchdog-register data `0x00` holds the digital
baseband off; a later charger edge resets the CPU, MAD2, GENSIO, MBUS, DSPIF,
SIMI and LCD domains together while CCONT and nonvolatile storage persist.
Both 3210 ROMs restart through MAD2 reset value `0x01`, consume CCONT charger
cause `0x04` and reach acting-dead mode. With the scripted four-second power
hold, v6.00 removes the rail at about 14.03 emulated seconds; the charger-wake
fixture therefore applies its external edge at 16 seconds. That is a bounded
firmware-lifecycle observation, not a claimed physical rail-settling time.
Exact electrical sequencing remains unknown.

The MAD2-ledger MAME category (`RUN_VERBOSE=1`) provides a curated register-access pass: at most
one read and one write record per MAD2 byte
offset per reset, including value, previous value for writes, PC, time and the
register description. It intentionally excludes RAM and firmware hooks.

Validation run (3210 v6.00 coherent profile, eight emulated seconds,
2026-07-15): 104 bounded records were emitted, comprising 44 first reads and 60
first writes across IO, DSPIF and MCUIF. `tools/mad2_access_census.py` checks the one-record-per-direction
contract and produces JSON plus Markdown through `make mad2-census
MAD2_LOG=...`. The trace captures reset/UIF setup from `0x200068`, GENSIO/LCD
initialization, CCONT selection, timer-0 setup, MBUS status, interrupt activity,
watchdog service and the complete boot SIMI setup. Offset `0x31` is classified
as CTRL-I/O signal register 1. `make mad2-runtime-census` aggregates
the same parser over five bounded organic two-second boots into the checked
first-access census `docs/data/mad2_runtime_census.json`.

The `0x31` literal census is exhaustive: six loads, all followed by byte
read-modify-write operations on bit 1. Five are in the power subsystem's
duty-cycle update paths (`0x21c506`, `0x21c57a`, `0x21c5b8`, `0x21c724`, and
`0x21c738`); initialization at `0x2a6664` sets the same bit. No site consumes
an external pin level or associates an interrupt. The v5.01 initializer aligns
at `0x2a3b26`. A stored output latch is therefore the complete currently
observable contract, while the PCB signal name remains deliberately unknown.

Timer-0 initialization at v6.00 `0x2aa934` aligns uniquely and byte-for-byte
with v5.01 `0x2a75c4`. Both routines write divider `0xf9`, wait until the live
divider is at most `0xea`, program a compare two counter ticks ahead, wait for
FIQ line 4/status bit `0x10`, and acknowledge it through status offset `0x08`.
`make verify-mad2` checks that complete lifecycle from a targeted organic trace.
This validates the live divider, coherent 16-bit counter read, compare and
write-one-clear contract. Runtime assertion, status and acknowledgement all
establish FIQ bit `0x10`; the earlier `0x04` assignment is retained only as a
falsification in the evidence ledger.
The NSE-8/9 system-module documentation establishes a 13 MHz ARM clock and a
32.768 kHz sleep-clock input to MAD2PR1, and states that MCU/DSP clocks stop
in sleep while the sleep clock remains active. It does not document the
internal timer divider tree. The paired ROMs prove the functional relation
instead:
Timer 0 uses programmed divider `0xf9` (`250` source ticks per counter tick),
while timeout code compares its remaining interval with
`round(Timer1_remaining / 8)`. The current `33,055 Hz` Timer-0 source and
`1,057 Hz` Timer-1 rate preserve that observed relation within calibration
error and keep the boot lifecycle coherent. Applying 32.768 kHz directly to
Timer 1 and the ratio-derived 1.024 MHz to Timer 0 passes the isolated timer and
sleep gates but drives coherent firmware into repeated terminal reset reason
`0x6c` at about four seconds. This disproves the direct-input assignment, not
the external crystal: at least one undocumented internal divider remains.
Using the 13 MHz ARM clock directly as Timer 0's input is independently
disproven because it starves task 2 and expires CCONT at 49 seconds. No
scheduler wake or firmware state is synthesized;
The former process-environment clock overrides have been removed; conformance
fixtures now exercise the configured product clocks through mapped registers.
Timer 1 runs independently at the retained `1,057 Hz` calibration, reaches
terminal count `0x7fff`, raises FIQ5 and wraps to zero on the next tick.
Both timers remain active while the ARM clock is stopped, consistent with the
sleep-clock domain; this establishes domain ownership but not the exact divider
ratios. Catch-up remains disabled, and none of this establishes other MAD2
revisions' clocks.

No persistent 13 MHz/32.768 kHz selector is visible in the paired ROMs: bit 1
is a one-shot stop request, not a retained domain-select bit. The remaining
clock work is therefore limited to the exact divider tree and transition
latency, the physical source of FIQ8, and attached consumers for the other gate
bits. Additional wake-source claims require either an exercised routed source
or board-level evidence; the implementation deliberately treats MAD2's routed
IRQ/FIQ output as the wake boundary rather than maintaining an invented source
allow-list.

The same target performs a scheduled save/load round trip. Main RAM, MAD2
registers, IRQ/FIQ pending state, timer counters/divider/compare latch, keypad
and CCONT aggregation, power-on state and GENSIO state are registered. Post-load
reconstructs the CPU interrupt lines without manufacturing a new source.

The MAD2-interrupt MAME category (`RUN_VERBOSE=1`) records source assertions and level
recomputation, pending masks, write-one-clear acknowledgements, relevant
register accesses and only actual CPU-line transitions. It is capped at 4,096
records per reset. The paired conformance target runs three scenarios through
physical inputs or mapped MAD2 registers: overlapping keypad/charger sources,
IRQ0 held pending behind its mask/global gate, and FIQ8 held behind its local
mask/global gate. These are controller tests, not firmware-state fixtures.

The widened ledger observes one MCUIF dword write (`6a 0f 61 20`) from boot and
no MCUIF reads. DSPIF receives its initial zero halfword and then 26 command-4
writes from `0x29103c` and `0x290778`. `nokia_dspif_device` now owns the
register. Service-transport ring parsing and delayed shared-service completion now use
independent timers. Repeating the command-4-only experiment after that split
still did not preserve the frontier: not every service-transport producer commit is
paired with command 4. The established ring-producer and service-pending
triggers therefore remain.

## GENSIO focused trace

The GENSIO MAME category (`RUN_VERBOSE=1`) logs value-level CCONT/LCD and SELECT-bank accesses
and is capped at 20,000 records per reset. Firmware disassembly and runtime
tracing establish:

- control `0x21` selects the LCD path;
- control `0x25` selects the CCONT path;
- status bit 0 is endpoint-write ready;
- status bit 1 is controller idle/available; and
- status bit 2 indicates CCONT read data available.

The causal status model returns `0x03` after selection, `0x07` after a CCONT
command byte and `0x03` after consuming `0x6c`. A one-second trace produced
both complete read and write transactions and exercised both values.
`make verify-ccont` validates the phase/status grammar and all eight configured
ADC selectors from this bounded organic trace. A second physical-input fixture
latches charger source bit 3 and proves MAD2 IRQ2 routing plus firmware-owned
CCONT status read, write-one-clear acknowledgement, cleared follow-up read and
final deassertion. The GENSIO
endpoint/status and SELECT state is registered alongside the CCONT device
state. The byte-exact 20-second oracle was unchanged. An
earlier interpretation that firmware polled status bit 3 was
incorrect: Thumb `LSRS #3` exposes original bit 2 through carry.

The v5.01 firmware repeats the same polling and transaction grammar
instruction-for-instruction. Endpoint `0x25` selection is the observable
transaction boundary in both ROMs. ADC result delivery remains synchronous in
the model because neither firmware exposes a conversion-complete interrupt or
a minimum busy duration that could be implemented without calibration.

`make verify-gensio` checks both ROMs' endpoint traffic and SELECT latches.
They initialize `ad/ed/ae/ee` to `c4/21/20/80`, clear `af/6f/ef`, later mask
`af`, and set `6f.bit0` through instruction-equivalent routines. This does not
identify the components attached to those lines.
