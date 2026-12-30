import unittest

from tools import run_lab_coverage as coverage

RELEASED = "native_dsp_reset_line: released=1 t=%.9f context=':maincpu' (0028F9C8)\n"


class LabCoverageTest(unittest.TestCase):
    def test_boot_pulses_are_not_resets(self):
        result = coverage.summarize(RELEASED % 0.007 + RELEASED % 0.136)
        self.assertEqual((result['boot_resets'], result['late_resets']), (2, []))

    def test_a_watchdog_restart_is_a_late_reset(self):
        result = coverage.summarize(RELEASED % 0.136 + RELEASED % 49.007851461)
        self.assertEqual(result['late_resets'], [49.007851461])

    def test_a_page_answer_is_counted_apart_from_registration(self):
        result = coverage.summarize('npe3_raw_agch: ra=0\nnpe3_raw_lu_accept: x\n'
                                    'npe3_bts_page_access: t=1\nnpe3_raw_agch: ra=1\n')
        self.assertEqual((result['location_updates'], result['accesses'], result['page_accesses']), (1, 2, 1))

    def test_call_schedules_use_each_phones_own_keys(self):
        self.assertEqual(coverage.call_keys('noki5110'), (20, [], 'Menu', 'Menu'))
        page, ready, answer, end = coverage.call_keys('noki6150')
        self.assertEqual((page, ready[-1], answer, end), (48, (16.5, 'Left Softkey'), 'Send', 'End / Mode'))
        self.assertEqual(coverage.call_keys('noki6190')[0], 20)
        page, ready, answer, end = coverage.call_keys('noki3330')
        self.assertEqual((page, ready[-1], answer, end), (48, (39, 'Menu'), 'Menu', 'Menu'))
        for machine in coverage.PHONES:
            self.assertLess(max([0, *(time for time, _ in coverage.call_keys(machine)[1])]),
                            coverage.call_keys(machine)[0])

    LOST = ('kind=connect_acknowledge x\nlab_coverage: state=off t=28\n' + 'channel=sacch\n' * 4 +
            'lab_coverage: state=on t=29.2\nlab_coverage: state=off t=33\nnpe3_radio_link_failure: x\n')

    def test_a_reestablished_call_must_be_carried_and_cleared(self):
        back = ('npe3_raw_reestablishment: held=1\nnpe3_tch_start: x\n'
                'npe3_tch_facch: kind=disc_ua \n')
        text = 'npe3_tch_start: x\n' + self.LOST + back
        self.assertEqual(coverage.check_call('gap', coverage.summarize_call(text)), [])
        self.assertIn('the re-established call was not carried and cleared',
                      coverage.check_call('gap', coverage.summarize_call(text.replace('kind=disc_ua ', ''))))

    def test_a_lost_call_must_be_released(self):
        text = 'npe3_tch_start: x\n' + self.LOST
        self.assertEqual(coverage.check_call('gap', coverage.summarize_call(text)),
                         ['the call was neither re-established nor released'])
        self.assertEqual(coverage.check_call('gap', coverage.summarize_call(text + 'npe3_radio_link_release: x\n')), [])

    def test_a_lost_call_frees_the_line_for_the_next(self):
        lost = 'kind=connect_acknowledge x\nnpe3_radio_link_failure: x\nnpe3_radio_link_release: x\n'
        self.assertEqual(len(coverage.check_call('drop', coverage.summarize_call(lost))), 1)
        again = lost + 'kind=connect_acknowledge x\nnpe3_tch_facch: kind=disc_ua \n'
        self.assertEqual(coverage.check_call('drop', coverage.summarize_call(again)), [])

    def test_every_promoted_phone_is_covered_once(self):
        self.assertEqual(len(coverage.PHONES), 21)
        self.assertEqual(len(set(coverage.PHONES)), 21)


if __name__ == '__main__':
    unittest.main()
