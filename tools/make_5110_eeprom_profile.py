#!/usr/bin/env python3
"""Provision the NSE-1 v5.30 factory-identity records in a 24C16 image."""

import argparse
from pathlib import Path


SIZE = 0x800
IDENTITY_OFFSET = 0x00C
FAID_RECORD_704 = 0x304
FAID_RECORD_705 = 0x334
FAID_RECORD_706 = 0x32C
FAID_RECORD_707 = 0x335
RECORD_CHECKSUM_OFFSET = 0x03E
TUNE_START = 0x040
TUNE_END = 0x11E
TUNE_CHECKSUM_OFFSET = 0x11E
TUNE_CORRECTION = (0x074, 0x075)
DSP_FAULT_LATCH = 0x29E
SECURITY_LEVEL = 0x2C7
FACTORY_KEY_FLASH_OFFSET = 0xAADB4
MSID = bytes.fromhex("8264b000eb8f457e168bd2d32a")
IMEI14 = "49054410901987"
LOCK_PART1 = bytes.fromhex("ffffffffff0f0000007854c2")
LOCK_PART2 = bytes.fromhex("0000000000000000087c54c2")
# Flash checksum the 5110i v5.53a MCU sends as DSP security message 13.
NSE2_FLASH_CRC = bytes.fromhex("80a66581")

ENCOD = bytes.fromhex("b173e65aab478e0d1a34680b")
DECOD = bytes.fromhex("d0162c58b071e2d55a67ce8d")
MSID_DEC_82 = bytes.fromhex("9f7aad34e77927734e410d26")
FLASH_ENC_82 = bytes.fromhex("4fb96c2702dd77dd06e3e2df")
LOCK_ENC_82 = bytes.fromhex("d1a25feb4ff02d7b0f4ce1c3")
IMEI_ENC_82 = bytes.fromhex("0baefc8cc7fc792ac194c237")
PERM = (
    (1, 4, 8, 9, 11), (5, 6, 10, 8, 9), (3, 1, 6, 10, 11),
    (0, 7, 8, 10, 11), (0, 1, 3, 5, 8), (2, 0, 1, 9, 10),
    (2, 3, 5, 7, 10), (0, 2, 3, 4, 11), (0, 4, 5, 7, 9),
    (1, 2, 4, 5, 6), (2, 6, 7, 9, 11), (3, 4, 6, 7, 8),
)


def sum16(data: bytes) -> int:
    return sum(data) & 0xFFFF


def _bit_reverse(value: int) -> int:
    return int(f"{value:08b}"[::-1], 2)


def _reverse_buffer(data: bytearray) -> None:
    data[:] = bytes(_bit_reverse(value) for value in reversed(data))


def _rotate_right32(data: bytearray, offset: int, count: int) -> None:
    value = int.from_bytes(data[offset:offset + 4], "big")
    count %= 32
    value = ((value >> count) | (value << (32 - count))) & 0xFFFFFFFF
    data[offset:offset + 4] = value.to_bytes(4, "big")


def _round_codec(source: bytes, table: bytes, schedule: bytes) -> bytes:
    data = bytearray(source)

    def mix(round_index: int) -> None:
        for index in range(12):
            data[index] ^= table[index]
        for index in (2, 3, 8, 9):
            data[index] ^= schedule[round_index]

        work = bytearray(12)
        seen = [False] * 12
        parity = 0
        for source_index, destinations in enumerate(PERM):
            value = data[source_index]
            parity ^= value
            for destination in destinations:
                work[destination] = (work[destination] ^ value) if seen[destination] else value
                seen[destination] = True
        for index in range(12):
            data[index] = work[index] ^ parity

    for round_index in range(11):
        mix(round_index)
        _rotate_right32(data, 0, 10)
        _rotate_right32(data, 8, 31)
        old = bytes(data)
        for index in range(12):
            data[index] = old[index] ^ (old[(index + 4) % 12] | (~old[(index + 8) % 12] & 0xFF))
        _rotate_right32(data, 8, 10)
        _rotate_right32(data, 0, 31)
    mix(11)
    _reverse_buffer(data)
    return bytes(data)


def decode_msid(msid: bytes) -> tuple[bytes, bytes, bytes]:
    if len(msid) != 13 or msid[0] != 0x82:
        raise ValueError("NSE-1 profile requires an algorithm-0x82 MSID")
    decoded = _round_codec(msid[1:], MSID_DEC_82, DECOD)
    return decoded[:4], decoded[4:8], decoded[8:]


def encode_record(plain: bytes, table: bytes, cobba: bytes) -> bytes:
    keyed = bytes(value ^ (cobba[index] if index < 4 else 0)
                  for index, value in enumerate(table))
    return _round_codec(plain, keyed, ENCOD)


def _imei_record(imei14: str, cobba: bytes) -> bytes:
    packed = bytes((int(imei14[index]) << 4) | int(imei14[index + 1])
                   for index in range(0, 14, 2))
    plain = bytearray.fromhex("792900000000000000ff0000")
    plain[2:9] = packed
    return encode_record(plain, IMEI_ENC_82, cobba)


def _simlock_pad(imei_record: bytes) -> bytes:
    work = bytearray(imei_record * 2)
    for index in range(12):
        product = work[index * 2] * work[index * 2 + 1]
        work[index * 2] = product & 0xFF
        work[index * 2 + 1] = product >> 8
    return bytes(_bit_reverse((~work[23 - index]) & 0xFF) for index in range(12))


def provision_low_records(image: bytearray, flash_crc: bytes | None = None) -> None:
    msid_crc, cobba, identity_hash = decode_msid(MSID)
    flash_crc = flash_crc or msid_crc
    imei_record = _imei_record(IMEI14, cobba)
    image[0x00:0x0C] = imei_record

    flash_plain = bytearray(flash_crc + cobba + identity_hash)
    mask = bytes.fromhex("17ca6089")
    for index in range(4):
        flash_plain[index] ^= mask[index]
        flash_plain[4 + index] = flash_plain[index] ^ 0xFF
    flash_plain[8:12] = bytes(4)
    image[0x14:0x20] = encode_record(flash_plain, FLASH_ENC_82, cobba)

    pad = _simlock_pad(imei_record)
    encoded1 = encode_record(LOCK_PART1, LOCK_ENC_82, cobba)
    encoded2 = encode_record(LOCK_PART2, LOCK_ENC_82, cobba)
    image[0x20:0x2C] = bytes(a ^ b for a, b in zip(encoded1, pad))
    image[0x2C:0x38] = bytes(a ^ b for a, b in zip(encoded2, pad))


def provision_nse2_records(image: bytearray) -> None:
    """Write the same DSP security records in the 5110i (NSE-2 v5.53) layout.

    The 5110i keeps the flash record at 0x18, and the SIM-lock records in a
    table of twenty 24-byte slots at 0x44. Every slot is sent to the DSP, and
    each one resets its validation state. Its MCU sends the stored lock bytes
    as they are, so they are not XORed with the IMEI pad as on the 5110.
    Checksums cover these blocks and are not updated here.
    """
    low = bytearray(0x38)
    provision_low_records(low, NSE2_FLASH_CRC)
    _, cobba, _ = decode_msid(MSID)
    image[0x00:0x0C] = low[0x00:0x0C]
    image[0x0C:0x14] = bytes.fromhex(IMEI14 + "ff")
    image[0x18:0x24] = low[0x14:0x20]
    lock = encode_record(LOCK_PART1, LOCK_ENC_82, cobba) + encode_record(LOCK_PART2, LOCK_ENC_82, cobba)
    for slot in range(20):
        image[0x44 + 24 * slot:0x5C + 24 * slot] = lock


# The 5110i keeps the 5110's parameter records 0x200 higher: its tuning block
# 0x240..0x31d (checksum 0x31e, less the bytes at 0x274/0x275), the DSP
# configuration word at 0x412 and the records its MCU reads up to 0x49d.
NSE2_PARAMETER_SHIFT = 0x200
NSE2_PARAMETER_END = 0x29E  # 5110i 0x49e is its own reason-68 policy byte


def provision_nse2_parameters(image: bytearray, profile: bytes) -> None:
    """Copy the 5110 profile's tuning and parameter records to the 5110i layout.

    `profile` is a built NSE-1 image (`build_profile`). These are that
    handset's calibration values, not a 5110i factory calibration.
    """
    shift = NSE2_PARAMETER_SHIFT
    image[TUNE_START + shift:NSE2_PARAMETER_END + shift] = profile[TUNE_START:NSE2_PARAMETER_END]
    start, end, check = TUNE_START + shift, TUNE_END + shift, TUNE_CHECKSUM_OFFSET + shift
    tune_sum = (sum(image[start:end]) - image[TUNE_CORRECTION[0] + shift]
                - image[TUNE_CORRECTION[1] + shift]) & 0xFFFF
    image[check:check + 2] = tune_sum.to_bytes(2, "big")


# 5110 records the ROM4 siblings read in the same order, each layout at its
# own offsets (I2C traces of every phone's start-up reads):
#   0x120..0x133  three records that look like ADC calibration pairs; erased,
#                 about two start-ups in three show a one-shot "Battery low";
#   0x212         the DSP configuration word 0xdf29 (in the 5110's record
#                 0x00e0 0xdf29 at 0x210; the 5110i's 0x412). The MCU writes
#                 it to DSP shared RAM 0x0bc at start-up; erased, the DSP
#                 programs COBBA register 9 as 0xccf, not 0xe00, and the
#                 microphone is about 35 dB down. The 6130 reads it as the
#                 last-but-one word of a 148-byte record, the 6190 and
#                 5190 as the last word of theirs;
#   0x214..0x21b  an 8-byte record read next; erased, the earpiece is about
#                 35 dB down.
# Later 5110 records (0x298) make a sibling report a headset at idle, so
# only these are copied (donor values, not the siblings' own calibration).
# The 6150's template carries its own ADC records (0x168..0x17b, close to the
# 5110's) and they are kept; its word is read at 0x2da (template 0x0dca, the
# microphone about 35 dB down) and its audio record at 0x2dc.
SIBLING_RECORDS = {
    # layout: (ADC records, configuration word, audio record) offsets
    "nsk1": (0x120, 0x212, 0x214),  # 5130: the 5110's own offsets
    "nsk3": (0x120, 0x320, 0x324),  # 6130
    "nsb3": (0x200, 0x41A, 0x41C),  # 6190, 5190
    "nsm1": (None, 0x2DA, 0x2DC),  # 6150: its own ADC records kept
}


def provision_sibling_records(image: bytearray, profile: bytes, layout: str) -> None:
    """Copy the 5110 profile's ADC, DSP configuration and audio records."""
    adc, word, audio = SIBLING_RECORDS[layout]
    if adc is not None:
        image[adc:adc + 0x14] = profile[0x120:0x134]
    if layout == "nsk1":
        image[0x210:0x212] = profile[0x210:0x212]
    image[word:word + 2] = profile[0x212:0x214]
    image[audio:audio + 8] = profile[0x214:0x21C]


# Start-up notes: up to two texts and a full-screen picture, shown after the phone
# code. The firmware skips a text that starts with a zero character and a
# picture whose bytes are all zero (6190 0x2aaf4c, 0x2aaf9a and 0x2ab03c; 6130
# 0x2a3374, 0x2a33c2 and 0x2a3464; 5110i 0x294300), so erased records show pages
# of one repeated character and a black screen. (offset, length) from each
# phone's own record descriptors; 504 bytes is an 84 x 48 picture.
STARTUP_NOTES = {
    "nsk3": ((0x4E8, 37), (0x50D, 37), (0x532, 504)),  # 6130 records 0744..0746
    "nsb3": ((0x5EC, 31), (0x60B, 37), (0x630, 504)),  # 6190 records 0745..0747
    "nsb1": ((0x5EC, 31), (0x60B, 37)),  # 5190 records 0745, 0746
    "nsk1": ((0x3D0, 37),),  # 5130 record 073b
    "nse2": ((0x55C, 50),),  # 5110i records 0739 (16-bit characters), 073a
    # 6150 record 0750 is not text in its template; 0751 is already empty, and
    # 0752 holds a Nokia start-up picture, which is kept.
    "nsm1": ((0x550, 37),),
}


def clear_startup_notes(image: bytearray, product: str) -> None:
    """Leave the phone with no start-up text or picture that was never written."""
    for offset, length in STARTUP_NOTES[product]:
        image[offset:offset + length] = bytes(length)


# Record 0604, the Field test display: erased, the phone idles on test 01 (the
# engineering page). These are the values each phone's own firmware stores when
# test 00 is chosen in its menu (the diagnostic-display checks); the 5110 and 5110i
# already hold theirs.
FIELD_TEST_OFF = {
    # product: (offset, value)
    "nsk3": (0x3A9, 0x3F),  # 6130
    "nsb3": (0x4A1, 0x41),  # 6190
    "nsb1": (0x4A1, 0x41),  # 5190
    "nsk1": (0x299, 0x3D),  # 5130
}


def turn_off_field_test(image: bytearray, product: str) -> None:
    """Idle on the network name, as after choosing Field test 00."""
    offset, value = FIELD_TEST_OFF[product]
    image[offset] = value


# Flash checksum the 6190 (NSB-3) MCU sends as DSP security message 13.
NSB3_FLASH_CRC = bytes.fromhex("62b7899b")
NSB3_LOCK_SLOTS = 9


# Flash checksum the 5190 (NSB-1 v6.71 PPM A) MCU sends as DSP security
# message 13, decoded from the native ROM4 reply (34 0e 00 82 ...).
NSB1_FLASH_CRC = bytes.fromhex("5dff8fde")


def provision_nsb3_records(image: bytearray, flash_crc: bytes = NSB3_FLASH_CRC) -> None:
    """Write the DSP security records in the 6190 (NSB-3) layout.

    The 5190 (NSB-1) keeps the same block sum at 0x11C, with its own flash
    checksum.

    The 6190 keeps the 5110's IMEI record (0x00), identity (0x0C), flash
    record (0x14) and SIM-lock record (0x20), plus nine further 24-byte lock
    slots from 0x38; its MCU sends every one as stored, without the IMEI pad.
    The records are encrypted for the substituted NSE-1 DSP mask. The
    security-block sum over 0x000..0x11B is stored big-endian at 0x11C.
    """
    low = bytearray(0x38)
    provision_low_records(low, flash_crc)
    _, cobba, _ = decode_msid(MSID)
    image[0x00:0x0C] = low[0x00:0x0C]
    image[0x0C:0x14] = bytes.fromhex(IMEI14 + "ff")
    image[0x14:0x20] = low[0x14:0x20]
    lock = encode_record(LOCK_PART1, LOCK_ENC_82, cobba) + encode_record(LOCK_PART2, LOCK_ENC_82, cobba)
    for offset in (0x20, *range(0x38, 0x38 + 24 * NSB3_LOCK_SLOTS, 24)):
        image[offset:offset + 24] = lock
    image[0x11C:0x120] = (sum(image[:0x11C]) & 0xFFFF).to_bytes(4, "big")

# Flash checksum the 6130 (NSK-3) MCU sends as DSP security message 13.
NSK3_FLASH_CRC = bytes.fromhex("82153f2d")
# Flash checksum the 6150 (NSM-1 v5.23) MCU sends as DSP security message 13
# (6150_bringup.md, record exchange arithmetic).
NSM1_FLASH_CRC = bytes.fromhex("9a1870dd")
# Flash checksum the 5130 (NSK-1 v5.61) MCU sends as DSP security message 13.
NSK1_FLASH_CRC = bytes.fromhex("e688a8f2")


def provision_nsk3_records(image: bytearray, flash_crc: bytes = NSK3_FLASH_CRC) -> None:
    """Write the DSP security records in the 6130 (NSK-3) layout.

    The 6130 uses the 5110's layout: IMEI record (0x00), identity (0x0C),
    flash record (0x14) and the IMEI-padded SIM-lock record (0x20), whose
    sum over 0x00..0x3B is stored big-endian at 0x3C. Its MCU sends the lock
    record once without the pad and once as stored; storing it unpadded
    instead costs one extra MCU restart. Encrypted for the NSE-1 mask.
    The 5130 (NSK-1) uses the same layout with its own flash checksum.
    """
    provision_low_records(image, flash_crc)
    image[0x0C:0x14] = bytes.fromhex(IMEI14 + "ff")
    image[0x3C:0x40] = (sum(image[:0x3C]) & 0xFFFF).to_bytes(4, "big")

def build_profile(eeprom: bytes, flash: bytes) -> bytearray:
    if len(eeprom) != SIZE:
        raise ValueError(f"NSE-1 EEPROM must be {SIZE} bytes")
    if len(flash) < FACTORY_KEY_FLASH_OFFSET + 8:
        raise ValueError("NSE-1 flash is too short for the factory key")

    image = bytearray(eeprom)
    provision_low_records(image)
    identity = image[IDENTITY_OFFSET:IDENTITY_OFFSET + 8]
    # Selector 3 at 0x258798 expands the serial portion of this specific
    # factory identity to the eight bytes consumed by derive routine 0x25f130.
    serial = b"9019871\0"
    key = flash[FACTORY_KEY_FLASH_OFFSET:FACTORY_KEY_FLASH_OFFSET + 8]
    derived = bytes(a ^ b ^ c for a, b, c in zip(identity, serial, key))

    image[FAID_RECORD_704:FAID_RECORD_704 + 8] = derived
    image[FAID_RECORD_706:FAID_RECORD_706 + 8] = derived
    image[FAID_RECORD_705] = 1
    image[FAID_RECORD_707] = 1

    image[DSP_FAULT_LATCH] = 0
    image[SECURITY_LEVEL] = 0xFF

    tune_sum = (sum(image[TUNE_START:TUNE_END])
                - image[TUNE_CORRECTION[0]]
                - image[TUNE_CORRECTION[1]]) & 0xFFFF
    image[TUNE_CHECKSUM_OFFSET:TUNE_CHECKSUM_OFFSET + 2] = tune_sum.to_bytes(2, "big")

    record_sum = sum16(image[:RECORD_CHECKSUM_OFFSET])
    image[RECORD_CHECKSUM_OFFSET:RECORD_CHECKSUM_OFFSET + 2] = record_sum.to_bytes(2, "big")
    return image


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--eeprom", type=Path, required=True)
    parser.add_argument("--flash", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    profile = build_profile(args.eeprom.read_bytes(), args.flash.read_bytes())
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(profile)
    print(f"wrote {args.output} ({len(profile)} bytes)")


if __name__ == "__main__":
    main()
