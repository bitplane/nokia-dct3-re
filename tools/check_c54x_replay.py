#!/usr/bin/env python3
"""Check the C54x core's recorded-span replay against the pipeline model.

Runs the lean 6210 call (tools/bench_6210_call.py) with the core's REPLAY
switch at 2, which replays every chain of recorded spans, puts the state back
and lets the model run the same clocks; the core stops on the first difference
in its state or in the words written. Clocks that reach the board, or that
only the whole model can run, are not checked that way, so the call's log must
also be the same with replay on and off. The 5110's laboratory call is checked
as well: its ROM4 code hands over to the model in places the 6210's does not.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.bench_6210_call import CONNECTED, prepare, run  # noqa: E402

CHECKED = re.compile(r'C54x replay: (\d+) chains checked against the model')
REPLAYED = re.compile(r'C54x replay: replayed=(\d+) ')
MODES = {'check': 2, 'on': 1, 'off': 0}


def totals(console):
    """(clocks replayed, chains checked) of a check run."""
    replayed, checked = REPLAYED.search(console), CHECKED.search(console)
    return (int(replayed[1]), int(checked[1])) if replayed and checked else (0, 0)


def rom4_call(mame):
    """Console log of the 5110's checked call."""
    result = subprocess.run([sys.executable, ROOT / 'tools/run_rom4_lab_registration.py', 'nse1ap5', '--traffic-channel',
                             '--check-replay', '--keep', '--mame', mame], capture_output=True, text=True)
    evidence = re.search(r'evidence retained: (.+)', result.stdout + result.stderr)
    if not evidence:
        raise RuntimeError(f'5110 call: {(result.stdout + result.stderr).strip()[-500:]}')
    directory = Path(evidence[1].strip())
    console = (directory / 'console.log').read_text(errors='replace')
    if result.returncode:
        faults = [line for line in console.splitlines() if line.startswith('Fatal error')]
        raise RuntimeError(f'5110 call: {" ".join(faults) or "failed"}; evidence in {directory}')
    shutil.rmtree(directory)
    return console


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    args = parser.parse_args()
    (ROOT / 'tmp').mkdir(exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix='c54x-replay.', dir=ROOT / 'tmp'))

    def call(mode):
        directory = base / mode
        directory.mkdir()
        prepare(directory)
        return run(args.mame.resolve(), directory, 30, f'REPLAY={MODES[mode]}')[2]
    try:
        with ThreadPoolExecutor(2) as pool:
            rom4 = pool.submit(rom4_call, args.mame.resolve())
            logs = dict(zip(MODES, pool.map(call, MODES)))
            rom4_replayed, rom4_checked = totals(rom4.result())
    except Exception as error:
        faults = {line for log in base.glob('*/run30/console.log')
                  for line in log.read_text(errors='replace').splitlines() if line.startswith('Fatal error')}
        raise SystemExit(f'FAIL - {" ".join(faults) or error}; evidence in {base}')
    replayed, checked = totals((base / 'check/run30/console.log').read_text(errors='replace'))
    if CONNECTED not in logs['check'] or not checked:
        raise SystemExit(f'FAIL - call not connected or no chain checked; evidence in {base}')
    if not rom4_checked:
        raise SystemExit('FAIL - no chain checked in the 5110 call')
    if not logs['check'] == logs['on'] == logs['off']:
        raise SystemExit(f'FAIL - the call log changes with REPLAY; evidence in {base}')
    shutil.rmtree(base)
    print(f'C54x replay: PASS (6210 {replayed} clocks in {checked} chains identical to the model, call log identical; '
          f'5110 {rom4_replayed} clocks in {rom4_checked} chains)')


if __name__ == '__main__':
    main()
