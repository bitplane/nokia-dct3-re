import unittest

from tools.radio_registration_trace_check import verify


GOOD = """
dsp_hle: TX packet type=0c payload=8 words=5 radio_phase=random_access data=0000096b00000000
dsp_hle: TX packet type=1b payload=25 words=14 radio_phase=contention_resolution data=0080013f4905087000f000fffe30080910101032547698
dspif_transport: RX enqueue type=80 payload=34 producer=09c data=8012000049b50001000001734905087000f000fffe330809101010325476982b2b2b
radio_mm_parse: phase=return object=001017d0 payload=00101b10 result=00000048 mm=00/00/00/00
display_frontier: operator-resource data=00 f1 10 01 00
dspif_transport: RX enqueue type=86 payload=8 producer=09d data=8000000000000000
dsp_hle: LAPDm Location Updating Accept acknowledged nr=1
dsp_hle: TX packet type=1b payload=25 words=14 radio_phase=location_update_accept data=00800321012b2b
dspif_transport: RX enqueue type=86 payload=8 producer=0a9 data=8000000000000000
dsp_hle: LAPDm registration MM Information acknowledged nr=2
dsp_hle: TX packet type=1b payload=25 words=14 radio_phase=rr_channel_release data=00800341012b2b
dspif_transport: RX enqueue type=86 payload=8 producer=0b4 data=8000000000000000
dsp_hle: LAPDm Channel Release acknowledged nr=3
dsp_hle: TX packet type=1b payload=25 words=14 radio_phase=release_deconfigure data=00800361012b2b
sim_device: update-binary fid=6f7e offset=4 length=5
sim_device: update-binary fid=6f7e offset=10 length=1
dsp_hle: TX packet type=02 payload=20 words=11 radio_phase=release_channel_change data=041202000000001a600000010000000f00000000
dsp_hle: radio peer RX type=89 sequence=53
dspif_transport: RX enqueue type=80 payload=34 producer=0aa data=601200000005000100001506210001f02b2b
dspif_transport: RX enqueue type=80 payload=34 producer=0ba data=5012000000010001000049061b00
dspif_transport: RX enqueue type=80 payload=34 producer=0cc data=5012000000020001000059061a00
dspif_transport: RX enqueue type=80 payload=34 producer=0de data=5012000000030001000031061c00
dspif_transport: RX enqueue type=80 payload=34 producer=0f0 data=5012000000040001000019061d00
"""

NHM5_GOOD = GOOD.replace(
    "radio_mm_parse: phase=return object=001017d0 payload=00101b10 result=00000048 mm=00/00/00/00\n"
    "display_frontier: operator-resource data=00 f1 10 01 00",
    "dspif_transport: RX enqueue type=80 payload=34 producer=0c1 "
    "data=80120000052a00580000030045050200f1100001170809101010325476982b2b2b2b",
).replace(
    "data=041202000000001a600000010000000f00000000",
    "data=041202000000001a600000580000000f00000000",
).replace(
    "dsp_hle: TX packet type=0c payload=8 words=5 radio_phase=random_access "
    "data=0000096b00000000",
    "dsp_hle: TX packet type=0c payload=8 words=5 radio_phase=random_access "
    "data=0000096b00000000\n"
    "dsp_hle: TX packet type=02 payload=20 radio_phase=assigned_channel_change\n"
    "dspif_transport: RX enqueue type=89 payload=8 data=0100000000000000",
).replace(
    "dsp_hle: radio peer RX type=89 sequence=53",
    "dspif_transport: RX enqueue type=89 payload=8 data=0000000000000000\n"
    "dsp_hle: radio peer RX type=89 sequence=53",
)

NHM6_GOOD = NHM5_GOOD.replace(
    "00580000030045050200f110",
    "03370000030045050200f110",
).replace(
    "data=041202000000001a600000580000000f00000000",
    "data=040000000000001a600003370000000f00000000",
)

# The current NHM-5 firmware owns a zeroed release header, not NSE-8's.
NHM5_GOOD = NHM5_GOOD.replace(
    "data=041202000000001a600000580000000f00000000",
    "data=040000000000001a600000580000000f00000000",
)

NHM2_GOOD = NHM5_GOOD.replace(
    "00580000030045050200f110",
    "00010000030045050200f110",
).replace(
    "data=040000000000001a600000580000000f00000000",
    "data=041202000000001a600000010000000f00000000",
)

NSM5_GOOD = NHM5_GOOD.replace(
    "00580000030045050200f110",
    "00560000030045050200f110",
).replace(
    "data=040000000000001a600000580000000f00000000",
    "data=040000000000001a600000560000000f00000000",
)


class Nsm5PinReleaseTest(unittest.TestCase):
    def test_pin_release_is_explicit_and_strict(self):
        text = NSM5_GOOD.replace('data=040000000000001a60000056',
                                 'data=041202000000001a60000056')
        verify(text, 'nsm5', nsm5_pin=True)
        with self.assertRaises(ValueError):
            verify(text, 'nsm5')
        with self.assertRaises(ValueError):
            verify(NSM5_GOOD, 'nsm5', nsm5_pin=True)

    def test_pin_contract_rejects_other_product(self):
        with self.assertRaisesRegex(ValueError, 'only validated'):
            verify(GOOD, 'nse8', nsm5_pin=True)

NHM6_PRESERVED_GOOD = NHM6_GOOD.replace(
    "4905087000f000fffe",
    "4905087200f1100001",
).replace(
    "sim_device: update-binary fid=6f7e offset=10 length=1\n",
    "",
)

NHM2_PRESERVED_GOOD = NHM2_GOOD.replace(
    "4905087000f000fffe",
    "4905087200f1100001",
).replace(
    "sim_device: update-binary fid=6f7e offset=4 length=5\n",
    "",
).replace(
    "sim_device: update-binary fid=6f7e offset=10 length=1\n",
    "",
)


class RegistrationTraceCheckTest(unittest.TestCase):
    def test_nhm5_rejects_stale_release_header(self):
        with self.assertRaisesRegex(ValueError, "deconfiguration"):
            verify(NHM5_GOOD.replace(
                "data=040000000000001a600000580000000f00000000",
                "data=041202000000001a600000580000000f00000000"), "nhm5")

    def test_nhm5_release_repeats_a_neighbour_cell_header(self):
        # With a listed neighbour every channel change carries 041202, from
        # the first candidate change to the release.
        candidate = ("dsp_hle: TX packet type=02 payload=20 words=11 radio_phase=candidate_channel_change "
                     "data=0412020000000050500000580000000000296ff6\n")
        neighbour = candidate + NHM5_GOOD.replace(
            "data=040000000000001a600000580000000f00000000",
            "data=041202000000001a600000580000000f00000000")
        verify(neighbour, "nhm5")
        with self.assertRaisesRegex(ValueError, "deconfiguration"):
            verify(candidate + NHM5_GOOD, "nhm5")

    def test_nsm2_registration(self):
        verify(NHM2_GOOD, "nsm2")

    def test_nsm2_requires_location_storage(self):
        with self.assertRaisesRegex(ValueError, "EF_LOCI status"):
            verify(NHM2_GOOD.replace(
                "sim_device: update-binary fid=6f7e offset=10 length=1", ""), "nsm2")

    def test_complete_registration(self):
        verify(GOOD)

    def test_complete_nhm5_registration(self):
        verify(NHM5_GOOD, "nhm5")

    def test_complete_nhm6_registration(self):
        verify(NHM6_GOOD, "nhm6")

    def test_complete_nhm2_registration(self):
        verify(NHM2_GOOD, "nhm2")

    def test_complete_nsm5_registration(self):
        verify(NSM5_GOOD, "nsm5")

    def test_complete_nhm2_preserved_registration_without_redundant_loci_write(self):
        verify(NHM2_PRESERVED_GOOD, "nhm2", preserved=True)

    def test_complete_nhm6_preserved_registration(self):
        verify(NHM6_PRESERVED_GOOD, "nhm6", preserved=True)

    def test_preserved_registration_rejects_fresh_identity(self):
        with self.assertRaisesRegex(ValueError, "persisted LAI/TMSI"):
            verify(NHM6_GOOD, "nhm6", preserved=True)

    def test_nhm6_rejects_assignment_value_zero(self):
        with self.assertRaisesRegex(ValueError, "assigned-channel confirmation"):
            verify(NHM6_GOOD.replace(
                "data=0100000000000000",
                "data=0000000000000000",
                1,
            ), "nhm6")

    def test_nhm6_rejects_borrowed_nse8_release_prefix(self):
        with self.assertRaisesRegex(ValueError, "RR channel deconfiguration"):
            verify(NHM6_GOOD.replace(
                "data=040000000000001a600003370000000f00000000",
                "data=041202000000001a600003370000000f00000000",
            ), "nhm6")

    def test_nhm5_rejects_nse8_channel_deconfiguration(self):
        with self.assertRaisesRegex(ValueError, "RR channel deconfiguration"):
            verify(NHM5_GOOD.replace(
                "data=040000000000001a600000580000000f00000000",
                "data=041202000000001a600000010000000f00000000",
            ), "nhm5")

    def test_nhm5_rejects_assignment_value_zero(self):
        with self.assertRaisesRegex(ValueError, "assigned-channel confirmation"):
            verify(NHM5_GOOD.replace(
                "data=0100000000000000",
                "data=0000000000000000",
                1,
            ), "nhm5")

    def test_nhm5_rejects_release_value_one(self):
        marker = "data=0000000000000000\n" \
            "dsp_hle: radio peer RX type=89 sequence=53"
        with self.assertRaisesRegex(ValueError, "release-channel confirmation"):
            verify(NHM5_GOOD.replace(
                marker,
                "data=0100000000000000\n"
                "dsp_hle: radio peer RX type=89 sequence=53",
            ), "nhm5")

    def test_rejects_retry(self):
        with self.assertRaisesRegex(ValueError, "expected one Location Updating Request"):
            verify(GOOD + "\n" + GOOD.splitlines()[2])

    def test_rejects_missing_steady_camp(self):
        with self.assertRaisesRegex(ValueError, "serving BCCH"):
            verify("\n".join(GOOD.splitlines()[:-3]))

    def test_rejects_operator_resource_before_acceptance(self):
        lines = GOOD.splitlines()
        operator = next(line for line in lines if "operator-resource" in line)
        without = [line for line in lines if "operator-resource" not in line]
        without.insert(1, operator)
        with self.assertRaisesRegex(ValueError, "operator presentation"):
            verify("\n".join(without))

    def test_rejects_unrelated_type80_as_ua(self):
        bad = GOOD.replace(
            "8012000049b50001000001734905087000f000fffe330809101010325476982b2b2b",
            "5012000049b50001000049061b00f110",
        )
        with self.assertRaisesRegex(ValueError, "contention-resolution UA"):
            verify(bad)

    def test_rejects_missing_loci_update(self):
        without = "\n".join(
            line for line in GOOD.splitlines() if "update-binary fid=6f7e" not in line)
        with self.assertRaisesRegex(ValueError, "EF_LOCI"):
            verify(without)

    def test_rejects_missing_location_update_acknowledgement(self):
        without = "\n".join(
            line for line in GOOD.splitlines()
            if "LAPDm Location Updating Accept acknowledged" not in line)
        with self.assertRaisesRegex(ValueError, "LAPDm acknowledgement"):
            verify(without)

    def test_rejects_wrong_receive_sequence(self):
        bad = GOOD.replace("data=0080032101", "data=0080030101")
        with self.assertRaisesRegex(ValueError, "SAPI-0 RR"):
            verify(bad)

    def test_rejects_missing_channel_release_acknowledgement(self):
        without = "\n".join(
            line for line in GOOD.splitlines()
            if "LAPDm Channel Release acknowledged" not in line)
        with self.assertRaisesRegex(ValueError, "Channel Release LAPDm acknowledgement"):
            verify(without)

    def test_rejects_wrong_channel_release_receive_sequence(self):
        bad = GOOD.replace("data=0080036101", "data=0080034101")
        with self.assertRaisesRegex(ValueError, r"N\(R\)=3"):
            verify(bad)

    def test_rejects_missing_mm_information_acknowledgement(self):
        without = "\n".join(
            line for line in GOOD.splitlines()
            if "registration MM Information acknowledged" not in line)
        with self.assertRaisesRegex(ValueError, "MM Information LAPDm acknowledgement"):
            verify(without)

    def test_accepts_mm_status_answer_acknowledging_the_release(self):
        # The 3210 answers MM Information with MM STATUS (cause 97); that I
        # frame's N(R)=3 acknowledges the release.
        verify(GOOD.replace("data=00800361012b2b", "data=008001600d0571612b2b"))


if __name__ == "__main__":
    unittest.main()
