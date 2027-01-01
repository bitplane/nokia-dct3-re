"""Build the 8290's own-derived storage for the acquired-ROM6 trial (nsb7n6).

Three cold nsb7n6 boots each capture the logical EEPROM shadow; between
them the existing research fixtures from nsb7_storage_check append the
calibration checksum, the prefix checksum and the erased-retry clear to the
firmware's own journal. Before the calibration checksum, rom6_donor_calibration
writes the 8890's band table and audio items: without them pages go
unanswered. No identity or code is invented here; make_rom6_record_profile
then supplies the synthetic DSP records.
"""
import argparse
import hashlib
import shutil
import subprocess
from pathlib import Path

try:
    from tools.nsb7_storage_check import checksum_fixture, inspect, record_checksum, security_retry_fixture
    from tools.rom6_donor_calibration import chunks, plan
except ModuleNotFoundError:
    from nsb7_storage_check import checksum_fixture, inspect, record_checksum, security_retry_fixture
    from rom6_donor_calibration import chunks, plan

ROOT = Path(__file__).resolve().parent.parent
MACHINE = 'nsb7n6'
# Record 0604, the Net monitor test shown at idle. Erased, the phone idles on
# the engineering page (test 01); 3d is the byte this firmware stores when test
# 00 is chosen in its own menu (nsb7_netmonitor_check).
NET_MONITOR, NET_MONITOR_OFF = 0x4f1, b'\x3d'
# The fixtured flash is deterministic; pin it so a drift fails loudly.
STORAGE_SHA1 = '8cf863342e952db50240f70637b10cade5373d7f'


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
                    '-seconds_to_run', '14', '-autoboot_delay', '0',
                    '-autoboot_script', str(ROOT / 'tools/nsb7_rom6_shadow.lua')],
                   cwd=work, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)
    return (nvram / 'flash').read_bytes(), (work / 'nsb7_nv_shadow.bin').read_bytes()


def append(flash, destination, payload):
    """Append one record over an erased logical field; nothing else may change."""
    cache, stop, report = inspect(flash)
    base = int(report['sector_base'], 16)
    if cache[destination:destination+len(payload)] != b'\xff' * len(payload):
        raise ValueError(f'requires erased logical field at {destination:04x}')
    record = bytes([len(payload) << 2, record_checksum(destination, payload)]) + destination.to_bytes(2, 'big') + payload
    if flash[base+stop:base+stop+len(record)+2] != b'\xff' * (len(record)+2):
        raise ValueError('no erased journal append space')
    result = bytearray(flash)
    result[base+stop:base+stop+len(record)] = record
    expected = bytearray(cache)
    expected[destination:destination+len(payload)] = payload
    if inspect(bytes(result))[0] != expected:
        raise ValueError('donor write changed logical bytes beyond its field')
    return bytes(result)


def build(mame, work):
    flash, shadow = boot(mame, work / 'cold')
    for destination, payload in chunks(plan('nsb7')):
        flash = append(flash, destination, payload)
    # The calibration checksum covers the donor table; the next boot's
    # shadow then confirms the firmware reads the result as replayed.
    flash, _ = checksum_fixture(flash, inspect(flash)[0])
    flash, shadow = boot(mame, work / 'calibration', flash)
    flash, _ = checksum_fixture(flash, shadow, prefix=True)
    flash, shadow = boot(mame, work / 'prefix', flash)
    flash, _ = security_retry_fixture(flash, shadow)
    flash = append(flash, NET_MONITOR, NET_MONITOR_OFF)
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
