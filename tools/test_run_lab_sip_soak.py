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

    def test_the_5110_uses_navi_and_needs_no_setup(self):
        model = soak.MODELS['noki5110']
        self.assertEqual((model['send'], model['end']), ('Menu', 'Menu'))
        self.assertEqual(soak.setup_events(model), [])

    def test_rom4_siblings_enter_their_security_code_and_ok(self):
        events = soak.setup_events(soak.MODELS['noki6190'])
        self.assertEqual([name for _, name, _ in events],
                         ['Keypad 1', 'Keypad 2', 'Keypad 3', 'Keypad 4', 'Keypad 5', 'Left Softkey / Menu'])
        self.assertEqual([at for at, _, _ in events], [14, 14.5, 15, 15.5, 16, 16.5])
        self.assertEqual(soak.setup_events(soak.MODELS['noki5130'])[-1][1], 'Menu')
        self.assertEqual((soak.MODELS['noki6150']['send'], soak.MODELS['noki6150']['end']), ('Send', 'End / Mode'))

    def test_idle_comparison_ignores_the_status_edges(self):
        import tempfile
        from pathlib import Path
        from PIL import Image
        with tempfile.TemporaryDirectory() as directory:
            paths = []
            for index, pixel in enumerate(((80, 2), (2, 30), (40, 30))):
                image = Image.new('L', (84, 48), 255)
                image.putpixel(pixel, 0)
                paths.append(Path(directory) / f'{index}.png')
                image.save(paths[-1])
            digests = [soak.idle_digest(path) for path in paths]
        self.assertEqual(digests[0], digests[1])
        self.assertNotEqual(digests[0], digests[2])

    def test_the_8290_compares_only_its_softkey_row(self):
        import tempfile
        from pathlib import Path
        from PIL import Image
        body = soak.MODELS['nsb7']['idle_body']
        with tempfile.TemporaryDirectory() as directory:
            paths = []
            for index, pixel in enumerate(((40, 10), (40, 24), (40, 44))):
                image = Image.new('L', (84, 48), 255)
                image.putpixel(pixel, 0)
                paths.append(Path(directory) / f'{index}.png')
                image.save(paths[-1])
            digests = [soak.idle_digest(path, body) for path in paths]
        self.assertEqual(digests[0], digests[1])
        self.assertNotEqual(digests[0], digests[2])

    def test_every_soak_model_names_its_keys(self):
        for key, model in soak.MODELS.items():
            self.assertIn('send', model, key)
            self.assertIn('name', model, key)

    def test_memory_growth_starts_after_the_first_call_but_sees_a_leak(self):
        def sizes(cleared, leak):
            return [dict(wall=wall, rss_kib=150_000 + (70_000 if wall >= cleared else 0) + leak * wall)
                    for wall in range(0, 600, 10)]
        for cleared in (40, 90):  # before and after the first minute
            settled = soak.settled_memory(sizes(cleared, 0), cleared)
            self.assertEqual(settled[-1] - settled[0], 0)
            settled = soak.settled_memory(sizes(cleared, 150), cleared)
            self.assertGreater(settled[-1] - settled[0], 64 * 1024)
        self.assertEqual(soak.settled_memory([], 0), [])

    def test_speed_windows_skip_samples_before_the_first_tick(self):
        samples = [dict(wall=0, emulated=None), dict(wall=10, emulated=5.0), dict(wall=40, emulated=35.0),
                   dict(wall=70, emulated=50.0), dict(wall=130, emulated=110.0)]
        self.assertEqual(soak.speed_windows(samples, 60), [0.75, 1.0])


if __name__ == '__main__':
    unittest.main()
