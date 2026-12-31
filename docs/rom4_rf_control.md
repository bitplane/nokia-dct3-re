# ROM4 RF control and receive maps

NSE-1 synthesizer, tuning and receive-window observations. [COBBA control](cobba_control_boundary.md) owns admitted device semantics. Calibrated samples, score-only negatives and opaque serial writes do not establish RF acquisition.

The current `check-c54x-rom4-transfers` gate uses single-engine bus-time PC
contexts `a23f/3711` for queued pairs and `a243/3716` for compare writes.
The observer checks the corresponding native PORTW opcode/operand bytes.
Older end-PC stamps in the maps below are compatibility observations, not
current issuing-instruction identities. The gate captures all 24 relevant pair
records for four complete firmware-owned chains; unrelated RF pairs retain a
complete inventory but cannot consume that capture budget. It proves 20 queued
advances, exact payloads/pointers and compare/ack causality, not RF delivery.

## NSE-1 synthesizer boundary

Nokia's NSE-1 System Module manual (03/98, pp. 3-50--51 and 3-61--63),
available as a [complete manual reproduction](https://www.scribd.com/document/74806191/41-Mobile100-Technical),
separates PLUSSA tuning from COBBA sample/control traffic. The synthesizer
bus uses SDATA, SCLK and SENA1; SCLK is 3.25 MHz and SENA1 latches the
transferred word. The startup diagram lists five 23-bit transfers: mode,
VHF reference divider, VHF N/A, UHF reference divider and UHF N/A.
The UHF PLL uses a 64/65 prescaler and 200 kHz reference/channel spacing;
the VHF PLL uses a 16/17 prescaler. The divider relation is `M = N*P + A`.

These are physical constraints, not decoded MAD2 SCU registers. In particular,
the observed DSP port-31/32 pairs are not established as these 23-bit words.
The native MCU upload and resident accumulator packing are mapped below;
physical bit order, address mapping and timed latch mechanism remain unknown.
A future tuning model must connect
an evidenced software write path to this bus rather than infer an ARFCN
from arbitrary COBBA control values. RF sample encoding remains a separate
unresolved MFI contract.

The resident destination branch `0x401a..0x402d` is byte-pinned:
`*AR2 == 0x31` sends AL to port 31 and AH to port 32, then advances
AR2 by two; the other branch stores accumulator halves in memory.
The packing helper `0x403a..0x4048` is separately byte-pinned, but its
input's physical units are not established. Fresh native zero-input
and rotating-input controls capture the selected `006d` entry alongside
AR2=`0031`, flags `0x216a=0004`, field `0x0060=0050` and
accumulator `00302813`. Port 31 receives `2813` (advanced PC `4023`),
then port 32 receives `0030` (advanced PC `4028`). Thus these two writes
are one accumulator's halves, not two independent register addresses.
Other writers use different PCs (`a23c/a240`, `370e/3712`); the port
pair is not exclusively owned by this resident helper. The bounded
observer records the first 32 writes without changing their values.
`check_tuning` validates the selected-entry pair and accumulator halves;
it does not establish PLUSSA's 23-bit layout, clock/latch timing or RF
frequency. Those require tracing the helper's inputs and programming owner.

For the captured selected entry, the byte-pinned scan caller at `0x0a84`
loads `*AR4` into A and delayed-calls `0x3ffb`, setting AR2=`0031`.
The bounded native stage capture observes entry A=`006d`,
`0x06be=0010` (bit 7 clear), `0x216a=0004` and both addend fields
`0x216b/0x216c=13a6`. The `0x3ffb` path selects `0x216b`; at
`0x400f` its B operand is `13a6`, and at `0x402e/0x403a` A is
`1413`. Flag bit 1 is clear, so the `0x4049` transform is skipped;
bit 2 selects `0x402e`, whose bit-7-clear path does not double A.
For this nonnegative branch, `0x403a..0x4048` takes quotient and
remainder at 64, packs `(quotient << 7) | remainder | (0x30 << 16)`
and leaves the quotient in `0x0060`. Here quotient `0050`, remainder
`0013` produce `00302813`, matching the returned A/B and port pair
in both fresh controls. `check_tuning_stages` checks the ordered
operands, branch flags, quotient and result; its arithmetic reference
is not a native basis test or proof of alternate signed/doubled paths.
The resident hook defaults `0x244a/0x244c` are return/NOP sequences
in the checked image. Candidate direct-call scanning finds callers
`0x099d` and `0x0a85` for `0x3ffb`, none for `0x4006`; this is
raw direct-call coverage, not closure over computed calls or patches.
The checked initial DSP data image holds zero in `0x216a..0x216c`.
Fresh zero/rotating controls observe data-space clearing writes at advanced
PC `0x0f15`, then program-overlay writes at advanced PC `0x31d7` around
0.134044 seconds: `0x216a=0004`, `0x216b=13a6`, `0x216c=13a6`.
The byte-pinned loop at `0x31d4..0x31d9` copies data through AR2 into
program space; the backend's active overlay maps those destinations to
the same data storage. Observed AR2 advances `0931,0932,0933`. A
data-space-only watch therefore misses the load-bearing upload writes.
`check_tuning_upload` requires the native copy-loop tuple before the
already-validated programming stages. The original NSE-1 v5.30 MCU image
contains the tuple at file offsets `0x095450`, `0x098694`, `0x0998a0`;
each has nearby destination word `216a`. Native MCU reads identify the
selected descriptor as CPU address `0x299894` (raw offset `0x099894`,
catalogue record 26). At `0x272122`, firmware reads its five header
halfwords `216a,1e80,011c,0130,0078`; at `0x2936f0`, it reads payload
words `000413a6` and `13a62a04` from `0x2998a0/a4` before the DSP
overlay writes. Big-endian ARM decoding identifies `0x2936f0` as the
source LDM in the copy loop, not a Thumb instruction. Other blob copies
are read later at PC `0x276e88`; those reads do not establish upload
selection. `check_tuning_blob` checks the selected header, payload,
read masks and ordering before the native upload in both fresh controls.

Static Thumb decoding at `0x2720f8..0x272142` explains the selector:
request index 2 can be remapped by `0x28dd00` to index 11 (return 2)
or 26 (return 3). It then indexes the descriptor-pointer table and copies
five halfwords to the shared header, derives the staging pointer from
descriptor offset 6, and advances the source by 12 bytes. The live
descriptor address establishes the selected record. Static decoding of
`0x28dd00..0x28dd20`, with pools `0x28ddec=0002000e` and
`0x28ddd8=00020000`, identifies its inputs as MAD2 external-status
byte `0x2000e` bit 3 and PUP GenIO byte `0x20020` bit 1. Both clear
select return 3; otherwise the status bit chooses return 1 or 2. This
names the register predicates, not their external pin functions. The values are
firmware-uploaded configuration, not a backend-invented addend. Physical
the selector's input semantics remain unresolved. The numeric physical
consistency test below does not replace the missing port-to-wire contract.

### Frequency-plan consistency

The [Nokia NSE-1 manual](https://www.scribd.com/document/74806191/41-Mobile100-Technical)
(03/98, pp. 3-48, 3-51--53) specifies a 64/65 UHF prescaler with
200 kHz reference, upper-side receive injection at 71 MHz IF and
116 MHz transmit IF. [ETSI TS 45.005, section 2, table 2-2](https://www.etsi.org/deliver/etsi_ts/145000_145099/145005/11.03.00_60/ts_145005v110300p.pdf)
gives P-GSM 900 carriers `935 + 0.2*n` MHz receive and
`890 + 0.2*n` MHz transmit for channels 1..124.

**Inference:** the recovered addend `13a6` is 5030; at 200 kHz that
is 1006 MHz. Adding selected entry 109 gives divider 5139, whose
64-based quotient/remainder are 80/19, exactly the captured packing
`00302813`. Its inferred LO is 1027.8 MHz, simultaneously equal to
channel-109 RX 956.8 MHz plus 71 MHz and TX 911.8 MHz plus 116 MHz.
Thus two independent IF relationships support a channel/divider
interpretation, rather than an arbitrary numeric coincidence.
`nse1_gsm900_tuning_consistency` checks this relation in integer Hz;
unit coverage of all 124 channels is reference arithmetic, not native
execution coverage. Cold-run summaries label it
`numeric-consistency-inference` with `wire_validated=false`.

This does not prove that the DSP pair is serialized unchanged onto
PLUSSA, decode control bits `0x30`, establish settling/readiness, or
validate sample cadence/encoding. Keep it out of the operational hardware
decoder until the port-to-wire path is evidenced. No DCS/PCS/extended-band
mapping or native acquisition follows from this bounded P-GSM result.

### Transfer boundary audit

The NSE-1 manual (pp. 3-42 and 3-51) identifies MAD2's SynthEna,
SynthClk and SynthData outputs connected to PLUSSA. It does not give
the DSP I/O register mapping or the serializer's latch/queue semantics.
The checked program-image candidate census is now regression-protected:

| DSP I/O port | Candidate reads | Candidate writes |
| --- | --- | --- |
| `30` | 0 | `0a94,30b5,4565,6976,a17c` |
| `31` | 0 | `36f7,370c,4020,a23a` |
| `32` | 0 | `36fb,3710,4025,a23e` |

All thirteen candidate writer instructions are covered by byte-pinned
sequences, including the existing `rf_slot_queue_consumption` contract.
This is coverage of the checked image, not every future upload, other
port status register or computed entry. There is no busy poll at these
three ports in that image. Do not infer that hardware has zero latency,
no queue, or no readiness signal elsewhere.

The fresh controls capture initialization write `port30=1` at advanced
PC `4567`, followed by repeated `port30=1` at `30b8`. Static sequences
also write zero at `a17c` and use an indirect data operand at `0a94`.
Port 30's meaning is still opaque: it is not established as a transfer
trigger, reset or enable. Trace caps are per port because these repeated
early writes otherwise hide the later selected-entry pair. The native
backend currently retains all three as saved latches; no physical serial
transfer or settling timer exists. The next evidence needed is the SCU
register/serializer contract or an independently captured pin transfer,
not a guessed busy bit or a replayed firmware result.

### Sibling RF documentation

The [Nokia RAE-2 service manual](https://www.scribd.com/document/969092511/nokia-9110-rae-2-1),
BS8_RF pp. 3-35..3-36, explicitly specifies the GSM channel-1..124
UHF counters as `N=INT((channel+5030)/64)` and
`A=MOD((channel+5030)/64)`, with reference divider 65. This independently
corroborates the recovered NSE-1 arithmetic; it does not validate its
physical transfer.

That board uses SUMMA, not NSE-1's PLUSSA. Its external serial protocol
places a three-bit address before register data; address 3 selects the
18-bit UHF divider. The adjacent timing diagrams describe 23-bit
transfers. These are sibling-device facts, not a license to interpret
the captured `00302813` as an unchanged NSE-1 wire frame. Neither the
external register table nor the timing diagrams map MAD2 DSP ports
`30..32` to serial launch, length, latch or completion behavior.

The bounded public-document search therefore supplies a stronger
divider interpretation, but leaves the SCU serializer contract open.
Do not invent a transfer timer or control-bit decoder from the sibling
format. Native acquisition still needs that contract and independently
supported RF sample timing/encoding.

## Software RF reference boundary

Nokia's [NSE/K-1/3 Repair Hints v2.0, 2001-06-13](https://files.elektroda.pl/44719,nokia%2B5110_5130_6110_6130_v20.html),
printed pp. 29..31, identifies the receive second IF at COBBA pins 22/23
as 13 MHz and separately checks the COBBA reference clock. These are
analogue/clock measurements, not a digital word-rate or port-`27` packing
specification. Do not derive the sample cadence from that frequency.

The [RAE-3 system manual, issue 06/01, pp. 3-37..3-38](https://www.eserviceinfo.com/preview_html.php?fileid=26922&previewid=13302)
describes COBBA_GJP receiving IF, separating/converting I/Q, and exchanging
digital RF data/control through SerialMFI, separately from audio PCM.
This later MADLinda board corroborates distinct interfaces only; it does
not establish NSE-1 COBBA variant compatibility, sample width, sign,
lane order, scaling or timing. No machine configuration follows from it.

An independent baseband waveform source is available in
[OsmoTRX's signal-processing implementation](https://github.com/osmocom/osmo-trx/blob/master/Transceiver52M/sigProcLib.cpp).
Its `modulateBurst` accepts burst bits and produces a shaped complex
GMSK signal; `generateDummyBurst` supplies a standard dummy-burst
input. The [OsmoTRX manual](https://downloads.osmocom.org/docs/osmo-trx/master/osmotrx-usermanual.pdf)
describes device-specific samples-per-symbol settings. These are
waveform references, not Nokia register or sample-packing specifications.

The software-only experiment must keep two contracts separate: generate
known baseband I/Q with an independently validated implementation, then
adapt it to the recovered Nokia sample lane/order, numeric scaling,
clock cadence and tuning selection. None of those adapter properties is
established by selecting OsmoTRX's four-sample setting. Do not transplant
reference code into the BSD driver; use independently generated fixture
data with recorded provenance and licensing. First validate the adapter
against the resident filter's reads and arithmetic, then test acquisition
with physical-interface input only. A passed energy threshold alone is
not decoded FCCH/SCH, native registration or native speech.

The NSE-1 resident scan filter is now byte-pinned in the ROM4 contract
checker. Setup `0x32f4` selects a 16-word circular history, input cursor
`0x0080`, history cursor `0x0084`, coefficient pointer `0x21a9`,
AR0 stride 2, ASM zero, and eight loop iterations. Loop
`0x330a..0x3325` performs four port-`0x27` reads per iteration and
stores two high-accumulator output words through AR3 into the
`0x1a48` intermediate area. Thus this consumer reads 32 input words
and emits 16 intermediate words per invocation. This is a software
word-consumption contract, not proof of four samples per GSM symbol,
which lane is I/Q, ADC sign extension, or continuous physical cadence.
A fresh provisioned eight-second native run captures the first two loop
entries at about 1.579 seconds with ST0=`0x1800`, ST1=`0xc900`, and
coefficient words at `0x21a9..0x21b0`:
`0387 11a3 2ad6 4000 4000 2ad6 11a3 0387`.
In the current C54x core, ST1 bit 8 (SXM) is set, bit 6 (FRCT) is clear,
and bit 9 (OVM) is clear. These are bounded live observations, not a
claim that every filter invocation uses the same arithmetic state.
ST0 read `0x181f` here until 2026-12-23. The `0x1f` was the core's own reset
value for DP, which ROM4 had not loaded by then; TI documents DP=0 at reset.
The passive `c54x_rom4_mode_observe.lua` observer reproduces this capture.
Its bounded operand census observes history reads in order
`84,85,87,86,88,89,8b,8a,8c,8d,8f,8e,80,81,83,82`
at DSP PCs `0x3310..0x3325`, followed by the next iteration's first read,
`0x21a9` at `0x3310`. (The retired core also read `0x0084` for the `MAR` at
`0x3323`, which only modifies AR4.) The coefficient reads advance through `0x21a9..0x21b0`;
these data-tap PCs are the core's advanced execution PC, not a claim
that the operand's instruction starts at that address. An expanded
coefficient probe covering `0x21a0..0x21b8` observes the same prefix,
with no ninth coefficient read. A live 32-word program capture at
`0x330a` matches the byte-pinned resident sequence; the program probe at
`0x3322` reads opcode `0xe4e9`, AR4=`0x0084` and AR5=`0x21b0` on its
first invocation (AR4=`0x0088` on the second). Do not interpret the
operand trace PC as the start of a supposed extra MAC instruction.
the census excludes the observer's own memory reads. This demonstrates
interleaved circular-history consumption in the executed core, but does
not assign physical I/Q names to either lane. The capture uses zero RF
input and is not an impulse-response or nonzero arithmetic test.
Validate a captured log with
`tools/c54x_rom4_scan_filter_check.py /path/to/error.log`. The checker
requires both bounded state captures and the exact 32-read prefix,
including coefficient values; it deliberately allows nonzero history
values so it does not encode silence as an RF-format requirement.
The diagnostic `c54x_rom4_rf_impulse.lua` supplies a single configured
word through the I/O read boundary at port `0x27`, followed by zeros.
It never writes firmware RAM, registers or messages. Its external event
starts at emulated time 1.6402 seconds (a fixture alignment, not physical
timing); the first supplied word is consumed at PC `0x330c`. Output
observation excludes earlier initialization and filter writes.
With `ROM4_RF_IMPULSE_INDEX=0`, the first 16 output words have nonzero
values only at indices 1,3,5,7: `0469 1000 0ab6 00e2`.
With index 1, the same values appear at indices 0,2,4,6 instead.
The isolated runner `run_c54x_rom4_rf_impulse.py` verifies all 32 input
positions with both `0x4000` and `0xc000` (-16384), using a fresh
generated EEPROM and independent run directory per case. All 64
eight-second cases pass against 48 captured output words, including
tails crossing an invocation boundary. For input position n, the
output starts at `2*floor(n/4) + 1 - (n mod 2)`, with stride 2.
Its four coefficients are entries `phase, phase+2, phase+4, phase+6`
of the captured table, where `phase = 1-floor((n mod 4)/2)`.
Each expected word is `((signed_input*coefficient + 0x8000) >> 16)`
modulo 65536. Thus adjacent words feed separate, oppositely ordered
output lanes, and the two tested signed amplitudes agree with rounded
fixed-point multiplication in the executed core.

Reproduce with `.venv/bin/python tools/run_c54x_rom4_rf_impulse.py
--mame mame/mame --rompath mame/roms`. This validates the numerical
firmware/core contract for impulses, not arbitrary-input linearity,
saturation, continuous sample cadence, physical ADC scaling or which
lane is I versus Q. The Lua override is a diagnostic port-input
fixture, not a shipped RF model. Those remaining physical mappings
must be explicit assumptions in any independent waveform experiment.

The downstream queue helper is not adequately described as an energy
detector. Byte-pinned `0x47e6..0x47f5` reads previous pair `(x1,y1)`
from `0x1252/1253` and current pair `(x2,y2)` from `0x1254/1255`.
It forms A=`x2*x1 + y2*y1` and B=`x2*y1 - y2*x1`, subject to the
core's multiply modes, on both TC paths.
These are adjacent-pair dot/cross products, consistent with a complex
lag correlation without identifying which physical lane is I.
TC selects history publication, not reduced arithmetic. The conditional
branch at `47ee` is delayed: both the MAS at `47f0` and MAC at `47f1`
execute before either return path. TC-set reaches the delayed return at
`47f3`, whose two MVDD delay words copy the current pair back into
`1252/1253`; TC-clear returns at `47f2` without those writes.

`tools/run_c54x_rom4_crc.py --mame mame/mame --rompath mame/roms
--rf-pairs` executes the unchanged 16-word helper in an isolated ROM
algorithm fixture. Eight bounded signed vectors, both TC states and FRCT
off/on give 32 cases and full 65440-word ordinary-RAM replays. Each case
checks the independently computed dot/cross result, T, history/current-pair
words, guards, final AR2/AR3, TC and balanced caller stack. No input or
result is injected into a handset. The vectors avoid overflow with OVM and
SMUL clear; saturation, other mode combinations, physical timing, I/Q
identity and sample cadence are not established by this fixture.

The byte-pinned result tail `0x4778..0x4797` normalizes,
squares and combines accumulated terms, then performs 15 SUBC steps
against a nonzero denominator. Accordingly the uploaded caller's
threshold comparison is a processed correlation-score boundary, not
an established raw ADC-energy or dBm threshold. Exact score units and
the caller's physical interpretation of TC remain unresolved.

## Current RF-control reproducibility boundary

A fresh `run_c54x_rom4_rf_delivery.py --repeats 1 --execution-probes` check
against binary SHA-256
`343ce4adb8736b95c587a8b1d639be520b032c77e90ed735723e04abc183de86`
does not reproduce the accepted-store result below. The execution-owned
legacy-bus zero control produces 4,888 zero scores; rotating input produces
4,888 nonzero scores, maximum
`0x0538`, and zero second-comparison/accepted-store entries. Threshold remains
`0x0574`. The strict rotating-input gate fails and is not rebanked.
The retained comparison data below therefore describes earlier captures,
not verified acceptance on this executable. Further comparison needs matched
capture provenance or independently supported RF input; do not increase input
amplitude or lower the acceptance threshold to make this diagnostic pass.
The RF delivery runner writes `inputs.json` before launching any case and
per-case `invocation.json` before emulation: binary/observer/generator/loose-ROM
hashes, explicit missing inputs, command and generated EEPROM hash survive a
failed gate. Source revision alone is not treated as executable provenance.
Both controls currently consume 991,360 input words and independently pass
startup/scan consumption, first response delivery (`1390`, object `101438`,
body `006d`), request correlation and channel-109 numerical tuning consistency.
Neither has an accepted score. The zero case passes its control conditions;
the rotating case fails only score acceptance. This is not physical RF input,
successful acquisition or registered-network evidence.

Passing isolated CPU and codec fixtures neither proves every RF
operand/pipeline context nor establishes a physical RF adapter.
The retained MADos reference provides matching NHM-5 upload payloads and MCU
interface definitions, not a measured NSE-1 receive-word stream. The parallel
RF contract in the NSE-1 manual and the separate 1 MHz/8 kHz PCM contract
must not be conflated: neither the PCM rate nor the twelve-bit parallel bus
width fixes port-`0x27` sample packing or timing.

An evidence-backed receiver fixture still needs these independently justified
properties before its success or failure can diagnose acquisition:

| Boundary | Required evidence |
| --- | --- |
| Word representation | Signed/offset encoding, significant bits, alignment and lane order at DSP port `27`. |
| Production | Sample cadence and retention/backpressure across reads and receive-window transitions. |
| Tuning | Selected channel/frequency and the relationship between sampled waveform and SCU programming. |
| Waveform | Independent FCCH/SCH or other known GSM input with generator and adapter provenance. |

The existing impulse and mathematical rotating-input diagnostics qualify
software consumption and arithmetic only. They do not fill these physical
contracts. Neither a continuously supplied tone nor an accepted score alone
is a native GSM decode. A new waveform experiment may declare explicit
adapter hypotheses, but must not promote them to product configuration merely
because a threshold is crossed.

The MCU response header belongs to `STRH r0,[r4]` (`8020`) at `26be4a`,
not the preceding literal load at `26be48`. The observer pins that opcode
before installing its write tap, and the checker requires the store-owned PC,
upper-halfword `1390` write, correlated post and subsequent task-10 receipt
in order. Both fresh controls reproduce this chain; a missing observation at
the adjacent load is not evidence that native response delivery stopped.

The runner writes schema-2 `result.json` per case and `summary.json` even
when a checker fails. Observed values and independently evaluated boundaries
remain visible alongside named failures; a decoded summary is not score
acceptance. Failed cases cannot make the overall exit status green. Binary,
observer, generator and actual ROM identities remain in `inputs.json`, with
the per-case command and generated storage identity in `invocation.json`.

### Frontend observation boundary

The RF runner accepts three live compositions, all on the single stage-owned
engine: `nse1nc` (the former ordinary `noki5110`) and `nse1pipe` (standard SWWSR) and `nse1plg` (legacy
SWWSR). The parser still recognizes archived `nse1astd` (atomic/standard)
captures, but that machine and the atomic engine are retired, and the
`noki5110` atomic/legacy results below predate the change. Each has isolated own
NVRAM, recorded frontend/bus metadata and a unique observed machine header.
The final DSP illegal flag is independently checked: a normal MAME exit does
not prove that the CPU continued executing. These choices do not identify the
fitted Lead bus dialect.

`nse1pipe` zero and rotating-input controls each consume 991,360 RF words
over 60 emulated seconds and finish with the illegal flag clear after the
independently qualified MVDM-to-T/TRN extension. The original staged stop at
`47f6` was `720e 06be`, a transfer from data `06be` to T; it was a CPU
coverage boundary, not an RF-input verdict.

The Lua program-read probes are not instruction-entry probes on staged
execution: prefetch can sample a different live accumulator and can count
unretired instructions. Their staged score values are explicitly rejected.
`--execution-probes` instead selects `c54x_rom4_rf_execute.lua`; this is
automatic for staged machines. Read-only debugger breakpoints at `0ad1`,
`0add` and `0ae4` capture the score input, second-comparison entry and
accepted-store entry. The DSP is explicitly the debugger's visible CPU:
otherwise `a` can parse as hexadecimal 10 rather than the DSP accumulator.
The observer never writes firmware registers or RAM.

The execution parser requires a unique probe marker, complete source summary
and ordered result/second/store records. It derives score counts and maxima
from those entries, not fetch snapshots; the shared summary contributes only
the mathematical input mode and actual port-read count. It preserves the same
zero/DC negative control and strict rotating-input criterion. Instruction-entry
observation is not proof that a store subsequently completed or that a physical
signal was acquired.

The matched comparison below used `--machine noki5110 --execution-probes`,
`--machine nse1astd --execution-probes` and `--machine nse1pipe`, each with
`--repeats 1`, before the atomic engine was retired; `nse1astd` cannot be
rerun.
Recorded binary, observer, generator and loose-ROM hashes are identical; only
the machine/frontend/bus profile differs. Each case consumes 991,360 input words
over 60 emulated seconds and ends with the illegal flag clear.

| Input | Legacy atomic entries | Standard atomic entries | Standard staged entries | Every observed score | Second/store entries |
| --- | ---: | ---: | ---: | --- | --- |
| Zero | 4,888 | 4,887 | 4,885 | `0000` | 0 / 0 |
| Rotating | 4,888 | 4,887 | 4,885 | `0538` | 0 / 0 |

Thus the staged zero-score anomaly from fetch snapshots is excluded, and the
rotating stimulus remains below `0574` across all three compositions. The entry-count
difference is not hidden or treated as timing parity. The rotating score gate
still fails. This establishes neither a valid physical stimulus nor acquisition.

The same execution observer protects three additional boundaries:

| Probe | Checked contract |
| --- | --- |
| `37ce` / `3807` | Capture native type `008a`, its two-byte body and the producer/consumer cursors at execution entry. Require a coherent two-word ring advance, ordered MCU consumption, store-owned `1390` header, correlated task-10 post and receipt. |
| `3ffb` / `400f` / `402e` / `403a` / `4048` | Check selected-entry addition and packing against the same independent numeric model as the atomic fixture. Require the actual program-space upload before these entries, then the corresponding port-31/32 values after the result. I/O callback PCs are context, not opcode owners. |
| `330a` / `3310` / `3316` / `331c` | Require the first 64 execution entries in the exact four-instruction order, with live program words `74d6 0027` at each site. A debugger-only counter bounds observation; no firmware state is changed. |

Execution records have no synthetic timestamps. Their log order establishes
causal sequence; actual MCU/upload/I/O timestamps retain their own monotonicity
checks. The filter result is explicitly an executed-input-instruction count,
not the earlier bus-read timing measurement or proof of ADC cadence. Legacy
atomic fetch-based checks remain separate and unchanged in scope. Missing
markers, incomplete groups, wrong payload/cursor identity, changed arithmetic
or port order invalidate the corresponding execution check.

All three boundaries pass in the full matched atomic/staged controls, for both
zero and rotating input. Native `008a/006d` reaches MCU object `101438` as
status `1390`; selected-entry packing yields `00302813` and the channel-109
numeric consistency check passes. The staged delivery/tuning failures from
fetch-based snapshots therefore do not demonstrate missing firmware activity.
This is a correlated scan-response transport contract, not accepted RF data or
laboratory registration through native DSP execution.

Other broad caller/request snapshots remain diagnostic. Neither these transport
observations, score agreement nor matched SWWSR selections establishes physical
sample packing, synthesizer-wire serialization or the fitted bus dialect.
`--seconds` permits short development probes, but does not relax the score or
completeness checks; the matched comparison above uses the default 60 seconds.

The retained arithmetic audit used binary SHA-256
`67575b98a9ba96d7aa61ef3875fe5e677b9ab455ef990d6cf2bf3595896d8765`.
A minimal-observer control from `ee56297f`, without delivery/tuning taps,
also produced 991360 reads, 4889 nonzero scores, maximum `0x0538` and zero
accepted stores. That rules out the added observation layer on that binary,
not all executable/configuration differences. The operand-level proofs below
belong to that retained capture; they do not assert that every present
instruction operand is unchanged.

That arithmetic-audit executable passes all 64 signed RF-filter impulse controls after
correcting fixture alignment. The previous fixed `1.6402`-second onset selected
port reads at `0x33cb/0x33d1/0x33d7/0x33dd`, not the filter under test, and
failed its unchanged input-PC check. The fixture now waits for the first filter
read at `0x330c` after that minimum time. All 32 positions at both `+16384`
and `-16384` match the existing coefficient, lane and rounding expectations.
This validates the isolated filter contract on that executable, not the
continuous correlation score, physical RF timing or acquisition.

Retained passive taps localize the rotating-input arithmetic.
The first eight entries at `0x4778` have `A=0x0d047a80`, `B=0`,
`ST1=0x6103`; at `0x478a` the scratch denominator at data `0x0060`
is `0x0a90` and both accumulators are zero. At `0x4791`, `A=0x6e40`
and `B=0`; at `0x4796`, `A=0x800538`, before the returned low-word
score becomes `0x0538`. Independent integer checks below reproduce that
captured path through normalization; it is not an outstanding instruction
defect or grounds for changing divisor, scaling or threshold.

The captured division tail is independently consistent: at `0x4791`,
`ADD B,A` leaves `A=0x6e40`, and `SFTA A,8` supplies numerator `0x6e4000`.
For the following 15 `SUBC` iterations, unsigned integer division gives
`divmod(0x6e4000, 2*0x0a90) = (0x0538, 0x0100)`; remainder shifted by 15
plus quotient is exactly the observed accumulator `0x800538`.
`test_c54x_rom4_rf_division.py` pins this calculation without reproducing the
core's iterative implementation. This checks the captured unsigned division
domain only, not all SUBC signed/status semantics or the upstream
correlation/normalization calculation. The current discrepancy is therefore
not evidence of a wrong quotient for these captured operands.

Instruction-boundary captures likewise reproduce the normalization arithmetic
independently for these operands. `EXP` selects exponent 3 for incoming
`A=0x0d047a80`; normalization followed by right shift 9 yields high word 52,
whose square is `0x0a90`. The signed double-word loaded at `0x478a` is
`-0x14fc0440`; the same normalization and right shift yield high word -84,
whose square is `0x1b90`. The following shifts by 2 and 8 supply numerator
`0x6e4000`. The independent signed-integer test pins this complete captured
arithmetic chain. No mismatch is established within normalization for these
inputs; the incoming correlation accumulators and their lifecycle are the
next boundary to audit. This does not validate all status/saturation cases.

The first correlation input is accounted for by 17 observed returns at
`0x47f2` before the first `0x4778` entry. Each returns `A=-0x13c0040`,
`B=0`; their sum is exactly `-0x14fc0440`. Across the first 32 captured
calls, data `0x1254/0x1255` remains `0x09e0/0x0ec8`, and
`0x09e0^2 + 0x0ec8^2 = 0x13c0040`. This numerical identity does not establish
the helper's general dot/cross semantics. A subsequent data-bus capture
does establish its operands for this case: reads are `1254=09e0`,
`1253=f138`, `1252=f620`, `1255=0ec8`, `1252=f620`, `1253=f138`.
The signed stored pairs are therefore `(-2528,-3784)` and `(2528,3784)`;
their dot product is exactly `-0x13c0040`, and cross product zero.
The first 17 calls use the same six reads, with no writes by this helper
in the observed TC-clear branch. These products are independently pinned in
the arithmetic test. The producers are active: initialization writes the four
words at observed PCs `0x4725..0x4728` at 1.737134 seconds; repeated writes
at `0x4752/0x4753/0x4756/0x4757` begin at 1.741749 seconds and republish
the same four values approximately every 4.616 ms (first eight updates
captured). Earlier filter-path writes at `0x33e5/0x33e7` populate these words,
and reset clears occur at `0x0f15/0x3074`. Thus this case is not a stalled
history update. Source-buffer selection and its relationship to the synthetic
input phase remain to be audited; the advancing outer cursor alone is not
proof that each call consumes a different pair. No multiply/addressing defect
is demonstrated by this captured case. These PCs are values observed during
bus writes, not independently recovered instruction-start labels.

Source-bus tracing confirms distinct queue addresses: initialization reads
`0x1a00..0x1a03`; the next 17 four-word groups advance from
`0x1a04..0x1a07` through `0x1a44..0x1a47`. Each group contains
`f620 f138 09e0 0ec8`. The consumer waits on producer/consumer pointers
`0x06b7/0x06b8` between groups. A stuck source cursor is therefore excluded
for this first window. The repeated values originate in queue contents;
the next audit is the producers of those contents and their input phase,
not changing the helper's indirect-address arithmetic.

The queue producer publishes the four-word groups at observed PCs
`0x3338/0x3339/0x3342/0x3343`. In the first complete correlation window,
input-read counts advance from 10976 through 11520 in steps of 32, one group
per approximately 4.615385 ms. The diagnostic tone has period 32 words, so
each block sees the same stimulus phase. Repeated queue values are consistent
with that periodic input, not evidence of a stuck producer. After this window,
the distinct `0x335d/0x335e` producer publishes zero pairs. Keep these
lifecycles separate when tracing the historical score discrepancy; this does
not establish the port's physical sample cadence or the old capture's validity.

The first window's two totals have different, observed accumulation contracts.
At `0x4734/0x4735`, the firmware seeds data `0x124e/0x124f` from the
double-word energy queue at `0x1a80/0x1a81`, value `0x00b92340`.
The block with `BRC=0x0010` then makes 17 adjacent-pair comparisons. Each
adds `-0x13c0040` to the correlation at `0x124a/0x124b` and reads one
further energy double word, advancing `0x1a82..0x1aa3`. Thus the entry to
`0x4778` is exactly `18*0x00b92340 = 0x0d047a80`, while the correlation
is `17*(-0x13c0040) = -0x14fc0440`. The native energy producer publishes
`0x00b9/0x2340` at observed bus-write PC `0x3374`. Its value is not the
squared magnitude of the stored correlation pair. The independent integer
test pins both totals; unequal counts alone are not a repeat defect.
These are bounded read-only observations on the same synthetic rotating
input, not an RF-format claim. The next numerical boundary is the energy
producer around `0x3374` and how it derives its term from filter outputs;
do not replace the separate energy stream with pair magnitude by assumption.

The captured energy producer is also numerically accounted for. In the
TC-clear filter path, `0x3369` primes A with the difference at `0x1a57`
against reference `0x06d2`; the `SQDST` block at `0x336a/0x336b`, with
`BRC=3`, executes eight squares. Its sampled differences in square order
are `-340,-1708,-1448,-968,-1708,340,-968,1448`, from filtered words
`0x1a57..0x1a50`, with both reference words `0x06d2/0x06d3` zero.
Their squared sum is exactly `0x00b92340`. A ninth read at `0x1a4f`
supplies difference 340, leaving A=`0x01540000`; it is not included in
that B sum. This follows the previous-A operation specified by TI
SPRU172C, SQDST (4-160), not a missing final square inferred from read
count. `test_c54x_rom4_rf_division.py` independently pins all eight
partial sums and the remaining A value. FRCT and OVM are clear in this
capture; this does not validate their general status/overflow behavior.
No mismatch has been established from these filter outputs through energy,
correlation accumulation and normalization for the captured first window.
The historical accepted-tone result remains unreproduced; it is not an
oracle for modifying this numerically consistent path or for declaring
physical RF acquisition. Further comparison needs matched executable/input
provenance or independently supported RF sample-format evidence.

`make check-c54x-rom4-fr-decoder` and
`make check-c54x-rom4-fr-decoder-staged` independently pass 32 acquired-ROM
decoder frames: 5,120 PCM samples match the reference exactly on atomic and
staged CPUs. Inputs cover silence, impulses, alternating signed samples and
deterministic pseudorandom PCM encoded by the independent codec. Each native
frame is replayed from its prepared input/history snapshot, comparing all
65,440 ordinary RAM words without advancing the reference twice. The staged
`fr-decoder` BIOS loads the same program/DROM and checks the decoder
entry words. This is isolated decoder acceptance, not handset RF acquisition,
a fitted codec clock or end-to-end speech.

The original native clear sequence is `RPTZ A,#0027; MVMD AL,122e` at
`84d5..84d8`. RPTZ must clear A before the first AL sample, not merely before
the move retires (SPRU172C 4-150). Matched frame-8 traces had identical entry
registers, all ordinary RAM and 9,884 executed instructions; their first
different write was `122e`, atomic `0` versus staged `5`. Sampling after the
older RPTZ clear fixes the PCM differences without changing arithmetic or
clamping outputs. The `mvmd-rptz` matrix checks matching/opposite clears;
ordinary ALU producer latency is unchanged. MMRs `08/0b` are AL/BL.

The decoder also covers the qualified RPTBD delay T load at `8527` and
delayed forward exit at `84c2`. Their independent instruction matrices are
documented in [ROM4 DSP loader](rom4_dsp_loader.md). Other MMR sources,
mapped destinations and general interrupt compositions are not inferred
from successful decoder execution.

`tools/run_c54x_rom4_crc.py --fr-decoder --trace-fr`
retains frame-8 entry RAM/registers and execution-owned instruction/data traces.
Only CPU-executing data accesses are logged; comparison/replay reads and
debugger peeks are excluded. Trace PC contexts are not operand-owner labels.
Tracing preserves the same strict PCM/replay criteria and does not turn a
diagnostic capture into acceptance.

`check-c54x-rom4-fr-encoder-staged` validates the transmit direction on the
staged frontend; `check-c54x-rom4-fr-encoder` remains its atomic control.
`fr-encoder` loads the acquired program/DROM and verifies its entry words
before running reset, preprocessing and encoding. Both frontends match all
2,432 parameters over 32 frames: eight each of silence, impulse, alternating
and deterministic random PCM. Preprocessing histories match independently.
Every frame replays from its pre-preprocessing checkpoint and reproduces all
65,440 ordinary RAM words, with the independent reference advancing once.
The eight native PCM-mute cases also pass, including buffer guards.
Adding `--trace-fr` captures frame-0 encoding entry RAM/registers and the
execution-owned instruction/data stream without weakening parameter or replay
checks; it does not yet capture the frame-8 instruction stream.
Instruction, repeat and delay-load qualifications live in the
[ROM4 DSP loader contract](rom4_dsp_loader.md). This is bounded isolated FR
algorithm acceptance, not a handset PCM stream, fitted codec clock, native
RF acquisition or end-to-end call. Broader frontend/bus parity remains open.

## RF receive observation contract

The present port-`27` receive implementation calls
`nokia_cobba_device::rf_receive_sample()` synchronously for every DSP
read with side effects enabled. COBBA increments a saved observation counter
and invokes its external callback; there is no independently clocked RF receive FIFO,
sample-ready transition or overrun behavior. Consequently, read counts
per second measure this execution's consumption, not a recovered ADC
sample rate. A waveform fixture indexed by reads alone cannot establish
physical cadence, even when the filter arithmetic and score checks pass.
Side-effect-disabled debugger reads instead return the saved last-consumed
word (zero before the first sample or after reset), without calling the
source, advancing its count or spending the backend's RF trace budget.
This observation value is not a hardware sample-ready latch or FIFO.
The actual-backend fixture checks eight peeks around three ordinary reads,
save/load and reset against a counted source. The fixture source cursor is
itself saved; this does not automatically serialize arbitrary external
callback providers. Its separate mandatory result is
`C54x native backend RF observation: PASS` with `physical_rf_claim=0`.
The backend gate, native mixed/full-scale filter controls, native tone and
save-state gates, and default 3210 structural gate pass with this behavior.
The next timing audit must distinguish the firmware's frame/slot pacing
from a peripheral sampling clock before adding either buffering or a
GSM waveform adapter. Codec serial PCM timing is a separate bus contract
and must not be reused for RF samples.

The current 30-second zero-input gate attributes all 648,032 reads to
sixteen instruction sites in four resident families. The static census
requires the complete port-27 reader set and each `PORTR` destination;
runtime attribution additionally requires XPC zero and the corresponding
advanced PCs (instruction address plus two). This covers the acquired
resident image and this execution, not unseen uploaded/computed readers.

The byte-pinned INT0 entry first loads `00aa` into AR2 and tests it with
`BANZ` at `322a`, before consulting mode `00ac`. A nonzero value selects
the circular-history fill at `32c5`; the delayed return commits the updated
counter through `32db`. With zero holdoff, mode 1 selects the scan filter,
mode 2 selects the capture filter, and the other observed modes select
the initial filter. Every read in the full census must match this priority
order using passively observed `00aa != 0` and `00ac`; these words never
drive a model clock or interrupt. All 242,144 unfiltered-history reads have
nonzero holdoff and all other reads have zero holdoff in this execution.

The entry's I/O operation is the existing port-`21` read/mask/write-back,
not a newly decoded receive-ready discriminator. The external reference's
decimal `pa33` denotes this same hexadecimal `0x21`; the resident immediate
port census has no `0x33` accesses. Do not create a second status register
from that notation. Nokia's
[NSE-3 manual, p. 3-32](https://www.manualshelf.com/manual/nokia/6110/5-user-guide-english/page-32.html)
independently documents a data-available strobe on the parallel interface
and a separate PCM clock/frame interface. It does not map that strobe to
a DSP port or interrupt vector. The consumer dispatch therefore does not
identify a physical receive-ready producer or justify a 32-quarter-symbol
interrupt period by itself.

| Family | Instruction starts | Reads | Reads with port-3 bit 0 clear |
| --- | --- | ---: | ---: |
| Initial filter | `3249,324f,3255,325b` | 372,160 | 81,920 |
| Unfiltered circular history | `32cd,32d0,32d3,32d6` | 242,144 | 0 |
| Scan filter | `330a,3310,3316,331c` | 32,768 | 32,064 |
| Capture filter | `33c9,33cf,33d5,33db` | 960 | 160 |

The passive observer latches port-3 writes, observes ordinary mode RAM
and the holdoff predicate, and counts every input read. It does not read I/O to obtain a control
value or feed mode RAM back into the emulator. Its 64 buckets preserve
raw mode/control values and first/last timestamps. All four instructions
within each family must have identical mode/control/count partitions;
histogram totals must equal the independent backend read count. The
checker rejects unclassified pages/sites, missing or duplicated buckets,
partial runs and changed family/control-clear totals. Its JSON report
retains the mode/control partitions without assigning application names.

In particular, 114,144 reads occur with bit 0 clear. Capture-filter reads
under control `0104` continue in the observed 1.682--1.700 s interval;
scan-filter reads under control zero continue from about 1.820 to 6.436 s.
Suppressing all INT0 delivery or sample reads with that bit alone would
remove these observed paths under the current frame-clock model. This is
not independent proof that physical hardware produces fresh post-clear
samples: the frame model, FIFO draining and stale/empty reads remain open.
Do not promote a universal gate from this emulator-only observation.
The external emulator's faster receive-block schedule remains a hypothesis
for a distinct hardware source, not a license to read firmware mode RAM
to choose an interrupt period. A FIFO/ADC-ready producer and its clock
must be established separately from the already modeled frame-wrap source.

`make check-c54x-rom4-processing KEEP_NATIVE_EVIDENCE=1` retains the
fresh own-profile run and `rf_consumers.json`; omit the retention option
for normal disposable acceptance runs. The consumer checker also accepts
`--program`, `--log` and `--output` for independently retained captures.
No physical sample rate, I/Q lane, scaling or acquisition follows from
this census. The bounded cadence observations below are earlier controls,
not replacements for this full-run ownership accounting.

The cold zero and tone controls independently capture the first 64
port-`27` reads at advanced PCs `324b,3251,3257,325d`. Each initial
32-word group spans approximately 4.788 microseconds, with group starts
4.615385 milliseconds apart. Adjacent reads within the groups are as
close as 115.384 ns; counter snapshots advance from 1 through 6 and
restart for the next group. This establishes early burst consumption
under the current frame-counter model, not uniformly clocked ADC
sampling. It does not characterize the later `330a` scan-filter loop.
The two stimuli produce identical timing for this bounded initial window.
`c54x_rom4_rf_consumption_check.py` requires exactly 64 consecutive
observations and non-regressing timestamps; the isolated cold runner
records their measured span, gaps, PCs and counter values separately
from the score and delivery results. Its summary explicitly denies a
physical sample-rate claim.

The separately bounded scan window starts at 1.640203134550 seconds in
both fresh controls and captures advanced PCs `330c,3312,3318,331e`.
Its first two 32-word groups are again frame-spaced bursts, with minimum
adjacent gap about 115.384 ns. Across all 64 reads the zero stimulus spans
4.619480769 ms and the tone spans 4.619557692 ms; their largest gaps are
4.611250000 ms and 4.611326923 ms respectively. The roughly 77 ns
difference is an observed execution-timing difference, not a changed
physical ADC clock. Counter snapshots again range from 1 through 6.
The checker requires the exact repeating advanced-PC sequence
`330c,3312,3318,331e`, separately from startup. Each 32-word scan group
spans about 4.115385 microseconds; the start intervals are
4.615365384 ms (zero) and 4.615442307 ms (tone). The cold-run summary
retains group spans and start intervals rather than inferring a sampling
rate from aggregate reads. These
captures constrain consumption scheduling but do not select a receive
buffer depth, latch policy, lane order or sample-production clock.
Do not connect read-indexed tone/GMSK data as an operational RF source
merely because both windows are frame-paced.

## NSE-1 laboratory receive transport

The no-cell composition (`nse1nc`; until 2026-12-04 the ordinary
`noki5110`, which is now the `nse1ap5` lab composition) raises INT0 only from compare timers,
roughly 2.4 times per TDMA frame. A passive census
(`tools/c54x_rom4_rf_cadence_observe.lua`, 60 s, fresh profile) shows every
INT0 drains exactly 32 port-`27` words within 3–6 µs in every `00ac` mode.
That delivers about 16 complex samples per frame, far below one normal burst,
so no sample representation can acquire a cell in that composition.

ROM4 writes the same receive controls as the ROM6 laboratory: port 3 = `0105`
(bit 0 set) and port `21` = `0c82` (bit 10 set, bit 12 clear). The research
machines `nse1ad0`, `nse1adc` and `nse1afs` attach the unchanged ROM6
`nokia_mfi_rx` transport (13 MHz / 12 words, 32-word data-available blocks)
and lab ADC source to the 5110. They do not alter the production machine.

Observed in 60-second fresh-profile runs:

| Machine | Transport | DSP publications |
| --- | --- | --- |
| `nse1ad0` (silent) | Window-gated; no overrun/underrun | `008b` RSSI with every entry `ff7c` |
| `nse1afs` (FCCH + SCH, BSIC 42) | Same | Varied `008b` RSSI; new mode `00ac=000a`; twelve `0080` reports in triplets about 46 ms apart; four port-`38` reads |

The latest `0080` triplets carry self-consistent words such as
`0034,0000,0001,0001,...`, `003e,000a,000b,0001,...`,
`0048,0014,0015,0001,...`: FCCH frames 0/10/20 and SCH frames 1/11/21 of
the generated multiframe, with the fourth word 1. Earlier triplets have that
word 0 and inconsistent offsets. This is a provisional field reading, not a
decoded consumer contract. It establishes native FCCH detection and frame
alignment from the laboratory waveform, but not SCH decoding.

### Port-9 capture start and native SCH decode

Before each SCH window ROM4 programs port `0a`=`117e`, port `09`=`1221` and
port `2b`=`02a8`, then sets port 3 bit 0, the same ordering as ROM6. `nse1afs`
starts sampling at the port-3 write. `nse1cp9` instead uses the existing ROM6
port-9 compare-start hypothesis (without the ROM6 block-request latch). The
waveform, source epoch and transport are otherwise unchanged.

That path first exposed two C54x composition gaps, now admitted with focused
sections: absolute DST in BD delay words (`0b9c`) and a delayed TC exit whose
delay words end at REA (`0bee` in block `0bd8..0bf1`); see
[the CPU contracts](c54x_execution_contracts.md). With both, a fresh 60-second
`nse1cp9` run publishes 14-word received-block reports such as
`502a 0100 0236 006d ...` from 2.614 s: class `50`, **BSIC `2a` (42)**, error
1, **FN `000236` (566)**, list entry `006d`. The generator's frame number is
absolute reference time / 60,000 ticks; 2.614 s is frame 566. Later reports
advance FN by exactly 51. The DSP has therefore recovered the encoded BSIC
and FN through its own SCH Viterbi/CRC path, which establishes the laboratory
sample representation (I/Q at two complex samples per symbol) by decode, not
by hardware measurement. The MCU then requests BCCH blocks each multiframe;
they report error 1 because this source carries no BCCH. Port-9 capture start,
physical MFI timing, RF tuning and the zero-epoch source remain laboratory
assumptions. `nse1afs` is unchanged by the CPU admissions.

### Native SI decoding and random access

`nse1sp9` adds the existing ROM6 full-broadcast source (SI1–SI4 for the
laboratory cell ARFCN 35/BSIC 42 on the standard BCCH schedule) to `nse1cp9`.
In a fresh 60-second run the native DSP publishes class-`50` blocks with
error `00` whose 23 octets equal the generated SI4, SI2, SI3 and SI1 between
2.61 and 3.79 s; the BCCH fire code makes this a strong representation check.
The MCU then proceeds as for idle-mode access: a failed class-`60` CCCH read
(4.28 s), pairs of type-`84` reports (the RA_INFO family in the established
HLE grammar) at 17.95/18.22, 24.09/24.35 s, each followed by a failed
class-`60` read, then periodic serving measurements every 0.94 s (204
frames). The source carries no AGCH, so no Immediate Assignment can follow.
LCD frames at 3/20/45/59 s are pixel-identical to the SCH-only `nse1cp9`
control: no service presentation. Native uplink burst content, transmit
timing, AGCH/SDCCH response and Location Updating remain open; the ROM6
`npe3ap5` raw-AGCH responder is the existing reference for that step.

### Native uplink and Location Updating

ROM4 uses the ROM6 transmit grammar unchanged: port `21` bits 9–11 frame a
load (`0a00`) and commit (`0600`) of exactly 15 twelve-bit port-`27` words,
and ports 5–8 receive the release compares. `nse1tp5` releases at the port-5
compare; its four access bursts decode through `gsm::rach::decode_p27` with
BSIC 42 to RA `0d/00/07/07`, all in the `000xxxxx` location-updating cause
range.

`nse1ap5` adds the existing ROM6 raw-AGCH laboratory BTS (`nse1_raw_bts`
inputs share `dct3_lab_bts` with `npe3_raw_bts`). A fresh run completes the
whole dialogue through the native DSP in both directions:

| Frame | Direction | Content |
| --- | --- | --- |
| 3028 | uplink | access burst, RA `0d` |
| 3066 | downlink | Immediate Assignment, SDCCH/4 |
| 3097 | uplink | SABM + MM Location Updating Request (`05 08`, IMSI) |
| 3133 | downlink | UA echoing the request |
| 3184 | downlink | Location Updating Accept, LAI `00f110`/`0001` |
| 3199 | uplink | RR acknowledging the Accept |
| 3235 | downlink | Channel Release |
| 3250/3301 | uplink | RR, DISC |
| 3337 | downlink | UA |

Every uplink block decodes with an exact code. A repeated 30-second run
reproduces the same frames (measured before the tuned carrier below). The
59-second LCD shows operator `DCT3 LAB` and full signal bars; the `nse1sp9`
control without the responder shows neither.
This is laboratory registration through native ROM4 code, not promotion of
the normal machine: port-9 capture, port-5 release, the zero-epoch source,
MFI timing and the tuning decode below remain laboratory assumptions.

`make verify-5110-lab-registration` protects the result on the tuned carrier
(22 seconds, staged CPU, `tools/run_rom4_lab_registration.py nse1ap5`).
`tools/rom4_lab_registration_check.py` requires one location-updating access
burst answered by Immediate Assignment, a SABM carrying the MM Location
Updating Request, the UA, Accept, Release and closing UA each bound to the
uplink block that caused it, every uplink decoded with an exact code, strictly
increasing frames, a single power-on DSP reset cycle (no MCU restart), no
illegal DSP execution, and the final LCD frame (operator `DCT3 LAB`, full bars,
`Menu`). The uplink contents are the BTS's decode of the native port-27 bits;
unlike the ROM6 checks, it does not yet bind each downlink to a native DSP
ring publication.

### Native incoming call

The laboratory BTS options already used on the 6210 also drive the 5110. After
Location Updating the BTS knows the IMSI from the air request; its page input
(`npe3_bts_page_input.lua`, now admitted on `nse1ap5` from 18 s) pages it on
PCH. With SETUP, call-control RR, clearing and SACCH enabled (`LAB_BTS` bits
4, 16, 32, 64), a page at 20 s gives:

| Frame | Direction | Content |
| --- | --- | --- |
| 4341 | downlink | Paging Request, IMSI |
| 4456 | uplink | access burst, RA `17` (answer to paging) |
| 4494 | downlink | Immediate Assignment |
| 4525 | uplink | SABM + RR Paging Response (`06 27`, IMSI) |
| 4612 | downlink | SETUP from `5551234` |
| 4678 | uplink | CALL CONFIRMED (`83 08`) |
| 4729 | uplink | ALERTING; the LCD shows `5551234 calling` / `Answer` |
| 5035 | uplink | CONNECT, after the physical Answer softkey at 23 s; LCD `Call 1` / `End` |
| 5953 | uplink | DISCONNECT, normal clearing, after End at 27.2 s |
| 5989 | downlink | RELEASE |
| 6055 | uplink | RELEASE COMPLETE |
| 6091 | downlink | Channel Release |
| 6157/6193 | up/down | DISC / UA |

The phone then returns to the `DCT3 LAB` idle frame. Every uplink decodes with
an exact code and the DSP is not restarted. `make verify-5110-lab-incoming-call`
(`run_rom4_lab_registration.py nse1ap5 --incoming-call`) checks the dialogue
binding and order and the ringing, connected and idle LCD frames. The run is
deterministic.

The whole call stays on SDCCH; the lab does not send CONNECT ACKNOWLEDGE.

### Traffic channel

With traffic assignment (bit 8) the BTS sends an Assignment Command to TCH/F
on timeslot 1 (TSC 2) after CALL CONFIRMED and serves that channel:

- **Downlink.** `nokia_rf_lab::traffic_channel` (`nokia_rf_lab_tch.h`) fills
  timeslot 1 from frame 4719, the first block boundary after the command.
  TS 45.002 table 1 puts timeslot 1's SACCH in frame 25 of each 26-frame
  multiframe and its idle frame in 12. The SACCH alternates SI5 and SI6 per
  104-frame block. FACCH blocks steal traffic blocks through the diagonal
  interleaver. The idle frame carries the dummy burst.
- **Uplink.** A release in the fifth timeslot of a frame is timeslot 1's
  uplink. `decode_p27_traffic` keeps the stealing flags, which are clear on
  speech. The SDCCH path, `decode_p27`, still requires both flags.
- **FACCH link.** The lab is the network side of LAPDm:
  - SABM → UA.
  - Each I-frame is acknowledged by an RR response (C/R 0, F echoing P), or
    by the network I-frame it causes: CONNECT → CONNECT ACKNOWLEDGE,
    DISCONNECT → RELEASE, RELEASE COMPLETE → Channel Release.
  - DISC → UA.
  - Unacknowledged network I-frames are resent after 40 frames (T200) or on
    REJ.
- **Speech.** With bit `0x800` every traffic block not stolen for FACCH
  carries a GSM 06.10 1 kHz tone (about -12 dBFS). While the channel runs,
  the lab also stands in for COBBA's 8 kHz PCM frame strobe on the DSP
  serial port. Earpiece words go to COBBA's earpiece output, and the
  microphone carries a 500 Hz tone at the same level. The lab decodes the
  phone's uplink speech blocks with the same codec.

`make verify-5110-lab-traffic-call` (`run_rom4_lab_registration.py nse1ap5
--traffic-channel`) runs the paged call with bits 4, 8, 16, 32, 64 and
`0x800`:

| Frame | Direction | Content |
| --- | --- | --- |
| 4714 | downlink (SDCCH) | Assignment Command, TCH/F timeslot 1, full-rate speech |
| 4732 | uplink (FACCH) | SABM; the lab answers UA |
| 4753 | uplink (FACCH) | RR ASSIGNMENT COMPLETE |
| 4771 | uplink (FACCH) | ALERTING; the LCD shows `5551234 calling` |
| 5000 | uplink (FACCH) | CONNECT after Answer at 23 s; CONNECT ACKNOWLEDGE; LCD `Call 1` |
| 5915 | uplink (FACCH) | DISCONNECT after End; the lab sends RELEASE |
| 5936 | uplink (FACCH) | RELEASE COMPLETE; the lab sends Channel Release |
| 5954 | uplink (FACCH) | DISC; the lab answers UA |

Twelve SACCH Measurement Reports decode exactly on the way; every one after
the first reports RXQUAL 0. The phone then returns to the `DCT3 LAB` idle
frame and camps on timeslot 0 again. The gate binds each network reply to
the first uplink it answers. It also requires every FACCH uplink to decode
exactly and at least four Measurement Reports. With speech it requires the
tone in at least half of the non-silent 20 ms blocks each way, and in at
least 50 (`npe3_tch_audio`). The run gives 209 of 290 earpiece blocks and
202 of 224 uplink blocks. A tone counts when it is four times the bins a
quarter of its frequency either side, so the earpiece sidetone (500 and
1500 Hz) does not count as the 1 kHz downlink.

`make verify-5110-lab-traffic-state` saves the call at three points (22.0 s
ringing, 24.5 s connected, 27.46 s clearing between RELEASE COMPLETE and
DISC), runs 200 ms recording every DSP I/O write, reloads and requires the
same writes, then completes the call as above. At 24.5 s that is 4,308
writes. The lab saves its traffic channel, FACCH window, codecs and audio
state as one serialized block. Without restoring that block the connected
replay diverges after 4 ms. Lua key timers are outside the machine image,
so every press after the save comes from the restored branch at the
ordinary run's time (Answer 23.0 s, End 27.22 s).

`make verify-5110-lab-degraded-call` (and `verify-6210-lab-degraded-call`
on the ROM6 lab) adds lab option `0x2000`. From 520 frames after the traffic
channel starts, for 208 frames (two SACCH reporting periods), the lab flips
every third data bit of each speech/FACCH burst both ways. Tails, training
sequence and stealing flags stay intact, and SACCH is not touched. The
evidence is each receiver's own judgement. The handset's Measurement Reports
show RXQUAL-FULL 6, 7 and 5 for the impaired periods (from 0 and occasional
2 before), then 0 again. The lab's GSM-FR decoder counts 49 bad uplink
frames in the window, no more after it, and good speech resumes. The 6210
gives RXQUAL 4, 7, 6, then 0, with 48 bad uplink frames
(`npe3_tch_impairment_check.py`).

Five problems were in the emulation, not the lab:

- **Staged core.** The DSP first fell silent 0.08 s after the command on a
  repeated `ABDST` (`e3e0` at `abb3`), then on nine further unadmitted
  forms. They are now admitted with their own sections
  ([ROM4 traffic-channel forms](c54x_execution_contracts.md#rom4-traffic-channel-forms)).
- **In-service mask.** Once the lab served timeslot 1, the call connected
  and then dropped to idle 0.1 s later. At call connect the MCU writes a
  parameter (`4aee`) to shared word `0aa`. The model had projected the DSP's
  port-2 in-service mask onto that same word, so the parameter masked the
  slot-compare request (bit 3). INT2 never fired, the frame-compare chain
  stopped, and the DSP sat idle at `408d` while the MCU fell back to idle.
  With the headset inputs the MCU writes `11be`, which also masks the
  transfer request, and the stop came before CONNECT. Request gating and
  port-2 reads now use the DSP's own register (`m_service_mask`), which only
  port 2 writes. Port-2 writes still also appear in shared `0855`, because the
  boot code reads that word: dropping the projection changes the boot BSP
  echo (`check-c54x-rom4-coherent`). The MCU never reads `0aa`.
  `check-c54x-backend-requests` checks that an MCU parameter in shared `0855`
  no longer masks a request.
- **Lost receive windows.** About 30 % of timeslot-1 receive windows heard
  ARFCN 0, the neighbour-monitor word for an empty BA list, and half the
  downlink FACCH blocks were lost (RXQUAL 5-7). The DSP's synthesizer queue
  builder (`a1d6`) runs once per frame. It reads its event mask from the
  program table at `a26f - [197e]` with `READA *AR2` (`a1e7`) and loads it
  with the next instruction, `LD *AR2,B` (`a1e8`). The core wrote READA's
  RAM destination in Execute but let that adjacent read see the stale word,
  so the mask was whatever `12c8` last held. Masks `fffa` and `ffee` queue
  the monitor load without the return to 35 (`0fb4`). Frame type 0 selects
  `000f`: transmit (`0299`), monitor (`09ec`) and receive (`0fb4`) every
  frame. READA now uses the same-location bypass as other copies
  ([READA RAM bypass](c54x_execution_contracts.md#rom4-speech-path-forms)).
  Every receive window is now on 35 and no FACCH block is resent before
  clearing.
- **Uplink DTX.** The lab's SI6 copied SI3's cell options, which allow
  uplink DTX, so with a silent microphone the handset sent mostly non-speech
  blocks (37 good, 256 failing CRC). SI6 now says DTX "shall not be used"
  (TS 44.018 10.5.2.3, DTX `10`); without lab speech the uplink then
  carries 274 good speech blocks and 4 bad.
- **Earpiece level (a lab artefact).** The earpiece first carried the tone
  at about 5 for an 8192 input. The decoder (`8458`, from `9ce2`) received
  the lab's exact parameters, its history (`1100..118a`) was untouched
  between frames, and it is bit-exact in isolation. The parameters showed
  why: the steady tone is fully predicted by the long-term predictor, so
  every subframe has xmaxc 0 and bc 3 (gain 1). A decoder that starts after
  the encoder, as the handset's does at connect, has an empty history that
  gain 1 preserves, and decodes only residue (about ±100). Reference libgsm
  decoding from the first frame gives 8162. The lab now restarts its
  encoder every 50 frames. The restart frame carries the whole signal as
  excitation and resynchronises the handset's history. The decoder output
  is then 8100-8200 and the earpiece gets about 1/16 of it (peak tone
  amplitude 871), against a 256 sidetone; that step is the DSP's
  post-decoder gain.
- **Speech-path forms.** Downlink speech reached `STL A,-8,*AR5` in a `BD`
  delay (`ab16`), the codec port's interrupt reached `RPT PSHD *AR0+` over
  memory-mapped registers including SP and AR0 (`b687`), and a microphone
  signal reached `MAC *AR4,#7ef8,A` in a `BD` delay (`b081`). Each is
  admitted with its own section
  ([ROM4 speech-path forms](c54x_execution_contracts.md#rom4-speech-path-forms)).

- **Dropped frame.** The phone's DSP sometimes skipped one whole TDMA
  frame of its schedule shortly after a FACCH exchange. It missed two
  transmissions and stayed one frame behind the lab, so the lab's uplink
  deinterleaver never resynchronised. Clearing then stalled with every
  FACCH message resent forever. The DSP chains its frame through slot
  compares, and each one raises a request that its handler accepts with a
  port-1 write (`25b8`). ROM4's critical section at `35f9..3605` saves the
  port-2 in-service mask, writes `ffff` and restores it. The model treated
  any port-2 write as acceptance as well, so a compare that fired inside
  that window was dropped (frame 5674 in a run whose host hung up after 149
  frames). Port 2 is now only the mask, and only port 1 accepts. This is
  probably also the earlier unexplained Channel Release resend in the
  speech run.

### Host-placed calls

The lab can take its call from MAME's host call endpoint
(`/nokia/dct3/calls`, [protocol v1](external_call_bridge.md#protocol-contract)),
which is where the SIP bridge connects. `nokia_lab_call_host` replaces the
HLE adapter's route on the native machines. It publishes `call_adapter_ready`
and `network_state`: registered once Location Updating completes, on ARFCN
35 with BSIC 0. An `incoming_call` pages the phone and puts the caller's
digits in SETUP. The lab publishes `alerting` and `connected` from the
phone's FACCH ALERTING and CONNECT. While connected, each uplink speech block
goes to the host as `incoming_call_media_uplink` (`good` false for a bad
frame), and host `incoming_call_media_downlink` frames replace the lab's
tone; when the host has none queued, the lab sends encoded silence. An
`incoming_call_terminate` clears from the network side on FACCH (GSM 04.08
5.4.4): DISCONNECT with the host's cause, the phone's RELEASE, RELEASE
COMPLETE, Channel Release and the phone's DISC. The lab then publishes
`network_clearing` and `ended`. One call is taken per run. A reset or state
load starts a new epoch.

`make verify-5110-lab-host-call` runs a synthetic remote
(`tools/lab_host_call_client.py`). It answers each uplink frame with one
frame of a 1 kHz tone and hangs up after 150 uplink frames. The run pages
at 16.13 s and shows alerting at 18.99 s, connected at 23.12 s,
network_clearing at 26.14 s and ended at 26.68 s. The host gets 166 good
and 1 bad uplink frames; 0.80 of their energy is the handset's 500 Hz
microphone tone. 151 earpiece blocks carry the host's tone. The gate
requires the phases in order, the clearing messages in order, at least 100
frames each way, a microphone fraction of 0.5 and 100 earpiece tone
blocks.

`make verify-5110-lab-sip-call` places a real SIP call. PJSUA calls
`tools/dct3_sip_bridge.py`, which places it on the lab. The handset rings
and is answered with its own key. The remote plays 1 kHz and records what
it hears. Six seconds after the answer it hangs up, and the bridge
forwards the BYE as `incoming_call_terminate`. MAME runs throttled, since
RTP runs in real time. The talk window is in wall time. It was twelve
seconds when the emulation reached only about 40 % of real time in a call;
since the C54x speed work the call runs at about real time, and twelve
seconds pushed the hang-up to 33 s of the 36 s run, too late for the idle
screen to return before the final LCD check. Six seconds gives about 240
frames, well over the bridge's 100. The
remote offers only G.711, since pjsua otherwise negotiates wideband
Speex. When the bridge has no handset frame ready it sends a silent one,
so at this speed the remote hears speech and silence frames alternately.
The gate drops exact-zero runs of 80 samples or more before scoring;
otherwise the gating alone halves the tone's share of the energy. A run
gives about 315 uplink and 583 downlink frames. With the gaps dropped,
0.86 of the remote recording's energy is the 500 Hz microphone tone; the
bridge's own decode of the same uplink scores 0.865. The 1 kHz tone the
bridge receives from the remote is pure (1.000). An early version of the
gate ran pjsua with `--auto-loop`, which echoes received RTP back to the
sender. The handset then heard its own microphone tone mixed into the
remote's, and the scores fell to about 0.5.

Calls the handset dials use the lab's mobile-originated path (LAB_BTS
`0x100` CM SERVICE ACCEPT, `0x200` CALL PROCEEDING, `0x80` late
assignment), which the 5110 follows unchanged. It sends CM SERVICE
REQUEST and SETUP with the called number. With a host connected, the lab
offers the call as `outgoing_call` with the decoded digits. After the
handset's ASSIGNMENT COMPLETE on FACCH it sends ALERTING, and once the
host decides `connect` it sends CONNECT. A decision that arrives earlier,
as from a SIP remote that answers at once, waits for ALERTING. The
handset's CONNECT ACKNOWLEDGE publishes `connected`. Media then flows in
the outgoing direction. Pressing End clears the call: the handset's
DISCONNECT, then RELEASE, RELEASE COMPLETE, Channel Release and DISC. The
CC transaction began with SETUP on SDCCH, so starting the traffic channel
keeps its identifier for a dialled call.

`make verify-5110-lab-host-outgoing-call` dials 123 from 17 s after
start-up and presses End 7.5 s later. The synthetic host answers when the
call alerts. It gets 274 good uplink frames (0.90 microphone tone), and
256 earpiece blocks carry its 1 kHz tone. `make
verify-5110-lab-sip-outgoing-call` places the same call through the
bridge to a PJSUA remote that answers at once: 274 uplink and 504
downlink frames, with 0.91 of the remote's gap-free recording being the
microphone tone.

Open: with End pressed 0.75 s earlier (26.0 s), about half the lab's
downlink FACCH blocks during the handset's clearing went undecoded. The
DSP posted the RELEASE only on its T200 resend, missed the RR answers to
three of the handset's retransmitted DISCONNECTs, and the clearing took
0.75 s longer. The DSP's frame task ran on time throughout. The same
moment with silent host speech, and End 0.75 or 2.25 s later, cleared
without a resend. The cause was not traced.

The host time is the C54x pipeline model: about 80 % of a profile, spread
over its per-cycle opcode tests with no single hot spot (the DSP's IDLE
is already skipped, so every modelled cycle is an executed one).
`make build-pgo` recompiles that one object under profile-guided
optimisation, trained on the traffic call. The connected call then costs
7.2 host seconds per 4 emulated seconds, about 56 % of real time, and a
whole host-call run 31.2 s of CPU instead of 38.7 s.

### Lost signal during a call

The cell's coverage option (`LAB_BTS` `0x8000`) can take the signal away in
the middle of a call. Before 2026-12-30 the handsets coped and the cell did
not: it held the dead call for ever and ignored every later page
(`npe3_bts_page_ignored`).

**What the handsets do.** The cell broadcasts RADIO-LINK-TIMEOUT 0, four
SACCH blocks. All 21 phones carry on through a 1.2 s gap, and the 5110 and
6210 stop transmitting 2.2 s into a longer one. The cell also allows call
re-establishment (RACH control RE = 0), so a phone that finds the cell again
quickly enough sends CM RE-ESTABLISHMENT REQUEST (`05 28`) instead of
clearing. The old cell never answered it, which left the 5110 showing "Call 1"
on an SDCCH with nothing to say.

**What the cell does now** (GSM 04.08 3.4.13.2.2 and 4.5.1.6, GSM 05.08 5.3):

- It counts missed uplink SACCH blocks as the handset counts downlink ones
  (four, two back for each one heard). On SDCCH/4 any block on the channel
  counts. `npe3_radio_link_failure` marks the failure.
- It then stops its own SACCH, so a handset that still hears it fails too, and
  holds the channel for T3109 (20 periods, 9.6 s; the value is the network's).
- A re-establishment request for a held, answered call gets CM SERVICE ACCEPT
  and a new Assignment Command. Speech, the call's CC transaction and a host's
  call carry over. Any other request, or an unanswered call, gets CM SERVICE
  REJECT cause 38 and Channel Release.
- When T3109 expires (`npe3_radio_link_release`) a host call ends, and the
  subscriber can be paged again.
- An unanswered page stops after 10 s (T3113), and the host's call with it.

**The receiver's own noise.** "No signal" used to feed the ADC exact zeros,
which the DSP reported (message `83`) as -128 dBm. A phone averages its recent
levels before it judges a cell usable, so those readings outweighed the
returning cell: the 6250 found it and read all its System Information, but
re-established in only one of two runs that differed in nothing but an earlier
gap. A receiver always has noise. GSM 05.05 6.2 requires decoding at -102 dBm,
about 9 dB above it, so the lab now gives -111 dBm: 47 dB below its cell. The
6250 reports -110 dBm for it and re-establishes in both runs. The noise needs
the ROM6 receive gain model ([stability soak](stability_soak.md)), so phones
without it still get zeros.

**Start-up notes.** After the phone code, six ROM4 lab phones used to show pages
of one repeated character, and the 6190 a black screen, for up to 14 s. A call
lost over them brought the 6190's code prompt back. These are the phone's
start-up text, start-up picture and welcome note, which the lab EEPROM had never
written. The firmware skips a text that starts with a zero character and a
picture whose 504 bytes are all zero (6190 `2aaf4c`, `2aaf9a`, `2ab03c`), so
erased bytes are a full page and a black picture. `clear_startup_notes` in
`tools/make_5110_eeprom_profile.py` now empties each phone's own records:

| Phone | Texts | Picture |
| --- | --- | --- |
| 6130 | `0744` at `04e8`, `0745` at `050d` | `0746` at `0532` |
| 6190 | `0745` at `05ec`, `0746` at `060b` | `0747` at `0630` |
| 5190 | `0745` at `05ec`, `0746` at `060b` | none |
| 5130 | `073b` at `03d0` | none |
| 5110i | `0739` at `055c` (16-bit characters), `073a` at `0569` | none |
| 6150 | `0750` at `0550` | `0752` at `059a`, kept |

The 6150's template holds a real Nokia picture that its unreadable note had
hidden; it now shows. Empty records are a lab choice, not recovered factory
content.

**Engineering page at idle.** The 6130, 6190, 5190 and 5130 also idled on the
Field test page (test 01), because record `0604` was erased. Their lab EEPROMs
now hold what each phone's own firmware stores when test 00 is chosen in its
menu: `3f` at `03a9`, `41` at `04a1` (6190 and 5190) and `3d` at `0299`. The
6130 and 5130 idle on `DCT3 LAB`; the 6190 and 5190 show `001 01`, the network's
code. The page can still be turned on in the Field test menu.

**Why the 6190 and 5190 show the code.** `DCT3 LAB` is the card's service
provider name (EF `6f46`). The 6190 reads and stores it exactly as the 6130
does, but its firmware never asks for it again: the routine that returns the
stored name has one caller in the 6130 (`27278c`, from `27ee5e`) and 5130, and
no branch or pointer to it in the 6190 (`27590c`) or either 5190 build
(`26d484`). The 6190's own order, at `2852a2`, is a second name string from the
card (only on the home network, up to 24 characters), then a built-in table
that includes the US carriers, then the code. The lab card has no second
string and 001-01 is not in the table, so the code is correct. That string is
probably EF `6f14`, which the 6190 asks for and the card does not have; this
was not tested. Its home network check is not the cause: it keeps a third
network digit only for country codes 310-316 and 302.

*Open: the ROM4 receive gain.* The ROM4 air does not follow the gain the phone
sets, so its levels are only relative: the 5110 reports +15 dBm in a call.
Given the same noise, the 5190 raised its gain while out of range, then read
the returning cell as +2 dBm in its scan (-28 dBm at power-up) and never camped
on it. Noise on ROM4 has to wait for a gain model from its own firmware.

`make verify-lab-coverage` runs both cases on all 21 phones: `gap` (1.2 s,
then 2.5 s) and `drop` (20 s, then a second call answered and cleared).
`make verify-6250-lab-coverage-sip` loses a live SIP call: the remote party is
hung up if the signal stays away, and stays connected if it returns.

In `gap`, 18 phones re-establish after 2.5 s. The 5110, 5110i and 8290 give up
instead. That passes too, as long as both sides release the call.

### Tuned laboratory carrier

The untuned source put the cell on every channel. The 5110 happened to try
ARFCN 35 first; the 5110i (`nse2ap5`) tried 66 and 55, decoded SI describing
35, correctly refused to camp and showed `NSPS`. The lab now hears only the
channel ROM4 programs.

ROM4 writes the synthesizer word as two DSP port writes: port 31 holds the
low half, port 32 the high half. Bits 20–22 tag the transfer; tag 3 is the
UHF N/A word, and `M = ((word >> 7) & 0x1fff) * 64 + (word & 0x7f)` matches
the manual's 64/65 prescaler relation. With 200 kHz steps and the RX LO
71 MHz above the 935 MHz band, `ARFCN = M - 5030`. This decode is inferred,
not byte-pinned to the SENA1 bus: its support is that the power-up scan sweeps
`M` exactly over ARFCN 1→124 and that `M = 5030` (ARFCN 0) appears for empty
neighbour slots. The DSP programs the next window's channel during the current
capture, so the lab latches the programmed channel when a port-9 capture
starts (`m_capture_arfcn`) and returns silence for any channel but 35.

A real BCCH carrier transmits on all eight timeslots, so timeslots 1–7 now
carry the GSM 05.02 §5.2.6 dummy burst (bits from OsmoTRX
`GSM::gDummyBurst`). Without it some RSSI scans landed in empty slots and
missed the carrier. With both changes `nse1ap5` still completes Location
Updating, and its scan reports 35 well above the noise floor. The tuned
source is enabled only on the `*ap5` laboratory machines (`m_tuned_air`).

### Sibling laboratory machines

`nse2ap5` (5110i), `nsk1ap5` (5130), `nsk3ap5` (6130) and `nsb3ap5` (6190)
apply the same laboratory BTS to the unproved ROM4 compatibility machines,
to test whether their reason-68 resets are only missing receive activity.

On the 5110i with its native storage profile, the untuned lab removes the
31.97 s reset. With the tuned carrier it camps on 35, decodes SI, sends an
access burst (RA `0f`) and decodes the Immediate Assignment; its MCU then
queues the SABM (ring message kind `1b`). An earlier note here said the MCU
never sent that command. It does; the DSP halts while handling it.

Kind `1b` calls `3de6`, which compares DSP word `1f11` with 7. On mismatch it
ORs `0x40` into `0866` and loops on `IDLE 3` at `3e22..3e2c` forever, with
the MCU ring unconsumed and INT2 masked by the in-service accept mask. Word
`1f11` is the boot security-validation state: the DSP sets bit 0 when the
flash record (MCU message `70`/13, the flash checksum, XORed with
`17ca6089`) matches, bit 1 when the IMEI record decodes to its `a5a5`-padded
key at `1f06..1f0b`, and bit 2 when the SIM-lock record decodes. The 5110
profile passes all three; the 5110i fixture's erased EEPROM passes none.

`provision_nse2_records` writes the 5110 profile's records, encrypted for the
substituted NSE-1 mask, in the 5110i layout:

| Record (message `70` sub) | 5110 EEPROM | 5110i EEPROM |
| --- | --- | --- |
| IMEI record + identity (15) | `000..013` | `000..013`, checksum `014` |
| flash record (14) | `014..01f` | `018..023`, checksum `024`; own checksum `80a66581` |
| SIM-lock record (16) | `020..037`, XORed with an IMEI-derived pad | twenty 24-byte slots `044..223`, unpadded; checksum `224` |

The 5110i MCU sends every SIM-lock slot (`0x44 + 24 * index`, routine
`259d70`), and each one re-runs validation, so a single valid slot followed by
an erased one leaves `1f11` at 3. With all twenty provisioned, `1f11` ends at
7, the DSP transmits the SABM, and `nse2ap5` completes the same Location
Updating dialogue as `nse1ap5`. It then runs 90 s without the 62 s reason-68
reset. After the physical phone code it shows its field-test display, camped
on 35 (`CCCH`). `make verify-5110i-lab-registration` protects the dialogue and
the absence of a restart over 70 s.

Calls on the 5110i (2026-12-01): `make verify-5110i-lab-incoming-call` (SDCCH)
and `make verify-5110i-lab-call` (TCH/F) pass. Three things stood between the
registered 5110i and a call:

- Erased tuning. The fixture EEPROM carried only checksums and security
  records, so the MCU's DSP parameter download (handlers at DSP `27aa` and
  `3ac3..3b87`) delivered `ffff` for the receive gain table `00d8..00eb`, the
  table at `0678..068b`, words `06fa`, `1f32`, `1f34`, `1f39` and the
  configuration word `1f2b`. With `1f2b` bit 6 set the traffic path took the
  alternate routines (`24be`, `24d5`, the `b6b2..b6ec` upload loop that the
  5110 never enters), and the handset never decoded its downlink FACCH: it
  repeated SABM against the lab's UAs and dropped the channel. The 5110i keeps
  the 5110's parameter records exactly 0x200 higher: the tuning block
  `0240..031d` with checksum `031e` (less the bytes at `0274/0275`, routine
  `23315c`), and `1f2b` from EEPROM `0412` (5110 `0212`; a marker-filled probe
  read back `4412`). `provision_nse2_parameters` copies the 5110 profile's
  `0040..029d` there and recomputes `031e`; the 5110i's own policy byte `049e`,
  phone-code record and retry byte stay as before. The FACCH then decodes, and
  the records from `0320` up restore the earpiece (0 of 290 tone blocks
  without them, 210 with).
- The phone code. Like the siblings, the 5110i boots to Security code and,
  locked, answers a page and then sends DISCONNECT (cause 16) after ALERTING.
  The call enters `12345` and OK from 14 s and answers and ends with Navi.
- Keys and LCD. The input exerciser now gives `noki5110i` and its research
  machines the 5110 contact matrix and early serial LCD; before this its
  generic table pressed other contacts and the LCD mirror stayed blank.

The traffic call gives 12 SACCH reports, 3 FACCH retransmissions and 208/199
earpiece/uplink tone blocks (see the capture phase below); the registration
gate passes unchanged with the same records. Its idle screen reads "Headset":
the fixture's accessory input looks like a headset to the 5110i, which these
gates do not examine.

### Receive capture phase

The traffic-channel capture target is a fixed reference (DSP port `0e`, the
same on both phones) plus the SCH timing estimate in `1976` (written at
`710e`, clamped to ±4, read by `99cd/99dc` into `a0c2`). When the 5110i call
first passed, the 5110 settled at −1/−2 (`1260`/`131f`) and the 5110i at +1
(`1262`/`1322`); partial EEPROM copies that left the 5110i at 0 (`1261`/`1321`)
lost every downlink FACCH. Two emulation timing errors caused that, not the
handset:

- A port-`0d` counter load, and DSP reset release, re-anchored the 13 MHz/12
  quarter-symbol prescaler at the instant of the write. The counter's edges
  then sat a DSP-instruction-dependent fraction of a quarter symbol off the
  reference grid (6 ticks on that 5110i run, 8.5 on the 5110), and that
  fraction followed boot timing. A load now sets the count and leaves the
  prescaler on the reference clock, as a port-`0e` reload already did. Each
  load used to discard the partial quarter symbol in progress, so the
  30-second no-cell scan now runs 20272 frames (was 20269), with 647968 RF
  reads and 1027 mode-1 processing passes (was 1028).
- The MFI started a capture at `(now/12 + 1) * 12`, so a capture armed on a
  compare edge began one quarter symbol late (and an off-grid edge was rounded
  to the following one). It now samples from the compare edge.

With two complex samples per symbol, a one-quarter-symbol error moves the
capture onto the other sample phase. A temporary lab knob shifted the TCH
downlink burst from −48 to +48 reference ticks. Before the fixes both phones
lost the call at the same capture-to-burst distances (390–396 ticks, and 444
on the 5110); after them all 26 shifted calls pass. One weak position remains:
a burst 390–396 ticks after the capture start (I/Q on odd quarter symbols at
symbol 16.5) costs 1–3 FACCH retransmissions on both phones, and the 5110i's
estimate of 0 now lands there (`1321`, capture at reference tick 7104 of the
frame against the burst at 7500). The 5110 captures at 7080/7092 and repeats
nothing. The gate tolerates the retransmissions. The prescaler and
capture-start models are consistent with the 13 MHz reference, not measured
silicon.

That position is not a tie the receiver fails to resolve. It is the centre of
the ROM4 timing tracker's lock range, and the receiver's own quality figure is
what drops there:

- **Timing tracker** (`7050..710e`). Each normal burst's channel estimate
  (`7271..7303`: training table `738b + TSC`, correlator `7378`, tap energies
  at `1208`, strict-maximum 5-tap window into `1205`) is averaged into
  `181e..` over 32 traffic bursts (8 otherwise). Its centroid gives `Q`, and
  `1975 = -1 + [Q > 15] + [Q >= 17]`. With the window-position sum in `181d`
  (against 56/72), that moves `1976` (clamped to ±4) about every 1.2 s.
  At 390–396 ticks the averaged profile is symmetric (taps 3/4/5 about
  2794/14478/2324). `Q` is 16 at every update, so the tracker holds. Bursts
  12 ticks later give a lopsided profile at `Q` 15–17, and the phone dithers
  `1976` between −1 and −2 around it. Lock points therefore sit 48 ticks
  apart, and the symmetric profile is their centre, not a midpoint between
  them.
- **Equaliser output is exact.** The MLSE loop (`8a01..8a38`, fast path
  `acs_run`) writes 146 soft values at `1ae0`. In both positions, all 553
  bursts from 21.8 to 24.5 s match the lab's transmitted bits at the same
  alignment (offset −1), with the same soft magnitudes (median 8). Running
  with the native loops off changes nothing.
- **Quality figure.** `7481..74b4` rebuilds the training sequence against
  the equaliser output (`SUB *AR3,1,A` is opcode `9211`), divides at `48f0`
  and stores the result to `1201` and a circular history. `74c2..74e0` then
  requantises each 57-bit half to 4-bit soft values. At 396 ticks that
  figure is about 300 for the whole call (floor 243); 12 ticks later it is
  550–1200. Lower confidence on the same hard decisions fits the
  early-call RXQUAL 3 and lost downlink FACCH frames (the phone repeats SABM
  and its I-frame against the lab's UA and RR). Later in the call RXQUAL
  returns to 0 at the same timing and quality.

Ruled out:
- `CMPS` matches SPRU172C on equality.
- Seeded noise of ±8, ±16 and ±32 per I/Q component lowers the
  retransmissions from 3 to 2, 2 and 1, but never to 0.
- Sampling Q one MFI word after I loses the traffic channel at every
  position.

Open: why the quality estimator rates the symmetric profile low, and so
whether the lab's ideal, unfiltered GMSK presents the ROM4 receiver with
something real air never does.

These records are the 5110 profile's identity and lock contents, not a 5110i
factory profile, and they are encrypted for the NSE-1 mask the machine
substitutes; a real 5110i on its own mask would need records for that mask.
The halt confirms that ROM4 enforces this check on dedicated-channel
transmission, not that the 5110i fitted mask behaves the same.

The 5130 and 6130 are DCS 1800 products and the 6190 is PCS 1900. Their
power-up scans sweep the tag-3 word over `M` 6591..6964 (DCS) and 7216..7514
(PCS): exactly 374 and 299 values, their bands' channel counts from ARFCN
512. The lab therefore decodes `ARFCN = M - 6079` (DCS) and `M - 6704` (PCS),
and `nsk1ap5`, `nsk3ap5` and `nsb3ap5` put the laboratory cell on ARFCN 600 of
their own band (variable-bitmap SI1/SI2; PCS band indicator on the 6190). The
earlier reports of ARFCNs 884 and 808 were the GSM900 decode applied to these
words. For ARFCN 600 the scan word implies the same 487 MHz IF in both bands.

Their scans rank ARFCN 600 first (about -14 against -148 for every other
channel). Sync captures then appeared to program a second word, `M` 6639 on
DCS (40 steps below the scan word 6679) and 7339 on PCS (35 above 7304), and
every SCH attempt failed. That second word is the transmit synthesizer. All
words pass through one builder, `3ffb`/`4006` (`402c` queues them at data
`1920`): it adds channel to offset `216b` (6704 on PCS) or `216c` (6739), with
`21ba`/`21bb` for bit 7 of `06be`. Offset `216b` puts the LO 487 MHz below the
downlink, the scan word; `216c` puts it exactly 400 MHz below the *uplink* in
both bands (DCS 600: 1727.8 - 1327.8 MHz; PCS 600: 1867.8 - 1467.8 MHz), a TX
LO. Each frame the DSP queues the receive word and then the TX word for the
transmit slot, each followed by a port-4 compare time; `a23f` writes the next
queued word when the previous compare fires. The GSM900 5110 uses one word
for both, so latching on the port-32 write was enough there.

The sibling labs therefore tune when the queued-transfer compare shifts a
word out (`synth_compare_w`, the tuple the C54x backend already publishes)
rather than on the write. With that alone both bands decode SCH and read the
cell. The 6190's own upload then runs `RPT #19; LD #06a0,A` at `27b5`, which
the core now admits ([C54x contracts](c54x_execution_contracts.md),
`repeated_long_load`), sends RA `0f` and receives the Immediate Assignment.
Its DSP then halts at `3e2c` with `1f11` at 3, the 5110i security-record
boundary above.

The records follow the same message-`70` grammar. Tapping the MCU buffer
(6190) and the MCU-to-DSP ring (6130) with position-coded erased EEPROM
bytes gives the layouts:

| Record (message `70` sub) | 6130 (NSK-3) | 6190 (NSB-3) |
| --- | --- | --- |
| flash checksum (13) | `82153f2d` | `62b7899b` |
| IMEI record + identity (15) | `000..013` | `000..013` |
| flash record (14) | `014..01f` | `014..01f` |
| SIM-lock record (16) | `020..037`, IMEI-padded; sent unpadded, then as stored | `020..037` and nine slots from `038`, unpadded |
| block checksum | sum `000..03b` at `03c` | sum `000..11b` at `11c` |

`provision_nsk3_records` and `provision_nsb3_records` write the 5110
profile's records for the NSE-1 mask in those layouts. Storing the 6130 lock
record unpadded also validates but costs one MCU restart. With them,
`nsk3ap5` and `nsb3ap5` complete Location Updating on ARFCN 600 of their own
band and run 70 s without a restart (`make verify-6130-lab-registration`,
`make verify-6190-lab-registration`). Each gate rebuilds its documented
nominal fixture from a cold run: 6130 control EEPROM `f38a6e39...`, the
published-record profile and retry counter `3b4`; the 6190's qualified cold
EEPROM, integrity sums, inserted card and retry reset. The 5130 (`nsk1ap5`)
uses the 6130 layout with its own flash checksum `e688a8f2`, and
registers the same way (`make verify-5130-lab-registration`). Its fixture is
a 6-second erased capture that keys the published record pair, then the
security checksum, nominal ADC2, inserted card and retry reset from
`tools/nsk1_rom4_compare.py`. The 5190 (`nsb1ap5`) uses the 6190 layout with
its own flash checksum `5dff8fde` and passes the same registration and
call gates (`make verify-5190-lab-registration`, `-lab-call`). As on the 5110i, these are the 5110 profile's records on the
substituted mask, not the products' own factory records or fitted DSP.

Calls on the siblings (2026-12-01). All three power up to their phone
**Security code** prompt, and in that state they answer a page, confirm and
alert, then send DISCONNECT (cause 16) one block later: the lab's first call
attempts all failed this way. The call fixture therefore enters the default
code `12345` and OK from 14 s, then runs the 5110's call: page at 20 s, Answer
at 23 s, End at 27.22 s. The 6130 and 6190 answer and end with Send/End
(5210 key matrix); the 5130 uses Navi (5110 matrix). The input exerciser
previously gave these machines its generic key table and LCD ports; it now
maps their matrices and early serial LCD, so the mirror shows their screens.

On TCH/F (timeslot 1, ARFCN 600) the uploads run the RPTBD block above with
`DELAY *AR4` and `DELAY *AR5` in its body; with the admission, all three
carry the call: SABM, Assignment Complete, ALERTING, CONNECT, eleven SACCH
measurement reports, no FACCH retransmissions, 283-284 downlink 1 kHz blocks
at the earpiece and 208 uplink 500 Hz blocks, then DISCONNECT, RELEASE
COMPLETE and DISC on FACCH (`make verify-6130-lab-call`,
`verify-5130-lab-call`, `verify-6190-lab-call`). The checks also pin each
phone's `Code accepted`, `5551234 calling`, `Call 1` and final idle LCD frames
(until 2026-12-31 the engineering page, `TFR` and `CCCH`). On the
SDCCH-only call (no assignment) the 6130 and 6190 also clear, but the 5130's
first Navi press during that call only turns its End softkey to Menu, and a
second press clears; on TCH/F one press clears. The siblings therefore define
only the traffic-channel call. As with registration, this runs the 5110
profile's records on the substituted NSE-1 mask, not the products' fitted
DSP.

Before the band-aware decode the DSP's scan reports were empty. They still
let each task-0 idle loop choose its deep-sleep arm. Without delivery restoration that arm starves the OS timers
and the CCONT watchdog resets the phone. These machines select the opt-in
MAD2 contract in
[MAD2 fidelity](mad2_fidelity.md#rom4-sibling-wake-delivery-opt-in). With it
they run 120 s without a restart, and the 6190 accepts its phone code. The
missing reason-68 reset reflects receive-activity bookkeeping from scan
reports, not camping on a cell. With the records above the 6130 and 6190
now camp and register, and so does the 5130.

### No-cell supervision resets

The native research machines (`*r4t`, `*r6`) reset without a cell: 6130,
6190 and 5130 request reason `68` at about 93.97 s, and 5110i, 6210 and 8850
at about 31.96 s and again at 63.93 s. This is the firmware's packet-window
policy (see the product bring-up documents): a window passes with no DSP
receive packets. These machines keep the backend's internal frame interrupt
(`set_external_rf_receive(false)`), which raises INT0 every frame but never
delivers MFI captures, so the DSP measures nothing and publishes nothing.

Attaching only the receive path (`configure_adc_lab`) with silent air removes
the reset. That means no lab cell, no FCCH/SCH/BCCH, every ADC sample zero
(`m_tone = false`), and on ROM6 latched block requests. The test machines
were temporary variants of each `*ap5` machine (2026-12-04), started from the
EEPROM/flash a lab registration had saved and run for 130 s (6210 for 120 s
through `run_npe3_native.py --reference-clock --adc-source silence
--capture-start p09`):

| Product | Internal frame interrupt | Receive path, silent air |
| --- | --- | --- |
| 6130 `nsk3` | reset 93.974 s | none |
| 6190 `nsb3` | reset 93.976 s | none |
| 5130 `nsk1` | reset 93.973 s | none |
| 5110i `nse2r4v` | reset 31.962 s, 63.930 s | watchdog at 80.000 s; none with the MAD2 sleep-wake flag the other NSE-1-mask products set |
| 8850 `nsm2` | reset 31.964 s, 63.933 s | none |
| 6210 `npe3` | reset about 31.96 s | none |

Low-level noise (zero-mean, amplitude 16 or 128) behaves like silence on
the 6130, and so does the full laboratory cell. The packets come from the
DSP completing its own measurement captures, not from a decoded signal. The
6130's cold-control EEPROM never reaches this policy within 130 s.

**On the ordinary phones (2026-12-30).** The promoted machines carry this
receive path but always had a cell. `LAB_BTS` bit `0x8000` ("Laboratory BTS
coverage") now silences the downlink and drops the uplink while the cell keeps
running; it can be changed during a run. No reason-68 reset remains on any of
the 21, but the 5110, 5190, 5110i and 6150 reset every 49 s from a different
cause, the missing [sleep wake](mad2_fidelity.md#rom4-sibling-wake-delivery-opt-in),
now fixed. `make verify-lab-coverage` runs every phone for 130 s with no
signal, then registers it, removes the signal from 80 s to 180 s and pages it
at 285 s: none resets and all 21 answer the page.

The internal frame interrupt is therefore not a no-cell receiver: it is
missing hardware. Moving the native machines to the receive path changes
the DSP interrupt timing under every gate that pins them (17-42 tools each),
so it is a promotion decision, not done here. The 8810's D6 reset was not
part of this test.
