"""Explicit synthetic low-record fixtures for products trialled on ROM6.

Never replaces an acquired PMM. The 8850, 6250 and 8890 send the same type-70
inputs as NPE-3 (13 seed, 14 FAID, 15 identity, 16 locks) from the same
low-record layout, so this reuses that fixture's records with each product's
own seed, the last four bytes of its MCU image. The example identities and
the modelled COBBA chip make no claim about any donor phone.
"""
from dataclasses import dataclass
import hashlib

from tools.make_npe3_record_profile import DROM_SHA1, EXAMPLE_IMEI14, OBSERVED_CHIP, low_records
from tools.nse5_pmm_journal import replay
from tools.noki6250_pmm_check import record_checksum


@dataclass(frozen=True)
class Product:
    mcu: str            # roms/ path and SHA-1
    mcu_sha1: str
    pmm: str
    pmm_sha1: str
    flash: int          # offset of the PMM in the flash image
    eeprom: int         # offset of the EEPROM journal in the PMM
    sector: int
    version: int
    length: int         # base record
    imei14: str = EXAMPLE_IMEI14
    size: int = 0       # flash region to pad the image to (0: PMM ends it)
    skip_uncommitted: bool = False  # header check 1ff marks an uncommitted write


PRODUCTS = {
    # Own 3002a8 stores the security code (NV item 0701) as its packed digits
    # XOR ASCII IMEI digits 11..14 XOR 33f888. The acquired value d73339dc is
    # 12345 only for an IMEI ending 076 with check digit 0, so the example
    # ends that way.
    'nsm2': Product('noki8850/8850v531.fls', '9f966787403b68a09530680ad911302403eb1521',
                    'noki8850/8850 virgin eeprom 003d0000.fls', 'b09455302d98fbedf35072c9ecfd7721a04924b0',
                    0x1d0000, 0x10000, 0x10000, 3, 0x8000, '49015420620076'),
    'nhm3': Product('noki6250/6250-503mcuppmc.fls', '95607ce39c383bda75f1e6aeae67a214b787b0a1',
                    'noki6250/6250 virgin eeprom 005fa000.fls', '57c29c8387caf864603d94a22bfb63ace427b7f9',
                    0x3fa000, 0, 0x2000, 1, 0xa28),
    # The 8210 keeps the same encoding and key; d03438d4 is 12345 for 707/8.
    'nsm3': Product('noki8210/8210_5.31ppm_c.fls', 'c1a0fe95cedb89a92b19654208cc4855e1a4988e',
                    'noki8210/8210 virgin eeprom 003d0000.fls', '1c01ad3948ff9919890498a84f31052369d93e1d',
                    0x1d0000, 0x10000, 0x10000, 100, 0x8000, '49015420622707'),
    # The 8250 (NSM-3D) keeps the 8850's journal layout (version 186) and
    # code encoding: its acquired d3313bd9 is 12345 for 454/5.
    'nsm3d': Product('noki8250/8250-502mcuppmk.fls', 'f26c98ffcfffbbd5714889e10cfa41c5f6dd2529',
                     'noki8250/8250 virgin eeprom 003d0000.fls', 'a974fb5fddcd0438ac4aaf32b431f1453e8d923c',
                     0x1d0000, 0x10000, 0x10000, 186, 0x8000, '49015420624454'),
    # The 3350 (NHM-9) has no acquired PMM. The Twister archive's journal
    # sector passes the v5.30 sums and keeps 12345 in clear at 0110. The
    # firmware also keeps the code scrambled at 0674: its packed digits XOR
    # ASCII IMEI digits 11..14 XOR e2163bbc. Boot rebuilds that copy in RAM
    # from 0110 without storing it, but a network time update reloads 0674,
    # after which only a code matching the stored copy is accepted. The
    # sector's d33039dd is 12345 for an IMEI ending 446 with check digit 1,
    # so the example ends that way. The other products below that keep the
    # code in clear follow the same rule where the record is confirmed.
    'nhm9': Product('noki3350/3350f530a.fls', '3d0dce9c098bdd619c6f3684f739796f64b66169',
                    'noki3350/3350 virgin eeprom 005f0000.fls', '44b14f396b2d8f42a5621cc4aea8ff8e7f92e834',
                    0x3f0000, 0, 0x10000, 3, 0x3800, '49015420624446'),
    # The 5510 (NPM-5) has no acquired PMM either. Its v3.53 version-3
    # journal at 3e0000 accepts the same Twister sector and its 12345 code.
    'nmp5': Product('nmp5stage/5510f353c.fls', '1c0217fb2b2fe350c455b3b1d71b3f920eeed8ec',
                    'nmp5stage/3350 virgin eeprom 005f0000.fls', '44b14f396b2d8f42a5621cc4aea8ff8e7f92e834',
                    0x3e0000, 0, 0x10000, 3, 0x3800, '49015420624446', size=0x400000),
    # The 3310 (NHM-5) v6.39 has its own PMM: EEPROM journal at 10000,
    # version 3, base record 4800 (the 3350's is 3800). Its scrambled code
    # at 066c, d4373edc, is 12345 for 331/0.
    'nhm5': Product('noki3310/3310f639e.fls', 'd5da65f417595200314eb0115bf46ca1fbf53128',
                    'noki3310/3310 v2 pmm.bin', '6bfb76a2055617e16016bf1b86efa621859efef6',
                    0x1d0000, 0x10000, 0x10000, 3, 0x4800, '49015420629331', skip_uncommitted=True),
    # The 3410 (NHM-2) v5.46E with its own virgin PMM: the active EEPROM
    # journal is the 8 KiB sector at 8c000 (sequence 4; 8e000 holds 3),
    # version 3, base record 1390. (Its 0644 holds d1363ed4, which would read
    # as 12345 for 621/8, but the 3410 then rejects its code at boot: it is
    # not this scrambled copy, and the example IMEI stays.)
    'nhm2': Product('noki3410/3410f546e.fls', 'e650b8a289b434f2c8260c68e44e70e84e41b4cc',
                    'noki3410/3410 virgin eeprom 005f0000.fls', 'c1cb3a37efc11ea57b96969d2b01ca0f3b0f6bbe',
                    0x370000, 0x8c000, 0x2000, 3, 0x1390, size=0x400000),
    # The 3330 (NHM-6) v4.50E with its own virgin journal sector: version 3,
    # base 3800, 12345 in clear at 0110, as on the 3350. Its 0674 holds
    # d43537dc (12345 for 318/0), but with that IMEI the clock prompt comes
    # later and the lab's clock keys miss it, and no gate has met the fault,
    # so the example IMEI stays.
    'nhm6': Product('noki3330/3330f450e.fls', '7e88caa4963c57ebbd4d919023e38103ff8b528a',
                    'noki3330/3330 virgin eeprom 005f0000.fls', '68481effb39d90a1639e8f261009c66e97d3e668',
                    0x3f0000, 0, 0x10000, 3, 0x3800),
    # The 5210 (NSM-5) v5.40E with its own virgin journal sector: version
    # 301, base 8000, 12345 in clear at 0110; d5313ad9 at 0680 is 12345 for
    # 255/5.
    'nsm5': Product('noki5210/5210_5.40_ppm_e.fls', 'f6c11cb013468c1d5e8550a2903f58ffa467a001',
                    'noki5210/5210 virgin eeprom 007f0000.fls', '6c1ac58c2b7d80301beec1df4a43616cf381d5a5',
                    0x3f0000, 0, 0x10000, 301, 0x8000, '49015420625255', skip_uncommitted=True),
    # The 8290 (NSB-7) has no acquired PMM: nsb7_rom6_storage builds its own
    # journal (version c8, base 8000) from three cold nsb7n6 boots and the
    # checksum/retry fixtures. The code at 0110 stays erased (12345).
    'nsb7': Product('noki8290/8290f522a.fls', '4dacc50f57fe295168a53d3e5855a81acf35ab96',
                    'generated:nsb7_rom6_storage', 'a7f6679df94863a088f4dc686272674ea9eebfd7',
                    0x1d0000, 0, 0x10000, 0xc8, 0x8000, size=0x200000),
    # The 8855 (NSM-4) has no acquired PMM: nsm4_rom6_storage takes the PMM
    # area its own cold boot formats (390000; EEPROM journal at 3e0000,
    # version c9, base 8000) and adds the prefix, calibration and retry
    # fixtures. The code at 0110 stays erased (12345).
    'nsm4': Product('noki8855/8855f518p.fls', '8f740f901f51ea60dcca560de011891eb8026f8a',
                    'generated:nsm4_rom6_storage', '8e22229e73cfda33162b37e4adf085b7640d103c',
                    0x390000, 0x50000, 0x10000, 0xc9, 0x8000, size=0x400000),
    'nsb6': Product('noki8890/8890_12.20_ppmc.fls', 'a214a0d69760ecd8eeca0b9d82f95c94bdfe70ed',
                    'noki8890/8890 virgin eeprom 003d0000.fls', 'cc0924cfd4c0ce796fca157c640fc3183c2b5f2c',
                    0x1d0000, 0, 0x10000, 50, 0x8000),
}


def replace_low_records(product, pmm, records):
    if not isinstance(records, bytes) or len(records) != 0x110:
        raise ValueError('record fixture requires identity, FAID and ten lock slots')

    def journal(image):
        return replay(bytes(image[product.eeprom:product.eeprom + product.sector]), product.length,
                      sector_size=product.sector, version=product.version,
                      skip_uncommitted=product.skip_uncommitted)
    cache, rows, _ = journal(pmm)
    base = {'record': 0x20, 'source': 0x26, 'destination': 0, 'length': product.length}
    if not rows or rows[0] != base:
        raise ValueError('unexpected low-record layout')
    # Later firmware writes into the low area (the 5210's journal rewrites
    # 0014..001f and the 011c sum) must stay inside the records or the sum.
    low_rows = [row for row in rows[1:] if row['destination'] < 0x120]
    if any(not (row['destination'] + row['length'] <= 0x110 or
                (row['destination'] == 0x11c and row['length'] == 4)) for row in low_rows):
        raise ValueError('unexpected low-record layout')
    if (sum(cache[:0x11c]) & 0xffff).to_bytes(4, 'big') != cache[0x11c:0x120]:
        raise ValueError('low-record sum differs from its storage field')
    result = bytearray(pmm)
    at = product.eeprom + 0x26
    payload = slice(at, at + product.length)
    # The acquired 8850 and 8890 base records do not satisfy the envelope
    # rule their other records do; keep those as acquired.
    enveloped = record_checksum(0, result[payload]) == result[product.eeprom + 0x21]
    result[at:at + 0x110] = records
    result[at + 0x11c:at + 0x120] = (sum(result[at:at + 0x11c]) & 0xffff).to_bytes(4, 'big')
    # Rewrite later low-area payloads so the replayed cache carries the same
    # records; the final sum covers the cache as replayed, not the base alone.
    def rewrite(row, payload):
        start = product.eeprom + row['source']
        result[start:start + row['length']] = payload
        header = product.eeprom + row['record']
        # Header low byte: destination+payload checksum, kept valid.
        result[header + 1] = ((row['destination'] >> 8) + (row['destination'] & 0xff) + sum(payload)) & 0xff
    for row in low_rows:
        if row['destination'] < 0x110:
            rewrite(row, records[row['destination']:row['destination'] + row['length']])
    final = bytearray(cache)
    final[:0x110] = records
    total = (sum(final[:0x11c]) & 0xffff).to_bytes(4, 'big')
    for row in low_rows:
        if row['destination'] == 0x11c:
            rewrite(row, total)
    if enveloped:
        result[product.eeprom + 0x21] = record_checksum(0, result[payload])
    after, after_rows, _ = journal(result)
    if (after[:0x110] != records or after[0x11c:0x120] != (sum(after[:0x11c]) & 0xffff).to_bytes(4, 'big') or
            after[0x110:0x11c] != cache[0x110:0x11c] or after[0x120:] != cache[0x120:] or rows != after_rows):
        raise ValueError('record fixture changed unrelated journal semantics')
    return bytes(result)


def make_profile(product, mcu, pmm, drom):
    for name, data, digest in (('MCU', mcu, product.mcu_sha1), ('PMM', pmm, product.pmm_sha1),
                               ('DROM', drom, DROM_SHA1)):
        if hashlib.sha1(data).hexdigest() != digest:
            raise ValueError(f'record fixture requires the pinned {name} input')
    if product is PRODUCTS['nhm3']:
        from tools.noki6250_pmm_check import initial_record_fixture
        pmm = initial_record_fixture(pmm)
    elif product is PRODUCTS['nsm3']:
        from tools.noki8210_pmm_check import base_record_fixture
        pmm = base_record_fixture(pmm)
    # The seed is the flash word just below the PMM; a full-flash MCU image
    # (the 3310's) also covers the PMM area, so cut it there first.
    records = low_records(mcu[:product.flash][-4:], OBSERVED_CHIP, product.imei14,
                          faid_table=drom[0xb74f * 2:0xb755 * 2],
                          identity_table=drom[0xb755 * 2:0xb75b * 2],
                          lock_table=drom[0xb749 * 2:0xb74f * 2])
    return replace_low_records(product, pmm, records)
