#!/usr/bin/env python3
"""Build the default laboratory EEPROMs of the promoted ROM4 sibling machines.

Each normal machine boots the laboratory composition of its research
`*ap5` machine. Its default EEPROM is exactly what that machine's lab gate
provisions: the same prepare step (cold or erased captures of the research
machine, the product's own repair tool, the inserted lab card, the phone
retry reset and the DSP security records). The result is pinned, then
staged with the borrowed NSE-1 DSP inputs into the normal machine's ROM set.
"""
import argparse
import hashlib
import os
import shutil
import sys
import tempfile
from pathlib import Path

if __package__ in (None, ''):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

# normal machine: (lab machine, default EEPROM file, its SHA-1)
DEFAULTS = {
    'noki6130': ('nsk3ap5', 'nsk3_lab_eeprom.bin', 'd30d522a4a6d013a68362071d2eb8cb0608e0fce'),
    'noki6190': ('nsb3ap5', 'nsb3_lab_eeprom.bin', '6e822fbbb95e7731dc395427fbfc1e074b3de351'),
    'noki5190': ('nsb1ap5', 'nsb1_lab_eeprom.bin', 'c16deb9704cab68f49f8c3da0b84a9438e65c822'),
    'noki5110i': ('nse2ap5', 'nse2_lab_eeprom.bin', '7a05cbf221cd4dfb618501cb8798b46af98491ae'),
    'noki5130': ('nsk1ap5', 'nsk1_lab_eeprom.bin', 'd48b9a2bdc8e2f70fa6b0884a85d175d064bf7f0'),
    'noki6150': ('nsm1ap5', 'nsm1_lab_eeprom.bin', '0e1e556e426762974361aab27b9c3ddae264e3f9'),
}
# A new normal machine whose own flash lives with its research machine.
FLASH = {
    'noki6150': ('nsm1r4t', ('6150-v523-ppm-c.fls',)),
}
DSP_INPUTS = ('nse1_rom4_dsp_program.bin', 'nse1_rom4_dsp_data.bin')


def build(root, mame, normal, scratch):
    """Return the lab machine's provisioned EEPROM, checked against its pin."""
    from tools.run_rom4_lab_registration import command
    lab, _, sha1 = DEFAULTS[normal]
    run = Path(tempfile.mkdtemp(prefix=f'{normal}-defaults.', dir=scratch))
    os.rmdir(run)  # the prepare steps require a new directory
    command(root, run, lab, mame)
    eeprom = (run / 'nvram' / lab / 'eeprom').read_bytes()
    if hashlib.sha1(eeprom).hexdigest() != sha1:
        raise SystemExit(f'{normal}: {lab} EEPROM differs from the pinned default; evidence: {run}')
    shutil.rmtree(run)
    return eeprom


def stage(root, normal, eeprom, destinations):
    _, name, _ = DEFAULTS[normal]
    for base in destinations:
        directory = base / normal
        directory.mkdir(parents=True, exist_ok=True)
        (directory / name).write_bytes(eeprom)
        for dsp in DSP_INPUTS:
            shutil.copyfile(root / 'roms/noki5110' / dsp, directory / dsp)
        source, names = FLASH.get(normal, (None, ()))
        for flash in names:
            shutil.copyfile(root / 'roms' / source / flash, directory / flash)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('machines', nargs='*', help=f'default: all of {", ".join(DEFAULTS)}')
    parser.add_argument('--mame', type=Path)
    parser.add_argument('--mame-roms', type=Path, help='also stage into this MAME rompath')
    args = parser.parse_args()
    if unknown := set(args.machines) - set(DEFAULTS):
        parser.error(f'unknown machines: {", ".join(sorted(unknown))}')
    args.machines = args.machines or list(DEFAULTS)
    root = Path(__file__).resolve().parents[1]
    mame = (args.mame or root / 'mame/mame').resolve()
    scratch = root / 'tmp/native-gates'
    scratch.mkdir(parents=True, exist_ok=True)
    destinations = [root / 'roms'] + ([args.mame_roms] if args.mame_roms else [])
    for normal in args.machines:
        stage(root, normal, build(root, mame, normal, scratch), destinations)
        print(f'{normal}: {DEFAULTS[normal][1]} staged')


if __name__ == '__main__':
    main()
