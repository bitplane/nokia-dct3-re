#!/usr/bin/env python3
"""A long SIP session on one native lab handset: stability under use.

The handset runs its own MCU and DSP on the laboratory cell, throttled and
headless, with the cell accepting both call directions. A ROM6 model key
(run_rom6_lab_call.py's; npe3 is the 6210) runs that composition with its
synthetic records; a ROM4 normal machine (noki5110, noki6130, ...) runs out of
the box, whose lab cell defaults already take calls both ways. After its start-up keys (security code, clock prompts)
and registration, calls alternate until --minutes have passed or --calls are
done: a PJSUA remote calls the handset, which answers with its own key and
the remote hangs up; then the handset dials 1234567, a remote answers and the
handset hangs up. The handset idles between calls.

Every call must carry speech both ways (the bridge requires 100 frames each
way and the remote must hear the handset's 500 Hz microphone tone). Across
the session the handset must not move its DSP reset line after registration,
its idle screen must return after every call, and MAME must keep up with real
time and not grow without bound. The health samples (wall time, emulated
time, resident memory) and per-call media counts go to summary.json.
"""
import argparse
import asyncio
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.lab_host_call_client import MICROPHONE_HZ, TONE_HZ  # noqa: E402
from tools.run_npe3_native import configure_cell_power  # noqa: E402
from tools.run_rom4_lab_registration import OUT_OF_BOX as ROM4_OUT_OF_BOX, command as rom4_command  # noqa: E402
from tools.run_rom4_lab_sip_call import recorded_fraction, wait_for_http  # noqa: E402
from tools.run_rom6_lab_call import DIALLED, MODELS, prepare, schedule  # noqa: E402
from tools.run_sip_stack_probe import write_tone  # noqa: E402

RESET = 'native_dsp_reset_line:'
# ROM4 normals: the Navi key (Menu) answers, sends a dialled number and hangs up.
ROM4 = {machine: dict(name=machine[4:], send='Menu', end='Menu', rom4=True)
        for machine in ('noki5110', *ROM4_OUT_OF_BOX)}
# The 6130, 6190 and 6150 have their own Send and End keys, and OK on a softkey.
ROM4['noki6130'].update(send='Send', end='End', ok='Left Softkey')
ROM4['noki6190'].update(send='Send', end='End', ok='Left Softkey / Menu')
ROM4['noki6150'].update(send='Send', end='End / Mode', ok='Left Softkey')
# The siblings power up to their phone Security code prompt, which refuses
# calls: from 14 s they enter the default 12345 and OK, as the lab call does.
for machine in ROM4_OUT_OF_BOX:
    ROM4[machine]['security_code'] = True
# The 6150 on its untuned cell completes Location Updating near 41 s.
ROM4['noki6150']['sip_delay'] = 35
MODELS = {**MODELS, **ROM4}
# Arguments the single-run compositions add that a soak must not have.
DROPPED = {'-nothrottle': 0, '-verbose': 0, '-seconds_to_run': 1, '-autoboot_script': 1}


def without_single_run(command):
    kept, skip = [], 0
    for part in command:
        if skip:
            skip -= 1
        elif part in DROPPED:
            skip = DROPPED[part]
        else:
            kept.append(part)
    return kept
TICK = re.compile(r'lab_soak_tick: t=([\d.]+)')


def setup_events(model):
    """The product's start-up keys, without the registration run's snapshot."""
    if model.get('rom4'):
        if not model.get('security_code'):
            return []
        keys = [f'Keypad {digit}' for digit in '12345'] + [model.get('ok', 'Menu')]
        return [(14 + index * 0.5, key, 0.22) for index, key in enumerate(keys)]
    events, _ = schedule(model, 'registration')
    return [event for event in events if not event[1].startswith('@')]


# The idle comparison leaves out the status edges: the signal and battery
# bars at the sides and the clock line some products show at the top.
IDLE_BODY = (8, 8, 76, 48)
# The 8290's lab storage keeps Net monitor test 01 on: its main area shows the
# live received level and C1/C2, which move by a dB from burst to burst. Only
# its softkey row (Menu, Names) is compared.
SOFTKEY_ROW = (8, 39, 76, 48)
MODELS['nsb7'] = dict(MODELS['nsb7'], idle_body=SOFTKEY_ROW)


def idle_digest(path, body=IDLE_BODY):
    from PIL import Image
    with Image.open(path) as image:
        return hashlib.sha256(image.convert('L').crop(body).tobytes()).hexdigest()[:16]


def resident_kib(pid):
    try:
        for line in Path(f'/proc/{pid}/status').read_text().splitlines():
            if line.startswith('VmRSS:'):
                return int(line.split()[1])
    except OSError:
        pass
    return None


def settled_memory(samples, first_cleared):
    """Resident sizes once boot and the first call have allocated what they keep.

    The first call adds about 40 MiB once; later calls add almost nothing
    (6190, eight calls: 226 MiB after the second and after the last)."""
    start = max(samples[0]['wall'] + 60, first_cleared) if samples else 0
    return [sample['rss_kib'] for sample in samples if sample['rss_kib'] and sample['wall'] >= start]


def speed_windows(samples, span):
    """Emulated seconds per wall second over consecutive windows of about span seconds."""
    windows, start = [], None
    for sample in samples:
        if sample['emulated'] is None:
            continue
        if start is None:
            start = sample
        elif sample['wall'] - start['wall'] >= span:
            windows.append((sample['emulated'] - start['emulated']) / (sample['wall'] - start['wall']))
            start = sample
    return windows


class Soak:
    def __init__(self, args, base, model, machine, head):
        self.args, self.base, self.model, self.machine, self.head = args, base, model, machine, head
        self.directory = base / 'handset'
        self.commands = self.directory / 'commands'
        self.bridge_log = base / 'sip-bridge.log'
        self.processes = []
        self.calls = []
        self.samples = []
        self.resets_at_ready = None
        self.log_offset = 0
        self.emulated = None

    def log(self, message):
        print(f'[{time.monotonic() - self.started:8.1f}s] {message}', flush=True)

    def send(self, *lines):
        with self.commands.open('a') as file:
            file.write(''.join(line + '\n' for line in lines))

    def key(self, name, seconds=0.15):
        self.send(f'key {name} {seconds}')

    def bridge_count(self, marker):
        return self.bridge_log.read_text(errors='replace').count(marker)

    def handset_log(self):
        return (self.directory / 'error.log').read_text(errors='replace')

    def check_processes(self, what):
        for process in self.processes:
            if process.returncode is not None:
                raise RuntimeError(f'a process exited ({process.returncode}) while {what}')

    async def wait_bridge(self, marker, count, timeout, what):
        deadline = time.monotonic() + timeout
        while self.bridge_count(marker) < count:
            self.check_processes(f'waiting for {what}')
            if time.monotonic() > deadline:
                raise RuntimeError(f'timed out waiting for {what}')
            await asyncio.sleep(0.1)

    async def wait_handset(self, marker, timeout, what):
        deadline = time.monotonic() + timeout
        while marker not in self.handset_log():
            self.check_processes(f'waiting for {what}')
            if time.monotonic() > deadline:
                raise RuntimeError(f'timed out waiting for {what}')
            await asyncio.sleep(0.2)

    def latest_tick(self):
        """The newest emulated-time tick, reading only what the log gained."""
        try:
            with (self.directory / 'error.log').open('rb') as file:
                file.seek(self.log_offset)
                data = file.read()
        except OSError:
            return self.emulated
        end = data.rfind(b'\n') + 1
        self.log_offset += end
        ticks = TICK.findall(data[:end].decode(errors='replace'))
        if ticks:
            self.emulated = float(ticks[-1])
        return self.emulated

    async def sample(self, handset):
        while handset.returncode is None:
            self.samples.append(dict(wall=round(time.monotonic() - self.started, 1),
                                     emulated=self.latest_tick(), rss_kib=resident_kib(handset.pid)))
            await asyncio.sleep(self.args.sample)

    async def remote(self, call, *arguments):
        """A PJSUA remote for one call, recording what it hears."""
        port = self.args.sip_port
        log = (self.base / f'remote-{call}.log').open('w')
        return await asyncio.create_subprocess_exec(
            str(self.args.pjsua), '--null-audio', '--no-tcp', '--no-vad', '--clock-rate=8000',
            '--bound-addr=127.0.0.1', '--ip-addr=127.0.0.1', f'--local-port={port}',
            *(f'--dis-codec={codec}' for codec in ('speex', 'iLBC', 'GSM', 'G722', 'PCMA')),
            f'--play-file={self.base / "remote.wav"}', '--auto-play',
            f'--rec-file={self.base / f"remote-{call}.wav"}', '--auto-rec',
            '--id', f'sip:4420@127.0.0.1:{port}', *arguments,
            stdin=asyncio.subprocess.PIPE, stdout=log, stderr=asyncio.subprocess.STDOUT)

    async def quit(self, process):
        try:
            process.stdin.write(b'q\n')
            await process.stdin.drain()
            await asyncio.wait_for(process.wait(), 10)
        except (asyncio.TimeoutError, BrokenPipeError, ConnectionResetError):
            process.kill()
            await process.wait()

    async def incoming(self, call, ended):
        # Dialled calls alert too, so count from this call's start.
        alerting = self.bridge_count('SIP handset alerting')
        answered = self.bridge_count('SIP physical answer')
        remote = await self.remote(call, f'sip:dct3@127.0.0.1:{self.args.sip_port + 1}')
        try:
            await self.wait_bridge('SIP handset alerting', alerting + 1, 60, 'the handset to ring')
            await asyncio.sleep(1)
            self.key(self.model['send'])
            await self.wait_bridge('SIP physical answer', answered + 1, 30, 'the answer')
            await asyncio.sleep(self.args.talk)
            remote.stdin.write(b'h\n')
            await remote.stdin.drain()
            await self.wait_bridge('SIP bridge ended', ended + 1, 60, 'the call to clear')
        finally:
            await self.quit(remote)

    async def outgoing(self, call, ended):
        confirmed = self.bridge_count('SIP confirmed status=200')
        remote = await self.remote(call, '--auto-answer=200')
        try:
            await asyncio.sleep(1)
            # A state to replay the dial from if this call fails.
            self.send('save pre-dial', 'wait 0.5')
            for digit in DIALLED:
                self.key(f'Keypad {digit}')
            self.key(self.model['send'])
            await self.wait_bridge('SIP confirmed status=200', confirmed + 1, 60, 'the remote to answer')
            await asyncio.sleep(self.args.talk)
            self.key(self.model.get('end', 'End'))
            await self.wait_bridge('SIP bridge ended', ended + 1, 60, 'the call to clear')
        finally:
            await self.quit(remote)

    async def run(self):
        self.started = time.monotonic()
        write_tone(self.base / 'remote.wav', TONE_HZ)
        self.commands.write_text('')
        environment = {k: v for k, v in os.environ.items() if not k.startswith(('NOKIA_DCT3_', 'ROM6_LAB_'))}
        environment['LAB_SOAK_COMMANDS'] = str(self.commands)
        environment['LAB_SOAK_SETUP'] = ';'.join(f'{at}|{name}|{held}' for at, name, held in setup_events(self.model))
        bridge_environment = dict(os.environ, PYTHONPATH=os.pathsep.join(
            filter(None, (self.args.pjsua2, os.environ.get('PYTHONPATH')))))
        command = [*self.head, '-snapshot_directory', 'snap', '-skip_gameinfo', '-nonvram_save', '-http', '-http_port', str(self.args.http_port),
                   '-autoboot_delay', '0', '-autoboot_script', str(ROOT / 'tools/lab_soak_input.lua')]
        sampler = None
        try:
            with (self.directory / 'console.log').open('wb') as console, self.bridge_log.open('w') as bridge_log:
                handset = await asyncio.create_subprocess_exec(
                    *command, cwd=self.directory, env=environment, stdout=console, stderr=asyncio.subprocess.STDOUT)
                self.processes.append(handset)
                sampler = asyncio.create_task(self.sample(handset))
                await wait_for_http(self.args.http_port, handset)
                bridge = await asyncio.create_subprocess_exec(
                    sys.executable, str(ROOT / 'tools/dct3_sip_bridge.py'),
                    '--url', f'ws://127.0.0.1:{self.args.http_port}/nokia/dct3/calls',
                    '--destination', f'sip:remote@127.0.0.1:{self.args.sip_port}',
                    '--sip-port', str(self.args.sip_port + 1), '--calls', '0',
                    '--require-frames', '100', env=bridge_environment,
                    stdout=bridge_log, stderr=asyncio.subprocess.STDOUT)
                self.processes.append(bridge)
                await self.wait_bridge('SIP registration ready', 1, 180, 'registration')
                await self.wait_handset('lab_soak_setup: done', 180, 'the start-up keys')
                self.log('registered; start-up keys done')
                await asyncio.sleep(max(self.args.idle, self.model.get('sip_delay', 0)))
                self.resets_at_ready = self.handset_log().count(RESET)
                self.send('snap idle-0')
                deadline = self.started + self.args.minutes * 60
                call = 0
                while (call < self.args.calls) if self.args.calls else (time.monotonic() < deadline):
                    call += 1
                    ended = self.bridge_count('SIP bridge ended')
                    direction = 'incoming' if call % 2 else 'outgoing'
                    try:
                        await getattr(self, direction)(call, ended)
                    except RuntimeError:
                        # Keep the handset's screen and state at the failure.
                        self.send(f'snap fail-{call}', f'save fail-{call}')
                        await asyncio.sleep(3)
                        raise
                    counts = json.loads(re.findall(r'SIP bridge ended (\{[^\n]+\})',
                                                   self.bridge_log.read_text(errors='replace'))[-1])
                    self.calls.append(dict(call=call, direction=direction,
                                           cleared_wall=round(time.monotonic() - self.started, 1), **counts))
                    sample = self.samples[-1] if self.samples else {}
                    self.log(f'call {call} {direction}: cleared {json.dumps(counts)} '
                             f'rss={sample.get("rss_kib")}KiB emulated={sample.get("emulated")}')
                    await asyncio.sleep(self.args.idle)
                    self.send(f'snap idle-{call}')
                await asyncio.sleep(1)
                self.check_processes('finishing')
        finally:
            for process in reversed(self.processes):
                if process.returncode is None:
                    process.terminate()
                    try:
                        await asyncio.wait_for(process.wait(), 15)
                    except asyncio.TimeoutError:
                        process.kill()
                        await process.wait()
            if sampler:
                await sampler

    def verify(self):
        failures = []
        for entry in self.calls:
            fraction = recorded_fraction(self.base / f'remote-{entry["call"]}.wav', MICROPHONE_HZ)
            entry['remote_microphone'] = round(fraction, 3)
            if fraction < 0.5:
                failures.append(f'call {entry["call"]}: the remote did not hear the microphone tone ({fraction:.3f})')
        if not self.calls:
            failures.append('no calls completed')
        text = self.handset_log()
        if 'LUA ERROR' in text or 'LUA ERROR' in (self.directory / 'console.log').read_text(errors='replace'):
            failures.append('the input script failed')
        resets = text.count(RESET) - (self.resets_at_ready or 0)
        if resets:
            failures.append(f'the DSP reset line moved {resets} times after registration')
        snaps = sorted((self.directory / 'snap').glob('idle-*.png'), key=lambda path: int(path.stem.split('-')[1]))
        if len(snaps) != len(self.calls) + 1:
            failures.append(f'{len(snaps)} idle snapshots, expected {len(self.calls) + 1}')
        digests = [idle_digest(path, self.model.get('idle_body', IDLE_BODY)) for path in snaps]
        if len(set(digests)) > 1:
            failures.append(f'the idle screen differs between calls: {digests}')
        speeds = speed_windows(self.samples, 60)
        settled = settled_memory(self.samples, self.calls[0]['cleared_wall'] if self.calls else 0)
        growth = (settled[-1] - settled[0]) // 1024 if settled else None
        if speeds and min(speeds) < self.args.min_speed:
            failures.append(f'emulation fell to {min(speeds):.3f}x real time (minimum {self.args.min_speed})')
        if growth is not None and growth > self.args.max_growth:
            failures.append(f'resident memory grew {growth} MiB (limit {self.args.max_growth})')
        summary = dict(model=self.model['name'], machine=self.machine, calls=len(self.calls),
                       wall_seconds=round(time.monotonic() - self.started),
                       emulated_seconds=self.emulated, idle_screens=sorted(set(digests)),
                       speed_min=round(min(speeds), 3) if speeds else None,
                       speed_mean=round(sum(speeds) / len(speeds), 3) if speeds else None,
                       rss_mib_first=settled[0] // 1024 if settled else None,
                       rss_mib_last=settled[-1] // 1024 if settled else None, rss_growth_mib=growth,
                       dropped_total=sum(entry.get('dropped', 0) for entry in self.calls),
                       early_total=sum(entry.get('early', 0) for entry in self.calls),
                       failures=failures, call_details=self.calls, samples=self.samples)
        (self.base / 'summary.json').write_text(json.dumps(summary, indent=1) + '\n')
        return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('model', choices=MODELS, help='ROM6 lab model key (npe3 is the 6210)')
    parser.add_argument('--minutes', type=float, default=30, help='wall-clock session length')
    parser.add_argument('--calls', type=int, default=0, help='a fixed number of calls instead of --minutes')
    parser.add_argument('--talk', type=float, default=8, help='wall-clock seconds of conversation per call')
    parser.add_argument('--idle', type=float, default=15, help='wall-clock seconds idle before and between calls')
    parser.add_argument('--sample', type=float, default=10, help='seconds between health samples')
    parser.add_argument('--min-speed', type=float, default=0.9,
                        help='slowest acceptable emulated/wall ratio over any minute')
    parser.add_argument('--max-growth', type=int, default=64, help='MiB of resident memory growth allowed')
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    parser.add_argument('--pjsua', type=Path, required=True)
    parser.add_argument('--pjsua2', default=os.environ.get('SIP_PYTHON_PATH', ''))
    parser.add_argument('--sip-port', type=int, default=25200, help="the remote's SIP port; the bridge takes the next one")
    parser.add_argument('--http-port', type=int, default=18121)
    parser.add_argument('--keep', action='store_true', help='keep the evidence even when the soak passes')
    parser.add_argument('--eeprom', type=Path, help='ROM4: boot from this EEPROM instead of the default')
    args = parser.parse_args()
    args.mame, args.pjsua = args.mame.resolve(), args.pjsua.resolve()
    model = MODELS[args.model]
    scratch = ROOT / 'tmp/native-gates'
    scratch.mkdir(parents=True, exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix=f'{args.model}-sip-soak.', dir=scratch))
    soak = None
    try:
        directory = base / 'handset'
        directory.mkdir()
        if args.model in ROM4:
            machine = args.model
            head = without_single_run(rom4_command(ROOT, directory, machine, args.mame))
            if args.eeprom:
                # A trial EEPROM in place of the machine's default.
                shutil.copyfile(args.eeprom, directory / 'nvram' / machine / 'eeprom')
        else:
            machine = prepare(base, args.model, True, args.mame)
            configure_cell_power(directory, machine, 'handset33', incoming_call=True, traffic_assignment=True,
                                 call_ack=True, clear_call=True, sacch=True, accept_outgoing_service=True,
                                 proceed_outgoing_call=True, speech=True)
            head = [str(args.mame), machine, '-rompath', f'{base / "roms"};{ROOT / "roms"}',
                    '-nvram_directory', str(base / 'nvram'), '-cfg_directory', 'cfg', '-noreadconfig',
                    '-video', 'none', '-sound', 'none', '-log']
        soak = Soak(args, base, model, machine, head)
        asyncio.run(soak.run())
        error = None
    except (OSError, RuntimeError, ValueError, asyncio.TimeoutError) as caught:
        error = caught
    try:
        summary = soak.verify() if soak else dict(failures=[])
    except OSError as caught:
        summary = dict(failures=[f'verification: {caught!r}'])
    if error:
        summary['failures'].insert(0, f'session: {error!r}')
        (base / 'summary.json').write_text(json.dumps(summary, indent=1) + '\n')
    for entry in summary.get('call_details', []):
        print(json.dumps(entry))
    print(' '.join(f'{key}={value}' for key, value in summary.items()
                   if key not in ('call_details', 'samples', 'failures')))
    if summary['failures']:
        print('\n'.join(f'  {failure}' for failure in summary['failures']))
        raise SystemExit(f'Native {model["name"]} lab SIP soak: FAIL; evidence retained: {base}')
    print(f'Native {model["name"]} lab SIP soak: PASS')
    if args.keep:
        print(f'evidence retained: {base}')
    else:
        shutil.rmtree(base)


if __name__ == '__main__':
    main()
