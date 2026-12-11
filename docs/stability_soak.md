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
  the first minute;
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

The drops that remain come at call start. On an outgoing call the remote
answers and starts sending before the GSM call connects, so the bridge's
8-frame downlink queue overflows with audio the handset can't hear yet. In
the short-call soaks (8 s calls, before the pacing fix) the counts were about
45 per outgoing call and 10 per incoming call.
