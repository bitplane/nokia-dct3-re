import unittest

from tools.radio_3330_incoming_call_boundary_check import CHECKPOINTS, verify
from tools.radio_call_lifecycle_common import RR_CHANNEL_RELEASE


def trace(omit=None):
    lines = []
    for label, expression in CHECKPOINTS:
        if label == "traffic release UA":
            lines.append(RR_CHANNEL_RELEASE.pattern.replace(
                ".*", " sample ").replace(
                "[0-9a-f]{18}", "000000000000000000").replace(
                "[0-9a-f]{2}", "00").replace("\\", ""))
        if label != omit:
            expression = getattr(expression, "pattern", expression)
            lines.append(expression.replace(".*", " sample ").replace(
                "[0-9a-f]*", "").replace("[0-9a-f]{18}", "000000000000000000")
                .replace("[0-9a-f]{4}", "0000")
                .replace("[0-9a-f]{2}", "00").replace("[01]", "0")
                .replace("(?:00|12)", "12")
                .replace("(?:04120200|04000000)", "04120200")
                .replace("\\", ""))
        if label == "Connect Acknowledge":
            lines.append(SPEECH_REQUEST)
    return "\n".join(lines)


SPEECH_REQUEST = "dsp_hle: doorbell pending=0000 wire=860b speech_control=060b"


class Radio3330IncomingCallBoundaryCheckTest(unittest.TestCase):
    def test_accepts_complete_lifecycle(self):
        verify(trace())

    def test_rejects_missing_release_transaction(self):
        with self.assertRaisesRegex(ValueError, "release transaction"):
            verify(trace("NHM-6 release transaction"))

    def test_accepts_physically_observed_paced_selector(self):
        verify(trace()
               .replace("041202000271012fc1", "040002000271012fc1")
               .replace("041202001117001a", "040000001117001a"))

    def test_speech_request_may_precede_connect_acknowledge(self):
        text = trace().replace(SPEECH_REQUEST + "\n", "")
        answer = "GSM service uplink sapi=0 pd=03 message=07 length=2"
        verify(text.replace(answer, answer + "\n" + SPEECH_REQUEST))

    def test_rejects_missing_speech_request(self):
        with self.assertRaisesRegex(ValueError, "speech request"):
            verify(trace().replace(SPEECH_REQUEST + "\n", ""))

    def test_handover_release_needs_handover_mode(self):
        text = trace().replace("041202001117001a", "042202001117001a")
        with self.assertRaisesRegex(ValueError, "release transaction"):
            verify(text)
        verify(text, handover=True)
        with self.assertRaisesRegex(ValueError, "release transaction"):
            verify(trace(), handover=True)

    def test_rejects_duplicate_connect(self):
        text = trace()
        connect = "GSM service uplink sapi=0 pd=03 message=07 length=2"
        with self.assertRaisesRegex(ValueError, "exactly one Connect"):
            verify(text + "\n" + connect)


if __name__ == "__main__":
    unittest.main()
