#pragma once
#include <opxy/types.hpp>

// The pattern_cc capability: CC 108 to 123 play pattern 1 to 16 on track 1 to 16.
// Stock's control-change handler queues requests on the MIDI task, and the
// controller update pastes them. A value above the track's pattern count is
// ignored, because stock's paste would clamp it to the last pattern instead.
namespace opxy { namespace platform { namespace pattern_cc {

// CC 108 is track 1 and CC 123 is track 16; value 1 is pattern 1 and 16 is
// pattern 16. Stock acts on no CC above 107, so it leaves these alone.
const u32 kFirstCc = 108, kTracks = 16, kPatterns = 16;

// Launch XY settings, stored in user/launchpad.cfg. Launch quantization is in
// 96-per-quarter transport ticks, except off (start at once) and pattern end,
// which waits for the track's current pattern to finish.
enum Quantization {
    kQuantOff = 0, kQuant32, kQuant16, kQuant8, kQuant4, kQuant2, kQuantBar, kQuantPatternEnd,
    kQuantizationChoices
};
inline u32 quantum_ticks(u32 quantization) {
    switch (quantization) {
        case kQuant32: return 12;
        case kQuant16: return 24;
        case kQuant8: return 48;
        case kQuant4: return 96;
        case kQuant2: return 192;
        case kQuantBar: return 384;
        default: return 0;
    }
}
inline bool valid_quantization(u32 quantization) { return quantization < kQuantizationChoices; }
// The next grid line after a tick (strictly after it), or 0 for off or pattern end.
inline u32 next_tick(u32 tick, u32 quantum) {
    if (!quantum) return 0;
    return (tick / quantum + 1u) * quantum;
}

// Keys mode: root pitch class 0..11 (C..B), or brain (12). Scale: chromatic,
// major, minor, or brain (3).
enum Root { kRootBrain = 12, kRootChoices = 13 };
enum Scale { kScaleChromatic = 0, kScaleMajor = 1, kScaleMinor = 2, kScaleBrain = 3, kScaleChoices = 4 };
inline bool valid_root(u32 root) { return root < kRootChoices; }
inline bool valid_scale(u32 scale) { return scale < kScaleChoices; }

// What a message or pad asks for: a track from 0 to 15 and a pattern from 0 to 15.
struct Request {
    u32 track, index;
};

// The request a message makes, or false for one this capability does not take:
// a number outside 108 to 123, value 0, or a value above the 16 patterns.
inline bool request_for(u32 number, u32 value, Request& out) {
    if (number < kFirstCc || number >= kFirstCc + kTracks) return false;
    if (!value || value > kPatterns) return false;
    out.track = number - kFirstCc;
    out.index = value - 1;
    return true;
}

// Whether the track holds the pattern. A value above its count is ignored: the
// paste would not refuse it, it would clamp to the last pattern.
inline bool holds(u32 index, u32 count) { return index < count; }

// Launch XY: on, MIDI notes and CC 108 to 123 launch patterns, quantized by the
// selected division. Off, MIDI behaves as stock. Default on, 1/32 note.
void ensure_settings();
bool enabled();
void set_enabled(bool on);
u32 quantization();
void set_quantization(u32 value);
u32 root_note();
void set_root_note(u32 value);
u32 scale();
void set_scale(u32 value);

// The track's pattern count, or 0 without a loaded project.
u32 pattern_count(u32 track);

// The pattern queued for a track as index + 1, or 0 when none waits.
u32 queued(u32 track);

// Queue creating the next pattern on a track and launching it (MIDI task).
void queue_create(u32 track);

// A control change arrived (MIDI task). Queues a launch and returns at once.
void control_change(u32 number, u32 value);

// One controller update (controller path). Schedules and pastes launches whose
// quantization boundary arrived.
void controller_update(u32 controller);

}}}
