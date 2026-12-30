#!/usr/bin/env python3
"""A live SIP call from the ordinary 6250 that loses the lab cell's signal.

The 6250 dials 123 and a PJSUA party answers. `lost` never gets its signal
back: the cell must release the call and the remote party must be hung up.
`back` returns the signal just after the handset declares radio link failure:
the call moves to a new channel, the remote party stays connected and hears the
handset again, and End clears the call.
"""
import argparse
import asyncio
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.run_lab_coverage import summarize, summarize_call  # noqa: E402
from tools.run_rom4_lab_sip_call import run_sip_call  # noqa: E402

DIAL = [(26, 'Keypad 1'), (27, 'Keypad 2'), (28, 'Keypad 3'), (29, 'Send')]
OFF, BACK, END = 45, 47.5, 60
SCENARIOS = {'lost': (DIAL + [(OFF, 'off')], 65),
             'back': (DIAL + [(OFF, 'off'), (BACK, 'on'), (END, 'End')], 66)}
PHASE = re.compile(r'npe3_host_call: request=1 epoch=\d+ phase=(\w+) .*?t=([\d.]+)')
UPLINK = re.compile(r'uplink_tone_blocks=(\d+)')


def check(text, scenario):
    """Failures in the cell's log of one call."""
    result, failures = summarize_call(text), []
    if summarize(text)['late_resets']:
        failures.append('reset')
    phases = dict((name, float(time)) for name, time in PHASE.findall(text))
    if phases.get('connected', OFF) >= OFF or phases.get('ended', 0) <= OFF:
        failures.append(f'the call was not connected, then ended after the loss: {phases}')
    if result['link_failures'] != 1:
        failures.append('the cell missed the radio link failure')
    if scenario == 'lost' and (result['releases'], result['channels']) != (1, 1):
        failures.append('the lost call was not released')
    if scenario == 'back':
        if (result['reestablished'], result['channels'], result['cleared']) != (1, 2, 1):
            failures.append('the call was not re-established and cleared')
        if phases.get('ended', 0) <= END:
            failures.append('the call ended before the handset ended it')
        tone = UPLINK.findall(text)
        # The new channel carries the handset's speech for about ten seconds.
        if not tone or int(tone[-1]) < 300:
            failures.append(f'no handset speech on the new channel: {tone}')
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('scenario', choices=SCENARIOS)
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    parser.add_argument('--http-port', type=int, default=18113)
    parser.add_argument('--sip-port', type=int, default=25200)
    parser.add_argument('--pjsua', default=os.environ.get('SIP_PJSUA_BIN', ''))
    parser.add_argument('--pjsua2', default=os.environ.get('SIP_PYTHON_PATH', ''))
    parser.add_argument('--keep', action='store_true')
    args = parser.parse_args()
    if not args.pjsua or not args.pjsua2:
        parser.error('needs --pjsua and --pjsua2')
    events, seconds = SCENARIOS[args.scenario]
    (ROOT / 'tmp').mkdir(exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix='lab-coverage-sip.', dir=ROOT / 'tmp'))
    (run / 'cfg').mkdir()
    command = [str(args.mame.resolve()), 'noki6250', '-rompath', str(ROOT / 'mame/roms'), '-nvram_directory', 'nvram',
               '-cfg_directory', 'cfg', '-seconds_to_run', str(seconds), '-autoboot_delay', '0',
               '-autoboot_script', str(ROOT / 'tools/lab_coverage.lua'), '-noreadconfig', '-video', 'none',
               '-sound', 'none', '-log', '-skip_gameinfo', '-http', '-http_port', str(args.http_port)]
    environment = {k: v for k, v in os.environ.items() if not k.startswith(('NOKIA_DCT3_', 'LAB_'))}
    environment['LAB_COVERAGE'] = ';'.join(f'{time:g}|{name}' for time, name in events)
    failures = []
    try:
        asyncio.run(run_sip_call(command, run, root=ROOT, pjsua=args.pjsua, pjsua2=args.pjsua2,
                                 http_port=args.http_port, sip_port=args.sip_port, outgoing=True, talk=0,
                                 handset_env=environment))
    except (RuntimeError, asyncio.TimeoutError) as error:
        failures.append(f'SIP call: {error!r}')
    text = (run / 'error.log').read_text(errors='replace') if (run / 'error.log').exists() else ''
    failures += check(text, args.scenario)
    remote = (run / 'sip-remote.log').read_text(errors='replace') if (run / 'sip-remote.log').exists() else ''
    if 'state changed to CONFIRMED' not in remote or 'DISCONN' not in remote:
        failures.append('the remote party was not connected and then hung up')
    if failures:
        sys.exit(f'6250 SIP call, signal {args.scenario}: FAIL: {"; ".join(failures)}; evidence in {run}')
    print(f'6250 SIP call, signal {args.scenario}: PASS')
    if args.keep:
        print(f'evidence retained: {run}')
    else:
        shutil.rmtree(run)


if __name__ == '__main__':
    main()
