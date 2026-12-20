// Drop steps in odd meter (odd_meter capability): the project's time signature
// selects how many of stock's 16 steps a bar plays. The playback position jumps
// from the last played step of a bar to the next bar's step 1, so every bar
// plays its first steps in stock's 16-step layout. Notes in the dropped steps
// are removed from a playback-only copy; notes in later bars keep their stock
// positions.
#pragma once
#include <opxy/types.hpp>
#include "note_container.hpp"

namespace opxy { namespace platform { namespace odd_meter {

// The live project header (the same project the scene byte and patterns are
// read from in pattern_cc.cpp). Stock's getter 8d584418 reads byte +0x1f and
// keeps its low nibble: the time signature enum 0..5. The serialized .xy image
// has this byte at +0x1c; the live header is three bytes longer.
const u32 kProject = 0x840a0524;
const u32 kTimeSignatureOffset = 0x1f;
const u8 kTimeSignatureMask = 0x0f;

// Stock 1.2.1 live time signature enum in the project header low nibble.
enum Signature : u8 {
    kThreeFour = 0,
    kFourFour = 1,
    kFiveFour = 2,
    kSixEight = 3,
    kSevenEight = 4,
    kTwelveEight = 5,
};

const u32 kStepsPerBar = 16;
const u32 kStepTicks = 480;
const u32 kBarTicks = kStepsPerBar * kStepTicks;
const u32 kTracks = 16;

// Stock's player position (8d5ab82c/8d5ac4d8) counts 1680 fixed-point units per
// tick, so one 16-step bar is 16 * 480 * 1680 units.
const u32 kPositionUnitsPerTick = 1680;
const u32 kStepUnits = kStepTicks * kPositionUnitsPerTick;

// Track scale indices in stock's 1.2.1 table at 0x840a36e0: 3 is 1/1 (a
// sixteenth-note step), 5 is 1/2 (an eighth-note step).
const u8 kScaleOne = 3;
const u8 kScaleHalf = 5;

// Steps played in one bar for a time signature. 4/4 and every unknown value
// keep stock's 16 steps.
inline u32 bar_steps(u8 signature) {
    switch (signature) {
        case kThreeFour: return 12;
        case kFourFour: return 16;
        case kFiveFour: return 10;
        case kSixEight: return 12;
        case kSevenEight: return 14;
        case kTwelveEight: return 12;
        default: return 16;
    }
}

inline bool active(u8 signature) { return bar_steps(signature) != kStepsPerBar; }

// A pattern length in stock steps becomes its played length. Complete bars
// are compressed to bar_steps each; a shorter final bar is kept up to
// bar_steps.
inline u32 effective_length(u32 original, u8 signature) {
    const u32 steps = bar_steps(signature);
    if (steps == kStepsPerBar || !original) return original;
    const u32 bars = original / kStepsPerBar;
    u32 remainder = original % kStepsPerBar;
    if (remainder > steps) remainder = steps;
    return bars * steps + remainder;
}

// 5/4 (10 eighth-note steps) and 12/8 (12 eighth-note steps) need a half-speed
// track scale so the shortened bar still lasts the meter's full duration.
// Leave any non-default scale the user chose alone; 3/4, 6/8 and 7/8 keep
// stock's sixteenth-note steps.
inline u8 effective_scale(u8 original, u8 signature) {
    if ((signature == kFiveFour || signature == kTwelveEight) && original == kScaleOne)
        return kScaleHalf;
    return original;
}


// Map a player position (in fixed units, from 0) that lies in a bar's dropped
// steps to the next bar's step 1 plus the same overrun. Positions in a bar's
// played steps are unchanged.
inline i32 jump_position(i32 position, u8 signature) {
    const u32 steps = bar_steps(signature);
    if (!active(signature) || position < 0) return position;
    const i32 bar = static_cast<i32>(kStepsPerBar * kStepUnits);
    i32 offset = position;
    while (offset >= bar) offset -= bar;
    if (offset >= static_cast<i32>(steps * kStepUnits))
        return position + static_cast<i32>((kStepsPerBar - steps) * kStepUnits);
    return position;
}

// Playback-only copy of a pattern's notes with the notes in each bar's
// dropped steps removed. Note positions, lengths, payload bytes and stock's
// linked slot order are unchanged: the playback position jumps over the
// dropped steps, so every later bar starts at its own stock step 1.
inline bool project(const notes::Container& source, u8 signature, notes::Container& destination) {
    const u32 steps = bar_steps(signature);
    if (!active(signature)) return false;
    bool used[notes::capacity];
    if (!notes::valid(source, used)) return false;
    const i32 bar_ticks = static_cast<i32>(kBarTicks);
    const i32 played_ticks = static_cast<i32>(steps * kStepTicks);
    const i32 max_ticks = static_cast<i32>(8u * kStepsPerBar * kStepTicks);
    u32 count = 0;
    for (i32 id = source.head; id != -1; id = source.slots[id].next) {
        const notes::Note& in = source.slots[id].note;
        if (in.position < 0 || in.position >= max_ticks) continue;
        const i32 step = in.position % bar_ticks;
        if (step >= played_ticks) continue;  // dropped step
        destination.slots[count].note = in;
        ++count;
    }
    for (u32 i = 0; i < count; ++i) {
        destination.slots[i].previous = i ? static_cast<i16>(i - 1) : -1;
        destination.slots[i].next = i + 1 < count ? static_cast<i16>(i + 1) : -1;
    }
    for (u32 i = count; i < notes::capacity; ++i) {
        destination.slots[i].previous = -1;
        destination.slots[i].next = i + 1 < notes::capacity ? static_cast<i16>(i + 1) : -1;
    }
    destination.head = count ? 0 : -1;
    destination.tail = count ? static_cast<i16>(count - 1) : -1;
    destination.free = count < notes::capacity ? static_cast<i16>(count) : -1;
    destination.count = static_cast<i16>(count);
    return true;
}

}}}
