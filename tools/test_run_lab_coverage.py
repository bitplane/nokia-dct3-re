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

    def test_every_promoted_phone_is_covered_once(self):
        self.assertEqual(len(coverage.PHONES), 21)
        self.assertEqual(len(set(coverage.PHONES)), 21)


if __name__ == '__main__':
    unittest.main()
