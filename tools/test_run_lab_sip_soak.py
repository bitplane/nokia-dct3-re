import unittest

from tools import run_lab_sip_soak as soak
from tools.run_rom6_lab_call import MODELS as ROM6_MODELS


class SoakHelperTest(unittest.TestCase):
    def test_single_run_arguments_are_dropped_with_their_values(self):
        command = ['mame', 'noki5110', '-rompath', 'roms', '-seconds_to_run', '70', '-log', '-verbose',
                   '-nothrottle', '-autoboot_script', 'x.lua', '-video', 'none']
        self.assertEqual(soak.without_single_run(command),
                         ['mame', 'noki5110', '-rompath', 'roms', '-log', '-video', 'none'])

    def test_rom6_setup_keys_enter_the_security_code_without_snapshots(self):
        events = soak.setup_events(ROM6_MODELS['nsm3'])
        names = [name for _, name, _ in events]
        self.assertEqual(names[:5], ['Keypad 1', 'Keypad 2', 'Keypad 3', 'Keypad 4', 'Keypad 5'])
        self.assertFalse(any(name.startswith('@') for name in names))

    def test_rom6_without_a_code_has_no_setup_keys(self):
        self.assertEqual(soak.setup_events(ROM6_MODELS['npe3']), [])

    def test_rom4_normals_answer_and_hang_up_with_navi(self):
        for machine in ('noki5110', 'noki6130', 'noki6150'):
            model = soak.MODELS[machine]
            self.assertEqual((model['send'], model['end']), ('Menu', 'Menu'))
            self.assertEqual(soak.setup_events(model), [])

    def test_every_soak_model_names_its_keys(self):
        for key, model in soak.MODELS.items():
            self.assertIn('send', model, key)
            self.assertIn('name', model, key)

    def test_speed_windows_skip_samples_before_the_first_tick(self):
        samples = [dict(wall=0, emulated=None), dict(wall=10, emulated=5.0), dict(wall=40, emulated=35.0),
                   dict(wall=70, emulated=50.0), dict(wall=130, emulated=110.0)]
        self.assertEqual(soak.speed_windows(samples, 60), [0.75, 1.0])


if __name__ == '__main__':
    unittest.main()
