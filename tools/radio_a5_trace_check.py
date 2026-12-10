#!/usr/bin/env python3
"""Check the observable, non-secret A5/1 activation and burst boundary."""

from __future__ import annotations

import argparse
import re
from pathlib import Path


def check(text: str, *, require_traffic: bool = True) -> list[str]:
    errors: list[str] = []
    required = {
        "A5/1 Cipher Mode Command":
            r"(?:data=8012[0-9a-f]*063501|"
            r"GSM service downlink .*pd=06 message=35)",
        "redacted DSP key publication":
            r"TX packet type=14 payload=(?:10|12) .*data=<redacted>",
        "organic Cipher Mode Complete":
            r"GSM service uplink sapi=0 pd=06 message=32 .*data=0632",
        "session activation":
            r"gsm_cipher: event=activated algorithm=1",
        "uplink burst ciphering":
            r"radio_l1: kind=cipher direction=uplink algorithm=1 fn=\d+ count=\d+",
        "downlink burst ciphering":
            r"radio_l1: kind=cipher direction=downlink algorithm=1 fn=\d+ count=\d+",
        "uplink SDCCH xCCH ciphering":
            r"radio_l1: kind=xcch direction=uplink algorithm=1 "
            r"first_fn=\d+ last_fn=\d+",
        "downlink SDCCH xCCH ciphering":
            r"radio_l1: kind=xcch direction=downlink algorithm=1 "
            r"first_fn=\d+ last_fn=\d+",
    }
    if not require_traffic:
        del required['uplink burst ciphering']
        del required['downlink burst ciphering']
    matches = {}
    for label, pattern in required.items():
        matches[label] = re.search(pattern, text)
        if not matches[label]:
            errors.append(f"missing {label}")

    if not require_traffic and all(matches.values()):
        command, publication, complete, activation, uplink, downlink = (
            matches[label].start() for label in (
                'A5/1 Cipher Mode Command', 'redacted DSP key publication',
                'organic Cipher Mode Complete', 'session activation',
                'uplink SDCCH xCCH ciphering', 'downlink SDCCH xCCH ciphering'))
        if not (command < publication < complete <= activation and
                publication < uplink and activation < downlink):
            errors.append('signaling cipher control/key/xCCH ordering differs')

    if re.search(r"(?:TX (?:pending|packet|consume)|DSP consume) type=14 [^\n]*data=(?!00)[0-9a-f]{20,}", text):
        errors.append("cipher-control trace exposes Kc")

    commands = list(re.finditer(
        r'GSM service downlink [^\n]*pd=06 message=35\b', text))
    for index, command_match in enumerate(commands):
        end = commands[index + 1].start() if index + 1 < len(commands) else len(text)
        exchange = text[command_match.end():end]
        activated = re.search(r'gsm_cipher: event=activated algorithm=1', exchange)
        information = re.search(r'GSM service downlink [^\n]*pd=05 message=32\b', exchange)
        if information and (not activated or information.start() < activated.start()):
            errors.append('MM Information precedes cipher completion')

    command = text.find("063501")
    # pd=06 only: the registration's MM Information (pd=05 message=32)
    # precedes any cipher exchange.
    complete = text.find("pd=06 message=32")
    activation = text.find("gsm_cipher: event=activated")
    first_burst = text.find("radio_l1: kind=cipher")
    if min(command, complete, activation, first_burst) >= 0 and not (
            command < complete <= activation < first_burst):
        errors.append("cipher activation ordering is not command -> complete -> bursts")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    errors = check(args.log.read_text(errors="replace"))
    if errors:
        for error in errors:
            print(f"ERROR - {error}")
        return 1
    print("OK - organic A5/1 command/completion and directional burst ciphering")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
