import unittest

from tools import check_c54x_replay as check

LINE = 'c54x_replay_reload: before=%d/%d after=%d/%d\n'


class CheckC54xReplayTest(unittest.TestCase):
    def test_changed_program_words_must_take_effect_at_once(self):
        self.assertTrue(check.reloaded(LINE % (130000, 130000, 390000, 130000)))
        self.assertFalse(check.reloaded(LINE % (130000, 130000, 130914, 130000)))

    def test_a_loop_that_never_ran_proves_nothing(self):
        self.assertFalse(check.reloaded(LINE % (0, 0, 0, 0)))
        self.assertFalse(check.reloaded(''))


if __name__ == '__main__':
    unittest.main()
