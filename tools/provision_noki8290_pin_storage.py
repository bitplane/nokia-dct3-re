#!/usr/bin/env python3
"""Build the 8290 PIN-registered storage its SIP gates start from.

The first boot writes the firmware's own erased settings. Three research
fixtures from tools/nsb7_storage_check.py then complete it (two checksums and
the erased retry count, docs/8290_bringup.md); nothing comes from another
handset. Every later step is a physical-key run of the nsb7hle laboratory
machine from the storage the previous one left: set the clock to 13:47, turn
Net monitor off, register a PIN-enabled card, register it again from cold, and
set the clock to 13:47 once more so the storage ends at the 13:47:45 the gates
expect.
tools/nsb7_pin_registration_check.py then accepts the result, including a
wrong-PIN control. The gates want OUTPUT/ready/nvram.
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys

if __package__ in (None, ''):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.make_sim_card_profile import make_profile
from tools.nsb7_pin_services_check import check_source
from tools.nsb7_storage_check import checksum_fixture, inspect, security_retry_fixture
from tools.prepare_physical_audio_config import prepare

ROOT = Path(__file__).resolve().parents[1]
# name, storage it continues, input script, fixture, starts with a fresh PIN card
STEPS = (
    ('erased', None, 'nsb7_storage_observe.lua', 'nsb7_sim_security', False),
    ('clock', 'erased', 'nsb7_clock_input.lua', 'nsb7_measurement', False),
    ('netmonitor', 'clock', 'nsb7_netmonitor_off.lua', 'nsb7_measurement', False),
    ('wrong', 'netmonitor', 'nsb7_pin_registration_wrong.lua', 'nsb7_measurement', True),
    ('fresh', 'netmonitor', 'nsb7_pin_registration.lua', 'nsb7_measurement', True),
    ('cold', 'fresh', 'nsb7_pin_registration.lua', 'nsb7_measurement', False),
    ('ready', 'cold', 'nsb7_pin_clock_input.lua', 'nsb7_measurement', False),
)


def execute(mame, output, name, source, script, fixture, pin_card):
    run = output / name
    storage = run / 'nvram/nsb7hle'
    if source:
        shutil.copytree(output / source / 'nvram', run / 'nvram')
    else:
        storage.mkdir(parents=True)
    if pin_card:
        (storage / 'sim_card').write_bytes(make_profile(True))
    if (storage / 'sim_card').is_file():
        shutil.copyfile(storage / 'sim_card', run / 'initial_sim_card.bin')
    prepare(ROOT / 'fixtures' / fixture, run / 'cfg')
    with (run / 'console.log').open('w') as console:
        subprocess.run([str(mame), 'nsb7hle', '-rompath', str(ROOT / 'roms'), '-nvram_directory', 'nvram',
                        '-cfg_directory', 'cfg', '-snapshot_directory', 'snap', '-noreadconfig',
                        '-video', 'none', '-sound', 'none', '-nothrottle', '-seconds_to_run', '7' if source is None else '130',
                        '-log', '-verbose', '-debug', '-debugger', 'none', '-autoboot_delay', '0',
                        '-autoboot_script', str(ROOT / 'tools' / script)],
                       cwd=run, stdout=console, stderr=subprocess.STDOUT, check=True, timeout=600)


def complete_settings(run):
    """Finish the erased settings the first boot wrote (research fixtures)."""
    path = run / 'nvram/nsb7hle/flash'
    flash, shadow = path.read_bytes(), (run / 'nsb7_nv_shadow.bin').read_bytes()
    for fixture in (checksum_fixture, lambda *a: checksum_fixture(*a, prefix=True), security_retry_fixture):
        flash, _ = fixture(flash, shadow)
        shadow = inspect(flash)[0]
    path.write_bytes(flash)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('output', type=Path, help='new directory for the seven runs')
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True)
    for step in STEPS:
        execute(args.mame.resolve(), output, *step)
        if step[0] == 'erased':
            complete_settings(output / 'erased')
    subprocess.run([sys.executable, str(ROOT / 'tools/nsb7_pin_registration_check.py'),
                    str(ROOT / 'roms/noki8290/8290f522a.fls'),
                    *(str(output / name) for name in ('wrong', 'fresh', 'cold'))], check=True)
    ready = output / 'ready/nvram/nsb7hle'
    check_source((ready / 'sim_card').read_bytes())
    if (ready / 'ccont').read_bytes()[:3] != bytes((45, 47, 13)):
        raise SystemExit('8290 storage clock is not 13:47:45')
    print(f'8290 PIN-registered storage: {output}/ready/nvram')


if __name__ == '__main__':
    main()
