// The odd_meter capability (drop steps in odd meter): stock 1.2.1 always runs a
// 16-step bar. The time signature is the low nibble of byte 0x1f of the live
// project header (stock's getter 8d584418).
//
// The profile hooks:
//  - 8d5ab800 (function entry, jump): returns a playback-only copy of the
//    pattern notes with the notes in each bar's dropped steps removed. Later
//    bars keep their stock positions.
//  - 8d5ab82c (function entry, jump): advances the track player's position.
//    A position inside a bar's dropped steps maps to the next bar's step 1, so
//    each bar plays only its first steps and the dropped steps take no time.
//    A position at the pattern end snaps to the stock loop length so stock
//    wraps it to zero.
//  - 8d5ac630, 8d592f8c and L1 11a0ac16/ada0/af46/b05e (calls to 8d586b50):
//    the default sixteenth-note step scale becomes eighth-note timing for 5/4
//    and 12/8, when the track still has stock's default 1/1 scale.
//  - L1 11a0a770 (the pattern-record call inside stock's loop-duration function
//    11a0a740): the returned record carries the effective played length and
//    scale, so the transport and metronome loop duration wraps after the
//    played bars instead of the raw 16-step bars. Both callers of 11a0a740 use
//    it.
//
// No project or pattern bytes are changed; the stock editor and saver keep
// their 16-step bar layout.
#include "odd_meter.hpp"
#include "stock.hpp"

namespace opxy { namespace platform { namespace odd_meter {
namespace {

const u32 kScale = 0x8d586b50;
const u32 kNotes = 0x8d5875c8;
const u32 kRawLength = 0x8d586800;
const u32 kTrackOffset = 0x194;
const u32 kPositionOffset = 0x198;
const u32 kPatternRecord = 0x8d586014;
const u32 kTrigger = 0x8d5ac4d8;

u8 signature() {
    const u32 project = word(kProject);
    if (!project || word(kProject + 4)) return kFourFour;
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

// Stock's 8d5ab82c adds the tick's position delta to the player's position at
// +0x198 and calls 8d5ac4d8(player, position, 1, 1, 0) to trigger notes and
// wrap the loop. Keep stock's position steps but jump over the dropped steps
// of every 16-step bar. The raw loop length is stock's own (8d586800).
u32 advance(u32 player, i32 delta) {
    if (!player) return stock<u32(u32, i32, u32, u32, u32)>(kTrigger)(player, delta, 1, 1, 0);
    i32 next = static_cast<i32>(word(player + kPositionOffset)) + delta;
    const u8 sig = signature();
    const u32 track = byte(player + kTrackOffset);
    if (active(sig) && track < kTracks) {
        next = jump_position(next, sig);
        const i32 loop = static_cast<i32>(stock<u32(u32)>(kRawLength)(track) * kStepUnits);
        if (loop > 0 && next >= loop) next = loop;
    }
    return stock<u32(u32, i32, u32, u32, u32)>(kTrigger)(player, next, 1, 1, 0);
}

}  // namespace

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
    static notes::Container projected;
    if (!project(*source, sig, projected)) return source;
    return &projected;
}

}}}

extern "C" {

// The profile hooks name these symbols without the Blackfin C ABI underscore.
opxy::platform::notes::Container* sdk_odd_meter_clock(void* clock)
    __asm__("sdk_odd_meter_clock");
opxy::u32 sdk_odd_meter_advance(opxy::u32 player, opxy::i32 delta)
    __asm__("sdk_odd_meter_advance");
opxy::u32 sdk_odd_meter_scale(opxy::u32 track)
    __asm__("sdk_odd_meter_scale");
opxy::u32 sdk_odd_meter_record(opxy::u32 track)
    __asm__("sdk_odd_meter_record");

opxy::platform::notes::Container* sdk_odd_meter_clock(void* clock) {
    return opxy::platform::odd_meter::clock(clock);
}

opxy::u32 sdk_odd_meter_advance(opxy::u32 player, opxy::i32 delta) {
    return opxy::platform::odd_meter::advance(player, delta);
}

opxy::u32 sdk_odd_meter_scale(opxy::u32 track) {
    return opxy::platform::odd_meter::scale(track);
}

opxy::u32 sdk_odd_meter_record(opxy::u32 track) {
    return opxy::platform::odd_meter::record(track);
}

}
