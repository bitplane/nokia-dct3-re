#!/usr/bin/env python3
"""Check the native C54x add-compare-select and bit loops against the pipeline model.

Runs the lean 6210 call (tools/bench_6210_call.py) with the core's NATIVELOOPS
switch at 2, which computes every native span and then lets the model run the same clocks; the
core stops on the first difference in its state or in the words written. Then
compares the call's log with one run with the native loop off.
"""
import argparse
from pathlib import Path
import re
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.bench_6210_call import CONNECTED, prepare, run  # noqa: E402

SPANS = re.compile(r'C54x ACS kernel: (\d+) butterfly and (\d+) bit spans checked')


def spans_checked(console):
    match = SPANS.search(console)
    return tuple(map(int, match.groups())) if match else (0, 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    args = parser.parse_args()
    (ROOT / 'tmp').mkdir(exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix='c54x-acs.', dir=ROOT / 'tmp'))
    logs = {}
    for mode, value in (('check', 2), ('on', 1), ('off', 0)):
        directory = base / mode
        directory.mkdir()
        prepare(directory)
        _, _, logs[mode] = run(args.mame.resolve(), directory, 30, f'NATIVELOOPS={value}')
        if mode == 'check':
            spans = spans_checked((directory / 'run30/console.log').read_text(errors='replace'))
    if CONNECTED not in logs['check'] or not all(spans):
        raise SystemExit(f'FAIL - call not connected or a loop was never checked; evidence in {base}')
    if not logs['check'] == logs['on'] == logs['off']:
        raise SystemExit(f'FAIL - the call log changes with NATIVELOOPS; evidence in {base}')
    shutil.rmtree(base)
    print(f'C54x native ACS loop: PASS ({spans[0]} butterfly and {spans[1]} bit spans identical to the model, call log identical)')


if __name__ == '__main__':
    main()
