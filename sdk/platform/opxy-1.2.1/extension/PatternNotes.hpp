#pragma once
#include <opxy/core/Types.hpp>
#include <opxy/extension/PatternNotes.hpp>
#include "PatternCc.hpp"
// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes).
// A pad note names one track and pattern: column c is track c + 1 in the
// current bank, row r (top first) is pattern r + 1 on the current page.
// Pattern view: Up/Down (CC 91/92) select pages 1..8 or 9..16; Left/Right
// (CC 93/94) select track banks 1..8 or 9..16; top four right-column buttons
// (CC 89, 79, 69, 59) arm and confirm the active pattern's length: the first
// tap makes only the target bar pulse red (bars 1 to 4, or bars 5 to 8 when the
// Shift pad, the red bottom button CC 19, is held at that tap) and a second
// tap on the same pulsing button confirms it; fifth and sixth (CC 49/39) are FX
// I/II send buttons; seventh (CC 29) is the amber mixer button. Pressing a
// send or mixer button in Pattern view shows its temporary fader page on every
// track column at once; a release without a fader change latches the page with
// persistent values, while changing a value while held previews live and
// restores the saved live values on release. In Keys mode the right column
// keeps these controls for the active track: bar buttons arm and confirm its
// current pattern length, and Send 1, Send 2 and Mixer switch grid column 8 to
// that fader for the active track (tap the same button to close, another to
// switch; hold to preview live and restore the previous value and view on
// release); Expanded view and loopview have no column 8 fader view, so Send 1,
// Send 2 and Mixer do nothing there while the bars and Shift pad still work. Empty
// existing patterns are dim white; with Shift held, only the next pattern pad
// is red, and tapping it creates and launches the next pattern. Scene mode
// (CC 96, green) shows all 64 scenes; only used scenes are lit (a queued scene
// pulses), and holding Scene while tapping an empty scene or Session saves the
// active scene there or to the next empty scene; releasing Scene after a save
// returns to Pattern view. Holding Scene 0.4 s in Scene mode shows used scenes
// red and pulsing; a pad press deletes that scene, and pressing Scene again or
// another mode button leaves delete view. Holding Session 0.4 s in Pattern
// view enters Pattern delete view; holding a pattern pad 0.4 s and releasing
// it deletes that pattern. Releasing
// Session in Pattern view opens Performance mode, and from Performance or any
// other mode opens Pattern view. Keys mode (CC 97) follows the XY's selected
// (active) track across tracks 1 to 16 and maps an isomorphic grid, with
// per-track octave; on a drum track the 6x4 sample box plays the 24 drum
// samples, the dim amber Clear notes and Clear parameters pads sit at column 7
// rows 5 and 6, the red Undo pad sits above them at row 4 (long press 0.4 s
// and release to undo the last recorded playing), the two green velocity
// modifiers sit at column 7 rows 7 and 8 (hold one while you hit a drum pad to
// raise or lower the hit velocity by 48 from the drum velocity level), and
// holding the Shift pad while you hit a drum pad toggles that pad's mute; the
// top corner switches with Left/Right between the 2x4 arpeggiator controls
// (default) and the filter page (7 selectors in row 1 and a 7-pad horizontal
// fader in row 2 for the selected target), while column 8 shows the active
// column 8 view: pattern launch by default, then velocity, track volume and
// the FX I/II sends chosen with Shift+Left/Right, Send 1/Send 2/Mixer taps, or
// a held Send/Mixer preview. In column 8 pattern views the Shift pad gates the
// next-pattern create pad. On an instrument track Keys mode always starts on
// the keys page: a 6x6 isomorphic grid, the same top-corner Arp and Filter
// pages at the top-left, the same Clear pads, pitch bend pads in column 7 rows
// 7 and 8 and the same column 8 views. Pressing Keys again while in Keys mode
// toggles to expanded view, which shows only the 8x8 isomorphic grid; leaving
// Keys mode returns to the keys page. Expanded view and loopview ignore
// Left/Right. User (CC 98) selects settings: root, scale, Brain, custom scale,
// launch quantization, new pattern length, scene launch quantization and scene
// order. A mute affects the whole
// track and
// survives pattern changes; the column shows red. With Launch XY off, controls
// pass to stock except User can still open settings to enable Launch XY.
namespace opxy { namespace platform { namespace pattern_notes {

const u32 kPages = 2, kRowsPerPage = 8;
const u32 kPads = 64;

// The Launchpad Mini MK3 top buttons in Programmer mode.
const u32 kArrowUp = 91, kArrowDown = 92, kArrowLeft = 93, kArrowRight = 94,
          kSession = 95, kScene = 96, kKeys = 97, kUser = 98;
// The right column CCs: 89 (top) to 19 (bottom), step 10.
const u32 kTrackTopCc = 89, kTrackBottomCc = 19, kTrackStep = 10;
// Keys mode follows the XY's selected track across all 16 tracks.
const u32 kKeysTracks = pattern_cc::kTracks;
// Right column in Pattern view and Keys mode: top four arm and confirm the
// active track's pattern length (first tap arms bars 1 to 4, or bars 5 to 8
// with the Shift pad held; only the target pad pulses red; the second tap on
// the same pulsing button confirms), fifth/sixth send faders, seventh mixer
// faders, bottom red (19) generic Shift pad. In Keys mode Send 1/Send 2/Mixer
// turn column 8 into the active track's fader instead of showing all track
// columns.
const u32 kPatternShiftPadCc = 19, kPatternMixerCc = 29, kPatternSend1Cc = 49,
          kPatternSend2Cc = 39, kPatternLengthBars = 4;
const u32 kPatternSend1Param = 22, kPatternSend2Param = 23,
          kPatternSendModeOff = 0, kPatternSendModeFx1 = 1,
          kPatternSendModeFx2 = 2, kPatternSendModeVolume = 3,
          kPatternSendLevels = 8;
// While the mixer faders are open, row_up 0 is a mute pad (dim red unmuted,
// bright red muted). Rows 1 to 7 are seven equal linear Q31 steps to maximum;
// stock's default volume maps to row_up 5 (third from the top).
const u32 kPatternVolumeParam = 41, kPatternVolumeRowMute = 0;
const u32 kPatternVolumeLevels = 8;
const u32 kButtonHoldUs = 400000u;  // 0.4 s hold threshold
inline u32 fader_mode_for_cc(u32 number) {
    if (number == kPatternMixerCc) return kPatternSendModeVolume;
    if (number == kPatternSend1Cc) return kPatternSendModeFx1;
    if (number == kPatternSend2Cc) return kPatternSendModeFx2;
    return kPatternSendModeOff;
}
inline u32 session_release_mode(u32 current) {
    return current == opxy::pattern_notes::kModePatterns
        ? opxy::pattern_notes::kModePerformance
        : opxy::pattern_notes::kModePatterns;
}
// A tap on a fader button toggles its latched page: the same button closes it,
// and another button switches to its own page.
inline u32 fader_toggle_after(u32 current, u32 number) {
    const u32 mode = fader_mode_for_cc(number);
    if (!mode) return current;
    return current == mode ? kPatternSendModeOff : mode;
}
inline bool fader_restore_allowed(u32 current_project, u32 current_generation,
                                   u32 saved_project, u32 saved_generation) {
    return current_project && current_project == saved_project &&
           current_generation == saved_generation;
}
// The eight fader rows from bottom (0, off) to top (7, 100%) in stock's Q31
// track-parameter units.
inline i32 pattern_send_level_word(u32 level) {
    static const i32 words[kPatternSendLevels] = {
        0x00000000, 0x12492492, 0x24924924, 0x36db6db6,
        0x49249249, 0x5b6db6db, 0x6db6db6d, 0x7fffffff
    };
    return words[level < kPatternSendLevels ? level : kPatternSendLevels - 1];
}
inline u32 pattern_send_fader_row(u32 value) {
    if (value > 0x7fffffffu) value = 0x7fffffffu;
    u32 best = 0, best_delta = 0xffffffffu;
    for (u32 level = 0; level < kPatternSendLevels; ++level) {
        const u32 word = static_cast<u32>(pattern_send_level_word(level));
        const u32 delta = word > value ? word - value : value - word;
        if (delta < best_delta) { best = level; best_delta = delta; }
    }
    return best;
}
// Stock's track volume is a linear Q31 gain: its CC 7 handler maps 0..127 to
// 0..0x7fffffff linearly (16909320 * value + (value >> 4)). Use the same
// linear steps from the bottom mute row (0) to the top maximum (0x7fffffff).
inline i32 pattern_volume_level_word(u32 row_up) {
    if (!row_up) return 0;
    if (row_up >= kPatternVolumeLevels - 1u) return 0x7fffffff;
    // floor(row_up * 0x7fffffff / 7) with 32-bit arithmetic only: the macOS
    // toolchain has no 64-bit division runtime. 0x7fffffff = 7 * 306783378 + 1
    // and row_up is 1..6, so the fractional part never carries.
    return static_cast<i32>(row_up * 306783378u);
}
inline u32 pattern_volume_fader_row(u32 value) {
    if (value > 0x7fffffffu) value = 0x7fffffffu;
    u32 best = 1, best_delta = 0xffffffffu;
    for (u32 row_up = 1; row_up < kPatternVolumeLevels; ++row_up) {
        const u32 word = static_cast<u32>(pattern_volume_level_word(row_up));
        const u32 delta = word > value ? word - value : value - word;
        if (delta < best_delta) { best = row_up; best_delta = delta; }
    }
    return best;
}
inline bool pattern_length_bar(u32 number, u32& bars) {
    if (number > kTrackTopCc || (kTrackTopCc - number) % kTrackStep) return false;
    const u32 index = (kTrackTopCc - number) / kTrackStep;
    if (index >= kPatternLengthBars) return false;
    bars = index + 1;
    return true;
}
const u32 kTrackBanks = 2, kTracksPerBank = 8;

using opxy::pattern_notes::kKeysCornerBars;
using opxy::pattern_notes::kKeysCornerArp;
using opxy::pattern_notes::kKeysCornerFilter;
using opxy::pattern_notes::kKeysCornerNone;
using opxy::pattern_notes::kModePatterns;
using opxy::pattern_notes::kModeKeys;
using opxy::pattern_notes::kModeScenes;
using opxy::pattern_notes::kModeSettings;
using opxy::pattern_notes::kModePerformance;
using opxy::pattern_notes::kLedWhiteKey;
using opxy::pattern_notes::kLedBlackKey;
using opxy::pattern_notes::kLedCustomEdit;
using opxy::pattern_notes::kLedCustomOff;
using opxy::pattern_notes::kLedScale;
using opxy::pattern_notes::kLedQuant;
using opxy::pattern_notes::kLedBrain;
using opxy::pattern_notes::kLedOutOfScale;
using opxy::pattern_notes::kLedKeyMode;
using opxy::pattern_notes::kLedSceneCurrent;
using opxy::pattern_notes::kLedSceneUsed;
using opxy::pattern_notes::kLedSceneOrder;
using opxy::pattern_notes::kLedSceneQuant;
using opxy::pattern_notes::kLedSceneDelete;
using opxy::pattern_notes::kLedSceneQueued;
using opxy::pattern_notes::kLedPitchBendUp;
using opxy::pattern_notes::kLedPitchBendDown;
using opxy::pattern_notes::kLedPatternBar;
using opxy::pattern_notes::kLedDrumMute;
using opxy::pattern_notes::kLedClear;
using opxy::pattern_notes::kLedUndo;
using opxy::pattern_notes::kLedPerformancePercussion;
using opxy::pattern_notes::kLedNewPatternLength;
using opxy::pattern_notes::kLedArpToggle;
using opxy::pattern_notes::kLedArpOption;
using opxy::pattern_notes::kKeysColumn8Patterns1;
using opxy::pattern_notes::kKeysColumn8Patterns2;
using opxy::pattern_notes::kKeysColumn8Velocity;
using opxy::pattern_notes::kKeysColumn8Volume;
using opxy::pattern_notes::kKeysColumn8Send1;
using opxy::pattern_notes::kKeysColumn8Send2;
using opxy::pattern_notes::kKeysColumn8None;
using opxy::pattern_notes::kLedLoopview;
using opxy::pattern_notes::kLoopviewRoleShift;
using opxy::pattern_notes::kLoopviewRoleMask;
using opxy::pattern_notes::kLoopviewRoleSendFx1;
using opxy::pattern_notes::kLoopviewRoleSendFx2;
using opxy::pattern_notes::kLoopviewRoleCutoff;
using opxy::pattern_notes::kLoopviewRoleResonance;
using opxy::pattern_notes::kLoopviewRoleFilterOn;
using opxy::pattern_notes::kLoopviewRoleFilterChoice;
using opxy::pattern_notes::kLoopviewRoleLoopMute;
using opxy::pattern_notes::kLoopviewRoleFilterEnvelope;
using opxy::pattern_notes::kLoopviewRoleFilterKey;
using opxy::pattern_notes::kLoopviewMark;
using opxy::pattern_notes::kSceneUiScenes;
const u32 kModes = 5;

// Scene mode pad -> scene index (0..63). Order 0 (descending, default) starts
// scene 1 at the top-left and runs left to right, row by row, to scene 64 at
// the bottom-right. Order 1 (ascending) starts scene 1 at the bottom-left and
// ends at the top-right. row_up 0 is the bottom row.
inline bool scene_for_pad(u32 column, u32 row_up, u32 order, u32& scene) {
    if (column >= 8 || row_up >= 8 || order > 1) return false;
    const u32 row = order ? row_up : 7u - row_up;
    scene = row * 8u + column;
    return true;
}
// Pad state for a scene slot: 0 when unused, so an empty scene stays dark;
// otherwise bit 0 is set, with bit 16 for the current and bit 17 for used.
inline u32 scene_led_state(bool current, bool used) {
    if (!used) return 0;
    return 1u | kLedSceneUsed | (current ? kLedSceneCurrent : 0u);
}
// Keys mode has one octave per track. Track 3 (index 2) starts one octave down,
// where stock usually puts a bass track; every other track starts at 0.
const i32 kOctaveMin = -4, kOctaveMax = 6;
const u32 kDefaultOctaveTrack = 2;
inline i32 default_key_octave(u32 track) {
    return track == kDefaultOctaveTrack ? -1 : 0;
}

inline bool grid_cell(u32 note, u32& column, u32& row_up) {
    const u32 tens = note / 10, units = note % 10;
    if (tens < 1 || tens > 8 || units < 1 || units > 8) return false;
    row_up = tens - 1;
    column = units - 1;
    return true;
}
inline bool request_for_bank(u32 note, u32 page, u32 bank, u32& track, u32& pattern) {
    u32 column, row_up;
    if (!grid_cell(note, column, row_up) || page >= kPages || bank >= kTrackBanks) return false;
    track = bank * kTracksPerBank + column;
    pattern = page * kRowsPerPage + (7 - row_up);
    return true;
}
inline bool request_for(u32 note, u32 page, u32& track, u32& pattern) {
    return request_for_bank(note, page, 0, track, pattern);
}
inline u32 page_after(u32 number, u32 value, u32 current) {
    if (!value) return current;
    if (number == kArrowUp) return 0;
    if (number == kArrowDown) return 1;
    return current;
}
inline u32 bank_after(u32 number, u32 value, u32 current) {
    if (!value) return current;
    if (number == kArrowLeft) return 0;
    if (number == kArrowRight) return 1;
    return current;
}
inline u32 mode_after(u32 number, u32 value, u32 current) {
    if (!value) return current;
    // Session switches on its release, not on its press, so a hold can enter
    // the Pattern delete view.
    if (number == kScene) return kModeScenes;
    if (number == kKeys) return kModeKeys;
    if (number == kUser) return kModeSettings;
    return current;
}
inline bool right_column_cc(u32 number) {
    return number >= kTrackBottomCc && number <= kTrackTopCc &&
           (number - kTrackBottomCc) % kTrackStep == 0;
}
inline bool launchpad_cc(u32 number) {
    return right_column_cc(number) || (number >= kArrowUp && number <= kUser);
}
inline i32 octave_after(u32 number, u32 value, i32 current) {
    if (!value) return current;
    if (number == kArrowUp) return current < kOctaveMax ? current + 1 : current;
    if (number == kArrowDown) return current > kOctaveMin ? current - 1 : current;
    return current;
}

// The 12-bit pitch-class sets of stock's two Brain families. A triad-family
// scale can be rotated to any member note; Brain stores the parent root and
// the key as two words, so the seven notes come from the family set.
const u32 kBrainMajorMask = 0x0ab5u, kBrainMinorMask = 0x0b35u;

const u32 kSettingsBrainColumn = 7, kSettingsBrainRow = 7;
// The bottom three rows are four 2x3 page-setting groups. Group 0 (columns 0
// and 1) holds the current page settings; the other three groups stay free for
// future page settings. Group 0 holds launch quantization (row 6 column 1,
// row_up 2 column 0), new pattern length next to it (row 6 column 2), scene
// launch quantization in row 6 column 4 and scene order next to it in row 6
// column 5. The old default Keys layout pad at row 6 column 7 is removed.
const u32 kSettingsGroupColumns = 2, kSettingsGroupRows = 3, kSettingsGroups = 4;
const u32 kSettingsLaunchQuantColumn = 0, kSettingsLaunchQuantRow = 2;
const u32 kSettingsNewPatternLengthColumn = 1, kSettingsNewPatternLengthRow = 2;
const u32 kSettingsSceneQuantColumn = 3, kSettingsSceneQuantRow = 2;
const u32 kSettingsSceneOrderColumn = 4, kSettingsSceneOrderRow = 2;
inline bool settings_root_cell(u32 column, u32 row_up, u32& pitch) {
    if (row_up == 6 && column < 7) {
        static const u8 white[7] = {0, 2, 4, 5, 7, 9, 11};
        pitch = white[column];
        return true;
    }
    if (row_up == 7) {
        if (column == 0) pitch = 1;
        else if (column == 1) pitch = 3;
        else if (column == 3) pitch = 6;
        else if (column == 4) pitch = 8;
        else if (column == 5) pitch = 10;
        else return false;
        return true;
    }
    return false;
}
inline bool settings_brain_cell(u32 column, u32 row_up) {
    return column == kSettingsBrainColumn && row_up == kSettingsBrainRow;
}
// Custom scale pad below Brain: column 7, row_up 6 (row 2, column 8).
inline bool settings_custom_cell(u32 column, u32 row_up) {
    return column == 7 && row_up == 6;
}
inline bool settings_scale_cell(u32 column, u32 row_up, u32& scale) {
    if (row_up != 5 || column >= 8) return false;
    static const u8 modes[8] = {
        pattern_cc::kScaleChromatic, pattern_cc::kScaleMajor, pattern_cc::kScaleDorian,
        pattern_cc::kScalePhrygian, pattern_cc::kScaleLydian, pattern_cc::kScaleMixo,
        pattern_cc::kScaleMinor, pattern_cc::kScaleLocrian
    };
    scale = modes[column];
    return true;
}
inline bool settings_quant_cell(u32 column, u32 row_up) {
    return column == kSettingsLaunchQuantColumn && row_up == kSettingsLaunchQuantRow;
}
inline bool settings_new_pattern_length_cell(u32 column, u32 row_up) {
    return column == kSettingsNewPatternLengthColumn &&
           row_up == kSettingsNewPatternLengthRow;
}
inline bool settings_scene_quant_cell(u32 column, u32 row_up) {
    return column == kSettingsSceneQuantColumn && row_up == kSettingsSceneQuantRow;
}
inline bool settings_scene_order_cell(u32 column, u32 row_up) {
    return column == kSettingsSceneOrderColumn && row_up == kSettingsSceneOrderRow;
}
inline bool brain_mode(u32 parent_root, u32 key, u32 family, u32& root, u32& mask, u32& mode) {
    if (parent_root >= 12 || key >= 12 || family >= 2) return false;
    static const u8 major_intervals[7] = {0, 2, 4, 5, 7, 9, 11};
    static const u8 minor_intervals[7] = {0, 2, 4, 5, 8, 9, 11};
    const u8* intervals = family ? minor_intervals : major_intervals;
    const u32 delta = (key + 12u - parent_root) % 12u;
    mode = 7;
    for (u32 i = 0; i < 7; ++i)
        if (intervals[i] == delta) { mode = i; break; }
    if (mode >= 7) return false;
    const u32 parent = family ? kBrainMinorMask : kBrainMajorMask;
    mask = delta ? ((parent >> delta) | (parent << (12u - delta))) & 0x0fffu : parent;
    root = key;
    return true;
}
inline bool pitch_in_mask(u32 note, u32 root, u32 mask) {
    if (root >= 12) return false;
    return ((mask >> ((note + 12u - root) % 12u)) & 1u) != 0;
}
inline u32 key_note_mask(u32 column, u32 row_up, u32 root, u32 mask, i32 octave = 0) {
    if (column >= 8 || row_up >= 8 || root >= 12) return 0xffffffffu;
    if (octave < kOctaveMin || octave > kOctaveMax) return 0xffffffffu;
    u32 offset;
    if (!mask) {
        offset = column + 5u * row_up;
    } else {
        // Any custom mask has 1 to 12 notes, always including root bit 0.
        u8 steps[12];
        u32 count = 0;
        for (u32 i = 0; i < 12; ++i)
            if (mask & (1u << i)) steps[count++] = static_cast<u8>(i);
        if (!count || steps[0] != 0) return 0xffffffffu;
        const u32 degree = column + 3u * row_up;
        offset = (degree / count) * 12u + steps[degree % count];
    }
    const i32 note = 48 + static_cast<i32>(root) + static_cast<i32>(offset) + 12 * octave;
    return note >= 0 && note <= 127 ? static_cast<u32>(note) : 0xffffffffu;
}

// The 24 drum sample notes are MIDI 53 to 76. On a drum track they sit in a
// 6-column by 4-row box at the bottom-left of the grid.
const u32 kDrumFirstNote = 53, kDrumNotes = 24, kDrumColumns = 6, kDrumRows = 4;
inline bool drum_cell(u32 column, u32 row_up, u32& note) {
    if (column >= kDrumColumns || row_up >= kDrumRows) return false;
    note = kDrumFirstNote + row_up * kDrumColumns + column;
    return true;
}

// The punch-in FX track (track 9, 0-based, MIDI 53 to 76).
const u32 kPunchInTrack = 9, kPunchFirstNote = 53;
// Keys page layout on an instrument track: a 6x6 isomorphic grid at the
// bottom-left, pitch bend pads in column 6 (row_up 0 down, row_up 1 up), red
// Clear notes and Clear parameters pads in column 6 (row_up 3 notes, row_up 2
// parameters), and a top-corner page in row_up 6..7 columns 0..6. Left/Right
// arrows step the page: Arp (default; 2x4 grid: column 0 on/off and hold,
// column 1 rate up/down, column 2 type up/down, column 3 range up/down), and
// Filter (top row columns 0..6: On/off, type left, type right, Frequency,
// Resonance, Envelope, Key; bottom row columns 0..6: horizontal fader for the
// selected target).
const u32 kHybridGridColumns = 6, kHybridGridRows = 6;
inline bool hybrid_grid_cell(u32 column, u32 row_up) {
    return column < kHybridGridColumns && row_up < kHybridGridRows;
}
const u32 kHybridBendColumn = 6, kHybridBendUpRow = 1, kHybridBendDownRow = 0;
inline bool hybrid_bend_cell(u32 column, u32 row_up, bool& up) {
    if (column != kHybridBendColumn) return false;
    if (row_up == kHybridBendUpRow) { up = true; return true; }
    if (row_up == kHybridBendDownRow) { up = false; return true; }
    return false;
}
// Keys top-corner pages: Arpeggiator (default) and Filter. Left/Right switch
// between them and wrap. kKeysCornerBars is kept for compatibility only and is
// never returned.
inline u32 keys_corner_step(u32 current, i32 direction) {
    if (!direction) return current;
    return current == kKeysCornerArp ? kKeysCornerFilter : kKeysCornerArp;
}
// Arp page 2x4 grid: column 0 is on/off (row 7) and hold (row 6); columns 1 to
// 3 are up (row 7) and down (row 6) pairs for rate, type and range.
const u32 kHybridArpToggleColumn = 0, kHybridArpToggleRow = 7;
inline bool hybrid_arp_toggle_cell(u32 column, u32 row_up) {
    return column == kHybridArpToggleColumn && row_up == kHybridArpToggleRow;
}
const u32 kHybridArpHoldColumn = 0, kHybridArpHoldRow = 6;
inline bool hybrid_arp_hold_cell(u32 column, u32 row_up) {
    return column == kHybridArpHoldColumn && row_up == kHybridArpHoldRow;
}
enum ArpControl {
    kArpRateDown = 0, kArpRateUp, kArpTypeUp, kArpTypeDown,
    kArpOctaveUp, kArpOctaveDown, kArpControlCount
};
inline bool hybrid_arp_control_cell(u32 column, u32 row_up, ArpControl& control) {
    if (column == 1 && (row_up == 7 || row_up == 6)) {
        control = row_up == 7 ? kArpRateUp : kArpRateDown; return true;
    }
    if (column == 2 && (row_up == 7 || row_up == 6)) {
        control = row_up == 7 ? kArpTypeUp : kArpTypeDown; return true;
    }
    if (column == 3 && (row_up == 7 || row_up == 6)) {
        control = row_up == 7 ? kArpOctaveUp : kArpOctaveDown; return true;
    }
    return false;
}
// Filter page: row 7 columns 0..6 are On/off, type left, type right and the
// Frequency, Resonance, Envelope and Key fader targets; row 6 columns 0..6 are
// the seven pads of the horizontal fader for the selected target.
enum FilterControl {
    kFilterControlOnOff = 0, kFilterControlTypeLeft, kFilterControlTypeRight,
    kFilterControlFrequency, kFilterControlResonance, kFilterControlEnvelope,
    kFilterControlKey, kFilterControlCount
};
inline bool hybrid_filter_cell(u32 column, u32 row_up, FilterControl& control) {
    if (row_up != 7 || column >= 7) return false;
    control = static_cast<FilterControl>(column);
    return true;
}
inline bool hybrid_filter_fader_cell(u32 column, u32 row_up, u32& index) {
    if (row_up != 6 || column >= 7) return false;
    index = column;
    return true;
}
const u32 kFilterCutoffParam = 16, kFilterResonanceParam = 17,
          kFilterEnvelopeParam = 18, kFilterKeyParam = 19;
inline u32 filter_control_param(FilterControl control) {
    if (control == kFilterControlFrequency) return kFilterCutoffParam;
    if (control == kFilterControlResonance) return kFilterResonanceParam;
    if (control == kFilterControlEnvelope) return kFilterEnvelopeParam;
    if (control == kFilterControlKey) return kFilterKeyParam;
    return 0xffffffffu;
}
const u32 kFilterTypeChoices = 5, kFilterFaderLevels = 7;
inline u32 filter_type_id(u32 choice) {
    static const u8 types[kFilterTypeChoices] = {10, 16, 9, 17, 18};
    return choice < kFilterTypeChoices ? types[choice] : 0xffffffffu;
}
inline u32 filter_type_step(u32 current, i32 direction) {
    u32 index = kFilterTypeChoices;
    for (u32 i = 0; i < kFilterTypeChoices; ++i)
        if (filter_type_id(i) == current) { index = i; break; }
    if (index >= kFilterTypeChoices) return direction > 0 ? filter_type_id(0)
                                                          : filter_type_id(kFilterTypeChoices - 1u);
    if (direction > 0) return filter_type_id((index + 1u) % kFilterTypeChoices);
    if (direction < 0) return filter_type_id(index ? index - 1u : kFilterTypeChoices - 1u);
    return current;
}
// Seven linear Q31 steps from 0 (left, off) to 0x7fffffff (right, maximum).
inline i32 filter_fader_level_word(u32 column) {
    static const i32 words[kFilterFaderLevels] = {
        0x00000000, 0x15555555, 0x2aaaaaaa, 0x40000000,
        0x55555555, 0x6aaaaaaa, 0x7fffffff
    };
    return words[column < kFilterFaderLevels ? column : kFilterFaderLevels - 1u];
}
inline u32 filter_fader_row(i32 value) {
    const u32 word = value < 0 ? 0u : static_cast<u32>(value);
    const u32 target = word > 0x7fffffffu ? 0x7fffffffu : word;
    u32 best = 0, best_delta = 0xffffffffu;
    for (u32 column = 0; column < kFilterFaderLevels; ++column) {
        const u32 level = static_cast<u32>(filter_fader_level_word(column));
        const u32 delta = level > target ? level - target : target - level;
        if (delta < best_delta) { best = column; best_delta = delta; }
    }
    return best;
}
// Column 7, rows 5 and 6 (row_up 3 and 2): dim amber Clear notes and Clear
// parameters pads, above the pitch bend or drum velocity pads. Row 4 (row_up 4)
// is the red long-press Undo pad. They work on every top-corner page.
const u32 kHybridClearColumn = 6, kHybridClearNotesRow = 3,
          kHybridClearParamsRow = 2, kHybridUndoRow = 4;
inline bool hybrid_undo_cell(u32 column, u32 row_up) {
    return column == kHybridClearColumn && row_up == kHybridUndoRow;
}
inline bool hybrid_clear_notes_cell(u32 column, u32 row_up) {
    return column == kHybridClearColumn && row_up == kHybridClearNotesRow;
}
inline bool hybrid_clear_params_cell(u32 column, u32 row_up) {
    return column == kHybridClearColumn && row_up == kHybridClearParamsRow;
}
// Column 8 view cycle in order: pattern launch (patterns 1-8, then patterns
// 9-16 when that page has notes), velocity, volume, send 1, send 2. Right (+1)
// and left (-1) step through the views and wrap; patterns 9-16 is skipped when
// it has no notes.
inline u32 keys_column8_step(u32 current, i32 direction, bool patterns2_available) {
    u32 views[6];
    u32 count = 0;
    views[count++] = kKeysColumn8Patterns1;
    if (patterns2_available) views[count++] = kKeysColumn8Patterns2;
    views[count++] = kKeysColumn8Velocity;
    views[count++] = kKeysColumn8Volume;
    views[count++] = kKeysColumn8Send1;
    views[count++] = kKeysColumn8Send2;
    u32 index = count;
    for (u32 i = 0; i < count; ++i)
        if (views[i] == current) { index = i; break; }
    if (index >= count) index = 0;
    if (direction > 0) return views[(index + 1u) % count];
    if (direction < 0) return views[index ? index - 1u : count - 1u];
    return views[index];
}
// Velocity column 8 view rows 0 (bottom) to 7 (top): eight levels from quiet
// (16) to full (127). Keys notes default to row 7 (127); drum hits keep their
// own level, defaulting to row 5 (96) so the velocity modifier pads have room
// to raise and lower the hit.
const u32 kKeysVelocityLevels = 8, kKeysVelocityDefaultRow = 7;
const u32 kDrumVelocityDefaultRow = 5;
inline u8 keys_velocity_value(u32 row_up) {
    static const u8 levels[kKeysVelocityLevels] = {
        16, 32, 48, 64, 80, 96, 112, 127
    };
    if (row_up >= kKeysVelocityLevels) row_up = kKeysVelocityLevels - 1u;
    return levels[row_up];
}
// Column 8 patterns page cell: row_up 7 (top) is the first pattern of the page,
// row_up 0 (bottom) is the eighth. Patterns 1-8 are indices 0..7 and patterns
// 9-16 are indices 8..15.
inline bool keys_column8_pattern(u32 view, u32 row_up, u32& pattern) {
    if (row_up >= 8) return false;
    if (view == kKeysColumn8Patterns1) { pattern = 7u - row_up; return true; }
    if (view == kKeysColumn8Patterns2) { pattern = 8u + 7u - row_up; return true; }
    return false;
}
// Arpeggio options: slot 0 speed (9 choices), slot 1 pattern (6 choices), slot
// 2 range (4 octaves). The stock readers bucket the Q31 words with the same
// formula as stock's discrete encoder turn.
const u32 kArpSpeedChoices = 9, kArpPatternChoices = 6, kArpRangeChoices = 4;
inline u32 arp_option_index(i32 value, u32 choices) {
    if (choices < 2) return 0;
    const u32 v = value < 0 ? 0u : static_cast<u32>(value);
    const u32 bucket = ((v >> 16) * choices) >> 15;
    return bucket < choices ? bucket : choices - 1;
}
inline i32 arp_option_word(u32 index, u32 choices) {
    if (choices < 2) return 0;
    if (index >= choices) index = choices - 1;
    const u32 width = 0x7fffffffu / choices;
    return static_cast<i32>(index * width + width / 2);
}
// Next or previous arpeggiator choice, wrapping at both ends.
inline u32 arp_step_index(u32 current, u32 choices, bool up) {
    if (choices < 2) return 0;
    if (current >= choices) current = choices - 1;
    if (up) return (current + 1u) % choices;
    return current ? current - 1u : choices - 1u;
}
const i32 kArpHoldOn = 0x7fffffff;
// Performance mode: the 24 punch-in FX fill the bottom three rows (row_up 0 to
// 2) as two 4x3 groups. Columns 0 to 3 (bottom-left) are the 12 drum
// (percussion) effects, MIDI 53 to 64; columns 4 to 7 (bottom-right) are the
// 12 instrument (melodic) effects, MIDI 65 to 76. Each group runs left to
// right, top row first. Above them, rows 3 to 5 are the 24 chromatic keys for
// the tape track (track 14, zero-based 13), MIDI 53 to 76, bottom row lowest.
// The top two rows (row_up 6 and 7) preview the FX I and FX II send levels of
// tracks 1 to 8: the lower send row sets 40% and the top row sets 80%.
const u32 kPerformanceRows = 3, kPerformanceColumns = 4,
          kPerformanceEffects = 12, kInstrumentFirstNote = 65;
const u32 kTapeTrack = 13, kTapeFirstNote = 53, kTapeRows = 3,
          kTapeNotes = 24;
const u32 kPerformanceSendLowRow = 6, kPerformanceSendHighRow = 7;
inline bool performance_tape_cell(u32 column, u32 row_up, u32& note) {
    if (column >= 8 || row_up < kPerformanceRows ||
        row_up >= kPerformanceRows + kTapeRows) return false;
    const u32 row_in_group = row_up - kPerformanceRows;
    note = kTapeFirstNote + row_in_group * 8u + column;
    return true;
}
inline i32 performance_send_level_word(u32 row_up) {
    // Q31 linear gain for 40% and 80%.
    return row_up == kPerformanceSendHighRow ? 0x66666666 : 0x33333333;
}
inline bool performance_send_cell(u32 column, u32 row_up, i32& word) {
    if (column >= 8 ||
        (row_up != kPerformanceSendLowRow && row_up != kPerformanceSendHighRow))
        return false;
    word = performance_send_level_word(row_up);
    return true;
}
inline bool performance_cell(u32 column, u32 row_up, u32& note) {
    if (column >= 8 || row_up >= kPerformanceRows) return false;
    const u32 row_from_top = kPerformanceRows - 1u - row_up;
    const bool instrument = column >= kPerformanceColumns;
    const u32 column_in_group = instrument ? column - kPerformanceColumns : column;
    const u32 index = row_from_top * kPerformanceColumns + column_in_group;
    note = (instrument ? kInstrumentFirstNote : kPunchFirstNote) + index;
    return true;
}
inline bool performance_pad_group(u32 column, u32 row_up, bool& instrument) {
    u32 note = 0;
    if (!performance_cell(column, row_up, note)) return false;
    instrument = column >= kPerformanceColumns;
    return true;
}

// The drum page's two green velocity modifier pads are column 7 rows 7 and 8
// (column 6, row_up 1 raise and row_up 0 lower), the same cells as the keys
// page pitch bend pads. Hold one while you hit a drum pad to change the hit
// velocity by 48; hold both for no change. Holding the Shift pad and tapping a
// drum pad turns that pad's level down to muted or restores its saved level.
const u32 kDrumVelocityColumn = 6, kDrumVelocityUpRow = 1,
          kDrumVelocityDownRow = 0, kDrumVelocityStep = 48;
const i32 kVolumeMutedDb = -30;
inline bool drum_velocity_cell(u32 column, u32 row_up, bool& up) {
    if (column != kDrumVelocityColumn) return false;
    if (row_up == kDrumVelocityUpRow) { up = true; return true; }
    if (row_up == kDrumVelocityDownRow) { up = false; return true; }
    return false;
}
inline u8 drum_velocity_value(u8 base, bool up, bool down) {
    if (up == down) return base;
    if (up)
        return base > 127u - kDrumVelocityStep ? 127
             : static_cast<u8>(base + kDrumVelocityStep);
    return base > kDrumVelocityStep ? static_cast<u8>(base - kDrumVelocityStep) : 1;
}
inline bool volume_muted(i32 db) { return db <= kVolumeMutedDb; }

// Loopview Keys layout: columns 4 and 5 are the filter cutoff and resonance
// faders; columns 6 and 7 are the track's FX I and FX II send faders. The top
// two rows of columns 0..3 hold the filter on/off pad (column 0, top row) and
// the five filter choices (row 7 columns 1..3 for SVF, ladder and z lowpass;
// row 6 columns 0..1 for z hipass and dynamic); row 6 columns 2..3 and rows
// 1..5 of columns 0..3 are dark. The bottom row of columns 0..3 toggles the
// mute of loops 1..4. Faders use all eight rows with the send Q31 levels.
const u32 kLoopviewSend1Column = 6, kLoopviewSend2Column = 7;
const u32 kLoopviewCutoffColumn = 4, kLoopviewResonanceColumn = 5;
const u32 kLoopviewSend1Param = kPatternSend1Param,
          kLoopviewSend2Param = kPatternSend2Param,
          kLoopviewCutoffParam = 16, kLoopviewResonanceParam = 17;
const u32 kLoopviewFilterOnColumn = 0, kLoopviewFilterOnRow = 7;
const u32 kLoopviewFilterChoices = 5;
const u32 kLoopviewLoopButtons = 4;
const u32 kLoopviewSideKind = 1u, kLoopviewCommandMark = 0x1000u,
          kLoopviewSlotMute = 4u;
inline bool loopview_fader_cell(u32 column, u32 row_up, u32& param, u32& role) {
    if (row_up >= 8) return false;
    if (column == kLoopviewSend1Column) {
        param = kLoopviewSend1Param; role = kLoopviewRoleSendFx1; return true;
    }
    if (column == kLoopviewSend2Column) {
        param = kLoopviewSend2Param; role = kLoopviewRoleSendFx2; return true;
    }
    if (column == kLoopviewCutoffColumn) {
        param = kLoopviewCutoffParam; role = kLoopviewRoleCutoff; return true;
    }
    if (column == kLoopviewResonanceColumn) {
        param = kLoopviewResonanceParam; role = kLoopviewRoleResonance; return true;
    }
    return false;
}
inline bool loopview_filter_on_cell(u32 column, u32 row_up) {
    return column == kLoopviewFilterOnColumn && row_up == kLoopviewFilterOnRow;
}
inline bool loopview_filter_choice_cell(u32 column, u32 row_up, u32& choice) {
    if (row_up == 7 && column >= 1 && column <= 3) { choice = column - 1; return true; }
    if (row_up == 6 && column < 2) { choice = 3u + column; return true; }
    return false;
}
// Stock filter type IDs in selector order: SVF, ladder, z lowpass, z hipass,
// dynamic.
inline u32 loopview_filter_type(u32 choice) {
    return filter_type_id(choice);
}
inline bool loopview_loop_cell(u32 column, u32 row_up, u32& loop) {
    if (row_up != 0 || column >= kLoopviewLoopButtons) return false;
    loop = column;
    return true;
}
inline u32 loopview_fader_pad_state(u32 role, u32 level_row, u32 row_up) {
    if (level_row >= 8 || row_up > level_row) return 0;
    return 1u | kLedLoopview | (role << kLoopviewRoleShift) |
           (row_up == level_row ? kLoopviewMark : 0u);
}
// Looper side command frame: kSideKind | (command mark | sequence<<5 | op<<2 | loop)<<2.
inline u32 loopview_mute_payload(u32 loop, u32 sequence) {
    const u32 value = kLoopviewCommandMark | ((sequence & 3u) << 5) |
                      ((kLoopviewSlotMute << 2) | (loop & 3u));
    return kLoopviewSideKind | (value << 2);
}

// Stock's scene flag byte marks a muted track with this bit; stock's own mute
// setter writes exactly 2 when muted and 0 when unmuted.
const u32 kMuteFlag = 0x02;
inline bool is_muted(u32 flags) { return (flags & kMuteFlag) != 0; }
inline u32 mute_after(u32 flags) { return is_muted(flags) ? 0 : kMuteFlag; }

u32 note_on(u8* record);
u32 note_off(u8* record);

u32 page();
void set_page(u32 value);
u32 track_bank();
void set_track_bank(u32 value);
u32 mode();
void set_mode(u32 value);
u32 keys_loopview();
u32 keys_corner();
u32 keys_column8();
u32 keys_column8_fader();
u32 pattern_create_shift();
u32 pattern_delete_hold();
u32 selected_track();
u32 keys_track();
u32 keys_recording();
u32 pattern_length_hold();
u32 key_state(u32 column, u32 row_up);
void key_states(u32* states);
u32 key_octave();
bool drum_track();
bool enabled();
u32 brain_note(u32 track, u32 note, const void* flags);
void settings_poll(u32 now_us = 0);
void compact_usb_midi_packets(u8* data, u32 length);
void filter_usb_midi_packets(u8* request);

}}}
