import unittest

from tools.check_c54x_approximate import verdict

GOOD = ("C54x approximate timing: 7709548 trips (295490 abandoned), 211630769 instructions (25600000 by the model) "
        "and 49344217 writes checked, 0 places differ, clocks 0.997 of the model's\n")


class VerdictTest(unittest.TestCase):
    def test_accepts_a_clean_report(self):
        self.assertIn('211630769 instructions', verdict('6210', GOOD))

    def test_rejects_differences_and_unchecked_runs(self):
        for text in ('', GOOD.replace('0 places', '1 places'), GOOD.replace('0.997', '0.950'),
                     GOOD.replace('7709548 trips', '0 trips'), GOOD.replace('49344217 writes', '0 writes')):
            with self.subTest(text=text), self.assertRaises(ValueError):
                verdict('6210', text)


if __name__ == '__main__':
    unittest.main()
