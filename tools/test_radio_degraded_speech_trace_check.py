from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from tools.radio_degraded_speech_trace_check import check


class RadioDegradedSpeechTraceCheckTests(unittest.TestCase):
    def good_lines(self):
        return [
            "dsp_shared_control: command=08 value=060b commit=1 t=9.990000",
            "dsp_hle: speech tick uplink=1 downlink=0 pcm=1 pcm_clock=520000/8000 pcm_shape=65 serial_clocks=10400/7680 mic_peak=0 ear_peak=0 nonzero=0/0 concealed=1 muted=0 t=10.000000",
            "gsm_voice_peer: exchange=1 uplink_peak=16 downlink_peak=4096 source=lab-1khz uplink_good=1 concealed=0 muted=0 t=10.001000",
            "dsp_hle: speech tick uplink=2 downlink=1 pcm=2 pcm_clock=520000/8000 pcm_shape=65 serial_clocks=20800/15360 mic_peak=0 ear_peak=4096 nonzero=0/1 concealed=1 muted=0 t=10.020000",
            "dsp_hle: speech tick uplink=3 downlink=2 pcm=3 pcm_clock=520000/8000 pcm_shape=65 serial_clocks=31200/23040 mic_peak=0 ear_peak=4096 nonzero=0/2 concealed=1 muted=0 t=10.040000",
            "radio_l1: direction=uplink impairment=invert-data burst=24 count=1 fn=100 t=10.100000",
            "radio_l1: direction=downlink impairment=invert-data burst=24 count=1 fn=100 t=10.100000",
            "radio_l1: direction=uplink kind=speech good=0 count=1 fn=104 t=10.120000",
            "radio_l1: direction=downlink kind=speech good=0 count=1 fn=104 t=10.120000",
            "radio_l1: direction=downlink kind=facch good=1 count=1 fn=120 t=10.200000",
            "dsp_hle: speech tick uplink=50 downlink=47 pcm=50 pcm_clock=520000/8000 pcm_shape=65 serial_clocks=520000/384000 mic_peak=0 ear_peak=2048 nonzero=0/48 concealed=3 muted=0 t=11.000000",
            "gsm_voice_peer: exchange=102 uplink_peak=16 downlink_peak=4096 source=lab-1khz uplink_good=1 concealed=1 muted=0 t=11.999000",
            "dsp_hle: speech tick uplink=102 downlink=100 pcm=102 pcm_clock=520000/8000 pcm_shape=65 serial_clocks=1060800/783360 mic_peak=0 ear_peak=4096 nonzero=0/101 concealed=3 muted=0 t=12.000000",
            "dsp_hle: speech tick uplink=103 downlink=101 pcm=103 pcm_clock=520000/8000 pcm_shape=65 serial_clocks=1071200/791040 mic_peak=0 ear_peak=4096 nonzero=0/102 concealed=3 muted=0 t=12.020000",
        ]

    def run_check(self, lines):
        with TemporaryDirectory() as directory:
            log = Path(directory) / "error.log"
            log.write_text("\n".join(lines))
            return check(log)

    def test_accepts_bad_frame_and_recovery(self):
        self.assertIn("observed 1", self.run_check(self.good_lines()))

    def test_discards_save_state_reference_branch(self):
        lines = self.good_lines()
        lines[5:5] = [
            "state_replay: phase=reference event=begin t=10.050000",
            "radio_l1: direction=uplink impairment=invert-data burst=1 count=99 fn=90 t=10.060000",
            "state_replay: phase=reference event=end t=10.070000",
            "state_replay: phase=restored event=begin t=10.050000",
        ]
        self.assertIn("observed 1", self.run_check(lines))

    def test_accepts_recovery_before_final_teardown_edge_loss(self):
        lines = self.good_lines()
        lines.extend([
            "radio_l1: direction=downlink kind=speech good=0 count=2 fn=200 t=12.030000",
        ])
        self.assertIn("observed 2", self.run_check(lines))


    def test_excludes_uplink_loss_after_explicit_speech_stop(self):
        lines = self.good_lines() + [
            "dsp_hle: speech stop control=040a uplink=103 downlink=101 t=12.030000",
            "radio_l1: direction=uplink kind=speech good=0 count=2 fn=200 t=12.040000",
        ]
        self.assertIn("observed 1", self.run_check(lines))

    def test_rejects_unrecovered_uplink_loss_before_speech_stop(self):
        lines = self.good_lines() + [
            "radio_l1: direction=uplink kind=speech good=0 count=2 fn=200 t=12.025000",
            "dsp_hle: speech stop control=040a uplink=103 downlink=101 t=12.030000",
        ]
        with self.assertRaisesRegex(ValueError, "independent downlink"):
            self.run_check(lines)

    def test_accepts_late_uplink_loss_when_downlink_counter_continues(self):
        lines = self.good_lines() + [
            "radio_l1: direction=uplink kind=speech good=0 count=2 fn=200 t=12.025000",
            "dsp_hle: speech stop control=040a uplink=110 downlink=108 t=12.200000",
        ]
        self.assertIn("observed 1", self.run_check(lines))


if __name__ == "__main__":
    unittest.main()
