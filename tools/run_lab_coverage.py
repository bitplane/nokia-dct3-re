#!/usr/bin/env python3
"""Run the ordinary lab phones with the lab cell out of range.

`none` never has a signal and runs past the old no-cell resets (32 and 94 s).
`return` registers, loses the signal, gets it back, and is then paged.
`gap` loses it in a call twice: for 1.2 s, which the call survives, and for
2.5 s, just past the cell's radio link timeout, so that the handset may ask for
its call back (GSM 04.08 5.5.4). `drop` loses it in a call for 20 s: both sides
must give the call up, and the handset must take the next one.
Reports DSP reset-line releases after boot, location updates and page accesses.
No NVRAM or configuration is provisioned; at most two phones run at once."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.run_rom4_lab_registration import HEADLESS, OUT_OF_BOX as ROM4, PAGE_AT, PHONE_CODE_ANSWER_END  # noqa: E402
from tools.run_rom6_lab_call import MODELS, OUT_OF_BOX as ROM6, schedule  # noqa: E402

PHONES = ('noki5110', *ROM4, *ROM6.values())
# Boot itself pulses the line; no phone restarts legitimately after this.
BOOTED = 25.0
RESET = re.compile(r'native_dsp_reset_line: released=1 t=([\d.]+)')
SCENARIOS = {'none': ('0|off', 130), 'return': ('80|off;180|on;285|page', 300)}
CALLS = ('gap', 'drop')


def call_keys(machine):
    """The phone's page time, the keys that make it ready, Answer and End."""
    key = next((key for key, name in ROM6.items() if name == machine), None)
    if key:
        model = MODELS[key]
        events, _ = schedule(model, 'registration')
        ready = [(time, name) for time, name, _ in events if not name.startswith('@')]
        return model['page'], ready, model['send'], model.get('end', 'End')
    lab = ROM4.get(machine)
    if not lab:
        return 20, [], 'Menu', 'Menu'
    ok = {'nsb3ap5': 'Left Softkey / Menu', 'nsk3ap5': 'Left Softkey', 'nsm1ap5': 'Left Softkey'}.get(lab, 'Menu')
    code = [(14 + 0.5 * n, name) for n, name in enumerate([f'Keypad {d}' for d in '12345'] + [ok])]
    fields = {'menu': 'Menu', 'send': 'Send', 'end': 'End / Mode' if lab == 'nsm1ap5' else 'End'}
    # The 6130 and 6190 show start-up notes, the 6190 until about 32 s. A call lost
    # over them, with no key pressed, uncovers them again: the 6190 then asks
    # for its code once more and refuses the next call. Call from idle instead.
    page = 36 if lab in ('nsb3ap5', 'nsk3ap5') else PAGE_AT.get(lab, 20)
    return page, code, *(fields[name] for name in PHONE_CODE_ANSWER_END[lab])


def scenario_events(machine, scenario):
    """The run's coverage changes, pages and keys, and its length."""
    if scenario in SCENARIOS:
        return SCENARIOS[scenario]
    page, events, answer, end = call_keys(machine)
    events = events + [(page, 'page'), (page + 4, answer)]
    if scenario == 'gap':
        events += [(page + 8, 'off'), (page + 9.2, 'on'), (page + 13, 'off'), (page + 15.5, 'on'),
                   (page + 27, '@held'), (page + 27.1, end)]
        seconds = page + 32
    else:
        events += [(page + 8, 'off'), (page + 28, 'on'), (page + 55, '@idle'), (page + 55.1, 'page'),
                   (page + 59, answer), (page + 63, '@call'), (page + 63.1, end)]
        seconds = page + 68
    return ';'.join(f'{time:g}|{name}' for time, name in events), seconds


TCH = re.compile(r'npe3_tch_start: ')
DISC = 'npe3_tch_facch: kind=disc_ua '


def summarize_call(text):
    """What the two sides did about the lost signal, from the cell's own log."""
    lost = text.split('lab_coverage: state=off ')
    return {'channels': len(TCH.findall(text)), 'link_failures': text.count('npe3_radio_link_failure: '),
            'reestablished': text.count('npe3_raw_reestablishment: held=1'),
            'releases': text.count('npe3_radio_link_release: '), 'cleared': text.count(DISC),
            'connects': text.count('kind=connect_acknowledge '),
            'survived': len(lost) > 2 and lost[1].count('channel=sacch') >= 4 and not TCH.search(lost[1])}


def check_call(scenario, result):
    failures = []
    if scenario == 'drop':
        if (result['link_failures'], result['releases']) != (1, 1):
            failures.append('the cell did not release the lost call')
        if result['connects'] != 2 or result['cleared'] != 1:
            failures.append('the next call was not answered and cleared')
        return failures
    if not result['survived']:
        failures.append('a 1.2 s gap ended the call')
    if result['link_failures'] != 1:
        failures.append('the cell missed the radio link failure')
    if result['reestablished']:
        if result['channels'] != 2 or result['cleared'] != 1:
            failures.append('the re-established call was not carried and cleared')
    elif result['releases'] != 1:
        failures.append('the call was neither re-established nor released')
    return failures


def summarize(text):
    times = [float(t) for t in RESET.findall(text)]
    return {'boot_resets': sum(t < BOOTED for t in times), 'late_resets': [t for t in times if t >= BOOTED],
            'location_updates': text.count('npe3_raw_lu_accept: '), 'accesses': text.count('npe3_raw_agch: '),
            'page_accesses': text.count('npe3_bts_page_access: '),
            'uplink_lost': text.count('npe3_bts_uplink_lost: ')}


def run_phone(machine, args, base):
    coverage, seconds = scenario_events(machine, args.scenario)
    run = base / machine
    (run / 'cfg').mkdir(parents=True)
    command = [str(args.mame.resolve()), machine, '-rompath', str(ROOT / 'mame/roms'), '-nvram_directory', 'nvram',
               '-cfg_directory', 'cfg', '-snapshot_directory', 'snap', '-seconds_to_run', str(seconds),
               '-autoboot_delay', '0', '-autoboot_script', str(ROOT / 'tools/lab_coverage.lua'),
               *(flag for flag in HEADLESS if flag != '-verbose')]
    environment = {k: v for k, v in os.environ.items() if not k.startswith(('NOKIA_DCT3_', 'LAB_'))}
    environment['LAB_COVERAGE'] = coverage
    with (run / 'console.log').open('w') as output:
        status = subprocess.run(command, cwd=run, env=environment, stdout=output, stderr=subprocess.STDOUT).returncode
    text = (run / 'error.log').read_text(errors='replace') if (run / 'error.log').exists() else ''
    result = summarize(text)
    failures = []
    if status or text.count('lab_coverage: ') != len(coverage.split(';')):
        failures.append(f'did not run (status {status})')
    if result['late_resets']:
        failures.append('reset')
    if args.scenario in CALLS:
        result.update(summarize_call(text))
        failures += check_call(args.scenario, result)
    if args.scenario == 'none' and result['accesses']:
        failures.append('heard a cell with no signal')
    if args.scenario == 'return' and not result['location_updates']:
        failures.append('never registered')
    if args.scenario == 'return' and not result['page_accesses']:
        failures.append('did not answer the page after the signal returned')
    return machine, result, failures


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('scenario', choices=(*SCENARIOS, *CALLS))
    parser.add_argument('machines', nargs='*', metavar='machine', help='default: all of them')
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    parser.add_argument('--jobs', type=int, choices=(1, 2), default=2)
    parser.add_argument('--keep', action='store_true')
    args = parser.parse_args()
    unknown = set(args.machines) - set(PHONES)
    if unknown:
        parser.error(f'unknown machine: {", ".join(sorted(unknown))}')
    (ROOT / 'tmp').mkdir(exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix='lab-coverage.', dir=ROOT / 'tmp'))
    failed = 0
    with ThreadPoolExecutor(args.jobs) as pool:
        for machine, result, failures in pool.map(lambda m: run_phone(m, args, base), args.machines or PHONES):
            failed += bool(failures)
            print(machine, ' '.join(f'{k}={v}' for k, v in result.items()),
                  'FAIL: ' + ', '.join(failures) if failures else 'PASS', flush=True)
    if failed or args.keep:
        print(f'evidence retained: {base}')
    else:
        shutil.rmtree(base)
    return bool(failed)


if __name__ == '__main__':
    sys.exit(main())
