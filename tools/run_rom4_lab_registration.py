#!/usr/bin/env python3
"""Run native ROM4 Location Updating on a laboratory BTS machine and check it."""
import argparse
import hashlib
import json
import os
import re
import shutil
from pathlib import Path
import sys
import tempfile

if __package__ in (None, ''):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.make_5110_eeprom_profile import (NSB1_FLASH_CRC, NSK1_FLASH_CRC, NSM1_FLASH_CRC, build_profile, clear_startup_notes,
                                            provision_nsb3_records, provision_nsk3_records, provision_sibling_records,
                                            turn_off_field_test)
from tools.make_nsk3_record_profile import build as build_nsk3_records
from tools.nsk3_nominal_input import config as nsk3_config
from tools.process_runner import run_emulator
from tools.lab_host_call_client import HostCallClient
from tools.rom4_lab_registration_check import (NSB3_BOOT_RESET_LINES, NSE1_LCD_SHA256, check, check_host_call, check_incoming_call,
                                              check_lcd, check_lcd_sequence, check_roundtrip, check_traffic_call)
from tools.nsb3_nominal_input import prepare as prepare_nsb3
from tools.nsb1_rom4_compare import prepare as prepare_nsb1
from tools.nsk1_rom4_compare import prepare as prepare_nsk1
from tools.run_nse2_native import prepare_native

HEADLESS = ['-noreadconfig', '-midiprovider', 'none', '-keyboardprovider', 'none',
            '-mouseprovider', 'none', '-lightgunprovider', 'none', '-joystickprovider', 'none',
            '-video', 'none', '-sound', 'none', '-log', '-verbose', '-skip_gameinfo', '-nothrottle']
# Laboratory BTS options: incoming SETUP, RR acknowledgement of call control,
# network clearing, and SACCH.
CALL_BTS_BITS = (4, 16, 32, 64)
# The same call moved to TCH/F on timeslot 1 after CALL CONFIRMED, with
# speech: a 1 kHz downlink tone, and a 500 Hz microphone tone from the lab.
TRAFFIC_BTS_BITS = (4, 8, 16, 32, 64, 2048)
# The page follows Location Updating; Answer and End are physical left-softkey presses.
CALL_INPUTS = {'NPE3_NATIVE_PAGE_AT': '20', 'NOKIA_DCT3_POST_READY_KEYS': 'menu,menu',
               'NOKIA_DCT3_POST_READY_KEY_DELAY_MS': '23000', 'NOKIA_DCT3_POST_READY_KEY_DURATION_MS': '220',
               'NOKIA_DCT3_POST_READY_KEY_GAP_MS': '4000'}
RINGING_LCD_SHA256 = '12fbdc9400c3ca1fc46e4769c9eac25eb40f97ec79f766bc3c2383515a00952c'
CALL_LCD_SHA256 = 'd74c752eb952af734ca6ab0243080daf1bc1a86b370d852da7205e3c611313ff'
# The DCS/PCS siblings power up to their phone Security code prompt, which
# refuses incoming calls. From 14 s they enter the default code 12345 and OK;
# Answer and End then fall at the 5110's 23 s and 27.22 s. The 6190 answers
# and the 6130 answer and end with their own Send/End keys, the 5130 with Navi.
SIBLING_ANSWER_END = {'nsk1ap5': ('menu', 'menu'), 'nsk3ap5': ('send', 'end'), 'nsb3ap5': ('send', 'end'),
                      'nsb1ap5': ('menu', 'menu')}
# The 5110i also starts at Security code and answers with Navi; it has both
# the SDCCH and the traffic-channel call.
PHONE_CODE_ANSWER_END = {**SIBLING_ANSWER_END, 'nse2ap5': ('menu', 'menu'), 'nsm1ap5': ('send', 'end')}
# The 6150 on its untuned GSM900 cell completes Location Updating near 41 s,
# so the lab pages it later; Answer still falls 3 s after the page.
PAGE_AT = {'nsm1ap5': 48}
# What their LCD shows: the shared Code accepted frame, then each phone's own
# '5551234 calling', 'Call 1' and final idle: the network name and Headset (the
# 6190 and 5190 show 001 01: their firmware never uses the card's SPN).
CODE_ACCEPTED_LCD_SHA256 = '1a3706318d65988764d0ffe84f613b0b815b218209dcf3916e9e8396f6009146'
SIBLING_CALL_LCD_SHA256 = {
    'nsk1ap5': ('2423bbc19275c071e5e1c7dfd4ed01d196babdf3822304df7fbe8d9abc7ec56f',
                'f6cce5520246ca3336572e7c83b7e67f317455c617d0ab88cdb51111ce3998f2',
                'c575ed116cfde80f4dbdc3ed5ee4fc584ad3f56e2cf99adb862e865ecef02bda'),
    'nsk3ap5': ('97fdfcb353c3c3724aba633463b08c6829445a25928e28f294a2469923d41e72',
                '42ef28c7b08c7ac7ef5dc08a29dad719ce922bfbf1995877bcd06bcb5e586f26',
                '76ec2215b904d494305202237380c841f025bc8f2c95bdaafec47fb382baca26'),
    'nsb3ap5': ('97fdfcb353c3c3724aba633463b08c6829445a25928e28f294a2469923d41e72',
                '42ef28c7b08c7ac7ef5dc08a29dad719ce922bfbf1995877bcd06bcb5e586f26',
                '9c9a56cf2d74bf323a6e14d5bcb3c0500e175f3ed4d3f0fddcdd47a1f61d32ea'),
    'nsb1ap5': ('b31c34a80bcfc70baea9063cf5dc92ae55e6f97ebd969c694899d24d7881a8a6',
                '8447f347902f4dbf6670006190e774057152c6ef4f009065da84fc4ff29ddbd7',
                '435ddc485db9b63e68f6098be3eedcc585cdd90b6a8aa39d79d3ca0d2f0eeb5f'),
    'nse2ap5': ('12fbdc9400c3ca1fc46e4769c9eac25eb40f97ec79f766bc3c2383515a00952c',
                'd74c752eb952af734ca6ab0243080daf1bc1a86b370d852da7205e3c611313ff',
                '377631960815d6cffd94ca5a2991ababca1d763050a1766d1579450e808599af'),
    'nsm1ap5': ('f318c0e307de1a28dfe95ba625835a91d8fedb748d512119afdc0329078f3f11',
                'a2a91d42d356b303cd917d0c5f5c8c4704f6a1ff2f3d2c8a349fa4f44060c981',
                'bb3c08d352cb97bdd40c8be2c370723035e0c285f0f6a3df5e7b9ce573e1f117'),
}


def sibling_call_inputs(machine):
    answer, end = PHONE_CODE_ANSWER_END[lab_name(machine)]
    # Six 0.5 s key slots finish at 17 s; 'waitN' holds N ms.
    page = PAGE_AT.get(lab_name(machine), 20)
    keys = f'1,2,3,4,5,menu,wait{(page - 14) * 1000},{answer},wait3720,{end}'
    return {'NPE3_NATIVE_PAGE_AT': str(page), 'NOKIA_DCT3_POST_READY_KEYS': keys,
            'NOKIA_DCT3_POST_READY_KEY_DELAY_MS': '14000', 'NOKIA_DCT3_POST_READY_KEY_DURATION_MS': '220',
            'NOKIA_DCT3_POST_READY_KEY_GAP_MS': '280'}


# The 5110 lab composition: the research machine with a provisioned EEPROM,
# and the ordinary noki5110 out of the box.
NSE1_LAB = ('nse1ap5', 'noki5110')
# Promoted sibling normal machines and the research lab machine whose
# composition, checks and key timings they share. They run out of the box:
# default EEPROM (tools/make_rom4_lab_defaults.py), lab card and ADC2 defaults.
OUT_OF_BOX = {'noki6130': 'nsk3ap5', 'noki6190': 'nsb3ap5', 'noki5190': 'nsb1ap5', 'noki5110i': 'nse2ap5',
              'noki5130': 'nsk1ap5', 'noki6150': 'nsm1ap5'}


def lab_name(machine):
    return OUT_OF_BOX.get(machine, machine)


# A mid-call save, 200 ms of recorded DSP I/O, then a load that must replay it.
ROUNDTRIP_REPLAY_MS = 200


# The promoted normals' own LAB_BTS defaults (dct3_lab_call_defaults): the
# traffic-channel call below, plus outgoing service acceptance and proceeding.
NORMAL_BTS_DEFAULTS = (4, 8, 16, 32, 64, 256, 512, 2048)


def bts_ports(machine, bits):
    """Port entries selecting exactly these lab options on this machine.

    MAME applies an entry only when its defvalue matches the field's default,
    so a normal's entries carry its defaults and clear the ones not wanted."""
    defaults = NORMAL_BTS_DEFAULTS if machine in OUT_OF_BOX or machine == 'noki5110' else ()
    return ''.join(f'<port tag=":LAB_BTS" type="CONFIG" mask="{bit}" defvalue="{bit if bit in defaults else 0}" '
                   f'value="{bit if bit in bits else 0}" />' for bit in sorted(set(bits) | set(defaults)))


def normal_default_call(machine, bits):
    """Whether a normal machine's own defaults already make this call."""
    return (machine in OUT_OF_BOX or machine == 'noki5110') and set(bits) | {256, 512} == set(NORMAL_BTS_DEFAULTS)


def write_bts_config(run, machine, bits):
    (run / 'cfg').mkdir()
    if normal_default_call(machine, bits) or (not bits and (machine in OUT_OF_BOX or machine == 'noki5110')):
        return  # registration and the traffic call need no configuration on a normal
    ports = bts_ports(machine, bits)
    (run / 'cfg' / f'{machine}.cfg').write_text(
        f'<?xml version="1.0"?>\n<mameconfig version="10"><system name="{machine}"><input>{ports}'
        '</input></system></mameconfig>\n')


# The handset dials 123 and presses Navi to call, then Navi again to end the
# call after it connects. Names without a key only hold a 0.75 s slot.
OUTGOING_KEYS = '1,2,3,menu,' + 'wait,' * 9 + 'menu'
# Mobile-originated service: CM SERVICE ACCEPT (0x100), CALL PROCEEDING
# (0x200) and the late TCH assignment (0x80), with handset clearing (32).
OUTGOING_BTS_BITS = (8, 16, 32, 64, 128, 256, 512, 2048)


# The 6130's 16-second cold nsk3r4t EEPROM, its published-record profile chip
# field, and the phone-code retry counter (own 0x3b4).
NSK3_CONTROL_EEPROM_SHA256 = 'f38a6e39f434ba557fd9e38419cef6bbcc5eead70211175091fb8254c55b7130'
NSK3_CHIP = bytes.fromhex('00160010')
NSK3_RETRY = 0x3b4


def stage_dsp(root, run, machines):
    for machine in machines:
        (run / 'roms' / machine).mkdir(parents=True)
        for name in ('nse1_rom4_dsp_program.bin', 'nse1_rom4_dsp_data.bin'):
            shutil.copyfile(root / 'roms/noki5110' / name, run / 'roms' / machine / name)
    return f"{run / 'roms'};{root / 'roms'}"


def cold_run(mame, machine, directory, rompath, seconds):
    (directory / 'cfg').mkdir(parents=True)
    with open(directory / 'console.log', 'wb') as output:
        if run_emulator([str(mame), machine, '-rompath', rompath, '-nvram_directory', str(directory / 'nvram'),
                         '-cfg_directory', str(directory / 'cfg'), '-seconds_to_run', str(seconds), *HEADLESS],
                        directory, output, timeout=600):
            raise ValueError(f'cold {machine} run failed')
    return (directory / 'nvram' / machine / 'eeprom').read_bytes()


def donor_profile(root):
    """The 5110 profile whose records the siblings borrow; without them their
    call audio is about 35 dB down (make_5110_eeprom_profile.SIBLING_RECORDS)."""
    return build_profile((root / 'roms/noki5110/nse-1.bin').read_bytes(),
                         (root / 'roms/noki5110/5110f530.fls').read_bytes())


# The research fixtures' nominal ADC2 (554) is the pack's rated 3.6 V, which
# ROM4 shows as one bar with a battery-low warning every minute; the warning
# can swallow a Call press. The lab phones take a charged pack, as the
# normal machines' defaults do.
LAB_VBATT = 634


def charge_battery(path):
    """Replace the research config's nominal ADC2 with the lab's charged pack."""
    text = path.read_text()
    if text.count('value="554"') != 1 or ':RESEARCH_ADC2' not in text:
        raise ValueError(f'{path.name} has no single nominal ADC2 entry')
    path.write_text(text.replace('value="554"', f'value="{LAB_VBATT}"'))


def prepare_nsk3ap5(root, run, mame):
    """The 6130 on its own DCS 1800 cell, from its documented nominal fixture."""
    rompath = stage_dsp(root, run, ('nsk3r4t', 'nsk3ap5'))
    control = cold_run(mame, 'nsk3r4t', run / 'cold', rompath, 16)
    if hashlib.sha256(control).hexdigest() != NSK3_CONTROL_EEPROM_SHA256:
        raise ValueError('cold nsk3r4t EEPROM differs from the qualified control')
    eeprom = bytearray(build_nsk3_records(control, NSK3_CHIP))
    if eeprom[NSK3_RETRY] != 0xff:
        raise ValueError('unexpected 6130 phone-code retry byte')
    eeprom[NSK3_RETRY] = 0
    provision_nsk3_records(eeprom)
    provision_sibling_records(eeprom, donor_profile(root), 'nsk3')
    clear_startup_notes(eeprom, 'nsk3')
    turn_off_field_test(eeprom, 'nsk3')
    (run / 'nvram/nsk3ap5').mkdir(parents=True)
    shutil.copyfile(run / 'cold/nvram/nsk3r4t/flash', run / 'nvram/nsk3ap5/flash')
    (run / 'nvram/nsk3ap5/eeprom').write_bytes(eeprom)
    (run / 'cfg').mkdir()
    tree = nsk3_config(True)
    tree.getroot().find('system').set('name', 'nsk3ap5')
    tree.write(run / 'cfg/nsk3ap5.cfg', encoding='utf-8', xml_declaration=True)
    charge_battery(run / 'cfg/nsk3ap5.cfg')
    return [str(mame), 'nsk3ap5', '-rompath', rompath, '-nvram_directory', str(run / 'nvram'),
            '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '70', *HEADLESS]


def prepare_nsb3ap5(root, run, mame):
    """The 6190 on its own PCS 1900 cell, from its documented nominal fixture.

    A 15-second cold nsb3r4t run yields the qualified own EEPROM; the nominal
    tool repairs its integrity sums, inserts the lab card and resets the phone
    retry count; the DSP security records are then provisioned (6190 layout).
    """
    rompath = stage_dsp(root, run, ('nsb3r4t', 'nsb3ap5'))
    cold = cold_run(mame, 'nsb3r4t', run / 'cold', rompath, 15)
    image = (root / 'roms/noki6190/6190f613a.fls').read_bytes()
    fixture = run / 'fixture'
    # prepare() refuses any cold EEPROM but the qualified one.
    prepare_nsb3(image, fixture, cold, include_security=True, insert_sim=True, initialize_phone_retry=True)
    eeprom = bytearray((fixture / 'nvram/nsb3r4t/eeprom').read_bytes())
    provision_nsb3_records(eeprom)
    provision_sibling_records(eeprom, donor_profile(root), 'nsb3')
    clear_startup_notes(eeprom, 'nsb3')
    turn_off_field_test(eeprom, 'nsb3')
    (run / 'nvram/nsb3ap5').mkdir(parents=True)
    for name in (fixture / 'nvram/nsb3r4t').iterdir():
        shutil.copyfile(name, run / 'nvram/nsb3ap5' / name.name)
    (run / 'nvram/nsb3ap5/eeprom').write_bytes(eeprom)
    (run / 'cfg').mkdir()
    (run / 'cfg/nsb3ap5.cfg').write_text((fixture / 'cfg/nsb3r4t.cfg').read_text().replace('"nsb3r4t"', '"nsb3ap5"'))
    charge_battery(run / 'cfg/nsb3ap5.cfg')
    return [str(mame), 'nsb3ap5', '-rompath', rompath, '-nvram_directory', str(run / 'nvram'),
            '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '70', *HEADLESS]


def prepare_nsk1ap5(root, run, mame):
    """The 5130 on its own DCS 1800 cell, from its documented nominal fixture.

    A 6-second erased nsk1r4t capture keys the published record pair; the
    NSK-1 tool adds the security checksum, nominal ADC2, inserted lab card and
    retry reset; the DSP security records are then provisioned (6130 layout).
    """
    capture = run / 'capture'
    run.mkdir()
    with open(run / 'capture.log', 'wb') as output:
        if run_emulator([sys.executable, str(root / 'tools/nsk1_rom4_compare.py'), str(mame), str(root / 'roms'),
                         str(capture), '--debug-startup'], run, output, timeout=600):
            raise ValueError('erased nsk1r4t capture failed')
    fixture = run / 'fixture'
    eeprom = bytearray(prepare_nsk1(root / 'roms', fixture, capture, False, True, True, True, True))
    provision_nsk3_records(eeprom, NSK1_FLASH_CRC)
    provision_sibling_records(eeprom, donor_profile(root), 'nsk1')
    clear_startup_notes(eeprom, 'nsk1')
    turn_off_field_test(eeprom, 'nsk1')
    roms = run / 'roms/nsk1ap5'
    roms.mkdir(parents=True)
    for name in (fixture / 'inputs/nsk1r4t').iterdir():
        shutil.copyfile(name, roms / name.name)
    (run / 'nvram/nsk1ap5').mkdir(parents=True)
    (run / 'nvram/nsk1ap5/eeprom').write_bytes(eeprom)
    (run / 'cfg').mkdir()
    (run / 'cfg/nsk1ap5.cfg').write_text((fixture / 'cfg/nsk1r4t.cfg').read_text().replace('"nsk1r4t"', '"nsk1ap5"'))
    charge_battery(run / 'cfg/nsk1ap5.cfg')
    return [str(mame), 'nsk1ap5', '-bios', '561a', '-rompath', str(run / 'roms'), '-nvram_directory', str(run / 'nvram'),
            '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '70', *HEADLESS]


def prepare_nsb1ap5(root, run, mame):
    """The 5190 on its own PCS 1900 cell, from its documented nominal fixture.

    A 6-second erased nsb1r4t comparison supplies the own EEPROM; the NSB-1
    tool adds its security/calibration sums, the inserted lab card and the
    retry reset; the DSP security records are then provisioned (6190 layout,
    the 5190's own flash checksum).
    """
    capture = run / 'capture'
    run.mkdir()
    with open(run / 'capture.log', 'wb') as output:
        if run_emulator([sys.executable, str(root / 'tools/nsb1_rom4_compare.py'), str(mame), str(root / 'roms'),
                         str(capture), '--seconds', '6'], run, output, timeout=600):
            raise ValueError('erased nsb1r4t capture failed')
    fixture = run / 'fixture'
    inputs = prepare_nsb1(root / 'roms', fixture, capture, insert_sim=True, initialized_retry=True)
    eeprom = bytearray((fixture / 'nvram/nsb1r4t/eeprom').read_bytes())
    provision_nsb3_records(eeprom, NSB1_FLASH_CRC)
    provision_sibling_records(eeprom, donor_profile(root), 'nsb3')
    clear_startup_notes(eeprom, 'nsb1')
    turn_off_field_test(eeprom, 'nsb1')
    roms = run / 'roms/nsb1ap5'
    roms.mkdir(parents=True)
    for name in (inputs / 'nsb1r4t').iterdir():
        shutil.copyfile(name, roms / name.name)
    (run / 'nvram/nsb1ap5').mkdir(parents=True)
    (run / 'nvram/nsb1ap5/eeprom').write_bytes(eeprom)
    (run / 'cfg').mkdir()
    (run / 'cfg/nsb1ap5.cfg').write_text((fixture / 'cfg/nsb1r4t.cfg').read_text().replace('"nsb1r4t"', '"nsb1ap5"'))
    return [str(mame), 'nsb1ap5', '-bios', '671a', '-rompath', str(run / 'roms'), '-nvram_directory',
            str(run / 'nvram'), '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '70', *HEADLESS]


# The 6150's checksum-valid repair template (its own NokiX source). Its
# graphical boot needs a real ADC2 input, not the saturated research default.
NSM1_TEMPLATE = 'roms/nsm1r4t/nsm1-security-checksum-valid.bin'
NSM1_TEMPLATE_SHA1 = '07335e492f72ba9da9c3436890c9eb4af67fd9a9'


def prepare_nsm1ap5(root, run, mame):
    """The 6150 on the untuned GSM900 lab cell, from its checksum-valid template.

    The DSP security records are provisioned in the 6130 layout (its stored
    lock record already carries the 6150's retained-record pad) with the
    6150's own flash checksum; the own phone-retry byte is initialized,
    the 5110's DSP configuration word and audio record are copied, and
    ADC2 takes the lab's charged pack.
    """
    from tools.nsm1_security_contract import inspect as inspect_security
    template = (root / NSM1_TEMPLATE).read_bytes()
    if NSM1_TEMPLATE_SHA1 and hashlib.sha1(template).hexdigest() != NSM1_TEMPLATE_SHA1:
        raise ValueError('6150 template differs')
    eeprom = bytearray(template)
    provision_nsk3_records(eeprom, NSM1_FLASH_CRC)
    retry = inspect_security((root / 'roms/nsm1r4t/6150-v523-ppm-c.fls').read_bytes())
    eeprom[retry['eeprom_offset']] = retry['initial_value']
    provision_sibling_records(eeprom, donor_profile(root), 'nsm1')
    clear_startup_notes(eeprom, 'nsm1')
    rompath = stage_dsp(root, run, ('nsm1r4t', 'nsm1ap5'))
    for name in ('6150-v523-ppm-c.fls', 'nsm1-security-checksum-valid.bin'):
        shutil.copyfile(root / 'roms/nsm1r4t' / name, run / 'roms/nsm1ap5' / name)
    (run / 'nvram/nsm1ap5').mkdir(parents=True)
    (run / 'nvram/nsm1ap5/eeprom').write_bytes(eeprom)
    write_bts_config(run, 'nsm1ap5', ())
    config = run / 'cfg/nsm1ap5.cfg'
    config.write_text(config.read_text().replace(
        '</input>', '<port tag=":RESEARCH_ADC2" type="CONFIG" mask="1023" defvalue="1023" value="554" /></input>'))
    charge_battery(config)
    return [str(mame), 'nsm1ap5', '-rompath', rompath, '-nvram_directory', str(run / 'nvram'),
            '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '70', *HEADLESS]


def add_lab_call(run, machine, traffic):
    """Add the lab call options beside the prepared configuration's own inputs."""
    (run / 'snap').mkdir(exist_ok=True)
    config = run / 'cfg' / f'{machine}.cfg'
    bits = TRAFFIC_BTS_BITS if traffic else CALL_BTS_BITS
    os.environ.update(sibling_call_inputs(machine) if lab_name(machine) in PHONE_CODE_ANSWER_END else CALL_INPUTS)
    if machine in OUT_OF_BOX and normal_default_call(machine, bits):
        return  # the normal's own defaults
    ports = bts_ports(machine, bits)
    if not config.exists():  # a normal registered from its defaults alone
        config.write_text(f'<?xml version="1.0"?>\n<mameconfig version="10"><system name="{machine}"><input>'
                          f'{ports}</input></system></mameconfig>\n')
        return
    text = config.read_text()
    if '</input>' not in text:
        raise ValueError(f'{config} has no input section')
    config.write_text(text.replace('</input>', ports + '</input>', 1))


def command(root, run, machine, mame, call=False, traffic=False, roundtrip=None, http_port=None, outgoing=False,
            degraded=False):
    siblings = {'nsb3ap5': prepare_nsb3ap5, 'nsk3ap5': prepare_nsk3ap5, 'nsk1ap5': prepare_nsk1ap5,
                'nsb1ap5': prepare_nsb1ap5, 'nsm1ap5': prepare_nsm1ap5}
    if machine in OUT_OF_BOX:
        (run / 'nvram' / machine).mkdir(parents=True)
        write_bts_config(run, machine, ())
        cmd = [str(mame), machine, '-rompath', str(root / 'mame/roms'), '-nvram_directory', str(run / 'nvram'),
               '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '70', *HEADLESS]
        if not call:
            return cmd
        add_lab_call(run, machine, traffic)
        cmd[cmd.index('-seconds_to_run') + 1] = str(16 + PAGE_AT.get(lab_name(machine), 20))
        return [*cmd, '-autoboot_script', str(root / 'tools/rom4_lab_call_input.lua')]
    if machine in siblings:
        cmd = siblings[machine](root, run, mame)
        if not call:
            return cmd
        # The 5110's lab call on the sibling's own band and cell.
        add_lab_call(run, machine, traffic)
        cmd[cmd.index('-seconds_to_run') + 1] = str(16 + PAGE_AT.get(lab_name(machine), 20))
        return [*cmd, '-autoboot_script', str(root / 'tools/rom4_lab_call_input.lua')]
    if machine in NSE1_LAB:
        nvram = run / 'nvram' / machine
        nvram.mkdir(parents=True)
        (run / 'snap').mkdir()
        # The ordinary 5110 starts from its own default EEPROM, the same
        # laboratory profile built into its ROM set.
        if machine == 'nse1ap5':
            nvram.joinpath('eeprom').write_bytes(build_profile(
                (root / 'roms/noki5110/nse-1.bin').read_bytes(),
                (root / 'roms/noki5110/5110f530.fls').read_bytes()))
        if call:
            bits = OUTGOING_BTS_BITS if outgoing else TRAFFIC_BTS_BITS if traffic else CALL_BTS_BITS
            # Lab option 0x2000: 208 frames of 1/3 bit errors on speech/FACCH both ways.
            write_bts_config(run, machine, (*bits, 0x2000) if degraded else bits)
            os.environ.update(CALL_INPUTS)
        if roundtrip is not None:
            # Lua key timers are outside the machine image, so every press
            # after the save comes from the restored branch, at the same
            # emulated time as the ordinary run: Answer at 23 s, End 4.22 s on.
            answer, end = 23.0, 23.0 + 0.22 + 4
            replay = ROUNDTRIP_REPLAY_MS / 1000
            keys = {'NOKIA_DCT3_STATE_ROUNDTRIP_AT': str(roundtrip),
                    'NOKIA_DCT3_STATE_ROUNDTRIP_REPLAY_MS': str(ROUNDTRIP_REPLAY_MS)}
            if 21.9 <= roundtrip <= answer - replay - 0.1:
                # Ringing: Answer and End both follow the reload.
                keys.update(NOKIA_DCT3_POST_READY_KEYS='',
                            NOKIA_DCT3_STATE_ROUNDTRIP_KEYS='menu,menu',
                            NOKIA_DCT3_STATE_ROUNDTRIP_KEY_DELAY_MS=str(round((answer - roundtrip - replay) * 1000)))
            elif answer + 0.5 <= roundtrip <= end - 1:
                # Connected: Answer precedes the save; End follows the reload.
                keys.update(NOKIA_DCT3_POST_READY_KEYS='menu',
                            NOKIA_DCT3_STATE_ROUNDTRIP_END_KEY='menu',
                            NOKIA_DCT3_STATE_ROUNDTRIP_END_DELAY_MS=str(round((end - roundtrip - replay) * 1000)))
            elif end + 0.22 < roundtrip <= end + 0.6:
                # Clearing: both presses precede the save.
                pass
            else:
                raise ValueError('the round trip must fall in ringing, the connected call or clearing')
            os.environ.update(keys)
        extra = []
        if http_port is not None:
            # The host places the call: no scripted page, and the host hangs
            # up, so only Answer is pressed.
            os.environ.pop('NPE3_NATIVE_PAGE_AT', None)
            os.environ['NOKIA_DCT3_POST_READY_KEYS'] = 'menu'
            if outgoing:
                # Dial once registered (17 s after ready); end the call 7.5 s later.
                os.environ.update(NOKIA_DCT3_POST_READY_KEYS=OUTGOING_KEYS, NOKIA_DCT3_POST_READY_KEY_DELAY_MS='17000',
                                  NOKIA_DCT3_POST_READY_KEY_DURATION_MS='150', NOKIA_DCT3_POST_READY_KEY_GAP_MS='600')
            extra = ['-http', '-http_port', str(http_port)]
        # The staged menu script adds the LCD mirror and the staged-CPU end marker.
        script = root / ('tools/rom4_lab_call_restore.lua' if roundtrip is not None else
                         'tools/rom4_lab_call_input.lua' if call else 'tools/c54x_rom4_staged_menu.lua')
        return [str(mame), machine, '-rompath', str(root / 'mame/roms'), '-nvram_directory', str(run / 'nvram'),
                '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '36' if call else '22', *HEADLESS,
                *extra, '-autoboot_script', str(script)]
    # The 5110i runs past its former 62-second reason-68 reset. Without the
    # 5110 profile's tuning records its DSP takes erased gain tables and
    # configuration, misses its traffic-channel FACCH and mutes the earpiece.
    prepare_native(root, run, record_checksum=True, nominal_vbat=True, insert_sim=True,
                   phone_retry_zero=True, security_records=True, lab=True, parameters=True)
    if call:
        # The same lab call as the 5110 after the phone code: page at 20 s,
        # Answer at 23 s, End 4.22 s on.
        add_lab_call(run, machine, traffic)
        return [str(mame), machine, '-rompath', str(run / 'roms'), '-nvram_directory', str(run / 'nvram'),
                '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '36', *HEADLESS,
                '-autoboot_script', str(root / 'tools/rom4_lab_call_input.lua')]
    return [str(mame), machine, '-rompath', str(run / 'roms'), '-nvram_directory', str(run / 'nvram'),
            '-cfg_directory', str(run / 'cfg'), '-seconds_to_run', '70', *HEADLESS]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('machine', choices=('noki5110', *OUT_OF_BOX, 'nse1ap5', 'nse2ap5', 'nsk1ap5', 'nsk3ap5', 'nsb3ap5', 'nsb1ap5', 'nsm1ap5'))
    parser.add_argument('--mame', type=Path)
    parser.add_argument('--incoming-call', action='store_true',
                        help='page after registration, answer, then end the call (nse1ap5, nse2ap5)')
    parser.add_argument('--traffic-channel', action='store_true',
                        help='the incoming call, assigned to TCH/F on timeslot 1 (nse1ap5, nse2ap5, DCS/PCS siblings, nsm1ap5)')
    parser.add_argument('--state-roundtrip', type=float, metavar='SECONDS',
                        help='save, replay and reload the traffic-channel call at this time (nse1ap5)')
    parser.add_argument('--host-call', type=int, metavar='HTTP_PORT',
                        help='a synthetic host places the traffic-channel call over the host call protocol and hangs up (nse1ap5)')
    parser.add_argument('--host-outgoing-call', type=int, metavar='HTTP_PORT',
                        help='the handset dials 123; a synthetic host answers it, and the handset hangs up (nse1ap5)')
    parser.add_argument('--degraded-frames', action='store_true',
                        help='impair the traffic-channel call mid-call and require native RXQUAL and recovery (nse1ap5)')
    parser.add_argument('--check-replay', action='store_true',
                        help='check the DSP core\'s recorded-span replay against the model (tools/check_c54x_replay.py)')
    parser.add_argument('--approximate', action='store_true', help='use the DSP core\'s approximate timing')
    parser.add_argument('--check-approximate', action='store_true',
                        help='check the DSP core\'s approximate timing against the model (tools/check_c54x_approximate.py)')
    parser.add_argument('--keep', action='store_true', help='retain the run directory after a pass')
    parser.add_argument('--dsp-trace', type=Path, metavar='FILE',
                        help="write the DSP core's state trace here (tools/c54x_state_trace.py)")
    args = parser.parse_args()
    lab = lab_name(args.machine)
    outgoing = args.host_outgoing_call is not None
    if outgoing:
        args.host_call = args.host_outgoing_call
    args.traffic_channel |= args.state_roundtrip is not None or args.host_call is not None or args.degraded_frames
    args.incoming_call |= args.traffic_channel
    if lab in SIBLING_ANSWER_END and args.incoming_call and not args.traffic_channel:
        parser.error('the DCS/PCS siblings define only the traffic-channel call')
    if args.machine not in NSE1_LAB and (args.state_roundtrip is not None or args.host_call is not None or
                                      args.degraded_frames):
        parser.error('only the lab incoming call is defined for nse2ap5')
    if args.dsp_trace and not args.traffic_channel:
        parser.error('--dsp-trace needs the traffic-channel call')
    os.environ['C54X_DEBUG_STATE'] = (
        'TRACE=1' if args.dsp_trace else 'REPLAY=2' if args.check_replay else
        'APPROXIMATE=2' if args.check_approximate else 'APPROXIMATE=1' if args.approximate else '')
    root = Path(__file__).resolve().parents[1]
    scratch = root / 'tmp/native-gates'
    scratch.mkdir(parents=True, exist_ok=True)
    run = Path(tempfile.mkdtemp(prefix=f'{args.machine}-registration.', dir=scratch))
    os.rmdir(run)  # prepare_native requires a new directory
    try:
        cmd = command(root, run, args.machine, (args.mame or root / 'mame/mame').resolve(), args.incoming_call,
                      args.traffic_channel, args.state_roundtrip, args.host_call, outgoing, args.degraded_frames)
        run.mkdir(exist_ok=True)
        os.environ['NOKIA_DCT3_SNAPSHOT_DIR'] = str(run / 'snap')
        client = None
        if args.host_call is not None:
            client = HostCallClient(f'ws://127.0.0.1:{args.host_call}/nokia/dct3/calls',
                                    hangup_after=None if outgoing else 150, outgoing=outgoing)
            client.start()
        with open(run / 'console.log', 'wb') as output:
            status = run_emulator(cmd, run, output, timeout=1200)
        if status:
            raise ValueError(f'emulator exited {status}')
        text = (run / 'error.log').read_text(errors='replace')
        if args.dsp_trace:
            args.dsp_trace.write_text(''.join(re.findall(r'c54x_state_trace: (.*\n)', text)))
        # The 5190 also uploads twice at boot (version 3 refused, version 4 accepted).
        reset_lines = NSB3_BOOT_RESET_LINES if lab in ('nsb3ap5', 'nsb1ap5') else 3
        if client is not None:
            client.join(10)
            (run / 'host_call.json').write_text(json.dumps(client.result(), indent=2) + '\n')
            if client.error is not None:
                raise ValueError(f'host client: {client.error}')
            # Registration ends where the call's own access begins: the page,
            # or for a dialled call its second Immediate Assignment.
            page = (text.find('npe3_raw_agch:', text.find('npe3_raw_agch:') + 1) if outgoing else
                    text.find('npe3_bts_page_request:'))
            result = check(text[:page] if page >= 0 else text)
            result.update(check_host_call(text, client.result(), outgoing))
            check_lcd(run / 'snap', NSE1_LCD_SHA256)
        elif args.incoming_call:
            page = text.find('npe3_bts_page_request:')
            result = check(text[:page] if page >= 0 else text, reset_lines)
            result.update(check_traffic_call(text) if args.traffic_channel else check_incoming_call(text))
            if lab in SIBLING_CALL_LCD_SHA256:
                ringing, in_call, idle = SIBLING_CALL_LCD_SHA256[lab]
                check_lcd_sequence(run / 'snap', (CODE_ACCEPTED_LCD_SHA256, ringing, in_call), idle)
            else:
                check_lcd_sequence(run / 'snap', (RINGING_LCD_SHA256, CALL_LCD_SHA256), NSE1_LCD_SHA256)
            if args.state_roundtrip is not None:
                result.update(check_roundtrip(text))
            if args.degraded_frames:
                from tools.npe3_tch_impairment_check import check as check_impairment
                result.update(check_impairment(text))
        else:
            result = check(text, reset_lines)
        if args.machine in NSE1_LAB:
            if 'rom4_staged_end:' not in text or 'illegal=0' not in text.split('rom4_staged_end:', 1)[1].split('\n', 1)[0]:
                raise ValueError('staged ROM4 execution did not end cleanly')
            if not args.incoming_call:
                check_lcd(run / 'snap', NSE1_LCD_SHA256)
    except Exception as error:
        raise SystemExit(f'FAIL - {error}; evidence retained: {run}')
    print(' '.join(f'{key}={value}' for key, value in result.items()))
    scenario = ('dialled traffic-channel call answered by the host' if outgoing else
                'host-placed traffic-channel call' if args.host_call is not None else
                'traffic-channel call with state round trip' if args.state_roundtrip is not None else
                'traffic-channel call with degraded frames' if args.degraded_frames else
                'traffic-channel call' if args.traffic_channel else
                'incoming call' if args.incoming_call else 'Location Updating')
    print(f'NSE ROM4 {args.machine} native laboratory {scenario}: PASS')
    if args.keep:
        print(f'evidence retained: {run}')
    else:
        shutil.rmtree(run)


if __name__ == '__main__':
    main()
