#!/usr/bin/env python3
"""Save-state stress: restore a lab phone from many saves and require identical futures.

A reference run boots the lab machine with no external I/O (no SIP bridge;
the lab cell is in the emulator), registers, then dials and ends calls on
the lab cell, saving the whole machine every --every emulated seconds.
Fork runs then start fresh processes from randomly chosen saves and replay
the same timeline. Every save a fork makes must be byte-identical
(decompressed) to the reference's save at the same instant: any difference
is machine state that a save or load loses.
"""
import argparse
import json
import os
import random
import shutil
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from tools.run_lab_sip_soak import MODELS, ROM4, prepare, setup_events, without_single_run  # noqa: E402
from tools.run_rom4_lab_registration import command as rom4_command  # noqa: E402
from tools.run_npe3_native import configure_cell_power  # noqa: E402
from tools.run_rom6_lab_call import DIALLED  # noqa: E402

STATE_HEADER = 0x20


def state_payload(path):
    """The decompressed body of a MAME .sta file (header dropped)."""
    data = path.read_bytes()
    body = data[STATE_HEADER:]
    try:
        return zlib.decompress(body)
    except zlib.error:
        return body


def timeline(model, first_call, calls, spacing, talk):
    """Start-up keys, then outgoing calls dialled and ended on the lab cell."""
    keys = [(at, name, held) for at, name, held in setup_events(model)]
    for call in range(calls):
        at = first_call + call * spacing
        for index, digit in enumerate(DIALLED):
            keys.append((at + index * 0.3, f'Keypad {digit}', 0.15))
        sent = at + len(DIALLED) * 0.3
        keys.append((sent, model['send'], 0.15))
        keys.append((sent + talk, model.get('end', 'End'), 0.15))
    return keys


def head_for(model_key, base, mame):
    directory = base / 'handset'
    directory.mkdir()
    if model_key in ROM4:
        return directory, without_single_run(rom4_command(ROOT, directory, model_key, mame))
    machine = prepare(base, model_key, True, mame)
    configure_cell_power(directory, machine, 'handset33', incoming_call=True, traffic_assignment=True,
                         call_ack=True, clear_call=True, sacch=True, accept_outgoing_service=True,
                         proceed_outgoing_call=True, speech=True)
    return directory, [str(mame), machine, '-rompath', f'{base / "roms"};{ROOT / "roms"}',
                       '-nvram_directory', str(base / 'nvram'), '-cfg_directory', 'cfg', '-noreadconfig',
                       '-video', 'none', '-sound', 'none', '-log']


def run(head, directory, states, environment, timeout=3600):
    states.mkdir(parents=True, exist_ok=True)
    command = [*head, '-nothrottle', '-skip_gameinfo', '-nonvram_save', '-state_directory', str(states),
               '-autoboot_delay', '0', '-autoboot_script', str(ROOT / 'tools/state_stress.lua')]
    log = states / 'console.log'
    with log.open('wb') as output:
        result = subprocess.run(command, cwd=directory, env=environment, stdout=output,
                                stderr=subprocess.STDOUT, timeout=timeout)
    shutil.move(directory / 'error.log', states / 'error.log')
    return result.returncode


def save_layout(head, directory, base):
    """(offset, bytes, name) for each save item, in image order."""
    path = base / 'layout.txt'
    command = [*head, '-skip_gameinfo', '-nonvram_save', '-autoboot_delay', '0',
               '-autoboot_script', str(ROOT / 'tools/save_layout.lua')]
    subprocess.run(command, cwd=directory, env=dict(os.environ, SAVE_LAYOUT=str(path)),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=600)
    rows = []
    for line in path.read_text().splitlines():
        offset, size, name = line.split(' ', 2)
        rows.append((int(offset), int(size), name))
    return rows


def differing_items(mine, theirs, layout):
    """Names of the save items whose bytes differ, with the first offset in each."""
    found = {}
    for offset, size, name in layout:
        a, b = mine[offset:offset + size], theirs[offset:offset + size]
        if a != b:
            found[name] = next(i for i in range(size) if a[i] != b[i])
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('model', choices=MODELS)
    parser.add_argument('--end', type=float, default=160, help='emulated seconds of the reference run')
    parser.add_argument('--every', type=float, default=1.0, help='emulated seconds between saves')
    parser.add_argument('--forks', type=int, default=12, help='restored runs, from random saves')
    parser.add_argument('--window', type=float, default=10, help='emulated seconds each fork runs')
    parser.add_argument('--first-call', type=float, default=60,
                        help='emulated time of the first dial (after the slowest registration)')
    parser.add_argument('--calls', type=int, default=3)
    parser.add_argument('--spacing', type=float, default=30)
    parser.add_argument('--talk', type=float, default=12)
    parser.add_argument('--seed', type=int, default=1)
    parser.add_argument('--fork-at', type=float, action='append', help='fork from this save time (repeatable)')
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    parser.add_argument('--keep', action='store_true')
    args = parser.parse_args()
    model = MODELS[args.model]
    scratch = ROOT / 'tmp/state-stress'
    scratch.mkdir(parents=True, exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix=f'{args.model}.', dir=scratch))
    directory, head = head_for(args.model, base, args.mame.resolve())
    machine = head[1]
    keys = timeline(model, args.first_call, args.calls, args.spacing, args.talk)
    environment = {k: v for k, v in os.environ.items() if not k.startswith(('NOKIA_DCT3_', 'ROM6_LAB_'))}
    environment.update(STRESS_KEYS=';'.join(f'{at:.3f}|{name}|{held}' for at, name, held in keys),
                       STRESS_EVERY=str(args.every))
    reference = base / 'reference'
    # Every run continues half an interval past its last save: a save requested
    # at the exit instant is written from a different scheduler state.
    code = run(head, directory, reference, dict(environment, STRESS_END=str(args.end + args.every / 2)))
    saves = sorted((reference / machine).glob('s*.sta'))
    print(f'reference: rc={code} saves={len(saves)}', flush=True)
    if code or not saves:
        print(f'FAIL: reference run; evidence {base}')
        return 1
    rng = random.Random(args.seed)
    if args.fork_at:
        picks = [reference / machine / f's{round(t * 10):06d}.sta' for t in args.fork_at]
    else:
        picks = sorted(rng.sample(saves[:-1], min(args.forks, len(saves) - 1)))
    results, failed, layout = [], False, None
    for pick in picks:
        at = int(pick.stem[1:]) / 10
        fork = base / f'fork-{pick.stem}'
        (fork / machine).mkdir(parents=True)
        shutil.copyfile(pick, fork / machine / pick.name)
        end = min(args.end, at + args.window) + args.every / 2
        code = run(head, directory, fork, dict(environment, STRESS_END=str(end), STRESS_START=str(at),
                                                  STRESS_STATE=pick.stem))
        compared, first_difference = 0, None
        for save in sorted((fork / machine).glob('s*.sta')):
            if save.name == pick.name:
                continue
            mine, theirs = state_payload(save), state_payload(reference / machine / save.name)
            compared += 1
            if mine != theirs:
                if layout is None:
                    layout = save_layout(head, directory, base)
                first_difference = dict(save=save.stem, items=differing_items(mine, theirs, layout))
                break
        ok = code == 0 and compared > 0 and first_difference is None
        failed |= not ok
        results.append(dict(fork=at, rc=code, compared=compared, difference=first_difference))
        print(json.dumps(results[-1]), flush=True)
    (base / 'summary.json').write_text(json.dumps(results, indent=1) + '\n')
    if failed:
        print(f'{args.model} save-state stress: FAIL; evidence retained: {base}')
        return 1
    print(f'{args.model} save-state stress: PASS ({len(picks)} forks)')
    if not args.keep:
        shutil.rmtree(base)
    return 0


if __name__ == '__main__':
    sys.exit(main())
