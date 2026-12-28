#!/usr/bin/env python3
"""Check the C54x core's approximate timing against the pipeline model.

With the core's APPROXIMATE switch at 2 the model runs the DSP, and every so
often the approximate path runs the next instructions on the side, undone
afterwards. Each instruction the model then executes, with its accumulators,
and each word it writes must match what the side trip did; only the clocks may
differ. Runs the lean 6210 call and the 5110's laboratory call that way, and
the 6210 call once more with approximate timing on, which must connect.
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

REPORT = re.compile(r'C54x approximate timing: (\d+) trips \(\d+ abandoned\), (\d+) instructions \(\d+ by the model\) '
                    r'and (\d+) writes checked, (\d+) places differ, clocks (\d+\.\d+) of the model\'s')
CLOCKS = 0.02  # how far the clock charge may be from the model's


def verdict(name, console):
    """Summary of a check run's report; raises if it did not check, or found a difference."""
    report = REPORT.search(console)
    if not report or not int(report[1]) or not int(report[2]) or not int(report[3]):
        raise ValueError(f'{name}: nothing was checked')
    if int(report[4]):
        raise ValueError(f'{name}: {report[4]} places differ from the model')
    if abs(float(report[5]) - 1) > CLOCKS:
        raise ValueError(f'{name}: clocks are {report[5]} of the model\'s')
    return f'{name} {report[2]} instructions and {report[3]} writes as the model, clocks {report[5]}'


def rom4_call(mame):
    """Console log of the 5110's checked call."""
    result = subprocess.run([sys.executable, ROOT / 'tools/run_rom4_lab_registration.py', 'nse1ap5', '--traffic-channel',
                             '--check-approximate', '--keep', '--mame', mame], capture_output=True, text=True)
    evidence = re.search(r'evidence retained: (.+)', result.stdout + result.stderr)
    if result.returncode or not evidence:
        raise ValueError(f'5110 call: {(result.stdout + result.stderr).strip()[-500:]}')
    directory = Path(evidence[1].strip())
    console = (directory / 'console.log').read_text(errors='replace')
    summary = verdict('5110', console)
    shutil.rmtree(directory)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    args = parser.parse_args()
    mame = args.mame.resolve()
    (ROOT / 'tmp').mkdir(exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix='c54x-approximate.', dir=ROOT / 'tmp'))

    def call(mode):
        directory = base / str(mode)
        directory.mkdir()
        prepare(directory)
        # Checking is the core's own switch; the mode itself is the machine configuration's.
        if CONNECTED not in run(mame, directory, 30, 'APPROXIMATE=2' if mode == 2 else '', approximate=mode == 1)[2]:
            raise ValueError(f'6210: the call did not connect with APPROXIMATE={mode}')
        return (directory / 'run30/console.log').read_text(errors='replace')
    try:
        with ThreadPoolExecutor(2) as pool:
            checked, rom4, _ = pool.submit(call, 2), pool.submit(rom4_call, mame), pool.submit(call, 1).result()
            summary = f'{verdict("6210", checked.result())}; {rom4.result()}'
    except (ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(f'FAIL - {error}; evidence in {base}')
    shutil.rmtree(base)
    print(f'C54x approximate timing: PASS ({summary}; 6210 call connected)')


if __name__ == '__main__':
    main()
