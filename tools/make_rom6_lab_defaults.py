#!/usr/bin/env python3
"""Build the default laboratory flash images of the promoted ROM6 machines.

Each normal machine boots the laboratory composition of its research `*ap5`
machine on the acquired 8210 ROM6 DSP. Its default flash is exactly what
that machine's lab gate provisions (run_rom6_lab_call.prepare): the own MCU
image with the synthetic low records written into the product's journal
(own, Twister donor or generated storage). The result is pinned, then staged
with the 8210 ROM6 DSP inputs into the normal machine's ROM set.
"""
import argparse
import hashlib
import shutil
import sys
import tempfile
from pathlib import Path

if __package__ in (None, ''):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

# normal machine: (lab model key, default flash file, flash region size, its SHA-1)
DEFAULTS = {
    'noki8250': ('nsm3d', 'nsm3d_lab_flash.bin', 0x200000, 'a46d887136cba439fb834fe7f4f7378ec435ccfb'),
    'noki3350': ('nhm9', 'nhm9_lab_flash.bin', 0x400000, 'c79aa84664df6c68031aa7b30c701e8c0c9eefa1'),
    'noki5510': ('nmp5', 'nmp5_lab_flash.bin', 0x400000, 'f5364a22beb80da798fc00d19bfac0a1ab6bb2be'),
    'noki8290': ('nsb7', 'nsb7_lab_flash.bin', 0x200000, 'e93b6cc6eb475dcd37f5c78266156d0a6d3625ef'),
    'noki8855': ('nsm4', 'nsm4_lab_flash.bin', 0x400000, 'd6d5def30d837266cdabb74f485b3d9d71df06c8'),
    'noki8850': ('nsm2', 'nsm2_lab_flash.bin', 0x200000, '95a566352d1901c6f6df31a72d73b96b9cde6aff'),
    'noki8890': ('nsb6', 'nsb6_lab_flash.bin', 0x200000, 'fbf609d6498de4f6b87d8be58e817c8edbb4da7d'),
    'noki6250': ('nhm3', 'nhm3_lab_flash.bin', 0x400000, 'abbb9b893c7e0973d57589818856b729f18c2a1e'),
    'noki8210': ('nsm3', 'nsm3_lab_flash.bin', 0x200000, 'a356ceaabe943c4a5a0631e41385b027d9ed84d3'),
    'noki3410': ('nhm2', 'nhm2_lab_flash.bin', 0x400000, '6b0d56fd1e83ea99979b62c40f0e36598ceda9bb'),
    'noki3310': ('nhm5', 'nhm5_lab_flash.bin', 0x200000, 'c1e9d123673d442fb99a7cd5cf8e89f75953ea98'),
    'noki3330': ('nhm6', 'nhm6_lab_flash.bin', 0x400000, '5ef140f5280a11a230ca5301e0f272da8a98fc25'),
    'noki5210': ('nsm5', 'nsm5_lab_flash.bin', 0x400000, '84f11479b564b7f67f18a2ff65ea4f7ed66876e1'),
    'noki6210': ('npe3', 'npe3_lab_flash.bin', 0x400000, '0d76652ca7e2864fca7394a2f398febee02624b2'),
}
# A new normal machine whose research clones keep their inputs elsewhere:
# re-parented under it, they now search its directory.
EXTRA = {
    'noki5510': ('nmp5stage', ('5510f353c.fls', '3350 virgin eeprom 005f0000.fls')),
}
DSP_INPUTS = ('nsm3_rom6_program.be16', 'nsm3_rom6_program_page1.be16', 'nsm3_rom6_data.be16')


def build(root, mame, normal, scratch):
    """Return the lab gate's provisioned flash image, checked against its pin."""
    from tools.run_rom6_lab_call import prepare
    key, _, size, sha1 = DEFAULTS[normal]
    base = Path(tempfile.mkdtemp(prefix=f'{normal}-defaults.', dir=scratch))
    machine = prepare(base, key, True, mame)
    image = (base / 'nvram' / machine / 'flash').read_bytes()
    if len(image) > size:
        raise SystemExit(f'{normal}: {len(image):#x}-byte image exceeds the {size:#x} flash region')
    image = image.ljust(size, b'\xff')
    digest = hashlib.sha1(image).hexdigest()
    if digest != sha1:
        raise SystemExit(f'{normal}: {machine} flash differs from the pinned default ({digest}); evidence: {base}')
    shutil.rmtree(base)
    return image


def stage(root, normal, image, destinations):
    name = DEFAULTS[normal][1]
    for base in destinations:
        directory = base / normal
        directory.mkdir(parents=True, exist_ok=True)
        (directory / name).write_bytes(image)
        for dsp in DSP_INPUTS:
            shutil.copyfile(root / 'roms/nsm3r6' / dsp, directory / dsp)
        source, names = EXTRA.get(normal, (None, ()))
        for extra in names:
            shutil.copyfile(root / 'roms' / source / extra, directory / extra)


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
