#!/usr/bin/env python3
"""Native lab calls on the products trialled with the acquired 8210 ROM6.

Each machine runs its own MCU and DSP uploads with the 6210's laboratory cell
(direct ADC, untuned). With the synthetic record fixture
(make_rom6_record_profile.py) it must register, ring with the caller's number,
answer with Send, carry lab tones both ways on TCH/F and clear with End.
--scenario sip-incoming or sip-outgoing runs the call against a real PJSUA
party through the SIP bridge instead; --roundtrip-at saves, replays and
reloads the lab call. --scenario sms-incoming or sms-outgoing switches the
cell to its session-driven SDCCH (LAB_BTS 0x4000) and receives and reads
"hello", or composes and sends "A" to 5551234, with the phone's own keys.
--acquired-records is the negative control: the donor's records fail the
DSP's own validation and the handset cannot register.
"""
import argparse
import asyncio
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
if __package__ in (None, ''):
    sys.path.insert(0, str(ROOT))
from tools.make_rom6_record_profile import PRODUCTS, make_profile  # noqa: E402

DIALLED = '1234567'
ROUNDTRIPS = {'ringing': 3.4, 'connected': 8.5, 'clearing': 14.4}  # after the page
MODELS = {  # page time, security code, Send field and reviewed LCD pixels (call; SMS "hello")
    # It registers before its security code is entered, and the phone declines
    # a call that arrives during code entry, so the SIP host calls after it.
    'nsm2': dict(name='8850', page=44, code=True, send='Call / Send', sip_delay=30,
        sms_incoming_frames={'sms_read_2.png':
                    '6a101291e5215012ec718748cca30958cf55e688c0075678c34bcd30c2c9eea3'},
        sms_outgoing_frames={'sms_sent.png':
                    '1eda22f78cde69cd4f9add1c90732b07254f3742ade7aede18cb818219712a78'},
        frames={
        'idle.png': '08737c08772c99df2b41fc8560587820c2c209f5f74c12893a657bd6f623e555',
        'ringing.png': '5e45fce4598de194cdc1a2a5ceb3feb728bec391040a6ad52b28839f56213389'}),
    'nhm3': dict(name='6250', page=24, code=False, send='Send', softkey='Left Softkey / Menu',
        sms_incoming_frames={'sms_read_1.png':
                    'ab21e640456a297698ff12e89d315fb469eca215975b8ba4cc5a1a9cb2a41be3'},
        sms_outgoing_frames={'sms_sent.png':
                    '6572493289ae45122d886b82085470e74ecd45c5dfe057c83ef14a1dda9b6adb'},
        frames={
        'idle.png': '7c541cfc93c2da8e854421941df0ac81755b73f47c3af98f2f6a40efac181b0b',
        'ringing.png': '7d5d7b6fc9f9562faf52cfa1a7f3b9bfcaf56b1611d0fba626e976174225535d'}),
    # It registers before its security code is entered, and the phone declines
    # a call that arrives during code entry, so the SIP host calls after it.
    'nsm3': dict(name='8210', page=44, code=True, send='Call / Send', sip_delay=30,
        sms_incoming_frames={'sms_read_2.png':
                    '6a101291e5215012ec718748cca30958cf55e688c0075678c34bcd30c2c9eea3'},
        sms_outgoing_frames={'sms_sent.png':
                    'fcae4c528cb5e8382886e6516531cd14aae80fcbd91cc9c49112d0bb85dcd269'},
        frames={
        'idle.png': '08737c08772c99df2b41fc8560587820c2c209f5f74c12893a657bd6f623e555',
        'ringing.png': '5e45fce4598de194cdc1a2a5ceb3feb728bec391040a6ad52b28839f56213389'}),
    'nsm3d': dict(name='8250', page=44, code=True, dismiss='Names / C', send='Call / Send',
        # Messages 1-1 is Write messages; Options 1 is Send.
        write=['Menu', 'Menu', 'Menu', 'Keypad 2', 'Menu', 'Menu'],
        sms_incoming_frames={'sms_read_2.png':
                    '6a101291e5215012ec718748cca30958cf55e688c0075678c34bcd30c2c9eea3'},
        sms_outgoing_frames={'sms_sent.png':
                    '1eda22f78cde69cd4f9add1c90732b07254f3742ade7aede18cb818219712a78'},
        frames={  # idle shows the 8250's screen-saver picture
        'idle.png': '2f635210a0811841f8efd34aa2798a5b10d66641190304bf7a7e3c1396a47122',
        'ringing.png': 'e38c72c6ee3b3e22b8b3394a2eea1a6c972cd19e9ed74cb581db228efea0f2eb'}),
    # A network time update shows "Date and time updated" during code entry,
    # and that note takes the OK, so it follows the note.
    'nhm9': dict(name='3350', page=44, code=True, code_ok=16, send='Send', softkey='Left Softkey / Menu',
        # Messages, Write messages; its editor starts lower case, so # first.
        write=['Left Softkey / Menu'] * 3 + ['Keypad #', 'Keypad 2'] + ['Left Softkey / Menu'] * 2,
        sms_outgoing_frames={'sms_sent.png':
                    '6d969b6e2dea5950495f5ff52572744c3fb44c3136d544aa2cca6357d87b2c2c'},
        sms_incoming_frames={'sms_read_2.png':
                    '749900b94b7b3992aa617465cc9d563b9d74dca733b908255d7f00f505240a4e'},
        frames={
        'idle.png': '0d5b2b51e31f95a0dd1af4b66e7b6d84119850c1ef08927ef8c3d31e8aeb4a32',
        'ringing.png': '4b87e10a39d3dd99ab98e2a254b2e0c0739c5a2943ea3a5fdf9711804fa99b5c'}),
    # MU4 HLE keys: the Navi key (Menu) answers, and in a call its softkey
    # is Auflegen (hang up).
    'nmp5': dict(name='5510', page=44, code=True, send='Menu', end='Menu',
        # Mitteilungen, Kurzmitteilung verfassen; Shift held with the A key in the
        # lower-case editor; Optionen, Senden.
        write=['Menu', 'Down', 'Menu', 'Menu', 'Shift+Key A', 'Menu', 'Menu'],
        sms_incoming_frames={'sms_read_2.png':
                    '39e3ed3e1b724ea439897e152953501b77f24fecaef9233fd2cc28ce027ab346'},
        sms_outgoing_frames={'sms_sent.png':
                    '50d71b475010b1b260fa883e099c8a63a7174479408a51c6f73fe1ea91e7b93f'},
        frames={
        'idle.png': '84d33a9aeeaf7342bddcb032bd5cbefe2528f2a5f0e32d13f62347170f26cfea',
        'ringing.png': '951e97c646789b3dba82e9e35d811aa1a82bd8dff7baabf2ee5878da950cafcd'}),
    # The 3410 runs its ping-pong upload with DSP execution on register-2
    # bit 0; the default soft-key SMS path is its own.
    'nhm2': dict(name='3410', page=44, code=True, send='Send', end='End',
        softkey='Left Softkey / Menu',
        sms_incoming_frames={'sms_read_2.png':
                    '66a4fdb9aaf05cbabfd2da02a7893ebeb131d028d5e9bc98aca71ab779aaad59'},
        sms_outgoing_frames={'sms_sent.png':
                    'ecbe6c87b7e0b3428850718c189b0a69033669a1adabb9a3ddd2e4a19b8fcd03'},
        frames={
        'idle.png': 'f8301b6c4314a28056c16234e2561fa6d48eeb2d13e946353eb7d3ccbc28f767',
        'ringing.png': '0e9470eb8c48b63af7f9453161863425a7c627074ad1b69ec4a39ff99b2736da'}),
    # Navi key (Menu) answers and, in a call, hangs up. The synthetic
    # records bring up the security-code prompt; the code's OK follows the
    # "Date and time updated" note, as on the 3350, so the SIP host calls
    # after code entry.
    'nhm5': dict(name='3310', page=44, code=True, code_ok=16, send='Menu', end='Menu', sip_delay=30,
        # Messages, Write message. The PMM's editor is Cyrillic, so Options,
        # Dictionary (item 8), English turns on English T9; 2 then gives "A".
        # Options, Send.
        write=['Menu', 'Scroll Down', 'Menu', 'Menu', 'Menu'] + ['Scroll Up'] * 5 + ['Menu'] +
              ['Scroll Down'] * 3 + ['Menu', 'Keypad 2', 'Menu', 'Menu'],
        sms_incoming_frames={'sms_read_2.png':
                    '3aa050d5b780b0d5d85e87cb0400397bee63fd8d86d917d56ea2c968b689fc0a'},
        sms_outgoing_frames={'sms_sent.png':
                    'e588d555e926ccc1ecbefe611a1996773d0811251b555191a3fbb65de1cb2dfd'},
        frames={
        'idle.png': '5871dd93badb1fa410dd22a6b7a12cf2d3b8f938e1514e989858dd45a2b35b74',
        'ringing.png': '192bcfd254b3042d6517f267c577f0b86a28db937bc0eb082c6d44a305a6b928'}),
    # The 3330's own journal asks for the clock after the code: 12:00, then
    # 01.01.2003. The time prompt appears at about 23.5 s and the date prompt
    # at about 30.5 s; registration timing moves them by a second, so the
    # keys follow each by 1.5 s or more. Idle follows at about 44.5 s.
    'nhm6': dict(name='3330', page=48, code=True, code_ok=16, send='Menu', end='Menu', sip_delay=27,
        # Messages, Write messages; the T9 editor starts lower case, so # first.
        write=['Menu', 'Scroll Down', 'Menu', 'Menu', 'Keypad #', 'Keypad 2', 'Menu', 'Menu'],
        sms_incoming_frames={'sms_read_2.png':
                    '0035a18b0387de3369612f67d781b97ed4119f0da38c049f737ed880115a42d2'},
        sms_outgoing_frames={'sms_sent.png':
                    '24a37b8bddc4a462c5efd64f1337c9744bdc16f0c7d98ddf720ffa4d8b81b44c'},
        setup=[(25, 'Keypad 1'), (25.5, 'Keypad 2'), (26, 'Keypad 0'), (26.5, 'Keypad 0'), (28.5, 'Menu'), (33.0, 'Keypad 0'), (33.5, 'Keypad 1'), (34.0, 'Keypad 0'), (34.5, 'Keypad 1'), (35.0, 'Keypad 2'), (35.5, 'Keypad 0'), (36.0, 'Keypad 0'), (36.5, 'Keypad 3'), (39, 'Menu')],
        frames={
        'idle.png': '04ee0e57cce0070de4651e58e7a8a4e3e6a559ee6496c47483d1fa2fcff00339',
        'ringing.png': '239c621371242d8175bdcb62d583da68962bf88e2dc60e920ab098edd6e71a52'}),
    'nsm5': dict(name='5210', page=44, code=True, send='Send', softkey='Left Softkey / Menu',
        # Messages, Write messages; the editor starts lower case, so # first.
        write=['Left Softkey / Menu'] * 3 + ['Keypad #', 'Keypad 2'] + ['Left Softkey / Menu'] * 2,
        sms_incoming_frames={'sms_read_2.png':
                    '6a101291e5215012ec718748cca30958cf55e688c0075678c34bcd30c2c9eea3'},
        sms_outgoing_frames={'sms_sent.png':
                    '1eda22f78cde69cd4f9add1c90732b07254f3742ade7aede18cb818219712a78'},
        frames={  # ringing matches the 5210 HLE oracle (ORACLE_5210_RINGING_SHA)
        'idle.png': '08737c08772c99df2b41fc8560587820c2c209f5f74c12893a657bd6f623e555',
        'ringing.png': 'e718b473da96dd768aab2cc5f27277618810b2853273706314851d13100b950b'}),
    # PCS1900 cell (carrier 600); the storage is built by nsb7_rom6_storage
    # with the 8890's band table and audio items (rom6_donor_calibration).
    # It registers before the security code, so the SIP host calls after it.
    'nsb7': dict(name='8290', page=44, code=True, send='Send', softkey='Left Softkey / Menu', sip_delay=30,
        sms_incoming_frames={'sms_read_2.png':
                    '6a101291e5215012ec718748cca30958cf55e688c0075678c34bcd30c2c9eea3'},
        sms_outgoing_frames={'sms_sent.png':
                    '1eda22f78cde69cd4f9add1c90732b07254f3742ade7aede18cb818219712a78'},
        # Messages 1-3 is Write messages; Options 1 is Send.
        write=['Left Softkey / Menu'] * 2 + ['Scroll Down'] * 2 + ['Left Softkey / Menu', 'Keypad 2'] +
              ['Left Softkey / Menu'] * 2,
        frames={
        'idle.png': '08737c08772c99df2b41fc8560587820c2c209f5f74c12893a657bd6f623e555',
        'ringing.png': '85f17a93d3bec49ca9e392f8a64837012020918983361f1956499b2278b4e5d7'}),
    # The storage is built by nsm4_rom6_storage with the 5210's band tables
    # and audio items (rom6_donor_calibration).
    # It registers before its security code is entered, and the phone declines
    # a call that arrives during code entry, so the SIP host calls after it.
    'nsm4': dict(name='8855', page=44, code=True, send='Call / Send', sip_delay=30,
        sms_incoming_frames={'sms_read_2.png':
                    '6a101291e5215012ec718748cca30958cf55e688c0075678c34bcd30c2c9eea3'},
        sms_outgoing_frames={'sms_sent.png':
                    '1eda22f78cde69cd4f9add1c90732b07254f3742ade7aede18cb818219712a78'},
        # Messages 1-1 is Write messages; the editor starts lower case, so #
        # first. Options 1 is Send.
        write=['Menu', 'Menu', 'Menu', 'Keypad #', 'Keypad 2', 'Menu', 'Menu'],
        frames={
        'idle.png': '08737c08772c99df2b41fc8560587820c2c209f5f74c12893a657bd6f623e555',
        'ringing.png': '1617c0312a2bc1ed203df4e42874561ecbf1eca2c3e141b8faf6db2de8eee716'}),
    # The 6210's early incoming call (its own runners page at 18 s).
    'npe3': dict(name='6210', page=18, code=False, send='Send', frames={
        'idle.png': '9b3fe27be727ece0d99040211b125ac319ee93f6c7ce6a0599b9ebe27ab84d37',
        'ringing.png': '4d7879e02b1d65a54f8c29ba9991e6d90155300e42052325b15a5dd65da98e29'}),
    'nsb6': dict(name='8890', page=44, code=True, dismiss='Names / C', send='Call / Send',
        sms_incoming_frames={'sms_read_2.png':
                    '2e2f140c3d6784a75a5c2488c202ddbd4fcb4980f28e618ce7b3610f150b7dde'},
        sms_outgoing_frames={'sms_sent.png':
                    '2ccdd8c6966a93b036fdb7776152e19d9d374661abbe986610e65bafcd28d8f8'},
        frames={
        'idle.png': 'c36fbbdd8756ea5f1964222761b2c92624d46a7182f089157171a0808ed884bc',
        'ringing.png': 'a8fe20ecce53006a7ccd8b52c038d468bd7a9f81bff40f540a7872f9610cdc93'}),
}


# Promoted normal machines: each boots its lab composition with the lab
# gate's provisioned flash as the default (make_rom6_lab_defaults.py).
OUT_OF_BOX = {'nsm3d': 'noki8250', 'nhm9': 'noki3350', 'nmp5': 'noki5510', 'nsb7': 'noki8290', 'nsm4': 'noki8855',
              'nsm2': 'noki8850', 'nsb6': 'noki8890', 'nhm3': 'noki6250',
              'nsm3': 'noki8210',
              'nhm2': 'noki3410', 'nhm5': 'noki3310', 'nhm6': 'noki3330', 'nsm5': 'noki5210',
              'npe3': 'noki6210'}


def prepare_npe3(base, provision=True):
    """The 6210's lab storage: own MCU and PMM with its own synthetic records."""
    from tools.make_npe3_record_profile import make_profile as make_npe3_profile
    flash = (ROOT / 'roms/noki6210/6210_556c.fls').read_bytes()
    pmm = (ROOT / 'roms/noki6210/6210 virgin eeprom 005fa000.fls').read_bytes()
    if provision:
        pmm = make_npe3_profile(flash, pmm, (ROOT / 'roms/nsm3r6/nsm3_rom6_data.be16').read_bytes())
    machine = 'npe3ap5'
    (base / 'nvram' / machine).mkdir(parents=True)
    (base / 'nvram' / machine / 'flash').write_bytes(flash.ljust(0x3fa000, b'\xff') + pmm)
    (base / 'roms').mkdir()
    (base / 'roms' / machine).symlink_to(ROOT / 'roms/nsm3r6', target_is_directory=True)
    return machine


def prepare(base, key, provision=True, mame=None):
    if key == 'npe3':
        return prepare_npe3(base, provision)
    product = PRODUCTS[key]
    flash = (ROOT / 'roms' / product.mcu).read_bytes()
    if product.pmm == 'generated:nsb7_rom6_storage':
        from tools.nsb7_rom6_storage import build
        pmm = build(mame or ROOT / 'mame/mame', base / 'storage')[product.flash:]
    elif product.pmm == 'generated:nsm4_rom6_storage':
        from tools.nsm4_rom6_storage import build
        pmm = build(mame or ROOT / 'mame/mame', base / 'storage')[product.flash:]
    else:
        pmm = (ROOT / 'roms' / product.pmm).read_bytes()
    profile = make_profile(product, flash, pmm, (ROOT / 'roms/nsm3r6/nsm3_rom6_data.be16').read_bytes())
    machine = f'{key}ap5'
    (base / 'nvram' / machine).mkdir(parents=True)
    (base / 'nvram' / machine / 'flash').write_bytes(
        (flash[:product.flash].ljust(product.flash, b'\xff') + (profile if provision else pmm)).ljust(product.size, b'\xff'))
    (base / 'roms').mkdir()
    (base / 'roms' / machine).symlink_to(ROOT / 'roms/nsm3r6', target_is_directory=True)
    return machine


REGISTRATION = (
    r'npe3_raw_agch: ', r'npe3_bts_uplink: start_frame=\d+ octets=013f490508', r'npe3_raw_ua: ',
    r'npe3_raw_lu_accept: ', r'npe3_bts_uplink: start_frame=\d+ octets=032101', r'npe3_raw_release: ',
    r'npe3_raw_disc_ua: ')
PAGED_CALL = REGISTRATION + (r'npe3_bts_page_access: ', r'npe3_raw_call_setup: ', r'npe3_raw_assignment: ')


def check_registration(text, exchange=PAGED_CALL):
    """Own SABM/LU, its UA and Accept, the RR acknowledgement and release, in order."""
    at = -1
    for pattern in exchange:
        match = re.compile(pattern).search(text, at + 1)
        if not match:
            raise ValueError(f'native exchange is missing or out of order: {pattern}')
        at = match.start()


def schedule(model, scenario):
    """Input events as (time, field or @snapshot, seconds), and the run length."""
    page, events = model['page'], []
    if model['code']:
        keys = ['Keypad 1', 'Keypad 2', 'Keypad 3', 'Keypad 4', 'Keypad 5', model.get('softkey', 'Menu')]
        events += [(12 + 0.5 * n, key, 0.15) for n, key in enumerate(keys)]
        if 'code_ok' in model:  # the editor ignores an OK too soon after the last digit
            events[-1] = (model['code_ok'], events[-1][1], 0.15)
    events += [(at, key, 0.15) for at, key in model.get('setup', ())]
    if model.get('dismiss'):
        events += [(28, model['dismiss'], 0.15)]
    if scenario == 'registration':  # Location Update and idle only, no page
        return events + [(page - 0.1, '@idle', 0)], page
    if scenario == 'sip-outgoing':
        keys = [f'Keypad {digit}' for digit in DIALLED] + [model['send']]
        events += [(page + n, key, 0.15) for n, key in enumerate(keys)]
        return events + [(page + 24, model.get('end', 'End'), 0.15)], page + 30
    if scenario == 'sms-incoming':
        # The lab pages for its queued SMS; the phone reads it with its own keys.
        softkey = model.get('softkey', 'Menu')
        return events + [(page, 'Laboratory BTS page', 0.05), (page + 10, '@sms_received', 0),
                         (page + 10.1, softkey, 0.15), (page + 12, '@sms_read_1', 0),
                         (page + 12.1, softkey, 0.15), (page + 14, '@sms_read_2', 0)], page + 15
    if scenario == 'sms-outgoing':
        # Compose "A" to 5551234 with the phone's own keys and send it.
        digits = [f'Keypad {d}' for d in '5551234']
        if 'write' in model:  # the product's own path to the number prompt
            keys = model['write'] + digits + [model.get('softkey', 'Menu')]
        elif 'softkey' in model:  # 6210-style: Messages, Message list (Write first)
            keys = [model['softkey']] * 3 + ['Keypad 2'] + [model['softkey']] * 2 + digits + [model['softkey']]
        else:  # Navi key: Messages, Inbox, Outbox, Write messages; Options, Send
            keys = (['Menu', 'Menu', 'Scroll Down', 'Scroll Down', 'Menu', 'Keypad 2', 'Menu', 'Menu'] +
                    digits + ['Menu'])
        events += [(page + n, key, 0.15) for n, key in enumerate(keys)]
        done = page + len(keys)
        # The phone's "Message sent" note follows the network's RP-ACK.
        return events + [(done + 2.5, '@sms_sent', 0)], done + 3
    if scenario == 'sip-incoming':
        # The host pages once the bridge has registered; it hangs up too.
        return events + [(page + 4, model['send'], 0.15)], page + 24
    events += [(page - 0.1, '@idle', 0), (page, 'Laboratory BTS page', 0.05), (page + 3.9, '@ringing', 0),
               (page + 4, model['send'], 0.15), (page + 14, model.get('end', 'End'), 0.15)]
    return events, page + 20


def check_inputs(text, events):
    keys = re.findall(r'rom6_call_input: key=(.+) t=[\d.]+', text)
    if keys != [name for _, name, _ in events if not name.startswith('@')]:
        raise ValueError('call inputs did not complete')


def check_frames(directory, frames):
    from PIL import Image
    for name, digest in frames.items():
        with Image.open(directory / name) as image:
            actual = hashlib.sha256(image.convert('L').tobytes()).hexdigest()
        if actual != digest:
            raise ValueError(f'{name} differs from its reviewed frame: {actual}')


def check(text, run, model, events, scenario, at):
    from tools.rom4_lab_registration_check import (HANDSET_CLEARING, OUTGOING_PHASES, check_host_lab,
                                                   check_roundtrip, check_traffic_call)
    if 'LUA ERROR' in (run / 'console.log').read_text(errors='replace') or 'LUA ERROR' in text:
        raise ValueError('call script failed')
    result = {}
    if at is not None:
        from tools.run_npe3_call_roundtrip import splice
        text = splice(text)
        result.update(check_roundtrip(text))
        replay = re.search(r'rom4_codec_replay: result=pass reference_events=(\d+)', text)
        result['replayed_dsp_writes'] = int(replay[1])
    check_inputs(text, events)
    if scenario.startswith('sms-'):
        from tools.run_6210_lab_sms import check as check_sms
        check_sms(text, scenario[4:])
        check_frames(run / 'snap', model.get(scenario.replace('-', '_') + '_frames', {}))
        return result
    if scenario.startswith('sip-'):
        from tools.run_rom4_lab_sip_call import check_sip_call
        outgoing = scenario == 'sip-outgoing'
        check_registration(text, REGISTRATION)
        result.update(check_host_lab(text, OUTGOING_PHASES, HANDSET_CLEARING, 'phase=connected') if outgoing
                      else check_host_lab(text))
        result.update(check_sip_call(run, outgoing, digits=DIALLED))
        return result
    if scenario == 'registration':
        check_registration(text, REGISTRATION)
        check_frames(run / 'snap', {k: v for k, v in model['frames'].items() if k == 'idle.png'})
        return result
    check_registration(text)
    result.update(check_traffic_call(text))
    check_frames(run / 'snap', model['frames'])
    return result


def main():
    from tools.run_npe3_native import configure_cell_power
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('model', choices=MODELS)
    parser.add_argument('--scenario', choices=('lab', 'registration', 'sip-incoming', 'sip-outgoing', 'sms-incoming', 'sms-outgoing'), default='lab')
    parser.add_argument('--roundtrip-at', choices=ROUNDTRIPS,
                        help='save, replay and reload the lab call in this phase')
    parser.add_argument('--mame', type=Path, default=ROOT / 'mame/mame')
    parser.add_argument('--acquired-records', action='store_true', help='negative control: keep the donor records')
    parser.add_argument('--out-of-box', action='store_true',
                        help="run the promoted normal machine with no provisioned NVRAM or configuration "
                             "(its default flash and lab cell; SMS still selects the SMS cell)")
    parser.add_argument('--approximate', action='store_true', help="use the DSP core's approximate timing")
    parser.add_argument('--http-port', type=int, default=18112)
    parser.add_argument('--sip-port', type=int, default=25190)
    parser.add_argument('--pjsua', default=os.environ.get('SIP_PJSUA_BIN', ''))
    parser.add_argument('--pjsua2', default=os.environ.get('SIP_PYTHON_PATH', ''))
    parser.add_argument('--keep', action='store_true')
    args = parser.parse_args()
    sip = args.scenario.startswith('sip-')
    sms = args.scenario.startswith('sms-')
    if sip and (args.roundtrip_at or not args.pjsua or not args.pjsua2):
        parser.error('SIP scenarios need --pjsua and --pjsua2, without --roundtrip-at')
    if args.out_of_box and args.approximate:
        parser.error('--out-of-box runs the phone without a configuration, so always with exact timing')
    if args.out_of_box and (args.model not in OUT_OF_BOX or args.acquired_records):
        parser.error(f'--out-of-box takes one of {", ".join(OUT_OF_BOX)}, without --acquired-records')
    model = MODELS[args.model]
    args.mame = args.mame.resolve()  # MAME runs from inside the run directory
    (ROOT / 'tmp').mkdir(exist_ok=True)
    base = Path(tempfile.mkdtemp(prefix=f'{args.model}-call.', dir=ROOT / 'tmp'))
    try:
        if args.out_of_box:
            machine = OUT_OF_BOX[args.model]
            (base / 'nvram' / machine).mkdir(parents=True)
            (base / 'roms').mkdir()
            rompath = str(ROOT / 'mame/roms')
        else:
            machine = prepare(base, args.model, not args.acquired_records, args.mame)
            rompath = f'{base / "roms"};{ROOT / "roms"}'
        run = base / 'run'
        run.mkdir()
        outgoing = args.scenario == 'sip-outgoing'
        if sms:
            configure_cell_power(run, machine, 'handset33', sacch=True, sms=True, approximate_dsp=args.approximate)
        elif args.out_of_box:  # the normal machine's own defaults: no configuration file
            (run / 'cfg').mkdir()
        else:
            configure_cell_power(run, machine, 'handset33', incoming_call=not outgoing, traffic_assignment=True,
                                 call_ack=not outgoing, clear_call=True, sacch=True, speech=True,
                                 accept_outgoing_service=outgoing, proceed_outgoing_call=outgoing,
                                 approximate_dsp=args.approximate)
        events, seconds = schedule(model, args.scenario)
        command = [str(args.mame), machine, '-rompath', rompath,
                   '-nvram_directory', str(base / 'nvram'), '-cfg_directory', 'cfg',
                   '-snapshot_directory', 'snap', '-noreadconfig', '-video', 'none', '-sound', 'none',
                   '-log', '-autoboot_delay', '0',
                   '-autoboot_script', str(ROOT / 'tools/rom6_lab_call.lua'),
                   '-seconds_to_run', str(seconds), '-nonvram_save']
        # SIP media runs in real time, so MAME is throttled for it.
        command += ['-http', '-http_port', str(args.http_port)] if sip else ['-nothrottle']
        environment = {k: v for k, v in os.environ.items() if not k.startswith(('NOKIA_DCT3_', 'ROM6_LAB_'))}
        environment['ROM6_LAB_EVENTS'] = ';'.join(f'{time}|{name}|{held}' for time, name, held in events)
        at = None
        if args.roundtrip_at:
            at = model['page'] + ROUNDTRIPS[args.roundtrip_at]
            environment.update(ROM6_LAB_ROUNDTRIP_AT=str(at), NOKIA_DCT3_STATE_ROUNDTRIP_REPLAY_MS='200')
        if sip:
            from tools.run_rom4_lab_sip_call import run_sip_call
            try:
                asyncio.run(run_sip_call(command, run, root=ROOT, pjsua=args.pjsua, pjsua2=args.pjsua2,
                                         http_port=args.http_port, sip_port=args.sip_port, outgoing=outgoing,
                                         talk=6, handset_env=environment, handset_timeout=300,
                                         call_delay=model.get('sip_delay', 0)))
            except (RuntimeError, asyncio.TimeoutError) as error:
                raise ValueError(f'SIP call: {error!r}') from error
        else:
            with (run / 'console.log').open('w') as output:
                subprocess.run(command, cwd=run, env=environment, stdout=output, stderr=subprocess.STDOUT,
                               check=True, timeout=1800)
        text = (run / 'error.log').read_text(errors='replace')
        result = check(text, run, model, events, args.scenario, at)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f'Native {model["name"]} {args.scenario} call failed: {error}; evidence in {base}\n')
    print(' '.join(f'{key}={value}' for key, value in result.items()))
    print(f'Native {model["name"]}{" out of the box" if args.out_of_box else ""} {args.scenario} call: PASS' +
          (f' with a state round trip while {args.roundtrip_at}' if at else ''))
    if args.keep:
        print(f'evidence retained: {base}')
    else:
        shutil.rmtree(base)


if __name__ == '__main__':
    main()
