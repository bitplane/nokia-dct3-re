import unittest

import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_5110_eeprom_profile import (
    DSP_FAULT_LATCH,
    FACTORY_KEY_FLASH_OFFSET,
    FIELD_TEST_OFF,
    FAID_RECORD_704,
    FAID_RECORD_705,
    FAID_RECORD_706,
    FAID_RECORD_707,
    RECORD_CHECKSUM_OFFSET,
    SECURITY_LEVEL,
    STARTUP_NOTES,
    TUNE_CHECKSUM_OFFSET,
    build_profile,
    clear_startup_notes,
    decode_msid,
    provision_nse2_parameters,
    provision_nse2_records,
    turn_off_field_test,
)


class Make5110EepromProfileTest(unittest.TestCase):
    def test_measured_msid_identity(self):
        self.assertEqual(
            (bytes.fromhex("054b7d89"), bytes.fromhex("00160010"), bytes.fromhex("a8a9aa60")),
            decode_msid(bytes.fromhex("8264b000eb8f457e168bd2d32a")))

    def test_factory_records_and_checksums(self):
        source = bytearray([0xFF]) * 0x800
        source[0x00C:0x014] = bytes.fromhex("49054410901987ff")
        flash = bytearray(FACTORY_KEY_FLASH_OFFSET + 8)
        flash[FACTORY_KEY_FLASH_OFFSET:] = bytes.fromhex("5d091658050c1d18")

        image = build_profile(source, flash)
        self.assertEqual(bytes.fromhex("e37069457c7457265d647bc9"), image[0x00:0x0C])
        self.assertEqual(bytes.fromhex("2fcd98412b9f39e55125afba"), image[0x20:0x2C])
        self.assertEqual(bytes.fromhex("a5e2e92b944a3855510ebb22"), image[0x2C:0x38])
        expected = bytes.fromhex("2d3c6371ad22abe7")
        self.assertEqual(expected, image[FAID_RECORD_704:FAID_RECORD_704 + 8])
        self.assertEqual(expected, image[FAID_RECORD_706:FAID_RECORD_706 + 8])
        self.assertEqual(1, image[FAID_RECORD_705])
        self.assertEqual(1, image[FAID_RECORD_707])
        self.assertEqual(0, image[DSP_FAULT_LATCH])
        self.assertEqual(0xFF, image[SECURITY_LEVEL])
        self.assertEqual(sum(image[:RECORD_CHECKSUM_OFFSET]) & 0xFFFF,
                         int.from_bytes(image[RECORD_CHECKSUM_OFFSET:RECORD_CHECKSUM_OFFSET + 2], "big"))
        tune = (sum(image[0x040:0x11E]) - image[0x074] - image[0x075]) & 0xFFFF
        self.assertEqual(tune, int.from_bytes(image[TUNE_CHECKSUM_OFFSET:TUNE_CHECKSUM_OFFSET + 2], "big"))

    def test_startup_notes_are_the_phones_own_records(self):
        """Every cleared range is exactly records its own firmware describes."""
        root = Path(__file__).resolve().parents[1] / "roms"
        phones = {"nsk3": ("noki6130/6130-v561-boot4-a.fls", ["0744 04e8 0025", "0745 050d 0025", "0746 0532 0054"]),
                  "nsb3": ("noki6190/6190f613a.fls", ["0745 05ec 001f", "0746 060b 0025", "0747 0630 0054"]),
                  "nsb1": ("noki5190/5190f671a.fls", ["0745 05ec 001f", "0746 060b 0025"]),
                  "nsk1": ("noki5130/5130f561a.fls", ["073b 03d0 0025"]),
                  "nse2": ("noki5110i/5110i_5.53a.fls", ["0739 055c 001a", "073a 0569 0025"]),
                  "nsm1": ("noki6150/6150-v523-ppm-c.fls", ["0750 0550 0025"])}
        self.assertEqual(set(phones), set(STARTUP_NOTES))
        for product, (name, records) in phones.items():
            if not (root / name).exists():
                continue
            flash = (root / name).read_bytes()
            for record in records:
                self.assertIn(bytes.fromhex("0000" + record), flash, product)
            starts = [int(record.split()[1], 16) for record in records]
            self.assertEqual(min(starts), STARTUP_NOTES[product][0][0])

    def test_startup_notes_are_cleared_and_nothing_else(self):
        for product, ranges in STARTUP_NOTES.items():
            image = bytearray(b"\xff" * 0x2000)
            clear_startup_notes(image, product)
            cleared = {n for offset, length in ranges for n in range(offset, offset + length)}
            self.assertEqual({n for n, value in enumerate(image) if value == 0}, cleared, product)

    def test_field_test_is_turned_off_in_the_phones_own_record(self):
        root = Path(__file__).resolve().parents[1] / "roms"
        flashes = {"nsk3": "noki6130/6130-v561-boot4-a.fls", "nsb3": "noki6190/6190f613a.fls",
                   "nsb1": "noki5190/5190f671a.fls", "nsk1": "noki5130/5130f561a.fls"}
        self.assertEqual(set(flashes), set(FIELD_TEST_OFF))
        for product, (offset, value) in FIELD_TEST_OFF.items():
            image = bytearray(b"\xff" * 0x2000)
            turn_off_field_test(image, product)
            self.assertEqual([(n, v) for n, v in enumerate(image) if v != 0xFF], [(offset, value)])
            if (root / flashes[product]).exists():
                descriptor = bytes.fromhex("00000604") + offset.to_bytes(2, "big") + b"\x00\x01"
                self.assertIn(descriptor, (root / flashes[product]).read_bytes(), product)

    def test_nse2_layout_carries_own_flash_checksum_and_unpadded_locks(self):
        image = bytearray([0xFF]) * 0x2000
        provision_nse2_records(image)
        self.assertEqual(bytes.fromhex("e37069457c7457265d647bc949054410901987ff"), image[0x00:0x14])
        self.assertEqual(bytes.fromhex("322ff260f05203bd5f817d45"), image[0x18:0x24])
        lock = bytes.fromhex("d6fb4394e437da169668964f5cd432fe5be2dba6964382d7")
        self.assertEqual(lock * 20, image[0x44:0x224])
        self.assertEqual(b"\xff" * 4, image[0x14:0x18])  # checksums are the caller's
        self.assertEqual(b"\xff" * 0x1c, image[0x28:0x44])

    def test_nse2_parameters_sit_0x200_higher_with_their_tune_checksum(self):
        profile = bytes((index * 7 + 3) & 0xFF for index in range(0x800))
        image = bytearray([0xFF]) * 0x2000
        provision_nse2_parameters(image, profile)
        self.assertEqual(profile[0x040:0x11E], image[0x240:0x31E])
        self.assertEqual(profile[0x120:0x29E], image[0x320:0x49E])
        self.assertEqual(profile[0x212:0x214], image[0x412:0x414])  # DSP word 1f2b
        tune = (sum(image[0x240:0x31E]) - image[0x274] - image[0x275]) & 0xFFFF
        self.assertEqual(tune, int.from_bytes(image[0x31E:0x320], "big"))
        # The 5110i's own reason-68 policy byte, phone code and records stay.
        self.assertEqual(b"\xff" * 0x240, image[:0x240])
        self.assertEqual(b"\xff" * (0x2000 - 0x49E), image[0x49E:])


if __name__ == "__main__":
    unittest.main()
