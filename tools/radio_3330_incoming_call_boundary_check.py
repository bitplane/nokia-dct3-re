#!/usr/bin/env python3
"""Verify NHM-6 organic incoming-call Answer/End and RR release."""

import pathlib
import re
import sys

if __package__ in (None, ""):
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))

from tools.radio_call_lifecycle_common import (
    ALERTING,
    ASSIGNMENT_COMPLETE,
    CIPHER_MODE_COMMAND,
    CIPHER_MODE_COMPLETE,
    CONNECT,
    CONNECT_ACKNOWLEDGE,
    DISCONNECT,
    IDLE_PCH,
    IMSI_PAGE,
    INCOMING_SETUP,
    MM_INFORMATION,
    NETWORK_RELEASE,
    PAGING_CONTENTION_UA,
    PAGING_RESPONSE,
    REGISTRATION_RELEASE,
    RELEASE_COMPLETE,
    RELEASE_CONFIRMATION,
    RR_CHANNEL_RELEASE,
    TRAFFIC_RELEASE_UA,
    TRAFFIC_SABM,
    TRAFFIC_UA,
    require_count,
    require_ordered,
)


CHECKPOINTS = (
    ("registration release", REGISTRATION_RELEASE),
    ("IMSI page", IMSI_PAGE),
    ("Paging Response", PAGING_RESPONSE),
    ("contention-resolution UA", PAGING_CONTENTION_UA),
    ("Cipher Mode Command", CIPHER_MODE_COMMAND),
    ("NHM-6 cipher publication",
     r"TX packet type=14 payload=12"),
    ("Cipher Mode Complete", CIPHER_MODE_COMPLETE),
    ("MM Information", MM_INFORMATION),
    ("incoming SETUP", INCOMING_SETUP),
    ("Call Confirmed",
     r"GSM service uplink sapi=0 pd=03 message=08 length=11"),
    ("Alerting", ALERTING),
    ("traffic configuration",
     # The same v4.50 image organically emits selector byte 0x12 in the
     # unthrottled lifecycle gate and 0x00 when the host-audio stream paces
     # execution. The remaining channel descriptor is invariant and the peer
     # consumes only its evidenced channel-id field at byte eight.
     r"TX packet type=02 payload=20 .*data=04(?:00|12)02000271012fc1"),
    ("traffic SABM", TRAFFIC_SABM),
    ("traffic UA", TRAFFIC_UA),
    ("Assignment Complete", ASSIGNMENT_COMPLETE),
    ("physical Answer", CONNECT),
    ("Connect Acknowledge", CONNECT_ACKNOWLEDGE),
    ("physical End", DISCONNECT),
    ("network Release", NETWORK_RELEASE),
    ("Release Complete", RELEASE_COMPLETE),
    ("traffic release UA", TRAFFIC_RELEASE_UA),
    ("NHM-6 release transaction",
     r"TX packet type=02 payload=20 .*data="
     r"(?:04120200|04000000)1117001a6000[0-9a-f]{4}0000001400000001"),
    ("release confirmation", RELEASE_CONFIRMATION),
    ("speech release", r"wire=840a speech_control=040a"),
    ("idle PCH", IDLE_PCH),
)


# After a successful handover the release transaction belongs to the target
# cell and carries its 0x22 header (the NHM-5 handover run shows the same
# 0x12 -> 0x22 change). Only handover gates accept it.
HANDOVER_RELEASE = (
    r"TX packet type=02 payload=20 .*data="
    r"042202001117001a6000[0-9a-f]{4}0000001400000001")


def verify(text: str, handover: bool = False) -> None:
    checkpoints = CHECKPOINTS
    if handover:
        checkpoints = tuple(
            (label, HANDOVER_RELEASE if label == "NHM-6 release transaction"
             else pattern) for label, pattern in CHECKPOINTS)
    require_ordered(text, checkpoints, "NHM-6")
    # The handset's speech request and the network's Connect Acknowledge both
    # follow Connect and can cross by a few milliseconds.
    require_ordered(text, (("physical Answer", CONNECT),
                           ("speech request", r"wire=860b speech_control=060b"),
                           ("physical End", DISCONNECT)), "NHM-6")
    # CC Release Complete and the independent RR Channel Release can cross by
    # one scheduler delivery. Both must occur after network release and before
    # the traffic link is acknowledged down, but neither owns the other.
    network_release = NETWORK_RELEASE.search(text)
    rr_release = RR_CHANNEL_RELEASE.search(
        text, network_release.end() if network_release else 0)
    traffic_release = TRAFFIC_RELEASE_UA.search(
        text, network_release.end() if network_release else 0)
    if not network_release or not rr_release or not traffic_release or not (
            rr_release.start() < traffic_release.start()):
        raise ValueError("NHM-6 RR release did not precede traffic teardown")
    require_count(text, CONNECT, 1, "NHM-6 must emit exactly one Connect")


def main() -> int:
    if len(sys.argv) not in (2, 3) or (
            len(sys.argv) == 3 and sys.argv[2] != "--handover"):
        raise SystemExit(
            "usage: radio_3330_incoming_call_boundary_check.py "
            "MAME_ERROR_LOG [--handover]")
    try:
        verify(pathlib.Path(sys.argv[1]).read_text(errors="replace"),
               handover=len(sys.argv) == 3)
    except ValueError as error:
        print(error, file=sys.stderr)
        return 1
    print("OK - NHM-6 organically answered, ended and returned to idle")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
