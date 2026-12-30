#!/usr/bin/env python3
"""Run the ordinary lab phones with the lab cell out of range.

`none` never has a signal and runs past the old no-cell resets (32 and 94 s).
`return` registers, loses the signal, gets it back, and is then paged.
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
from tools.run_rom4_lab_registration import HEADLESS, OUT_OF_BOX as ROM4  # noqa: E402
from tools.run_rom6_lab_call import OUT_OF_BOX as ROM6  # noqa: E402

PHONES = ('noki5110', *ROM4, *ROM6.values())
# Boot itself pulses the line; no phone restarts legitimately after this.
BOOTED = 25.0
RESET = re.compile(r'native_dsp_reset_line: released=1 t=([\d.]+)')
SCENARIOS = {'none': ('0|off', 130), 'return': ('80|off;180|on;285|page', 300)}


def summarize(text):
    times = [float(t) for t in RESET.findall(text)]
    return {'boot_resets': sum(t < BOOTED for t in times), 'late_resets': [t for t in times if t >= BOOTED],
            'location_updates': text.count('npe3_raw_lu_accept: '), 'accesses': text.count('npe3_raw_agch: '),
            'page_accesses': text.count('npe3_bts_page_access: '),
            'uplink_lost': text.count('npe3_bts_uplink_lost: ')}


def run_phone(machine, args, base):
    coverage, seconds = SCENARIOS[args.scenario]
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
    if args.scenario == 'none' and result['accesses']:
        failures.append('heard a cell with no signal')
    if args.scenario == 'return' and not result['location_updates']:
        failures.append('never registered')
    if args.scenario == 'return' and not result['page_accesses']:
        failures.append('did not answer the page after the signal returned')
    return machine, result, failures


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('scenario', choices=SCENARIOS)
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
