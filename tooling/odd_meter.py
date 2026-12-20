"""Drop steps in odd meter (odd_meter capability): profile audit for OS 1.2.1.

The capability links odd_meter.cpp and replaces sequencer reads with an
effective length and a playback-only note projection. Every edit is a hook
owned by the odd_meter service; off, stock bytes stay and no unit is linked.
"""
from .formats import require

SERVICE = 'odd_meter'

SITES = {
    0x8d5ab800: ('083200e80300', 6, 'sdk_odd_meter_clock', False, '0x1e2a58'),
    0x8d5ac4fa: ('fee383d1', 4, 'sdk_odd_meter_length', True, '0x1e3752'),
    0x8d59230a: ('ffe37ba2', 4, 'sdk_odd_meter_length', True, '0x1c9566'),
    0x11a0abe8: ('00de588d00680000', 8, 'sdk_odd_meter_length', True, '0xe278'),
    0x8d5ac630: ('fee390d2', 4, 'sdk_odd_meter_scale', True, '0x1e3888'),
    0x8d592f8c: ('ffe3e29d', 4, 'sdk_odd_meter_scale', True, '0x1ca1e8'),
    0x11a0ac16: ('00de588d506b0000', 8, 'sdk_odd_meter_scale', True, '0xe2a6'),
    0x11a0ada0: ('00de588d506b0000', 8, 'sdk_odd_meter_scale', True, '0xe430'),
    0x11a0af46: ('00de588d506b0000', 8, 'sdk_odd_meter_scale', True, '0xe5d6'),
    0x11a0b05e: ('00de588d506b0000', 8, 'sdk_odd_meter_scale', True, '0xe6ee'),
    0x11a0a770: ('00de588d14600000', 8, 'sdk_odd_meter_record', True, '0xde00'),
}


def check_profile(profile, registry):
    require(profile['services'].get(SERVICE) == [SERVICE], 'Expected the odd_meter service')
    require(registry.get(SERVICE) == dict(build=True), 'odd_meter registry entry differs')
    patches = [p for p in profile['patches'] if p.get('service') == SERVICE]
    require(len(patches) == len(SITES), 'Unexpected odd_meter edit count')
    by_address = {int(p['address'], 16): p for p in patches}
    require(set(by_address) == set(SITES), 'Unexpected odd_meter edit sites')
    for address, (before, length, symbol, call, offset) in SITES.items():
        p = by_address[address]
        require(p['kind'] == 'hook' and p['before'] == before and p['length'] == length and
                p['symbol'] == symbol and p['call'] is call and p['file_offset'] == offset,
                'odd_meter edit differs at %#x' % address)
