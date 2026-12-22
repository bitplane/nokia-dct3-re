#!/usr/bin/env python3
"""Verify one organic GSM registration and return-to-idle lifecycle."""

import argparse
import pathlib
import re


COMMON_CHECKPOINTS_BEFORE_ACCEPT = (
    ("random access", re.compile(r"TX packet type=0c .*data=000[0-9a-f]{3}")),
    ("Location Updating Request", re.compile(
        r"TX packet type=1b .*data=0080013f[0-9a-f]*"
        r"490508[0-9a-f]{12}3[03]080910101032547698")),
    ("contention-resolution UA", re.compile(
        r"RX enqueue type=80 payload=34 .*data=80[0-9a-f]*"
        r"0173490508[0-9a-f]{12}3[03]0809101010325476982b2b2b")),
)

def receive_ready(nr: int) -> str:
    """Handset SAPI-0 RR frame with N(R)=nr, as the DSP TX packet data."""
    return f"008003{(nr << 5) | 1:02x}01"


def final_response(nr: int) -> str:
    """Handset frame acknowledging the Channel Release with N(R)=nr.

    A phone that implements MM Information answers it with nothing and
    acknowledges the release with an RR. One that does not (the 3210)
    answers MM STATUS cause 97 in an I frame (N(S)=0) whose N(R) acknowledges
    the release.
    """
    return (rf"(?:{receive_ready(nr)}|008001{nr << 5:02x}0d0571" r"61)")


UPLINK_REQUEST = re.compile(r"RX enqueue type=86 payload=8 .*data=8000000000000000")

# The laboratory network sends MM Information (its time) on the registration
# connection, after the Location Updating Accept and before the RR Channel
# Release, so the release is the third SAPI-0 I frame.
COMMON_CHECKPOINTS_AFTER_ACCEPT = (
    ("dedicated uplink request after Location Updating Accept", UPLINK_REQUEST),
    ("Location Updating Accept LAPDm acknowledgement", re.compile(
        r"LAPDm Location Updating Accept acknowledged nr=1")),
    ("handset SAPI-0 RR N(R)=1", re.compile(
        rf"TX packet type=1b .*data={receive_ready(1)}")),
    ("dedicated uplink request after MM Information", UPLINK_REQUEST),
    ("MM Information LAPDm acknowledgement", re.compile(
        r"LAPDm registration MM Information acknowledged nr=2")),
    ("handset SAPI-0 RR N(R)=2", re.compile(
        rf"TX packet type=1b .*data={receive_ready(2)}")),
    ("dedicated uplink request after RR Channel Release", UPLINK_REQUEST),
    ("RR Channel Release LAPDm acknowledgement", re.compile(
        r"LAPDm Channel Release acknowledged nr=3")),
    ("handset SAPI-0 N(R)=3", re.compile(
        rf"TX packet type=1b .*data={final_response(3)}")),
    ("EF_LOCI location update", re.compile(
        r"sim_device: update-binary fid=6f7e offset=4 length=5")),
    ("EF_LOCI status update", re.compile(
        r"sim_device: update-binary fid=6f7e offset=10 length=1")),
)

PROFILE_CHECKPOINTS = {
    "nhm3": (
        ("Location Updating Accept", re.compile(
            r"RX enqueue type=80 payload=34 .*data=80[0-9a-f]{18}"
            r"03[0-9a-f][02468ace]45050200f11000011708")),
    ),
    "nse8": (
        ("Location Updating Accept", re.compile(
            r"radio_mm_parse: phase=return .*result=00000048 ")),
        ("operator presentation", re.compile(
            r"operator-resource data=.*00.*f1.*10.*01")),
    ),
    "nhm5": (
        ("Location Updating Accept", re.compile(
            r"RX enqueue type=80 payload=34 .*data=80[0-9a-f]{18}"
            r"030045050200f11000011708")),
    ),
    "nhm6": (
        ("Location Updating Accept", re.compile(
            r"RX enqueue type=80 payload=34 .*data=80[0-9a-f]{18}"
            r"030045050200f11000011708")),
    ),
    "nhm2": (
        ("Location Updating Accept", re.compile(
            r"RX enqueue type=80 payload=34 .*data=80[0-9a-f]{18}"
            r"030045050200f11000011708")),
    ),
    "nsm5": (
        ("Location Updating Accept", re.compile(
            r"RX enqueue type=80 payload=34 .*data=80[0-9a-f]{18}"
            r"030045050200f11000011708")),
    ),
    "nsm2": (
        ("Location Updating Accept", re.compile(
            r"RX enqueue type=80 payload=34 .*data=80[0-9a-f]{18}"
            r"030045050200f11000011708")),
    ),
}

PROFILE_ARFCN = {
    "nhm3": "0013",
    "nse8": "0001",
    "nhm5": "0058",
    "nhm6": "0337",
    "nhm2": "0001",
    "nsm5": "0056",
    "nsm2": "0001",
}

PROFILE_DECONFIG_PREFIX = {
    "nhm3": "040000",
    "nse8": "041202",
    "nhm5": "040000",
    # NHM-6's ordinary registration release publishes the same zeroed
    # header observed in its candidate/serving channel-change family.  The
    # older 0x041202 expectation belongs to the NSE-8 packet grammar.
    "nhm6": "040000",
    "nhm2": "041202",
    "nsm5": "040000",
    "nsm2": "041202",
}

CHANNEL_CHANGE_HEADER = re.compile(
    r"TX packet type=02 .*radio_phase=candidate_channel_change data=(04[0-9a-f]{4})")

COMMON_POST_ACCEPT_CHECKPOINTS = (
    ("idle-channel confirmation", re.compile(r"radio peer RX type=89 .*")),
    ("no-identity PCH fill", re.compile(
        r"RX enqueue type=80 payload=34 .*data=60[0-9a-f]{18}1506210001f0")),
)

def verify(text: str, profile: str = "nse8", preserved: bool = False, *, configured_carrier=False,
           nsm5_pin=False) -> None:
    if profile not in PROFILE_CHECKPOINTS:
        raise ValueError(f"unknown registration profile: {profile}")
    if configured_carrier and profile != 'nhm3':
        raise ValueError('configured carrier contract is only validated for NHM-3')
    if nsm5_pin and profile != 'nsm5':
        raise ValueError('PIN release contract is only validated for NSM-5')
    deconfig_prefix = '041202' if configured_carrier or nsm5_pin else PROFILE_DECONFIG_PREFIX[profile]
    # The channel-change header is one value per run: every candidate,
    # serving and release change repeats it. Where the cell lists a
    # neighbour, the zeroed-header profiles publish 041202 from the first
    # candidate change on, so the release must match the run's own header.
    first_change = CHANNEL_CHANGE_HEADER.search(text)
    if first_change and first_change.group(1) in (deconfig_prefix, '041202'):
        deconfig_prefix = first_change.group(1)
    acquisition = (
        ('configured SCH carrier 19', re.compile(
            r'RX enqueue type=80 payload=14 .*data=4012[0-9a-f]{8}0013000048')),
        ('configured candidate carrier 19', re.compile(
            r'TX packet type=02 .*radio_phase=candidate_channel_change data=041202000000005050000013')),
    ) if configured_carrier else ()

    if preserved and profile in ("nhm2", "nhm3"):
        after_accept = tuple(
            checkpoint for checkpoint in COMMON_CHECKPOINTS_AFTER_ACCEPT
            if not checkpoint[0].startswith("EF_LOCI"))
    elif preserved:
        after_accept = tuple(
            checkpoint for checkpoint in COMMON_CHECKPOINTS_AFTER_ACCEPT
            if checkpoint[0] != "EF_LOCI status update")
    else:
        after_accept = COMMON_CHECKPOINTS_AFTER_ACCEPT

    # Authentication consumes an I-frame before the accept. NHM-3's service
    # session owns this exchange, rather than the unauthenticated boot helper.
    authenticated = profile == 'nhm3' and re.search(
        r'GSM service uplink sapi=0 pd=05 message=14 length=6 data=05[159d]4[0-9a-f]{8}\b',
        text)
    if authenticated:
        # One more I frame precedes the Accept, so each N(R) is one higher,
        # and the service session's acknowledgements show as handset RRs.
        replacements = {
            'Location Updating Accept LAPDm acknowledgement':
                rf'TX packet type=1b .*data={receive_ready(2)}',
            'handset SAPI-0 RR N(R)=1':
                rf'TX consume type=1b .*data={receive_ready(2)}',
            'MM Information LAPDm acknowledgement':
                rf'TX packet type=1b .*data={receive_ready(3)}',
            'handset SAPI-0 RR N(R)=2':
                rf'TX consume type=1b .*data={receive_ready(3)}',
            'RR Channel Release LAPDm acknowledgement':
                r'LAPDm service Channel Release acknowledged nr=4\b',
            'handset SAPI-0 N(R)=3':
                rf'TX packet type=1b .*data={final_response(4)}',
        }
        after_accept = tuple((label, re.compile(replacements[label]))
                             if label in replacements else (label, pattern)
                             for label, pattern in after_accept)
        authentication = re.search(
            r'RX enqueue type=80 payload=34 .*data=80[0-9a-f]{18}'
            r'03004d051200[0-9a-f]{32}',
            text[:authenticated.start()])
        accept_frame = PROFILE_CHECKPOINTS[profile][0][1].search(text)
        if not authentication or not accept_frame or authenticated.end() >= accept_frame.start():
            raise ValueError('missing or out-of-order NHM-3 authentication exchange')

    # The handset commits the LAI and then the update status to EF_LOCI once
    # the Accept is in. Those SIM writes and the LAPDm frames that follow the
    # Accept (MM Information, Channel Release and their acknowledgements) are
    # independent firmware actions, and their interleaving varies by a few
    # milliseconds between products and runs. The writes are checked in their
    # own order, after the Accept and before the RR deconfiguration, rather
    # than placed between the acknowledgement frames.
    sim_writes = tuple(item for item in after_accept if item[0].startswith('EF_LOCI'))
    after_accept = tuple(item for item in after_accept
                         if not item[0].startswith('EF_LOCI'))

    checkpoints = (
        acquisition + COMMON_CHECKPOINTS_BEFORE_ACCEPT
        + PROFILE_CHECKPOINTS[profile]
        + after_accept
        + (("RR channel deconfiguration", re.compile(
            r"TX packet type=02 .*radio_phase=release_channel_change "
            rf"data={deconfig_prefix}000000001a6000"
            rf"{PROFILE_ARFCN[profile]}"
            r"0000000f00000000")),)
        + COMMON_POST_ACCEPT_CHECKPOINTS
    )
    cursor = 0
    matches = {}
    for label, pattern in checkpoints:
        match = pattern.search(text, cursor)
        if not match:
            raise ValueError(f"missing or out-of-order registration checkpoint: {label}")
        matches.setdefault(label, match)
        cursor = match.end()
    if sim_writes:
        accept = PROFILE_CHECKPOINTS[profile][0][1].search(text)
        deconfiguration = matches['RR channel deconfiguration']
        position = accept.end() if accept else len(text)
        for label, pattern in sim_writes:
            write = pattern.search(text, position, deconfiguration.start())
            if not write:
                raise ValueError(
                    f"missing or out-of-order registration checkpoint: {label}")
            position = write.end()

    requests = re.findall(
        r"TX packet type=1b .*data=0080013f[0-9a-f]*"
        r"490508[0-9a-f]{12}3[03]080910101032547698",
        text,
    )
    if len(requests) != 1:
        raise ValueError(f"expected one Location Updating Request, observed {len(requests)}")
    if preserved and not re.search(
            r"TX packet type=1b .*data=0080013f[0-9a-f]*"
            r"4905087200f11000013[03]080910101032547698",
            text):
        raise ValueError(
            "preserved cold boot did not use the persisted LAI/TMSI location update")
    if preserved and profile == "nhm3":
        accept = (accept_frame.start() if authenticated else
                  text.find("LAPDm Location Updating Accept acknowledged nr=1"))
        release_end = text.find("radio_phase=release_channel_change", accept)
        interval = text[accept:release_end]
        if "sim_device: update-binary fid=6f7e offset=4 length=5" not in interval:
            raise ValueError("NHM-3 did not refresh persisted EF_LOCI before deconfiguration")
        if "sim_device: update-binary fid=6f7e offset=10" in text:
            raise ValueError("NHM-3 redundantly rewrote persisted location status")
    if preserved and profile == "nhm2" and re.search(
            r"sim_device: update-binary fid=6f7e", text):
        raise ValueError(f"{profile.upper()} redundantly mutated persisted EF_LOCI")

    if profile in ("nhm3", "nhm5", "nhm6", "nhm2", "nsm5", "nsm2"):
        assigned_confirmation = re.search(
            r"radio_phase=assigned_channel_change[^\n]*"
            r"(?:\n.*)*?RX enqueue type=89 payload=8 .*data=0100000000000000",
            text,
        )
        if not assigned_confirmation:
            raise ValueError(
                f"missing {profile.upper()} assigned-channel confirmation value one")
        release_confirmation = re.search(
            r"radio_phase=release_channel_change[^\n]*"
            r"(?:\n.*)*?RX enqueue type=89 payload=8 .*data=0000000000000000",
            text,
        )
        if not release_confirmation:
            raise ValueError(
                f"missing {profile.upper()} release-channel confirmation value zero")

    release = text.find("radio_phase=release_channel_change")
    steady_bcch = len(re.findall(
        r"RX enqueue type=80 payload=34 .*data=50", text[release:]))
    if steady_bcch < 4:
        raise ValueError(
            f"serving BCCH did not remain active after release: {steady_bcch} blocks")


def main() -> int:
    parser = argparse.ArgumentParser(
        description="verify one organic registration and return-to-idle lifecycle")
    parser.add_argument("log", type=pathlib.Path)
    parser.add_argument("--profile", choices=tuple(PROFILE_CHECKPOINTS), default="nse8")
    parser.add_argument("--preserved", action="store_true",
                        help="require the persisted LAI/TMSI cold-boot request")
    parser.add_argument("--configured-carrier", action="store_true",
                        help="require acquisition of the coherent laboratory carrier")
    args = parser.parse_args()
    try:
        verify(args.log.read_text(), args.profile, args.preserved,
               configured_carrier=args.configured_carrier)
    except ValueError as error:
        raise SystemExit(str(error)) from None
    print(
        f"OK - {args.profile} Location Updating accepted, SIM persisted, "
        "channel released, and steady camp resumed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
