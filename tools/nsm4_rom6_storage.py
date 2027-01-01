"""Build the 8855's own-derived storage for the acquired-ROM6 trial (nsm4n6).

One cold nsm4n6 boot creates the firmware's own journal (3e0000, version
c9, base record 8000) and the logical shadow at 1115f4, which must equal an
independent replay. Four research fixtures then append one record each:

- prefix: own 2b4790 compares the 16-bit byte sum of 0000..011b with the
  u32 at 011c;
- calibration: own 25c424/25c670 compares the byte sum of 0120..0273 less
  the word at 0174 (35bb10) with the u16 at 0274, and requires the sum OR
  the u16 at 0190 to be nonzero;
- retry: the erased phone-code retry byte 0684 is cleared, as the 8290's
  09d8. Erased, the physical 12345 gives Code error; cleared, it is accepted;
- Net monitor: record 0604 at 0585 becomes 41, the byte this firmware stores
  when test 00 is chosen in its own menu (the 5210's acquired PMM holds the
  same). Erased, the phone idles on the engineering page (test 01).

Before them, rom6_donor_calibration writes the 5210's RF band tables and
audio items: without them the phone answers pages late and the call fails on
the traffic channel. No identity, code or other donor bytes are written. The
code at 0110 stays erased, so the firmware falls back to 12345.
make_rom6_record_profile then supplies the synthetic DSP records.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
from pathlib import Path

try:
    from tools.nse5_pmm_journal import replay
    from tools.nsb7_storage_check import record_checksum
    from tools.rom6_donor_calibration import chunks, plan
except ModuleNotFoundError:
    from nse5_pmm_journal import replay
    from nsb7_storage_check import record_checksum
    from rom6_donor_calibration import chunks, plan

ROOT = Path(__file__).resolve().parent.parent
MACHINE = 'nsm4n6'
BASE, SECTOR, CACHE, VERSION = 0x3e0000, 0x10000, 0x8000, 0xc9
PREFIX, CALIBRATION, EXCLUDED, GUARD, RETRY = 0x11c, 0x274, 0x174, 0x190, 0x684
NET_MONITOR, NET_MONITOR_OFF = 0x585, b'\x41'
# The fixtured flash is deterministic; pin it so a drift fails loudly.
STORAGE_SHA1 = '042a8c49e77be855ec2ff917d134d71ba7429d4a'


def journal(flash):
    if flash[BASE+6:BASE+12] != b'EEPROM' or flash[BASE+0x18:BASE+0x1a] != VERSION.to_bytes(2, 'big'):
        raise ValueError('requires the own version-c9 EEPROM journal at 3e0000')
    cache, rows, stop = replay(flash[BASE:BASE+SECTOR], CACHE, sector_size=SECTOR, version=VERSION)
    if not rows or rows[0]['destination'] != 0 or rows[0]['length'] != CACHE:
        raise ValueError('complete own initial shadow record required')
    return bytearray(cache), stop


def prefix_sum(cache):
    return sum(cache[:PREFIX]) & 0xffff


def calibration_sum(cache):
    return (sum(cache[0x120:CALIBRATION]) - cache[EXCLUDED] - cache[EXCLUDED+1]) & 0xffff


def append(flash, destination, payload):
    """Append one short record; every other logical byte must stay as replayed."""
    cache, stop = journal(flash)
    if cache[destination:destination+len(payload)] != b'\xff' * len(payload):
        raise ValueError(f'requires erased logical field at {destination:04x}')
    record = bytes([len(payload) << 2, record_checksum(destination, payload)]) + destination.to_bytes(2, 'big') + payload
    if stop+len(record)+2 > SECTOR or flash[BASE+stop:BASE+stop+len(record)+2] != b'\xff' * (len(record)+2):
        raise ValueError('no erased journal append space')
    result = bytearray(flash)
    result[BASE+stop:BASE+stop+len(record)] = record
    expected = bytearray(cache)
    expected[destination:destination+len(payload)] = payload
    if journal(result)[0] != expected:
        raise ValueError('fixture changed logical bytes beyond its field')
    return bytes(result)


def fixtures(flash):
    cache, _ = journal(flash)
    flash = append(flash, PREFIX, prefix_sum(cache).to_bytes(4, 'big'))
    cache, _ = journal(flash)
    if (calibration_sum(cache) | int.from_bytes(cache[GUARD:GUARD+2], 'big')) == 0:
        raise ValueError('calibration guard would still fail')
    flash = append(flash, CALIBRATION, calibration_sum(cache).to_bytes(2, 'big'))
    flash = append(flash, RETRY, b'\x00')
    flash = append(flash, NET_MONITOR, NET_MONITOR_OFF)
    cache, _ = journal(flash)
    if int.from_bytes(cache[PREFIX:PREFIX+4], 'big') != prefix_sum(cache) or \
            int.from_bytes(cache[CALIBRATION:CALIBRATION+2], 'big') != calibration_sum(cache):
        raise ValueError('fixtured sums do not hold')
    return flash


def boot(mame, work):
    if work.exists():
        shutil.rmtree(work)
    nvram = work / 'nvram' / MACHINE
    nvram.mkdir(parents=True)
    (work / 'roms').mkdir()
    (work / 'roms' / MACHINE).symlink_to(ROOT / 'roms/nsm3r6', target_is_directory=True)
    subprocess.run([str(mame), MACHINE, '-rompath', f'{work / "roms"};{ROOT / "roms"}',
                    '-nvram_directory', str(work / 'nvram'), '-cfg_directory', str(work / 'cfg'),
                    '-noreadconfig', '-skip_gameinfo', '-video', 'none', '-sound', 'none', '-nothrottle',
                    '-seconds_to_run', '9', '-autoboot_delay', '0',
                    '-autoboot_script', str(ROOT / 'tools/nsm4_rom6_shadow.lua')],
                   cwd=work, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900,
                   env={k: v for k, v in os.environ.items() if not k.startswith('NOKIA_DCT3_')})
    return (nvram / 'flash').read_bytes(), (work / 'nsm4_nv_shadow.bin').read_bytes()


def build(mame, work):
    flash, shadow = boot(mame, work / 'cold')
    if journal(flash)[0] != shadow:
        raise ValueError('runtime shadow differs from independent journal replay')
    for destination, payload in chunks(plan('nsm4')):
        flash = append(flash, destination, payload)
    flash = fixtures(flash)
    digest = hashlib.sha1(flash).hexdigest()
    if STORAGE_SHA1 is not None and digest != STORAGE_SHA1:
        raise ValueError(f'8855 storage differs from the pinned build: {digest}')
    return flash


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    parser.add_argument('--work', type=Path, default=ROOT / 'tmp/nsm4-rom6-storage')
    args = parser.parse_args()
    flash = build(args.mame.resolve(), args.work.resolve())
    args.output.write_bytes(flash)
    print(hashlib.sha1(flash).hexdigest())


if __name__ == '__main__':
    main()
