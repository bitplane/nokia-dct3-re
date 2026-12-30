import unittest

from tools.bench_6210_call import verdict


class VerdictTest(unittest.TestCase):
    def test_a_fast_host_uses_the_exact_timing(self):
        self.assertTrue(verdict(1.4, 3.0).endswith('make run-6210-sip'))

    def test_a_host_without_headroom_uses_approximate_timing(self):
        self.assertTrue(verdict(1.0, 2.5).endswith('APPROXIMATE=1'))

    def test_a_slow_host_is_told_so(self):
        self.assertIn('too slow', verdict(0.3, 0.8))


if __name__ == '__main__':
    unittest.main()
