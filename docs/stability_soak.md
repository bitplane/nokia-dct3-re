# Stability soaks

`tools/run_lab_sip_soak.py` keeps one native lab handset running for a long
session of real SIP calls and checks that nothing degrades. The gates prove
each behaviour once, in a short run; the soak checks that a handset survives
using that behaviour many times in a row.

## What a soak does

The handset runs its own MCU and DSP firmware on the laboratory cell,
throttled to real time and headless, beside the SIP bridge
(`dct3_sip_bridge.py`). Its start-up keys (security code, clock prompts) come
from the same schedule as `run_rom6_lab_call.py`. After registration, calls
alternate until the time is up:

- **incoming:** a PJSUA remote calls the handset, the handset answers with
  its own key, the remote hangs up after `--talk` seconds;
- **outgoing:** the handset dials 1234567, a PJSUA remote answers, the
  handset hangs up with its own key.

The handset idles for `--idle` seconds before and between calls. Keys and
snapshots reach MAME through a command file read by `tools/lab_soak_input.lua`,
which also logs the emulated time every 5 seconds.

The soak fails if:

- a call doesn't carry speech both ways: the bridge requires 100 frames in each
  direction, and the remote must hear the handset's 500 Hz microphone tone;
- the DSP reset line moves after registration;
- the idle screen after a call differs from the idle screen before the first;
- emulation runs slower than `--min-speed` (0.9) times real time over any
  minute;
- MAME's resident memory grows by more than `--max-growth` (64 MiB) after
  the first minute and the first call;
- MAME or the bridge exits.

`summary.json` in the evidence directory holds per-call media counts and the
health samples (wall time, emulated time, resident memory every 10 s).

## Running

```sh
make soak-lab SOAK_MODEL=nsm3 SOAK_MINUTES=30   # one model
make soak-lab-all SOAK_MINUTES=30               # every promoted lab-call model
make verify-6210-lab-sip-soak                   # six 6210 calls, about 4 minutes
```

`SOAK_MODEL` is a ROM6 lab key from `run_rom6_lab_call.py` (`npe3` is the
6210, `nsm3` the 8210, ...) or a ROM4 normal machine (`noki5110`,
`noki6130`, ...). The ROM4 normals run out of the box: their default lab
cell already takes calls in both directions. Pass `SOAK_ARGS=--keep` to keep
the evidence after a pass. Soaks on different `--sip-port`/`--http-port`
pairs can run side by side.

Before each outgoing call the handset saves state `pre-dial`. When a call
fails, the soak also saves `fail-N.png` and state `fail-N`, and keeps the
evidence. Replaying the dial from `pre-dial` with the same key times
reproduces the failure, since MAME is deterministic. `LAB_SOAK_KEYTRACE=1`
logs the MCU's keypad register accesses (`keytrace:` lines in `error.log`,
ROM4 register layout).

## Findings, 2026-12-11

| Model | Minutes | Calls | Slowest minute | Memory growth | Result |
| --- | ---: | ---: | ---: | ---: | --- |
| 6210 (`npe3`) | 30 | 62 | 0.915x | 0 MiB | pass |
| 5110 (`noki5110`) | 30 | 62 | 0.998x | 0 MiB | pass |
| 8210 (`nsm3`) | 18 | 34 | 0.915x | 0 MiB | **bridge SIGSEGV** at call 35 |
| 8210, bridge fixed | 30 | 61 | 0.915x | 0 MiB | pass |
| 6210, bridge fixed | 30 | 61 | 0.915x | 0 MiB | pass |

These runs had two or three soaks, and sometimes a gate sweep, sharing the
host.

### All lab models, 2026-12-11

Every lab-call model soaked for 30 minutes, seven at a time on one host
(`SOAK_MODELS` in the Makefile, the order of `make soak-lab-all`).

| Model | Calls | Result |
| --- | ---: | --- |
| 6210, 8210, 8850, 8250, 5510, 5210, 8855, 5110 | 60 to 62 each | pass |
| 6250 (`nhm3`), 3330 (`nhm6`) | 62, 60 | pass once the idle check ignores the status edges |
| 3310 (`nhm5`) | 48 | traffic-channel FACCH stall at call 49 |
| 3350 (`nhm9`) | 46 | bridge exit at call 47 |
| 8890 (`nsb6`) | 23 | call never cleared at call 24 |
| 8290 (`nsb7`) | 16 | received level fell from -64 to -89 dBm; no ring at call 17 |
| 3410 (`nhm2`) | 0 | FACCH stall on the first call; passes alone |
| ROM4 siblings | 0 | soak keys wrong (fixed); then muted audio, below |

The 6250 failed only because its first idle snapshot was taken before its
signal bars had settled, and the 3330 because its idle screen shows a clock.
The idle comparison now leaves out the screen's status edges
(`IDLE_BODY` in the soak).

**Traffic-channel FACCH stalls.** The 3310, 3410, 8290 and the 6150 stall
the same way. The traffic channel starts, then the phone misses every
downlink FACCH block for seconds at a time: it repeats SABM while the lab
answers UA, or it never acknowledges an I-frame the lab retransmits every 40
frames. Speech keeps flowing meanwhile. Shorter misses are common even in
calls that succeed: the 3310 logged 127 T200 retransmissions in 49 calls and
the 3350 144 in 46, against 21 in 62 on the 6250. Missed UAs aren't
retransmitted, so they don't appear in those counts. Run alone, the 3310
stalled at call 8, so the stalls aren't caused by host load, and on
neither model do they depend on the traffic channel's starting frame phase.
The stealing-flag convention matches GSM 05.03 (hu on a block's first four
bursts), and the phone's uplink FACCH decodes exactly. Separately, the lab
retransmits on T200 with P=0, where TS 44.006 timer recovery sets P=1.

*Fixed: a C54x pipeline bypass (f7be3afb).* Varying the lab's flags located
it: both flags on a block's last four bursts gave no stalls, and both on its
first four still stalled, so the phone was missing `hl` (burst bit 60),
which marks the last four. Tapping the 3310 DSP's data memory showed its
equalizer decides `hl` and `hu` correctly on every burst (one error in 2 222
each). The fault was in the code that weights them:

```
7921  PSHD *AR4            ; hl soft value
7924  PSHD *AR4+           ; hu soft value
792d  POPD *AR4            ; hu -> scratch
7931  MPYA *AR4            ; weight hu
7933  POPD *AR4            ; hl -> scratch
7934  MPYA *AR4            ; weight hl: read the scratch word before POPD wrote it
```

SPRU131G 7.3.2's same-location bypass forwards a pending write to an
adjacent reader. The core applied it to stores, copies and RMW but not to
POPD, so the second MPYA weighted the `hu` value again and the DSP never saw
`hl`. With POPD forwarded (C54x section `popd_read_bypass`), 10-minute soaks
with standard flags show no T200 expiry at all:

| Model | Calls | T200 | Result |
| --- | ---: | ---: | --- |
| 3310 (`nhm5`) | 20 | 0 (34 before) | pass |
| 3410 (`nhm2`) | 19 | 0 | pass |
| 3350 (`nhm9`) | 20 | 0 | pass |
| 8890 (`nsb6`) | 20 | 0 | pass |
| 8290 (`nsb7`) | 20 | 0 | received level drifted -64 to -74 dBm after call 17 (idle net monitor); fixed below |
| 6150 | 19 | 0 | muted audio; fixed by the sibling records above (rerun: 19 calls, earpiece about 1 855, remote 0.87 or better) |

Shifting the lab signal by half a symbol, the first hypothesis, changed the
pattern but did not remove it.

**The 8290's received level drifted.** After about 17 calls the 8290's idle
net monitor read -74 or -84 dBm instead of -64, and once -89, after which
pages went unanswered. The lab ignored the receive gain the DSP programs into
HAGAR, so the phone's AGC loop was open: the phone reads level as input minus
gain, and with the input fixed every gain step it took read as a level change
that nothing corrected. In a call the dedicated-mode AGC ran to its lowest
step (-20 dBm); afterwards the idle step settled on 5, 6 or 7 (-64, -74,
-84 dBm) depending on where the call left it.

*Fixed: the ROM6 air follows HAGAR's receive gain.* The DSP sends HAGAR one of
nine gain words (`0x4680xxxx`; the low half from its table at 0x3eea, `0225 0025
004d 8225 8025 804d 80d9 8119 8019`, the same on every ROM6 phone). Each step's
gain is the phone's own calibration in 1/64 dB, the table its DSP uses for
the band it is tuned to (DSP 0x0474, or 0x049c when bit 2 of 0x263b is
clear). On the 8290 the steps are 36.2, 46.2, 56.2, 61.2, 71.2, 80.8, 90.7,
100.9 and 110.3 dB, which matches the open-loop measurements (+10 dB per idle
step, step 5 to step 0 about 44 dB). The lab cell is now amplitude 1024 at
80.8 dB of gain, so the 8290 still reads -64 dBm, and each phone scales it
by its own calibration. Four further pieces were needed, each read from the
firmware:

- **Idle timeslots carry dummy bursts.** The ROM6 air was silent outside the
  bursts it had content for. With gain modelled, the DSP's block AGC
  (0x24a0..0x2547: one step up below a block power of 4 000, one down above
  252 382) wound to full gain in every gap and the phone never camped. A
  BCCH carrier never goes quiet (GSM 05.02 5.2.6), and the ROM6 air now
  sends the dummy burst there, as the tuned 5110 air already did.
- **Samples clip at 12 bits.** The serial RF interface carries 12-bit receive
  samples (NHM-3 system manual, printed page 15), so the scaled air clamps to
  -2048..2047. The DSP picks each burst's step as the smallest whose gain
  lifts the level it measured at the window's start to 51.0 dB (0x3e98), which
  puts bursts at amplitudes of about 390 to 1 240.
- **A band without calibration has no receive path.** The single-band 8290's
  GSM900 table is all zeros. With the gaps filled, its untuned scan camped on
  GSM900 channel 120, where the DSP's step choice degenerates to 1 or 8 and
  pages failed. The air is now silent in such a band.
- **The window-start word keeps the LNA on.** Bit 15 of a step word is the
  25 dB LNA (every pair of steps that differ only there is 25 dB apart). At a
  window's start the DSP sends its starting step's word (step 4, 0x3e9a) with
  bits 15 and 0 cleared (`0x0024`, built at 0x13f1 and 0x18fa), measures the
  first block and subtracts step 4's full calibration (0x2356..0x238f). Words
  with bit 0 clear therefore keep the LNA on; read as step 1 instead, the
  phone took the level as 25 dB low and overdrove every burst.

With these, the 8290 soaked 10 minutes with 20 calls, one idle screen, no
T200 and the idle level at -64 dBm, camped on 561 or 562 (its air is
untuned). Its displayed level now moves by a dB with burst content (-64 or
-65; the open loop measured every idle burst at the same step), so its soak
compares only its softkey row: the 8290's lab storage keeps the net monitor
on.

The 6210 was left out until 2026-12-30: its laboratory machine is configured
apart from the others. Its reported level climbed from -88 to -9 dBm during a
call. With the model it holds -58 dBm for the whole call, and its call speed
is the same within the noise of three interleaved runs.
It also registers about a second sooner, which can open its traffic channel
just before a SACCH block starts. The phone is not on the channel yet (first
burst 12 frames in), so that block has no first burst and cannot decode; the
6210 check now allows that one block and no later one.

Every ROM6 lab gate was rerun on all 13 products. The phones now see a
level that follows their own gain, so reviewed frames changed in three
expected ways, each checked by pixel diff against the old frame:
- signal bars rise to full on the 6250, 3310, 3330, 3350, 5510 and 5210;
- the 8290 camps on 561 rather than 562, and the 8855's and 8290's net
  monitor pages show their new level fields;
- the 8890's "message sent" note is caught at another frame of its animated
  icon.

With those re-reviewed, every lab call, state round trip, registration, SIP
and SMS gate passes, and `make verify-rom6-out-of-box` passes for all 14
products.

Phones also camp about a second sooner, so registration now overlaps typing
the security code:
- The 8850, 8210 and 8855 decline a call that arrives during code entry, so
  their SIP host now calls 30 s after registration, as for the 8290.
- The 3310 and 3350 show "Date and time updated" while the code is typed,
  and the note takes the code's OK, so their OK now comes at 16 s, as the
  3330's already did.
- The 3310 and 3350 SMS gates then exposed an older fault in the lab
  storage: once the lab's registration MM Information had arrived, the
  phone rejected every security code, 12345 included.

**The lab storage's scrambled security code belonged to another IMEI.**
Besides the clear code at 0110, these journals keep the code scrambled:
packed digits (length, then BCD) XOR the ASCII IMEI digits 11 to 14 XOR
e2163bbc, the 3350's table at 45c3ac. The check at 39fa14 scrambles the
entered code the same way (39f7f8, keyed by the IMEI from 32f8dc) and
compares it with the RAM copy at 1245ac. Boot rebuilds that copy from the
clear code without storing it, so the lab call, which carries no MM
Information, never noticed. A network time update makes the firmware
reload its settings group, record 0674 included, and the stored value
returns. The donor journals hold 12345 scrambled for their own IMEIs, and
the lab provisioned the example IMEI ending 0017:

| product | record | stored | IMEI digits 11-14 for 12345 |
|---|---|---|---|
| 3350, 5510 | 0674 | d33039dd | 4461 |
| 3310 | 066c | d4373edc | 3310 |
| 5210 | 0680 | d5313ad9 | 2555 |

Each product's example IMEI now ends with those digits, a valid check digit
included, as the 8850, 8210 and 8250 fixtures already did for their
acquired codes. Their default flash images and pins changed with it, and
all their gates pass. The 5510 and 5210 had not met the fault in a gate.

The 3310's SIP host now also calls 30 s after registration, since its code
entry ends later.

*Follow-up, 2026-12-20: the 3410 and 3330.* Both were first left on the
example IMEI. Their firmware has the same check as the 3350 (3410: 3d8d32
against RAM 12eb54; 3330: 3894b0 against RAM 1265d0; both item 0701 and key
e2163bbc), so their 0644 (d1363ed4) and 0674 (d43537dc) are the scrambled
code, 12345 for 621/8 and 318/0. Both now get those IMEIs. The two problems
the matching IMEIs seemed to cause were timing:

- **3330.** The IMEI changes the phone's random access, so with it the first
  access succeeds and registration ends about 0.9 s earlier, overlapping the
  code's OK. Everything after moves by a second, and the lab's first time
  digit came before the Time prompt. The prompt had been only 0.5 s ahead of
  that key even on the old IMEI. The clock keys now come 2 s later, at least
  1.5 s after each prompt.
- **3410.** It did not reject its code. It hung in its flash erase loop
  (RAM 17d344..17d3ca) and never acknowledged the Location Update Accept,
  until the CCONT watchdog reset it 43 s later. The loop polls SR7 and
  suspends the erase (B0h) whenever an IRQ or FIQ is pending. Here a FIQ0
  that the DSP raised at 14.142067 s reached the ARM at 14.142095 s, after the
  erase had completed at 14.142095: the ARM had run ahead to the flash timer,
  and the C54x caught up only then. Suspending a finished erase returns the
  ST part to Read Array (M28W640EC Table 32, Erase complete, B0h), and the
  poll then reads the array byte at 3fff01 (60) forever. On the phone the FIQ
  comes 28 us before completion, a normal suspend. The ST flash now asks the
  scheduler for a 1 us interleave while an operation runs
  (`patches/mame-intelfsh-st-interleave.patch`), within an ARM7's own
  interrupt latency, so the FIQ reaches the ARM within a microsecond of the
  DSP raising it. Only the 3410 uses this part.

**ROM4 siblings have muted audio.** With their keys fixed, the 6130, 6190,
5190, 5130 and 6150 carry calls, but the lab measures their earpiece tone
about 35 dB below the 5110's (amplitude 6 to 14 against 856) and their
uplink tone reaches the remote at 0.4 % to 3 %, below the 50 % the soak
requires. The 5110i, the only sibling whose lab EEPROM carries the 5110
profile's tuning and parameter records, measures at the 5110's level and
passes. As `run_rom4_lab_registration.py` notes for the 5110i, without those
records the DSP takes erased gain tables. The 6150 also missed its
traffic-channel FACCH. Their lab gates never checked speech levels.

*Fixed: three 5110 records.* The siblings' MCUs read the 5110's EEPROM
records in the 5110's order (I2C traces of every phone's start-up reads),
each layout at its own offsets, and their lab EEPROMs had those records
erased. Restoring the 5110 records one at a time on the 5130 (which uses the
5110's own offsets), and leaving each out in turn, isolates three:

| 5110 record | 5130 | 6130 | 6190, 5190 | 6150 | Erased |
| --- | --- | --- | --- | --- | --- |
| 0x120..0x133, `027c027c014a015d...`, apparently ADC calibration pairs | 0x120 | 0x120 | 0x200 | own, kept (0x168) | on about two start-ups in three, a one-shot "Battery low" popup at the first idle |
| DSP configuration word `0xdf29` (record `00e0 df29` at 0x210) | 0x212 | 0x320 | 0x41a | 0x2da | uplink tone about 1 200 instead of 36 000 |
| 0x214..0x21b, `0105050505000000` | 0x214 | 0x324 | 0x41c | 0x2dc | earpiece tone about 20 instead of 1 850 |

The MCU writes the configuration word to DSP shared RAM 0x0bc at start-up
(the 5110 writes `df20`, `df21`, then `df29`); erased, the siblings wrote
`fff6`, `fffe`, `ffff`. With it the DSP programs COBBA register 9 per frame
(`0xe00` on the 5130, `0x909` on the 5110); without it, once, as `0xccf`.
The 6130 reads the word as the last-but-one word of its 148-byte record
(0x290), the 6190 and 5190 as the last word of theirs (0x388); a record
filled with numbered words, read back at 0x0bc, locates it. No other record changes either audio level, and the
5110's later records (0x298) make the siblings report a headset at idle, so
only these three are copied (`SIBLING_RECORDS` in
`make_5110_eeprom_profile.py`, donor values, not the siblings' own
calibration). With them all four measure at the 5110's level
(earpiece about 1 860, remote 0.88) with no popup.

The 6150 reads its records in the same order at other offsets: ADC records
at 0x168..0x17b (its template's own, close to the 5110's, so kept), the
word at 0x2da (its template had `0x0dca`, written to 0x0bc in place of
`df29`; the template's `df29` at 0x388 is never sent) and the audio record at
0x2dc. With the word alone the remote microphone recovers (0.92) and the
earpiece stays at about 35; with both, earpiece 1 856 and remote 0.905.

The 6190 used to hold start-up screens past the soak's default 15-second idle
and its soak waited for them; its lab EEPROM no longer has any
([start-up notes](rom4_rf_control.md)). One 5190 run missed an outgoing
call (no channel request after the dialled
number; three earlier calls fine); a six-call rerun passed. The cause was the
lab battery voltage: see the 2026-12-18 findings.

**The bridge crash.** The bridge deleted its pjsua2 `AudioMediaPort` at the
end of every call. pjmedia's conference clock thread calls every registered
port on every tick, connected or not, and in pjproject 2.16 removing a port is
only queued, so the clock thread can call a port whose Python object has
already been freed. The heap corruption appeared a call later: pjsua2
dispatched the next call's `onCallState` to a `Port`. A test that drops ports
while audio flows crashes within a few hundred iterations; gdb places the fault
in `SwigDirector_AudioMediaPort::onFrameReceived` on the `clock` thread.
Keeping dropped ports alive for 2 s does not help, because the clock keeps
calling them. The bridge now keeps one port for its lifetime: each call's audio
connects to it, and it reads the current call's queues. `close()` deletes the
port only after the null sound device's one-second idle timeout has stopped
the clock.

**Downlink pacing.** Two 10-minute calls on the 5110 (`--calls 2 --talk 600`)
showed the bridge dropping about 2 downlink frames every second: 1243 and 1292
per call. PJSUA delivered 30 000 frames, 50 a second, but the bridge
forwarded only 28 750 to the handset, 47.9 a second. It paced each frame 20 ms
after the previous one was actually taken, and its loop polls every 5 ms, so
each polling delay stretched the next period. The bridge now keeps a fixed
20 ms grid while frames are taken within half a frame of it, and restarts the
grid after a longer stall; it still never bursts or catches up. The same calls
now drop 0 frames (incoming) and 28 (outgoing), and the handset receives all
30 000.

The drops that remained came at call start. On an outgoing call the remote
answers and starts sending about 0.75 s before the GSM call connects (SIP 200
OK, then the network's CONNECT). The bridge queued that audio, so its 8-frame
downlink queue filled with the oldest frames and dropped about 29 newer
ones. After connect the handset played those 160 ms of stale audio first, and
the queue stayed full for the rest of the call. That kept 160 ms of extra
downlink latency and dropped a frame on any jitter. The bridge now discards
downlink audio until the handset reports the call connected, and counts it as
`early` (about 37 frames per outgoing call), not as a drop. Four-call 6210
and 6130 soaks drop 0 frames in either direction (previously 30 per outgoing
call).

## Findings, 2026-12-18: the 5190's missed outgoing calls

Nineteen 30-minute 5190 rounds on five lanes (about 30 outgoing calls a
round) lost four outgoing calls at random points, about one in 100. Each
call never left the handset. The screen showed the dialled number and the
Call softkey. The keypad wasn't the cause: a key-register trace showed the
Menu (Call) press and release scanned and dispatched as usual, and pressing
Call again on the saved failure state worked.

Replaying from the `pre-dial` state of one failure, with the original key
times, failed every time. Moving the digits 50 ms later, or Call two seconds
later, made it pass. The MMI's message queue showed the difference. In the
failing replay a battery-low warning (message 0x4729, sent by the charging
monitor once every 60 s) arrived while the seventh digit was held. The editor
then handled the Call press as an editor key instead of sending the dial
request (0xa2e), and call control was never reached. Skipping that one send in
the failing replay placed the call.

The warning came from the lab battery input. ROM4 reads CCONT ADC2 at
1500/232 mV per bit, and the lab fed 554, the pack's rated 3.6 V. The
firmware shows that as one bar and warns every minute. A charged pack rests
near 4.1 V, which is 634. At 600 (3.88 V) the phone shows two bars; at 634
and above, four bars and no warning. The 8290 also gets 554, but its ROM6
conversion already shows four bars there, so it is unchanged.

The first fix covered the 5190 and 5110i. A sweep of every ROM4 model (one
30-minute round each) then lost the 5130's first outgoing call the same way:
the 6130, 6190, 5130 and 6150 lab machines took 554 from a shared input
default. Replaying that dial at 554 failed every time and placed the call at
634. All six ROM4 lab phones now default to 634 (`ROM4_CHARGED_VBATT`), and
the lab gates set it on their research machines too. The research fixtures
themselves keep 554, which their own checks expect. The lab-call gates'
in-call screens changed only in the battery bars: each old frame, with its
bars cleared above the first, matches the old hash.

A real phone on a low battery would interrupt dialling the same way, so the
firmware behaviour isn't a bug; the emulator's mistake was a flat battery.
With ADC2 raised, the failing replay places its call.

The soak change confirmed the timing. The 0.5 s pause after the `pre-dial`
save happened to put the first outgoing call's seventh digit on the first
warning, and the four rounds run that way before the fix all failed at that
call. Since the fix that call passes. Two lanes of two 30-minute rounds on the
fixed build (about 120 outgoing calls) missed none; at the old random rate
about one miss would be expected, so that count alone proves little.

### Sweep with the charged battery, 2026-12-18

One 30-minute round of every lab-call model, two at a time. All passed.
The 5110, 5110i and 5190 rounds ran on the first fix, which already gave
those three (and the 5110's own profile) a charged pack; the other ROM4
rounds ran on the final build.

| Model | Calls | Model | Calls |
| --- | ---: | --- | ---: |
| 5110 | 62 | 6210 | 62 |
| 5110i | 61 | 8210 | 61 |
| 5190 | 61 | 8850 | 61 |
| 5130 | 61 | 8890 | 61 |
| 6130 | 61 | 6250 | 61 |
| 6190 | 61 | 8250 | 61 |
| 6150 | 60 | 3350 | 61 |
| | | 5510 | 61 |
| | | 3410 | 61 |
| | | 3310 | 61 |
| | | 3330 | 60 |
| | | 5210 | 61 |
| | | 8290 | 61 |
| | | 8855 | 61 |

## Save-state stress

```sh
make stress-state SOAK_MODEL=nmp5   # one model, about 3 minutes
make stress-state-all               # every lab-call model
```

`tools/run_state_stress.py` checks that a save holds the whole machine. A
reference run boots the lab phone with nothing outside the emulator (no SIP
bridge: the lab cell is in the emulator), registers, then dials three calls
from 60 s and ends each after 12 s. It saves every emulated second. Twelve
forks then start fresh MAME processes from randomly chosen saves and replay
the same timeline for 10 s. Every save a fork makes must be byte-identical,
decompressed, to the reference's save at the same instant. On a difference
the tool names the save items that differ (`tools/save_layout.lua` maps the
image from MAME's own item lists) and keeps the evidence in
`tmp/state-stress/`.

The timeline (`tools/state_stress.lua`) avoids three things that differ
between runs without being emulation state:

- It runs from the per-frame callback, not `emu.wait()`: Lua's wait timers
  sit in the scheduler's timer table, which is in every save.
- The reference loads each save back on the next frame. MAME's Lua engine
  resets its own timer on every load, so the reference passes through the
  same loads the forks start with.
- Input levels are not in a save. A fork holds the keys the timeline holds
  at its save, for one frame before it loads, so a key with a change
  callback sees no fresh press after the load.

### Findings, 2026-12-19

The 5510's MU-4 keyboard HLE kept its FBUS state out of the save: whether
the power-up indication had been sent, the frame sequence number and any
partly received frame. A restored 5510 therefore dropped every key until
the phone sent another frame: its forks diverged at the first key after the
fork, in the DSP's AccIF receive queue. The state is now saved (the partial
frame through a fixed buffer filled before each save).

With that, all 21 lab-call models pass with 12 forks each, covering boot,
registration, dialling, calls, clearing and idle. As a check of the check,
removing one of the new save items again makes the 5510's fork from 54 s
fail at its first save after a key press, naming that item and the AccIF
queue.
