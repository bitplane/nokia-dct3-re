import unittest

from tools.make_rom6_record_profile import PRODUCTS, replace_low_records
from tools.noki6250_pmm_check import record_checksum
from tools.run_rom6_lab_call import MODELS, check_inputs, check_registration, schedule

NSM2 = PRODUCTS['nsm2']
EEPROM = NSM2.eeprom
BASE = {'source': 0x26}

EXCHANGE = '\n'.join((
    'npe3_raw_agch: ra=0f', 'npe3_bts_uplink: start_frame=1 octets=013f490508', 'npe3_raw_ua: x',
    'npe3_raw_lu_accept: x', 'npe3_bts_uplink: start_frame=2 octets=032101', 'npe3_raw_release: x',
    'npe3_raw_disc_ua: x', 'npe3_bts_page_access: x', 'npe3_raw_call_setup: x', 'npe3_raw_assignment: x'))


def image():
    """A minimal version-3 journal holding only the base record."""
    pmm = bytearray(b'\xff' * 0x30000)
    pmm[EEPROM:EEPROM + 0x20] = bytes.fromhex('f0f0fff80001454550524f4d00000002ffff0000000000020003ffffffffffff')
    pmm[EEPROM + 0x20:EEPROM + 0x26] = bytes.fromhex('000280000000')
    at = EEPROM + BASE['source']
    pmm[at:at + 0x8000] = bytes(0x8000)
    return pmm


class CallTest(unittest.TestCase):
    def test_exchange_order(self):
        check_registration(EXCHANGE)
        lines = EXCHANGE.split('\n')
        for missing in range(len(lines)):
            with self.assertRaises(ValueError):
                check_registration('\n'.join(lines[:missing] + lines[missing + 1:]))
        with self.assertRaises(ValueError):
            check_registration('\n'.join(reversed(lines)))

    def test_inputs_must_complete(self):
        with self.assertRaises(ValueError):
            check_inputs('rom6_call_input: key=Keypad 1 t=12.000', schedule(MODELS['nsm2'], 'lab')[0])

    def test_replaces_only_low_records_and_sum(self):
        before = image()
        after = replace_low_records(NSM2, bytes(before), b'\x01' * 0x110)
        at = EEPROM + BASE['source']
        self.assertEqual(after[at:at + 0x110], b'\x01' * 0x110)
        self.assertEqual(after[at + 0x11c:at + 0x120], (0x110).to_bytes(4, 'big'))
        self.assertEqual(after[:at], before[:at])
        self.assertEqual(after[at + 0x120:], before[at + 0x120:])

    def test_keeps_a_valid_envelope_valid(self):
        before = image()
        payload = slice(EEPROM + 0x26, EEPROM + 0x26 + NSM2.length)
        before[EEPROM + 0x21] = record_checksum(0, before[payload])
        after = replace_low_records(NSM2, bytes(before), b'\x03' * 0x110)
        self.assertEqual(after[EEPROM + 0x21], record_checksum(0, after[payload]))
        before[EEPROM + 0x21] = 2
        self.assertEqual(replace_low_records(NSM2, bytes(before), b'\x03' * 0x110)[EEPROM + 0x21], 2)

    def test_rejects_wrong_sum_and_size(self):
        before = image()
        before[EEPROM + BASE['source'] + 0x11f] = 1
        with self.assertRaises(ValueError):
            replace_low_records(NSM2, bytes(before), b'\x01' * 0x110)
        with self.assertRaises(ValueError):
            replace_low_records(NSM2, bytes(image()), b'\x01' * 0x10f)

    def test_8250_sms_uses_its_own_write_path(self):
        events, _ = schedule(MODELS['nsm3d'], 'sms-outgoing')
        keys = [name for _, name, _ in events if name.startswith(('Menu', 'Keypad', 'Scroll'))]
        # Security code, then Messages > Write messages, "A", Options > Send.
        self.assertEqual(keys[6:12], ['Menu', 'Menu', 'Menu', 'Keypad 2', 'Menu', 'Menu'])
        self.assertEqual(keys[12:], [f'Keypad {d}' for d in '5551234'] + ['Menu'])
        self.assertNotIn('Scroll Down', keys)

    def test_8250_keeps_the_8850_journal_layout(self):
        nsm3d = PRODUCTS['nsm3d']
        self.assertEqual((nsm3d.flash, nsm3d.eeprom, nsm3d.sector, nsm3d.length),
                         (NSM2.flash, NSM2.eeprom, NSM2.sector, NSM2.length))
        self.assertEqual(nsm3d.version, 186)
        # The acquired code d3313bd9 is 12345 only for 454 with check digit 5.
        self.assertTrue(nsm3d.imei14.endswith('454'))

    def test_scrambled_code_is_12345_for_the_example_imei(self):
        # The code each journal keeps scrambled: packed digits (length, then
        # BCD) XOR ASCII IMEI digits 11..14 XOR e2163bbc. A time update
        # reloads it, so it must decode to 12345 for the provisioned IMEI.
        def check_digit(imei14):
            total = 0
            for index, digit in enumerate(map(int, imei14)):
                if index % 2:
                    digit = sum(divmod(digit * 2, 10))
                total += digit
            return str(-total % 10)
        stored = {'nhm9': 'd33039dd', 'nmp5': 'd33039dd', 'nhm5': 'd4373edc', 'nsm5': 'd5313ad9',
                  'nhm2': 'd1363ed4', 'nhm6': 'd43537dc'}
        for model, value in stored.items():
            imei = PRODUCTS[model].imei14 + check_digit(PRODUCTS[model].imei14)
            key = bytes(a ^ b for a, b in zip(bytes.fromhex('e2163bbc'), imei[11:15].encode()))
            self.assertEqual(bytes(a ^ b for a, b in zip(bytes.fromhex(value), key)).hex(), '05123450', model)

    def test_3350_uses_its_softkey_and_upper_case(self):
        events, _ = schedule(MODELS['nhm9'], 'sms-outgoing')
        keys = [name for _, name, _ in events]
        softkey = 'Left Softkey / Menu'
        self.assertEqual(keys[5], softkey)  # the security code's OK
        self.assertNotIn('Menu', keys)
        self.assertEqual(keys[6:13], [softkey] * 3 + ['Keypad #', 'Keypad 2'] + [softkey] * 2)
        self.assertEqual(keys[-2], softkey)

    def test_3350_journal_is_the_twister_sector(self):
        nhm9 = PRODUCTS['nhm9']
        self.assertEqual((nhm9.flash, nhm9.eeprom, nhm9.sector, nhm9.version, nhm9.length),
                         (0x3f0000, 0, 0x10000, 3, 0x3800))

    def test_5510_navi_key_answers_and_hangs_up(self):
        events, _ = schedule(MODELS['nmp5'], 'lab')
        keys = [name for _, name, _ in events]
        self.assertEqual(keys[5], 'Menu')  # the security code's OK
        self.assertEqual(keys[-2:], ['Menu', 'Menu'])  # Antworten, Auflegen
        self.assertNotIn('End', keys)

    def test_5510_sms_uses_a_shift_chord(self):
        events, _ = schedule(MODELS['nmp5'], 'sms-outgoing')
        keys = [name for _, name, _ in events]
        self.assertEqual(keys[6:13], ['Menu', 'Down', 'Menu', 'Menu', 'Shift+Key A', 'Menu', 'Menu'])

    def test_5510_journal_is_the_twister_sector_padded(self):
        nmp5 = PRODUCTS['nmp5']
        self.assertEqual((nmp5.flash, nmp5.eeprom, nmp5.sector, nmp5.version, nmp5.length, nmp5.size),
                         (0x3e0000, 0, 0x10000, 3, 0x3800, 0x400000))
        self.assertEqual(nmp5.pmm_sha1, PRODUCTS['nhm9'].pmm_sha1)

    def test_3310_full_flash_image_is_cut_at_the_pmm(self):
        nhm5 = PRODUCTS['nhm5']
        self.assertEqual((nhm5.flash, nhm5.eeprom, nhm5.version, nhm5.length, nhm5.skip_uncommitted),
                         (0x1d0000, 0x10000, 3, 0x4800, True))
        events, _ = schedule(MODELS['nhm5'], 'sms-outgoing')
        keys = [name for _, name, _ in events]
        self.assertEqual(keys[5], 'Menu')  # the security code's OK
        self.assertIn('Keypad 2', keys)

    def test_uncommitted_record_is_skipped_only_when_declared(self):
        from tools.nse5_pmm_journal import replay
        sector = bytearray(b'\xff' * 0x100)
        sector[6:12] = b'EEPROM'
        sector[0x18:0x1a] = b'\x00\x03'
        sector[0x20:0x22] = bytes.fromhex('31ff')  # length 0c, check field 1ff (erased)
        sector[0x22:0x24] = bytes.fromhex('0010')  # destination
        sector[0x24:0x30] = bytes(range(12))
        with self.assertRaisesRegex(ValueError, 'deletion'):
            replay(bytes(sector), 0x40, sector_size=0x100, version=3)
        cache, rows, _ = replay(bytes(sector), 0x40, sector_size=0x100, version=3, skip_uncommitted=True)
        self.assertEqual(cache[0x10:0x1c], bytes(12))
        self.assertEqual(rows, [])

    def test_3330_waits_before_ok_and_sets_the_clock(self):
        events, _ = schedule(MODELS['nhm6'], 'lab')
        timed = [(at, name) for at, name, _ in events]
        self.assertEqual(timed[5], (16, 'Menu'))  # OK two seconds after the last digit
        self.assertIn((28.5, 'Menu'), timed)  # Time 12:00
        self.assertIn((39, 'Menu'), timed)  # Date 01.01.2003
        self.assertIn((48, 'Laboratory BTS page'), timed)

    def test_5210_later_low_writes_carry_the_synthetic_records(self):
        from pathlib import Path
        from tools.make_rom6_record_profile import make_profile
        from tools.nse5_pmm_journal import replay
        nsm5 = PRODUCTS['nsm5']
        roms = Path(__file__).resolve().parent.parent / 'roms'
        if not (roms / nsm5.pmm).exists():
            self.skipTest('5210 PMM not acquired here')
        profile = make_profile(nsm5, (roms / nsm5.mcu).read_bytes(), (roms / nsm5.pmm).read_bytes(),
                               (roms / 'nsm3r6/nsm3_rom6_data.be16').read_bytes())
        cache, rows, _ = replay(profile, nsm5.length, sector_size=nsm5.sector, version=nsm5.version,
                                skip_uncommitted=True)
        self.assertTrue(any(row['destination'] == 0x14 for row in rows[1:]))
        for row in rows[1:]:  # every committed header checksum stays valid
            header = int.from_bytes(profile[row['record']:row['record'] + 2], 'big')
            payload = profile[row['source']:row['source'] + row['length']]
            self.assertEqual(header & 0xff, ((row['destination'] >> 8) + (row['destination'] & 0xff) +
                                             sum(payload)) & 0xff)
        self.assertEqual(cache[0x11c:0x120], (sum(cache[:0x11c]) & 0xffff).to_bytes(4, 'big'))

    def test_8290_registration_scenario_stops_at_idle(self):
        events, seconds = schedule(MODELS['nsb7'], 'registration')
        self.assertEqual(seconds, MODELS['nsb7']['page'])
        self.assertEqual(events[-1], (seconds - 0.1, '@idle', 0))
        self.assertNotIn('Laboratory BTS page', [name for _, name, _ in events])
        nsb7 = PRODUCTS['nsb7']
        self.assertEqual((nsb7.pmm, nsb7.flash, nsb7.version, nsb7.length, nsb7.size),
                         ('generated:nsb7_rom6_storage', 0x1d0000, 0xc8, 0x8000, 0x200000))


    def test_8855_product_takes_its_own_formatted_pmm_area(self):
        nsm4 = PRODUCTS['nsm4']
        self.assertEqual((nsm4.pmm, nsm4.flash, nsm4.eeprom, nsm4.version, nsm4.length, nsm4.size),
                         ('generated:nsm4_rom6_storage', 0x390000, 0x50000, 0xc9, 0x8000, 0x400000))
        events, seconds = schedule(MODELS['nsm4'], 'registration')
        self.assertEqual(events[-1], (seconds - 0.1, '@idle', 0))


if __name__ == '__main__':
    unittest.main()
