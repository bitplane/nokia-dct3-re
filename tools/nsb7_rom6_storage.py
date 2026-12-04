"""Build the 8290's own-derived storage for the acquired-ROM6 trial (nsb7n6).

Three cold nsb7n6 boots each capture the logical EEPROM shadow; between
them the existing research fixtures from nsb7_storage_check append the
calibration checksum, the prefix checksum and the erased-retry clear to the
firmware's own journal. No identity, calibration or code is invented here;
make_rom6_record_profile then supplies the synthetic DSP records.
"""
import argparse
import hashlib
import shutil
import subprocess
from pathlib import Path

try:
    from tools.nsb7_storage_check import checksum_fixture, security_retry_fixture
except ModuleNotFoundError:
    from nsb7_storage_check import checksum_fixture, security_retry_fixture

ROOT = Path(__file__).resolve().parent.parent
MACHINE = 'nsb7n6'
# The fixtured flash is deterministic; pin it so a drift fails loudly.
STORAGE_SHA1 = '8851d20efab969daae1fb8f3a99b5e96075abaa2'


def boot(mame, work, flash=None):
    nvram = work / 'nvram' / MACHINE
    if work.exists():
        shutil.rmtree(work)
    nvram.mkdir(parents=True)
    (work / 'roms').mkdir()
    (work / 'roms' / MACHINE).symlink_to(ROOT / 'roms/nsm3r6', target_is_directory=True)
    if flash is not None:
        (nvram / 'flash').write_bytes(flash)
    subprocess.run([str(mame), MACHINE, '-rompath', f'{work / "roms"};{ROOT / "roms"}',
                    '-nvram_directory', str(work / 'nvram'), '-cfg_directory', str(work / 'cfg'),
                    '-noreadconfig', '-skip_gameinfo', '-video', 'none', '-sound', 'none', '-nothrottle',
                    '-seconds_to_run', '7', '-autoboot_delay', '0',
                    '-autoboot_script', str(ROOT / 'tools/nsb7_rom6_shadow.lua')],
                   cwd=work, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)
    return (nvram / 'flash').read_bytes(), (work / 'nsb7_nv_shadow.bin').read_bytes()


def build(mame, work):
    flash, shadow = boot(mame, work / 'cold')
    flash, _ = checksum_fixture(flash, shadow)
    flash, shadow = boot(mame, work / 'calibration', flash)
    flash, _ = checksum_fixture(flash, shadow, prefix=True)
    flash, shadow = boot(mame, work / 'prefix', flash)
    flash, _ = security_retry_fixture(flash, shadow)
    digest = hashlib.sha1(flash).hexdigest()
    if STORAGE_SHA1 is not None and digest != STORAGE_SHA1:
        raise ValueError(f'8290 storage differs from the pinned build: {digest}')
    return flash


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    parser.add_argument('--work', type=Path, default=ROOT / 'tmp/nsb7-rom6-storage')
    args = parser.parse_args()
    flash = build(args.mame.resolve(), args.work.resolve())
    args.output.write_bytes(flash)
    print(hashlib.sha1(flash).hexdigest())


if __name__ == '__main__':
    main()
