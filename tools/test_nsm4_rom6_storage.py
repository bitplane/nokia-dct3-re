import unittest

from tools.nsm4_rom6_storage import BASE, CALIBRATION, PREFIX, NET_MONITOR, RETRY, append, calibration_sum, fixtures, journal, prefix_sum


def cold_flash(payload=None):
    """A version-c9 journal holding only the firmware's full base record."""
    flash = bytearray(b'\xff' * 0x400000)
    flash[BASE:BASE + 6] = bytes.fromhex('f0f0fff80001')
    flash[BASE + 6:BASE + 12] = b'EEPROM'
    flash[BASE + 0x18:BASE + 0x1a] = b'\x00\xc9'
    base = bytearray(b'\xff' * 0x8000) if payload is None else payload
    flash[BASE + 0x20:BASE + 0x26] = b'\x00\x00\x80\x00\x00\x00'  # extended length 8000 at 0000
    flash[BASE + 0x26:BASE + 0x26 + 0x8000] = base
    return bytes(flash)


class Nsm4Rom6StorageTest(unittest.TestCase):
    def test_fixtures_satisfy_both_sums_and_clear_retry(self):
        base = bytearray(b'\xff' * 0x8000)
        base[:0x14] = bytes(range(0x14))
        base[0x174:0x176] = b'\x12\x34'  # excluded from the calibration sum
        flash = cold_flash(base)
        before, _ = journal(flash)
        after, _ = journal(fixtures(flash))
        self.assertEqual(int.from_bytes(after[PREFIX:PREFIX + 4], 'big'), prefix_sum(before))
        self.assertEqual(int.from_bytes(after[CALIBRATION:CALIBRATION + 2], 'big'),
                         (sum(before[0x120:0x274]) - 0x12 - 0x34) & 0xffff)
        self.assertEqual(calibration_sum(after), calibration_sum(before))
        self.assertEqual(after[RETRY], 0)
        self.assertEqual(after[NET_MONITOR], 0x41)  # test 00: idle on the network name
        changed = [i for i in range(0x8000) if after[i] != before[i]]
        self.assertEqual(changed, [0x11c, 0x11d, 0x11e, 0x11f, 0x274, 0x275, NET_MONITOR, RETRY])

    def test_refuses_provisioned_fields(self):
        flash = append(cold_flash(), RETRY, b'\x00')
        with self.assertRaises(ValueError):
            append(flash, RETRY, b'\x00')

    def test_refuses_a_foreign_journal_version(self):
        flash = bytearray(cold_flash())
        flash[BASE + 0x19] = 0xc8
        with self.assertRaises(ValueError):
            journal(bytes(flash))


if __name__ == '__main__':
    unittest.main()
