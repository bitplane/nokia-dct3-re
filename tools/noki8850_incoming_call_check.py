#!/usr/bin/env python3
"""Verify NSM-2 physical incoming-call signaling without claiming media."""
import argparse
from pathlib import Path
import re
import sys
import hashlib
from PIL import Image

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.radio_call_lifecycle_common import (
    REGISTRATION_RELEASE, IMSI_PAGE, PAGING_RESPONSE, PAGING_CONTENTION_UA,
    CIPHER_MODE_COMMAND, CIPHER_MODE_COMPLETE, INCOMING_SETUP,
    ALERTING, TRAFFIC_SABM, TRAFFIC_UA, ASSIGNMENT_COMPLETE, CONNECT,
    CONNECT_ACKNOWLEDGE, DISCONNECT, NETWORK_RELEASE, RELEASE_COMPLETE,
    RR_CHANNEL_RELEASE, TRAFFIC_RELEASE_UA, RELEASE_CONFIRMATION, IDLE_PCH,
    require_count, require_ordered,
)

CHECKPOINTS = (
    ("registration release", REGISTRATION_RELEASE),
    ("IMSI page", IMSI_PAGE),
    ("Paging Response", PAGING_RESPONSE),
    ("contention UA", PAGING_CONTENTION_UA),
    ("Cipher Mode Command", CIPHER_MODE_COMMAND),
    ("Cipher Mode Complete", CIPHER_MODE_COMPLETE),
    ("incoming SETUP", INCOMING_SETUP),
    ("Call Confirmed", re.compile(r"GSM service uplink sapi=0 pd=03 message=08 length=11")),
    ("Alerting", ALERTING),
    ("own traffic configuration", re.compile(
        r"TX packet type=02 payload=20 .*data=041202000271012fc10000010000000400000000")),
    ("traffic SABM", TRAFFIC_SABM),
    ("traffic UA", TRAFFIC_UA),
    ("Assignment Complete", ASSIGNMENT_COMPLETE),
    ("physical Send", re.compile(r"8850_incoming_physical: action=Call / Send")),
    ("Send decode", re.compile(r"8850_keypad_decoded key=0e\b")),
    ("Connect", CONNECT),
    ("Connect Acknowledge", CONNECT_ACKNOWLEDGE),
    ("physical End", re.compile(r"8850_incoming_physical: action=End")),
    ("End decode", re.compile(r"8850_keypad_decoded key=0f\b")),
    ("Disconnect", DISCONNECT),
    ("network Release", NETWORK_RELEASE),
    ("Release Complete", RELEASE_COMPLETE),
    ("RR release", RR_CHANNEL_RELEASE),
    ("traffic release UA", TRAFFIC_RELEASE_UA),
    ("own release configuration", re.compile(
        r"TX packet type=02 payload=20 .*data=041202001117001a600000010000001400000001")),
    ("release confirmation", RELEASE_CONFIRMATION),
    ("idle PCH", IDLE_PCH),
)


def verify(text: str) -> None:
    require_ordered(text, CHECKPOINTS, "NSM-2 incoming signaling")
    for label, pattern in (("incoming SETUP", INCOMING_SETUP),
                           ("Connect", CONNECT), ("Disconnect", DISCONNECT)):
        require_count(text, pattern, 1, f"expected exactly one {label}")


def check_frames(directory):
    for filename, crop, expected in (
        # Columns 0-4 and 81-83 hold the signal and battery bars and the
        # antenna icon; the caller number and 'calling' text lie between.
        ('8850_incoming_ringing.png', (5, 8, 81, 32),
         # Reviewed with 'calling' shown, then in the blank half of its blink.
         ('5623db8d10e5040fc8d17f745c99c2e3e39337c90d4500c6b45c2502a443b90c',
          '8a1fc3d7f546d92cb905be2aa55252fc65ed6783c851c53a0268c1cdae73a694')),
        ('8850_after_incoming_call.png', (15, 0, 69, 16),
         ('59b772b8dd4715490911ec43c4969b76a4cb57708473d2345b31f8e22fd77b7b',)),
    ):
        with Image.open(directory / filename) as source:
            frame = source.convert('L')
        # Caller and operator text only; signal and battery animations are excluded.
        if frame.size != (84, 48) or hashlib.sha256(
                frame.crop(crop).tobytes()).hexdigest() not in expected:
            raise ValueError(f'missing reviewed incoming presentation: {filename}')


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument('--frames', type=Path)
    args = parser.parse_args()
    try:
        verify(args.log.read_text(errors="replace"))
        if args.frames:
            check_frames(args.frames)
    except (ValueError, OSError) as error:
        print(f"FAIL - {error}", file=sys.stderr)
        return 1
    print("8850 incoming signaling PASS: paging, physical answer/end and CC/RR release")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
