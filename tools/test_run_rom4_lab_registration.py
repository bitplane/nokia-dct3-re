import unittest

from tools.run_rom4_lab_registration import (CALL_INPUTS, NSE2_CALL_LCD_SHA256, PAGE_AT, PHONE_CODE_ANSWER_END, SIBLING_ANSWER_END,
                                             SIBLING_CALL_LCD_SHA256, sibling_call_inputs)


class SiblingCallInputTest(unittest.TestCase):
    def test_phone_code_precedes_the_5110_answer_and_end_times(self):
        for machine, (answer, end) in PHONE_CODE_ANSWER_END.items():
            inputs = sibling_call_inputs(machine)
            # The 6150 registers late, so its page moves; Answer stays 3 s on.
            page = PAGE_AT.get(machine, int(CALL_INPUTS['NPE3_NATIVE_PAGE_AT']))
            self.assertEqual(inputs['NPE3_NATIVE_PAGE_AT'], str(page))
            wait = (page - 14) * 1000
            keys = inputs['NOKIA_DCT3_POST_READY_KEYS'].split(',')
            self.assertEqual(keys[:6], ['1', '2', '3', '4', '5', 'menu'])
            self.assertEqual(keys[6:], [f'wait{wait}', answer, 'wait3720', end])
            # Six 0.5 s slots from 14 s end at 17 s: Answer 3 s after the page, End 4.22 s on.
            slot = (int(inputs['NOKIA_DCT3_POST_READY_KEY_DURATION_MS']) +
                    int(inputs['NOKIA_DCT3_POST_READY_KEY_GAP_MS']))
            answer_ms = int(inputs['NOKIA_DCT3_POST_READY_KEY_DELAY_MS']) + 6 * slot + wait
            self.assertEqual(answer_ms, page * 1000 + 3000)
            self.assertEqual(answer_ms + slot + 3720, page * 1000 + 7220)

    def test_softkey_siblings_use_send_and_end(self):
        self.assertEqual(SIBLING_ANSWER_END['nsk3ap5'], ('send', 'end'))
        self.assertEqual(SIBLING_ANSWER_END['nsb3ap5'], ('send', 'end'))
        self.assertEqual(SIBLING_ANSWER_END['nsk1ap5'], ('menu', 'menu'))
        self.assertEqual(SIBLING_ANSWER_END['nsb1ap5'], ('menu', 'menu'))  # 5110 Navi matrix
        self.assertEqual(PHONE_CODE_ANSWER_END['nsm1ap5'], ('send', 'end'))  # Navi is Options in a call

    def test_6150_retained_transform_is_the_stored_lock_pad(self):
        import os
        from tools.dct3_rom4_record_codec import retained_record_transform
        from tools.make_5110_eeprom_profile import _simlock_pad
        imei, record = os.urandom(12), os.urandom(24)
        pad = _simlock_pad(imei)
        self.assertEqual(retained_record_transform(record, imei),
                         bytes(a ^ b for a, b in zip(record, pad + pad)))

    def test_5190_records_use_the_6190_layout_with_its_own_flash_checksum(self):
        from tools.dct3_msid_codec import decode_msid
        from tools.make_5110_eeprom_profile import NSB1_FLASH_CRC, provision_nsb3_records
        # The native ROM4 reply to the 5190's command 13 carries its checksum.
        self.assertEqual(bytes(decode_msid(bytes.fromhex('8255931f82b05010473e3e8729'))[:4]), NSB1_FLASH_CRC)
        image = bytearray(b'\xff' * 0x2000)
        provision_nsb3_records(image, NSB1_FLASH_CRC)
        self.assertEqual(image[0x11c:0x120], (sum(image[:0x11c]) & 0xffff).to_bytes(4, 'big'))
        other = bytearray(b'\xff' * 0x2000)
        provision_nsb3_records(other)
        self.assertNotEqual(image[0x14:0x20], other[0x14:0x20])  # the flash record differs

    def test_5110i_enters_the_code_and_answers_with_navi(self):
        self.assertEqual(PHONE_CODE_ANSWER_END['nse2ap5'], ('menu', 'menu'))
        self.assertNotIn('nse2ap5', SIBLING_ANSWER_END)  # it keeps the SDCCH call too
        self.assertEqual(len(set(NSE2_CALL_LCD_SHA256)), 3)

    def test_every_sibling_pins_distinct_call_and_idle_frames(self):
        self.assertEqual(set(SIBLING_CALL_LCD_SHA256), set(SIBLING_ANSWER_END))
        for in_call, idle in SIBLING_CALL_LCD_SHA256.values():
            self.assertNotEqual(in_call, idle)
            self.assertEqual(len(bytes.fromhex(in_call)), 32)
            self.assertEqual(len(bytes.fromhex(idle)), 32)


if __name__ == '__main__':
    unittest.main()
