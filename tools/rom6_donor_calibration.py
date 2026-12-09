"""Donor RF and audio tuning for the ROM6 trial products without their own.

The 8290 (NSB-7) and 8855 (NSM-4) have no acquired PMM, so their own-derived
storage carries no factory tuning. With the RF band tables erased the phone
computes C1 -17 on the lab cell and answers pages late or not at all; with the
audio items erased the uplink speech is weak and noisy. Each takes these from
the acquired virgin PMM of a sibling with the same storage layout:

- 8855 from the 5210 (NSM-5, GSM900/1800, the same item table except the
  07xx user records): both band blocks, 018c..0273, at the same offsets;
- 8290 from the 8890 (NSB-6, GSM900/PCS1900): the 8290 keeps one band block
  (016c..01df) where the dual-band layout keeps a second at 01e0, so it takes
  the 8890's first block at the same offsets. With the 8890's second block
  instead, incoming calls connect but the phone never receives its outgoing
  traffic channel (SACCH RXLEV 0, FACCH UA unheard).

Both also take the donor's item groups 02 (audio) and 03 by item ID, each
moved to the target's own offset from its firmware's NV item table. Group 05
(network and band settings) is not taken: the 8890's stops the 8290 on the
traffic channel. Identity, production data, codes and user records stay the
phone's own. These are another phone's measurements, not this one's.
"""
import hashlib
from pathlib import Path

try:
    from tools.make_rom6_record_profile import PRODUCTS
    from tools.nse5_pmm_journal import replay
except ModuleNotFoundError:
    from make_rom6_record_profile import PRODUCTS
    from nse5_pmm_journal import replay

ROOT = Path(__file__).resolve().parent.parent
GROUPS = (0x02, 0x03)


def nv_items(mcu):
    """The firmware's NV item table: ID -> (logical offset, length).

    Entries are big-endian (u32 ID, u16 offset, u16 length), with all-ones
    separators; the table starts with item 1 at offset 0 and item 2 directly
    after it. The longest such run is the table."""
    best = {}
    for at in range(0, len(mcu) - 16, 2):
        if (mcu[at:at+6] != b'\0\0\0\1\0\0' or mcu[at+8:at+12] != b'\0\0\0\2' or
                mcu[at+12:at+14] != mcu[at+6:at+8]):
            continue
        items, row = {}, at
        while row + 8 <= len(mcu):
            entry = mcu[row:row+8]
            row += 8
            if entry == b'\xff' * 8:
                continue
            ident, offset, length = (int.from_bytes(entry[:4], 'big'), int.from_bytes(entry[4:6], 'big'),
                                     int.from_bytes(entry[6:8], 'big'))
            if ident > 0xffff or offset >= 0x8000 or not 0 < length <= 0x8000:
                break
            items[ident] = (offset, length)
        if len(items) > len(best):
            best = items
    if not best:
        raise ValueError('no NV item table in this firmware')
    return best


def donor_cache(key):
    product = PRODUCTS[key]
    pmm = (ROOT / 'roms' / product.pmm).read_bytes()
    if hashlib.sha1(pmm).hexdigest() != product.pmm_sha1:
        raise ValueError(f'donor {key} requires its pinned PMM')
    cache, _, _ = replay(pmm[product.eeprom:product.eeprom + product.sector], product.length,
                         sector_size=product.sector, version=product.version,
                         skip_uncommitted=product.skip_uncommitted)
    return bytes(cache)


# target product: (donor product, RF block source, RF block destination, length)
DONORS = {
    'nsm4': ('nsm5', 0x18c, 0x18c, 0xe8),
    'nsb7': ('nsb6', 0x16c, 0x16c, 0x74),
}
# Pin each plan so a change in donor or table parsing fails loudly.
PLAN_SHA1 = {
    'nsm4': 'b2d565460bb68cb8c8fb30c19aa627a6e4e0e80b',
    'nsb7': '06b58f4cbcb750a918a772a9aeda6cd31e932683',
}


def plan(target):
    """(logical offset, payload) writes for the target's donor tuning."""
    donor, source, destination, length = DONORS[target]
    mine = nv_items((ROOT / 'roms' / PRODUCTS[target].mcu).read_bytes())
    theirs = nv_items((ROOT / 'roms' / PRODUCTS[donor].mcu).read_bytes())
    cache = donor_cache(donor)
    writes = [(destination, cache[source:source + length])]
    for ident in sorted(mine):
        if ident >> 8 not in GROUPS:
            continue
        if ident not in theirs or theirs[ident][1] != mine[ident][1]:
            raise ValueError(f'item {ident:04x} differs between {target} and {donor}')
        payload = cache[theirs[ident][0]:theirs[ident][0] + theirs[ident][1]]
        if payload != b'\xff' * len(payload):
            writes.append((mine[ident][0], payload))
    digest = hashlib.sha1(b''.join(at.to_bytes(2, 'big') + data for at, data in writes)).hexdigest()
    if PLAN_SHA1[target] is not None and digest != PLAN_SHA1[target]:
        raise ValueError(f'{target} donor tuning differs from the pinned plan: {digest}')
    return writes


def chunks(writes, size=0x3c):
    """Split writes to fit one journal record each (6-bit length)."""
    for at, data in writes:
        for start in range(0, len(data), size):
            yield at + start, bytes(data[start:start + size])


if __name__ == '__main__':
    for key in DONORS:
        writes = plan(key)
        print(key, len(writes), hashlib.sha1(b''.join(at.to_bytes(2, 'big') + data for at, data in writes)).hexdigest())
