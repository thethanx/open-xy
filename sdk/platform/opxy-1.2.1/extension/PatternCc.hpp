#pragma once
#include <opxy/core/Types.hpp>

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

// Keys mode: root pitch class 0..11 (C..B). Scale: chromatic, major, minor,
// the Brain mode names (dorian, phrygian, lydian, mixolydian, locrian), or
// custom. Custom keeps a saved 12-note mask relative to the root. Brain is
// one separate setting that replaces both root and scale. Value 3 was the old
// saved Brain scale and is migrated to the Brain setting.
enum Root { kRootChoices = 12 };
enum Scale {
    kScaleChromatic = 0, kScaleMajor = 1, kScaleMinor = 2, kScaleBrain = 3,
    kScaleDorian = 4, kScalePhrygian = 5, kScaleLydian = 6, kScaleMixo = 7,
    kScaleLocrian = 8, kScaleCustom = 9, kScaleChoices = 10
};
inline bool valid_root(u32 root) { return root < kRootChoices; }
inline bool valid_scale(u32 scale) { return scale < kScaleChoices && scale != kScaleBrain; }
const u32 kScaleCustomAll = 0x0fffu;
// Pitch-class mask relative to the root (bit 0 = root), or 0 for chromatic,
// brain and custom (brain resolves from the stock triple; custom uses its own
// saved mask).
inline u32 scale_mask(u32 scale) {
    switch (scale) {
        case kScaleMajor: return 0x0ab5u;
        case kScaleMinor: return 0x05adu;
        case kScaleDorian: return 0x06adu;
        case kScalePhrygian: return 0x05abu;
        case kScaleLydian: return 0x0ad5u;
        case kScaleMixo: return 0x06b5u;
        case kScaleLocrian: return 0x056bu;
        default: return 0;
    }
}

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

// A track's saved scene pattern index after deleting one pattern from a track
// that held `stored` patterns. Patterns after the deleted slot shift down one;
// a reference to the deleted slot follows the next pattern, or the last
// remaining pattern when the deleted slot was last. stored 1 keeps the slot.
inline u32 pattern_after_delete(u32 pattern, u32 deleted, u32 stored) {
    if (stored <= 1 || deleted >= stored) return pattern;
    const u32 remaining = stored - 1;
    if (pattern > deleted && pattern < stored) return pattern - 1;
    if (pattern == deleted) return deleted < remaining ? deleted : remaining - 1;
    if (pattern >= stored) return remaining - 1;
    return pattern;
}

// Pattern length is stored in steps at the record's first byte, 16 steps per
// bar. Bars are 1 to 8.
const u32 kPatternBars = 8, kPatternStepsPerBar = 16;
inline bool valid_pattern_bars(u32 bars) { return bars >= 1 && bars <= kPatternBars; }
inline u32 pattern_length_steps(u32 bars) { return bars * kPatternStepsPerBar; }

// Scene mode order: descending starts scene 1 at the top-left (default), and
// ascending starts scene 1 at the bottom-left. Saved in user/launchpad.cfg.
enum SceneOrder { kSceneDescending = 0, kSceneAscending = 1, kSceneOrderChoices = 2 };
inline bool valid_scene_order(u32 value) { return value < kSceneOrderChoices; }

// Legacy instrument Keys layout values, kept for compatibility. Keys mode
// always starts on the keys page (hybrid 6x6 grid); expanded view only appears
// after pressing Keys a second time while in Keys mode on an instrument track.
enum KeyMode { kKeyModeExpanded = 0, kKeyModeKeysPage = 1, kKeyModeChoices = 2 };
inline bool valid_key_mode(u32 value) { return value < kKeyModeChoices; }
// The saved Keys layout value is legacy and never selects expanded view: every
// config version loads on the keys page.
inline u8 saved_key_mode(u32, u8) {
    return kKeyModeKeysPage;
}
// A project companion's open-xy.launchpad key/scale (version 1): a root
// 0..11, a scale without the old Brain value, Brain on/off, and a custom mask
// with the root bit on.
inline bool valid_project_key_scale(u32 root, u32 scale, u32 brain, u32 mask) {
    return valid_root(root) && valid_scale(scale) && brain <= 1u &&
           mask <= kScaleCustomAll && (mask & 1u);
}

// Launch XY: on, MIDI notes and CC 108 to 123 launch patterns, quantized by the
// selected division. Scene selection has its own launch quantization. Off, MIDI
// behaves as stock. Default on, 1/32 note for both.
void ensure_settings();
bool enabled();
void set_enabled(bool on);
u32 quantization();
void set_quantization(u32 value);
// Length in bars (1..8) that a newly created pattern starts with.
u32 new_pattern_length();
void set_new_pattern_length(u32 bars);
// Legacy default Keys layout API: always returns the keys page; the setter
// does nothing.
u32 default_key_mode();
void set_default_key_mode(u32 value);
u32 scene_quantization();
void set_scene_quantization(u32 value);
u32 root_note();
void set_root_note(u32 value);
u32 scale();
void set_scale(u32 value);
// Custom scale: a 12-bit mask relative to the root, with bit 0 (root) always
// kept on. The default is all 12 notes.
u32 custom_mask();
void set_custom_mask(u32 value);
// Select the custom scale with a root and relative mask in one save.
void set_custom_key(u32 root, u32 mask);
bool brain();
void set_brain(bool on);
u32 scene_order();
void set_scene_order(u32 value);
// Per-project key and scale: reset copies the saved config defaults into the
// live settings; set changes them without rewriting user/launchpad.cfg.
void project_defaults();
u32 project_state(u32* out);
void project_set(u32 root, u32 scale, u32 brain, u32 mask);

// The track's pattern count, or 0 without a loaded project.
u32 pattern_count(u32 track);

// A pattern's length in bars (1..8), or 0 for an invalid track or pattern.
u32 pattern_bars(u32 track, u32 pattern);

// Whether an existing pattern holds no notes.
bool pattern_empty(u32 track, u32 pattern);

// The active bar (1..8) of the track's current pattern while playing, or 0
// while stopped or unavailable.
u32 pattern_playing_bar(u32 track);

// The pattern queued for a track as index + 1, or 0 when none waits.
u32 queued(u32 track);

// The scene queued to launch as index + 1, or 0 when none waits.
u32 queued_scene();

// Queue creating the next pattern on a track and launching it (MIDI task).
void queue_create(u32 track);

// Queue setting one pattern's length in bars, 1 to 8 (MIDI task).
void queue_length(u32 track, u32 pattern, u32 bars);

// Queue copying a pattern into an existing empty slot or the next slot.
void queue_copy(u32 track, u32 source, u32 target);

// Queue deleting a pattern. Later patterns on the track shift down, the count
// drops by one, and saved scene slots follow the same shift. The last pattern
// on a track is emptied instead of removed so a track always holds one.
void queue_delete(u32 track, u32 pattern);

// A control change arrived (MIDI task). Queues a launch and returns at once.
void control_change(u32 number, u32 value);

// A scene pad was pressed (MIDI task). Queues selecting that scene; the
// controller update applies the scene launch quantization.
void queue_scene(u32 scene);

// One controller update (controller path). Schedules and pastes launches and
// scene selections whose quantization boundary arrived.
void controller_update(u32 controller);

}}}
