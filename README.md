# Nokia DCT Platform Emulation

This project reverse-engineers and emulates Nokia's early digital cellular phone platforms in
[MAME](https://github.com/mamedev/mame). The reference machine is the Nokia 3210 (NSE-8/9), a
DCT3 phone built around the MAD2 baseband ASIC. The long-term aspiration is a reusable,
maintainable DCT-family architecture capable of running unmodified firmware from DCT1, DCT2,
DCT3, DCTL, and eventually DCT4 phones where the hardware is understood.

That is a research direction, not a compatibility promise. Nokia product generations differ in
ASICs, flash layout, displays, companion chips, RF, DSP firmware, product data, and application
software. The practical method is incremental:

1. Observe a real firmware/hardware boundary.
2. Map it statically and at runtime.
3. Prototype the absent peer without claiming the prototype is hardware.
4. Replace the prototype with a register, bus, mailbox, or device model.
5. Validate the component against another ROM before treating it as shared platform behavior.

The original milestone was to run Snake on a Nokia 3210. That remains a useful vertical test, but
the intended result is the platform implementation that makes Snake, T9, ringtones, the address
book, operator logos, settings, and the rest of the phone ordinary firmware behavior rather than
special cases.

## Current State

The 3210 firmware executes deeply enough to initialize the CPU, MAD2 peripherals, CCONT, display,
EEPROM paths, RTOS tasks, external-service machinery, and a substantial SIM conversation. The
validated CCONT, DSP-service, external-service and SIM devices are enabled by the 3210 machine
profile rather than an environment-variable stack. An explicit missing-hardware negative profile
is protected by semantic boot predicates without requiring a particular failure screen.

The coherent modeled profile reaches a verified interactive desktop. The SIM
completes ordinary non-CPHS initialization, provisioned identity data removes
the phone-lock prompt, and a physical left-softkey press opens the firmware's
`Phone book` menu. Task 1 remains in mode `0x0004`; that mode records a later
power/shutdown continuation and does not block the UI. Correct MAD2 IRQ0 keypad
wiring reaches the firmware matrix scanner and decoded key resources. The
unprovisioned Security-code editor also accepts a physical `12345` sequence.

`make verify-frontier RUN_DIR=run_frontier` is the authoritative 3210 hardware
baseline. It uses the request-driven external-service peer
and ordinary SIMI/FIQ6 card model, ending in mode `0x0004` with service-session status
`0x49`, no-SIM clear, and SIM enable set. Keypad interaction is independently
covered through MAD2 IRQ0 and the firmware matrix scanner. `make verify-mmi-menu`
adds provisioned identity and protects the interactive menu transaction.
For direct use, `make run-interactive` opens a normal MAME window with standard
remappable inputs and persistent NVRAM; it does not drive scripted keys.

The DSP, radio, GSM-network, and external-service HLE devices react at explicit
transport boundaries. They are executable protocol models, not finished silicon
emulation, but do not call firmware handlers or write registration state.
Firmware-PC conditions are confined to diagnostic traces; product provisioning
enters through EEPROM and other ordinary device boundaries.

Native DSP execution is tracked separately. On a laboratory cell, the
clean-room C54x core runs the phones' own DSP code: the 5110 on its ROM4, and
the 6210, 8210, 8850, 6250 and 8890 on an acquired 8210 ROM6. The handsets
register, receive and dial TCH/F calls with native GSM-FR speech both ways,
including real SIP parties through a bridge, and send and receive SMS. These are research compositions:
the cell, the RF sample path and the 6210-family identity records are
laboratory inputs, and only the 5110 and 8210 run their own model's DSP ROM. A connected 6210
call runs at about real time on a fast host, with no headroom, or about 2.5x
with the DSP's optional approximate timing
([`docs/6210_sip_quickstart.md`](docs/6210_sip_quickstart.md)). The
[coverage matrix](docs/model_coverage.md) holds the per-product gates.

## Maturity

The labels below have precise meanings:

- **Mapped**: firmware ownership and boundary are documented.
- **Prototype**: enough peer behavior exists to test the contract, usually through research hooks.
- **Partial hardware**: firmware uses ordinary registers or buses, but behavior is incomplete.
- **Component-ready**: the contract is stable enough to extract into a MAME device.
- **Validated**: the component passes the 3210 regression and a second-ROM confidence check.

| Subsystem | State | Evidence / next step |
|---|---|---|
| ARM7, flash, RAM mapping | Partial hardware | Product-owned layouts and native flash contracts have multi-ROM acceptance; exact RAM decode and physical flash timing remain qualified separately. |
| MAD2 timers, sleep and IRQ/FIQ | Partial hardware | Boot-critical paths work; paired ROMs and focused tests cover ARM clock-stop, timer/key wake and save-state restoration, while exact divider and transition timing remain open. |
| PCD8544 LCD and keypad | Partial hardware | Firmware renders authentic frames; MAD2 IRQ0 reaches the matrix scanner and decoded input resources. |
| 24C128 EEPROM | Partial hardware | Native serial transport, page writes, busy polling and persistence are tested. The unsupported parallel alias is unmapped; generated provisioning is not factory calibration. |
| CCONT power/ADC/RTC | Partial hardware | Deterministic binary RTC, alarm IRQs, watchdog reload and power lifecycles are tested. Physical ADC/clock timing and board-level analogue quantities remain qualified separately. |
| GENSIO serial/SELECT | Partial hardware | Extracted endpoint/status/LCD/CCONT transport passes two 3210 ROMs; physical timing and SELECT-attached peers remain open. |
| SIMI controller and SIM card | Partial hardware | Separate controller/card devices support ordinary initialization, persistent contacts/SMS, CHV/PUK/FDN security and bounded Toolkit workflows. Physical timing/error sources and per-product application coverage remain scoped by their contracts. |
| DSP mailbox/service corner | Partial | Bootstrap, service timing, packet rings, two firmware-programmed tone voices and GSM-FR speech work through HLE. The clean-room C54x core runs native RF acquisition, Location Updating and TCH/F speech on the 5110 and on the ROM6 lab machines; fitted masks for most products, the physical RF interface and DSP-local COBBA control interpretation remain open. |
| Startup/service/radio peers | Partial HLE | Separate service, Nokia L1 and standards-shaped GSM devices support laboratory registration and phone services, including multi-cell mobility. This is not native DSP/RF execution. |
| Interactive startup | Mapped | Provisioned boot reaches the idle screen and opens `Phone book` through a protected physical-keypad oracle. Mode 4 is compatible with the UI; cross-ROM presentation parity remains open. |
| MMI/RTOS internals | Mapped | Firmware owns these; observe them rather than emulate them. |
| Audio, RF, network | Partial HLE | The laboratory network supports organic registration, T3212-driven periodic Location Updating, paging, MT call/SMS control, bidirectional GSM-FR TCH/F media, FACCH/SACCH coexistence, A5/1-preserving dedicated-mode handover, degraded frames and teardown. Idle-mode same-/different-LAC cell reselection, total-coverage loss/recovery and replacement-cell paging are validated; physical RF propagation, frequency hopping, wider services and DSP-local COBBA mux/control decoding remain open. |

A component is considered boxed off only when firmware reaches it through its ordinary interface,
it performs no firmware-state writes, timing is expressed as device behavior, save state is
supported, and it passes the reference and portability checks.

## Roadmap

### Acceptance and remaining work

The [model coverage matrix](docs/model_coverage.md) owns demonstrated handset
capabilities and their acceptance gates. The [fidelity roadmap](docs/driver_vision.md)
owns remaining hardware work. Working applications, HLE services and native DSP
execution are separate claims; a passing menu or game does not promote the
other boundaries.

### Platform work

1. Recover MAD2's remaining clock-divider, transition-latency, extended-interrupt,
   and rail-sequencing contracts.
2. Replace calibrated CCONT ADC/serial timing and board-level analog values only
   when an exercised firmware consumer or hardware measurement supplies units.
3. Extend SIMI/card timing, error, removal, CHV, and file behavior from organic
   firmware requests or focused protocol conformance tests.
4. Keep DSPIF transport-only. Extend the existing native C54x backend from
   acquired ROMs, uploads and independently supported peripheral contracts;
   retain explicit HLE compositions where native inputs remain unavailable.
5. Use each product's own firmware and storage evidence to distinguish shared
   DCT3 behavior from product-specific display, flash, storage and peer contracts.
   The [coverage matrix](docs/model_coverage.md) records qualified models and boundaries.

New phone support is initially a portability probe. A ROM that fails early is still valuable when
it identifies a 3210-specific assumption.

## Repository Layout

```text
driver/                 MAME driver and extracted Nokia devices
tests/                  C++ unit, processor, device and original-firmware benches
tools/                  Thumb-1 disassembly and cross-ROM helpers
ghidra/scripts/         headless analysis and symbol-export scripts
ghidra/symbols/         firmware-specific symbol maps
docs/                   hardware atlas and RE reports
roms/                   ignored, user-supplied firmware plus verification instructions
```

Start with:

- [`docs/README.md`](docs/README.md) for the documentation map and authority rules.
- [`docs/hardware_atlas.md`](docs/hardware_atlas.md) for the firmware/hardware boundary.
- [`docs/driver_structure.md`](docs/driver_structure.md) for implementation rules.
- [`docs/driver_vision.md`](docs/driver_vision.md) for the component retirement path.
- [`docs/service_bootstrap.md`](docs/service_bootstrap.md) for service-session startup.
- [`docs/mmi_layer.md`](docs/mmi_layer.md) for the validated keypad, idle/menu, security-editor, and power lifecycle.
- [`docs/sim_registration.md`](docs/sim_registration.md) for SIM initialization and adjacent session firmware maps.
- [`docs/tooling.md`](docs/tooling.md) for the analysis tools.

## Firmware Policy

No Nokia firmware, EEPROM image, proprietary tool, or derived decompilation is distributed here.
Bring legally obtained images and place them under the ignored `roms/` directory. The repository
records filenames and hashes solely for reproducibility; see [`roms/README.md`](roms/README.md).

Absolute addresses and the exported 3210 symbol map are specific to NSE-8/9 v6.00. Other ROMs are
expected to move functions and data even when they implement the same hardware contract.

## Build and Reproduce

The Makefile pins the upstream MAME revision and overlays the Nokia sources into a local checkout.
With the required 3210 files installed:

```sh
make build
make verify
make swap16
```

To run the native 6210 as a SIP phone, which needs no 3210 files, follow
[`docs/6210_sip_quickstart.md`](docs/6210_sip_quickstart.md).

`make verify` boots the explicit missing-hardware profile and checks its semantic predicates.
Normal product composition is typed machine configuration. Named `HWCFG` and
`DIAGCFG` fixtures select negative-composition and controller-conformance tests;
passive diagnostics use MAME logging. `NOKIA_DCT3_*` variables are confined to
the external Lua harness for scripted input, capture, and test output. The former
`NOKI3210_*` prefix is not retained as a compatibility alias.

## Engineering Rules

- Hardware behavior belongs in a device or ordinary memory-map handler.
- Product differences are machine configuration or data, not firmware-PC conditions.
- Research hooks are opt-in, explicitly labelled, and must shrink as contracts become devices.
- Failed probes are documented and removed rather than retained as compatibility paths.
- The 3210 oracle runs after every behavior change.
- A second ROM is used before declaring behavior shared across DCT3.

## License

Original project code is BSD-3-Clause; see [`LICENSE`](LICENSE). MAME is fetched separately and is
GPL-2.0-or-later as a whole. Copyrighted phone firmware is not part of this project.
