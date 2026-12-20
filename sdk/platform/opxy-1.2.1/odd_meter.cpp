// The odd_meter capability (drop steps in odd meter): stock 1.2.1's sequencer
// reads a track's pattern notes through 8d5ab800 and its loop length through
// 8d586800. The time signature is the low nibble of byte 0x1f of the live
// project header (stock's getter 8d584418).
//
// The profile hooks:
//  - 8d5ab800 (function entry, jump): returns a playback-only projected note
//    container with dropped steps removed and later bars compressed left.
//  - 8d5ac4fa, 8d59230a and L1 11a0abe8 (calls to 8d586800): the effective
//    length in played steps.
//  - 8d5ac630, 8d592f8c and L1 11a0ac16/ada0/af46/b05e (calls to 8d586b50):
//    the default sixth-note step scale becomes eighth-note timing for 5/4 and
//    12/8, when the track still has stock's default 1/1 scale.
//  - L1 11a0a770 (the pattern-record call inside stock's loop-duration function
//    11a0a740): the returned record carries the effective length and scale, so
//    the transport and metronome loop duration wraps after the played bars
//    instead of the raw 16-step bars. Both callers of 11a0a740 use it.
//
// No project or pattern bytes are changed; the stock editor and saver keep
// their 16-step bar layout.
#include "odd_meter.hpp"
#include "stock.hpp"

namespace opxy { namespace platform { namespace odd_meter {
namespace {

const u32 kLength = 0x8d586800;
const u32 kScale = 0x8d586b50;
const u32 kNotes = 0x8d5875c8;
const u32 kTrackOffset = 0x194;
const u32 kPatternRecord = 0x8d586014;

u8 signature() {
    const u32 project = word(kProject);
    if (!project || word(kProject + 4)) return 0;
    return static_cast<u8>(byte(project + kTimeSignatureOffset) & kTimeSignatureMask);
}

// Stock's loop-duration calculation 11a0a740 calls 8d586014 for each track's
// pattern record and reads its length byte (+0) and scale byte (+8). Return a
// copy with those two bytes made effective for the project's time signature;
// the stock duration formula and mode handling then stay unchanged.
u32 record(u32 track) {
    const u32 original = stock<u32(u32)>(kPatternRecord)(track);
    const u8 sig = signature();
    if (!original || !active(sig) || track >= kTracks) return original;
    static u8 copy[kTracks][16];
    for (u32 i = 0; i < 16; ++i) copy[track][i] = static_cast<u8>(byte(original + i));
    copy[track][0] = static_cast<u8>(effective_length(byte(original), sig));
    copy[track][8] = effective_scale(static_cast<u8>(byte(original + 8)), sig);
    return static_cast<u32>(reinterpret_cast<Address>(copy[track]));
}

}  // namespace

u32 length(u32 track) {
    const u32 original = stock<u32(u32)>(kLength)(track);
    return effective_length(original, signature());
}

u32 scale(u32 track) {
    const u8 original = static_cast<u8>(stock<u32(u32)>(kScale)(track));
    return effective_scale(original, signature());
}

notes::Container* clock(void* track_clock) {
    const u32 address = static_cast<u32>(reinterpret_cast<Address>(track_clock));
    const u32 track = byte(address + kTrackOffset);
    auto* source = stock<notes::Container*(u32, u32)>(kNotes)(track, 0);
    if (!source) return source;
    const u8 sig = signature();
    if (!active(sig) || track >= kTracks) return source;
    static notes::Container projected[kTracks];
    if (!project(*source, sig, projected[track])) return source;
    return &projected[track];
}

}}}

extern "C" {

// The profile hooks name these symbols without the Blackfin C ABI underscore.
opxy::platform::notes::Container* sdk_odd_meter_clock(void* clock)
    __asm__("sdk_odd_meter_clock");
opxy::u32 sdk_odd_meter_length(opxy::u32 track)
    __asm__("sdk_odd_meter_length");
opxy::u32 sdk_odd_meter_scale(opxy::u32 track)
    __asm__("sdk_odd_meter_scale");
opxy::u32 sdk_odd_meter_record(opxy::u32 track)
    __asm__("sdk_odd_meter_record");

opxy::platform::notes::Container* sdk_odd_meter_clock(void* clock) {
    return opxy::platform::odd_meter::clock(clock);
}

opxy::u32 sdk_odd_meter_length(opxy::u32 track) {
    return opxy::platform::odd_meter::length(track);
}

opxy::u32 sdk_odd_meter_scale(opxy::u32 track) {
    return opxy::platform::odd_meter::scale(track);
}

opxy::u32 sdk_odd_meter_record(opxy::u32 track) {
    return opxy::platform::odd_meter::record(track);
}

}
