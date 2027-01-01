# Nokia 8855 / NSM-4 admission

## Normal machine (2026-12-04)

`noki8855` is the `nsm4ap5` laboratory composition, on the acquired 8210 ROM6
DSP with synthetic low records. Its default flash is the image the `nsm4ap5`
gate provisions (`make rom6-lab-defaults`, pinned in
`tools/make_rom6_lab_defaults.py`), and the lab cell starts as those gates configure it (33 dBm ceiling,
incoming and outgoing TCH/F calls with speech; `dct3_lab_cell_defaults`). With no saved NVRAM or configuration it registers
and carries its lab calls (`verify-rom6-out-of-box`). Its storage is the
`nsm4_rom6_storage` build, with the 5210's RF band tables and audio items
([donor tuning](#donor-rf-and-audio-tuning-2026-12-09)). The former MCU composition is `nsm4mcu`; references to
`noki8855` below this section describe that composition.

## Current boundary

`noki8855` is a fail-closed MCU research instrument. Two independent cold
runs of own v5.18 MCU/PPM-P create identical storage headers, install the
recovered catalogue and flash callbacks, and reach the same DSP ownership
wait. Graphical boot, firmware input delivery, SIM, radio and phonebook
acceptance are not established. No DSP acknowledgement or donor PMM is supplied.
The separate `nsm4n6` trial completes the own uploads on the acquired 8210
ROM6. On own-derived storage it reaches idle, and `nsm4ap5` registers on the
lab cell, and with donor tuning it carries the lab calls (see
[Native ROM6 compatibility trial](#native-rom6-compatibility-trial)).
The next question is the exact upload/release contract at the shared `0fe`
wait's missing resident-code dependency, not a guessed completion value.
The own upload/release sequence is now qualified below. Fitted flash identity
remains unproved.

Reproduce the static report:

```sh
.venv/bin/python tools/nsm4_static_check.py roms/noki8855/v518/nsm4_5.180.bin
```

## Erased-storage execution

Generate the own contiguous prefix into a fresh file (no fabricated tail):

```sh
.venv/bin/python tools/nsm4_archive.py roms/archive-dct3-packages/nsm4_518.zip --image roms/noki8855/8855f518p.fls
```

The `0x380000`-byte result has SHA1
`8f740f901f51ea60dcca560de011891eb8026f8a`. The machine supplies an erased
tail in a capacity/command-compatible Intel TE28F320 research device; this is
not identification of the fitted part. Boot and resident DSP masks are
`NO_DUMP`; the shared MCU boot-transfer HLE remains explicit. The generic
512 KiB RAM window is a research allocation covering own stack `146a24` and
RAM programming code through `15a8xx`, not a fitted SRAM/alias claim. The host
matrix reuses matching logical positions, not another handset's provisioning
or physical side-key legends. The socket is empty and all DSP/service/radio
completion models remain disabled.

After `make build`, reproduce in a fresh isolated directory:

```sh
.venv/bin/python tools/run_mame_isolated.py --mame-dir mame --run-dir tmp/nsm4-new -- nsm4mcu -rompath /data/gaz/src/nokia-dct3-re/roms -noreadconfig -video none -sound none -nothrottle -log -seconds_to_run 6 -autoboot_delay 0 -autoboot_script /data/gaz/src/nokia-dct3-re/tools/nsm4_boot_observe.lua
.venv/bin/python tools/nsm4_boot_check.py roms/noki8855/8855f518p.fls tmp/nsm4-new
```

The read-only observer samples seconds 1 through 5. Each sample has catalogue
selectors 0/27 equal to `3fae04/4019d8`, callbacks `3e0499/15a6b1`, DSP
control `01`, shared words `10000=0000`, `10002=ffff`, and PC in
`33e2e0..33e2e4` with LR `33e2d9`. This is an unmet DSP ownership boundary,
not a graphical boot or completed upload. The complete resulting 4 MiB flash
SHA256 is `7bc92e6b3bdedbc26a28e134b74909f478f2c5953020ff4f8681a7dd99c0a2fb`.
Only 83 tail bytes differ from erased state, including `PMM` at `590006`
and `EEPROM` at `5e0006`; every acquired MCU/PPM byte is unchanged. Captures
`tmp/nsm4-erased-boot` and `tmp/nsm4-erased-repeat` independently agree.

Collection provenance and the independent NSM-4 product identity are in
`roms/README.md`. The complete normalized MCU SHA256 is
`bf80e6961d37e071c73b0ec5eba448889b4134fa080dfd7f4a6dd04f3a69aac2`.
All addresses below refer to this own image, in big-endian CPU byte order.

## Startup and DSP declarations

ARM startup begins at `0x200040`, switches to Thumb at `0x200148`, and calls
`0x2ea064`, `0x23f900`, then `0x3ab530`. Its vector words at `0x2001dc`
are copied to address zero: decoding their relative branches at their flash
storage addresses instead of their execution addresses gives spurious targets.

The catalogue initializer at `0x3e8e60` declares `0x74` bytes for RAM
`0x13a9a8`: 28 nonzero descriptor pointers followed by a zero terminator.
The checker bounds and hashes all 28 declared payloads, retaining zero-length
entries. Declared destinations are not proof of program-space installation,
relocation, selection or runtime transfer.

The consumer at `0x33e95e` loads table RAM `0x13a9a8` from pool `0x33eb98`,
indexes it with selector times four, copies five descriptor halfwords to its
working header, reads the payload length from descriptor `+4`, and advances
the source pointer by twelve. This proves an indexed use of the catalogue,
not that a particular selector executes or that the DSP acknowledges it.

Selector 27 points at `0x4019d8`, header
`0f00 0000 00f6 0f00 00dc 0000`. The 246-word bootstrap payload has SHA256
`320c8b9c163e13491e0b867b24c2966e10bc51ad96beb2329e6d43eb32d8a9e2`.
At payload byte offset `0x18`, `76f8 0803 0006` writes identity 6 into
DSP data word `0x0803`. The stream includes direct CALL `f074 861f`.
Neither the identity nor this resident-code dependency proves compatibility
with a sibling mask. No resident mask is provided by the service archive.

## Own uploaded execution

`nsm4stage` separately executes the own uploaded program with the existing
C54x research executor. It supplies only selector 15's 104-word fragment
from `0x4007fc` and selector 27's 246-word verifier, never a sibling mask.
The MCU's `0x33e234..0x33e332` sequence selects catalogue RAM slot 27,
copies the payload, writes release fields
`0100/0300/001c/0000/0001/0001/0200` at `100f6..10102`, and requests
verification of `dff` full blocks from `200040` in `400`-byte strides through buffers
`10200/10600`. Ownership alternates through `100fe/10100`; the ordinary
silent-peer machine remains in its first `100fe` wait. These fields and
literal roots are independently pinned by `dsp_upload_contract`.

Reproduce the native negative boundary in a fresh directory:

```sh
.venv/bin/python tools/nsm4_native_boundary_check.py mame/mame roms tmp/nsm4-native-new
```

The own verifier starts at DSP `0f00` at 0.241519 s, writes `0006` to
immutable fragment word `ff87` at PC `0f12`, then executes its direct
`CALL 861f` at `0fd6..0fd7` (payload offset `1ac`). The executor stops on
unavailable program `861f` with PC `8620` at 0.243103 s. The checker requires
that precise controlled termination and rejects publication, loader handoff
or a different release. The 13 MHz cadence is an explicit research assumption,
not measured NSM-4 timing. No code at `861f` or return side effects are supplied;
the missing resident program remains a native execution boundary.

Public-reference check: the [parallel emulator's model inventory](https://github.com/djr-747/nokia-dct3-emulator/blob/main/README.md)
reports an NSM-4 v5.13 HLE standby result. That is a software lead, not a
resident-mask source or an independent native verifier oracle. No matching
ROM6 image was located by the bounded public `DCT3 ROM6 DSP ROM dump` and
`8855 NSM-4 DSP ROM dump` searches; this is a search result, not a proof of
global absence. The acquired 8210 ROM6 has since been tried in `nsm4n6` (below); it is a
compatibility source, not a qualified NSM-4 mask.

## Native ROM6 compatibility trial

`nsm4n6` runs the own v5.18 MCU and uploads on the acquired 8210 ROM6
(program pages 0 and 1 at 45.5 MHz, `attach_acquired_rom6()`), with the
synthetic SIM. Its decoder table `45dfd4` is the 8210's `33ee78` byte for
byte (raw row 0 unused), so it takes the `noki8210` ports with four rows on
pins 1..4. `nsm4stage` stays the strict negative boundary above.

On erased storage a 40-second run completes the own verifier and loader on
ROM6 (DSP releases at 0.24, 1.41 and 1.43 s; 3594 mailbox writes; no
unacquired program reads), then shows `CONTACT SERVICE`. The firmware's own
fresh journal at flash `3e0000` uses the 8xxx layout: version `00c9` (201)
and an `8000`-byte base record, as the 8850 (3) and 8250 (186).

No NSM-4 PMM is acquired; the six NSM-4 packages hold MCU/PPM streams only.
Two scratch experiments, not committed, did not get past the frame:

| Storage | ADC | Result |
| --- | --- | --- |
| Erased | default or BLB-2 (`ADC_5210`) | `CONTACT SERVICE` |
| 8250 acquired base sector, version word set to `00c9` | default or BLB-2 | Sector retained by the firmware; `CONTACT SERVICE` |

The donor test only shows that the 8250 record does not satisfy the 8855; it
is not an admissible input.

### Self-test audit and own-derived storage

On a cold `nsm4n6` boot the firmware formats its own PMM area from
`390000` (`PMM` file system at `390000`, EEPROM journal at `3e0000`). Its
logical shadow at RAM `1115f4` equals an independent replay of that journal.
Reads go through `3dd778` (mutex 5) to `338340` (r0 offset, r1 destination,
r2 count), so a breakpoint at `3dd77a` gives each caller. Two checks fail on
the erased journal, as on the 5510 and 8290:

| Check | Own code | Contract | Erased |
| --- | --- | --- | --- |
| Prefix | `2b4790` | 16-bit byte sum of `0000..011b` equals the u32 at `011c` | `1ae4` against `ffffffff` |
| Calibration | `25c424`, `25c670` | byte sum of `0120..0273` less the word at `0174` (`35bb10`) equals the u16 at `0274`, and that sum OR the u16 at `0190` is nonzero | `ffff` stored |

With both sums appended the frame is blank instead of CONTACT SERVICE.
Two board inputs then complete the boot:

- **Battery:** the BLB-2 nominal inputs of its NSM siblings (`ADC_5210`, as
  `nsm3dn6`). With the full-scale placeholders the screen stays blank.
- **Keypad:** column-status register `2b`. Own `3c102e` loads base
  `20029` and reads offset 2 for the pending column bits; a runtime read
  watch on `2002b` records only that PC. Without it no key reaches the
  firmware.

The phone then asks for the Security code. The physical `12345` (code at
`0110` erased, so the firmware's default) gives Code error until the
erased retry byte `0684` is cleared, as the 8290's `09d8`. Of four
candidates (`0498`, `0584`, `0586`, `0684`) only `0684` changes the result:
the code is accepted, the phone reaches idle, and Menu opens Messages.

The erased record `0604` at `0585` also leaves Net monitor test `01` showing at
idle. Since 2027-01-01 the build writes `41` there: this firmware stores that
byte when test `00` is chosen in its menu, and the 5210's acquired PMM holds
the same. The 8855 now idles on `DCT3 LAB`, pixel for pixel the 8210's screen.
The Net monitor readings below were taken with the page on.

`tools/nsm4_rom6_storage.py` reproduces this from one cold boot. It checks
the shadow against the replay, appends exactly these four records and
nothing else, and pins the result (SHA-1 `c7ef3e27` then, identical
across builds; the donor tuning below now precedes the sums). No identity, calibration, code or donor bytes are written.

### Laboratory registration (`nsm4ap5`)

`nsm4ap5` adds the ROM6 laboratory cell to `nsm4n6`. Product `nsm4` in
`make_rom6_record_profile` takes that generated PMM area (`390000`, journal
at offset `50000`) and supplies the synthetic DSP records with the 8855's
own seed. The DSP accepts them. `make verify-8855-lab-registration`
completes native Location Updating (SABM, UA, Accept, release).

Calls needed RF and audio tuning ([donor tuning](#donor-rf-and-audio-tuning-2026-12-09)).
Before it, the idle net monitor showed carrier 35 with C1/C2
`-17 -17`, the 8290's signature (`8290_bringup.md`), where the HLE shows
`0 0`. The 8855 answered the lab page only after 27 repetitions (57.3 s
instead of 44 s), after the call fixture's Send, so the call failed on the
traffic channel. Like the 8290 this pointed at the erased RF calibration.

## Donor RF and audio tuning (2026-12-09)

The own-derived storage carries no factory tuning. With the RF band tables
erased, idle Net monitor reads C1/C2 `-17`, the phone answers the lab page
only after 27 repetitions and the call fails on the traffic channel. With the
band tables but erased audio items, the uplink tone only just passes (4.5
times its neighbours, against about 7 on the 8250).

`tools/rom6_donor_calibration.py` writes both from the 5210's acquired
virgin PMM (NSM-5, GSM900/1800 like the 8855; no NSM-4 PMM is acquired). The
two firmwares' NV item tables (u32 ID, u16 offset, u16 length; the 8855's at
`2425b0`) match item for item apart from the 07xx user records, and both keep
the calibration sum at `0274`:

- both RF band blocks, `018c..0273`, at the same offsets;
- item groups 02 (audio) and 03, by item ID.

`nsm4_rom6_storage` appends these before its prefix and calibration sums, so
the sum covers them. Identity, production data, codes and user records stay
the phone's own. With them, idle reads C1/C2 `25`, and the 8855 passes
`verify-8855-lab-call`, `-lab-state`, `-lab-sip-call`,
`-lab-sip-outgoing-call` and `-lab-sms`. These are another phone's
measurements, not this phone's calibration. Messages 1-1 is Write messages,
and its editor starts lower case.

## Admission constraints

The own register contract is recovered from instruction fragments together
with their literal pools, checked by `peripheral_contract`:

| Consumer | Own evidence | Firmware-visible contract |
| --- | --- | --- |
| CCONT | `3ca4f4`, `3ca51a`, pool `3ca6a4` | Select `2d=22`, write `2c`, receive `6c`, status `6d` bit 2 |
| LCD | `3cda62`, `3cda6a`, `3cdad6`, pool `3cdc4c` | Select `2d=21`, command `6e`, data `2e`, status `6d` bit 0 |
| Keypad | Entry `3c0e68`; `3c0e9a`, `3c0eb2`, `3c0f2a`, pool `3c1150` | Row output `28`, direction `a8`, columns `2a`, raw index `row*5+column` |

Offsets are relative to MAD2 `0x20000`. The keypad routine manipulates row
bits 1 through 4 and tests five column bits; physical key labels require its
separate translation table. The header descriptor `fd` decodes to two-byte
EEPROM addressing, 64-byte pages and 16 KiB capacity; it does not identify a
fitted part or establish SDA/SCL wiring. Serial baud, ADC latency, electrical
polarity and LCD geometry do not follow from these instruction checks.

The logical decoder at `0x3c5fa4` calls scanner entry `0x3c0e68` (not the
interior prologue at `0x3c0e72`). Its layout selector is RAM `0x13de7b`.
Layout zero uses 25 normal entries at `0x45dfd4`, in raw-index order:

```text
3e 3e 3e 3e 3e
11 19 01 02 03
0e 17 04 05 06
0f 18 07 08 09
10 1a 0c 0a 0b
```

The special five-entry table at `0x45dff0` is `3e 3e 3e 3e 0d`, mapping
raw `0x84` to power logical `0x0d`. These are own firmware logical values;
runtime key delivery and all physical legends remain separate acceptance.

## Storage backend and display layout

Do not infer an external I2C EEPROM from header descriptor `fd`. Its decoded
geometry above is only a descriptor interpretation; the actual storage path
must be recovered independently. At `0x3383b8..0x3383c0`, firmware calls
`0x38952e` with `r0=0`, `r1=1`, `r2=c9` and `r3=0x338684`, an `EEPROM`
string. The byte-write routine `0x389212` performs word read/modify/program
through indirect callbacks: `0x389250` obtains its read pointer from RAM
`0x13c45c`; `0x38927e` obtains its program pointer from `0x13c458`.
The initializer at `0x3dbb52` selects one of two callback sets according to
its preceding identification result (values 1/3 versus other values). Both
sets install program pointer `0x15a6b1` (Thumb RAM entry `0x15a6b0`); read
pointers are `0x3e0499` and `0x3e04fd`. Both own read routines are exactly
`8800 46f7`: `ldrh r0,[r0]; mov pc,lr`. Thus this storage read path is
memory-mapped halfword access, not GPIO I2C. Identification result semantics,
particular fitted flash and PMM location remain unmapped; no particular part
follows from a callback address.

The copy roots at `0x3e04b0` and `0x3e0514` install respectively 120 bytes
from `0x45e8fc..0x45e974` or 136 bytes from `0x45e974..0x45e9fc` at RAM
`0x15a6b0`. The checker pins both complete payloads and copy roots. Both
limit programming to the half-open window `0x580000..0x600000`, use command
address `0x5fff00`, issue `50` (clear status), `40` (word program), write the
data halfword, poll status bit 7 and restore array mode with `ff`. The second
variant additionally issues `60/d0` before programming and `60/01` afterward.
This is an Intel-style command-family requirement, not a fitted-device ID.
The routines also inspect MAD2 `0x20073` bits `0c`; their physical protection
meaning is not established. The acquired MCU+PPM prefix ends exactly at the
lower programming bound; the archive does not provide those writable bytes.

The initializer at `0x3cdae6` selects LCD channel `21`, pulses GPIO bit 3,
then the `0x3cdb50..0x3cdbae` loop writes command `24`, selects banks with
`40|bank` and column `80`, writes 84 zero data bytes per bank, iterates six
banks and writes final command `20`. This establishes an 84x48 command-space
clear layout. It does not identify the physical panel, prove contrast or
refresh timing, or qualify pixel rendering in MAME. Its own MMIO literal is
`00020000` at `0x3cdc50`.

The conservative literal-seeded MMIO census, with constant-index recovery,
resolves 798 candidate accesses from 276 seeds (247 return, 16 decode-gap,
13 span-limit terminations; 10 seeds without an access). This is linear static
candidate coverage, not whole-program control-flow proof. Its byte input is
the normalized MCU with each 16-bit pair swapped, as required by
`mad2_static_census.analyze_image`; the checked fragments above use unswapped
big-endian CPU bytes. Do not interchange those representations.

The MCU contains SIMI initialization at `0x385874` matching the instruction
fragment `2138 20ff 5508 20c0 7220`. This alone is not a complete controller
or board contract. Older 8xxx exact CCONT/LCD/keypad fragments did not match;
that is a failed signature search, not evidence that those peripherals are
absent or incompatible. The own instructions above supersede that search as
the register-contract evidence; no older product's GPIO layout was inherited.

The service regions end at `0x580000`; no PMM or full-flash tail was acquired.
Do not borrow EEPROM/PMM, fabricate DSP completion, or assign a sibling board
profile merely to obtain a screen. Peripheral recovery, catalogue-consumer
recovery and an explicit erased-storage boot can proceed independently of
native mask acquisition.
