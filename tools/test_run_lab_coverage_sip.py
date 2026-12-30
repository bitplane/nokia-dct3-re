import unittest

from tools import run_lab_coverage_sip as sip

PHASE = 'npe3_host_call: request=1 epoch=2 phase=%s direction=outgoing t=%.9f\n'
TCH = 'npe3_tch_start: first_frame=1\n'
FAILURE = 'npe3_radio_link_failure: channel=tch\n'


class LabCoverageSipTest(unittest.TestCase):
    def test_a_lost_call_ends_for_the_remote(self):
        text = TCH + PHASE % ('connected', 31) + FAILURE
        self.assertTrue(sip.check(text, 'lost'))
        self.assertEqual(sip.check(text + 'npe3_radio_link_release: x\n' + PHASE % ('ended', 56), 'lost'), [])

    def test_a_regained_call_lasts_until_the_handset_ends_it(self):
        text = (TCH + PHASE % ('connected', 31) + FAILURE + 'npe3_raw_reestablishment: held=1\n' + TCH +
                'npe3_tch_facch: kind=disc_ua \nnpe3_tch_audio: uplink_tone_blocks=480 \n')
        self.assertEqual(sip.check(text + PHASE % ('ended', 60.4), 'back'), [])
        self.assertIn('the call ended before the handset ended it', sip.check(text + PHASE % ('ended', 56), 'back'))


if __name__ == '__main__':
    unittest.main()
