import unittest
from pathlib import Path

from tools import rom6_donor_calibration as donor


def entry(ident, offset, length):
    return ident.to_bytes(4, 'big') + offset.to_bytes(2, 'big') + length.to_bytes(2, 'big')


class Rom6DonorCalibrationTest(unittest.TestCase):
    def test_nv_items_reads_the_longest_table_across_separators(self):
        decoy = entry(1, 0, 0x10) + entry(2, 0x10, 4) + b'\0' * 8
        table = (entry(1, 0, 0x278) + entry(2, 0x278, 8) + b'\xff' * 8 + entry(0x201, 0x3ac, 0x20) +
                 entry(0x202, 0x383, 0x28) + b'\x12\x34\x56\x78\x9a\xbc\xde\xf0')
        items = donor.nv_items(b'\x55' * 6 + decoy + b'\x55' * 2 + table)
        self.assertEqual(items, {1: (0, 0x278), 2: (0x278, 8), 0x201: (0x3ac, 0x20), 0x202: (0x383, 0x28)})

    def test_nv_items_requires_a_table(self):
        with self.assertRaises(ValueError):
            donor.nv_items(b'\xff' * 64)

    def test_chunks_fit_one_journal_record_each(self):
        pieces = list(donor.chunks([(0x18c, bytes(range(0x80))), (0x37c, b'\1' * 7)]))
        self.assertEqual([(at, len(data)) for at, data in pieces],
                         [(0x18c, 0x3c), (0x1c8, 0x3c), (0x204, 8), (0x37c, 7)])
        self.assertEqual(b''.join(data for _, data in pieces[:3]), bytes(range(0x80)))

    def test_donors_take_rf_blocks_inside_their_checksummed_spans(self):
        # 8855: both band blocks end at its calibration sum (0274); 8290: its one
        # block ends at its sum (01e0). Neither touches the excluded words.
        self.assertEqual(donor.DONORS['nsm4'], ('nsm5', 0x18c, 0x18c, 0xe8))
        self.assertEqual(0x18c + 0xe8, 0x274)
        self.assertEqual(donor.DONORS['nsb7'], ('nsb6', 0x16c, 0x16c, 0x74))
        self.assertEqual(0x16c + 0x74, 0x1e0)
        self.assertEqual(donor.GROUPS, (0x02, 0x03))

    @unittest.skipUnless((donor.ROOT / 'roms/noki8855/8855f518p.fls').exists() and
                         (donor.ROOT / 'roms/noki5210').exists() and (donor.ROOT / 'roms/noki8890').exists(),
                         'needs the 8855, 8290, 5210 and 8890 images')
    def test_pinned_plans(self):
        for target in donor.DONORS:
            writes = donor.plan(target)
            self.assertEqual(len(writes), 8)
            self.assertEqual(writes[0][0], donor.DONORS[target][2])


if __name__ == '__main__':
    unittest.main()
