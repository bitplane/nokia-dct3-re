#!/usr/bin/env python3
"""Check durable A/123 storage and the observed save or cold-start detail frame."""
import argparse
from hashlib import sha256
from pathlib import Path

from PIL import Image

try:
    from .sim_phonebook_check import validate_phonebook_storage
except ImportError:
    from sim_phonebook_check import validate_phonebook_storage

ORACLES = {
    # "Saved to SIM card" animates its SIM icon through these seven phases.
    "save": (
        "907c2e3cc0dc7d0dc17827521badb7be0f647b6b945f1bac2e68094fd47568a7",
        "74756d969e1713e06b01ad1b9214c1a1e8b96fa9796e2b9b0cb3f4592ca436c2",
        "853d154901f7a2cbe89fb50c9c86d8613a0aad239764cd446c644aa2c09332fd",
        "e5e41c76d69c486cb75e0138142cfb16c312fb184aa490538751a478f8f74433",
        "740ad810ae85667208f4d02b29f349c30a042b91218d84622b0d39e3a6fa24f5",
        "5635acb74ff39c276a4f609e182ff11655ffa7652dfc936188676ee066a90f79",
        "28e3cecf5c0ca1796606db529bf6203bef2edfef0690c9957319b0f49d45ffa5",
    ),
    "readback": "39ca7b13f4afdc8c6e3ca553d7fd0bafcdd7dd3de42c054edf0f445713dd09bc",
}


def check(data, pixels, size, stage):
    validate_phonebook_storage(data, b"A")
    if size != (96, 60) or sha256(pixels).hexdigest() not in (
            ORACLES[stage] if isinstance(ORACLES[stage], tuple) else (ORACLES[stage],)):
        raise ValueError(f"6250 {stage} frame differs from the reviewed physical-input capture")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", choices=ORACLES)
    parser.add_argument("nvram", type=Path)
    parser.add_argument("frame", type=Path)
    args = parser.parse_args()
    try:
        with Image.open(args.frame) as frame:
            check(args.nvram.read_bytes(), frame.convert("L").tobytes(), frame.size, args.stage)
    except (OSError, ValueError) as error:
        parser.exit(1, f"6250 phonebook failed: {error}\n")
    print(f"6250 phonebook {args.stage} PASS: durable A/123 and reviewed frame")


if __name__ == "__main__":
    main()
