#pragma once
#include <opxy/types.hpp>
#include <opxy/pattern_notes.hpp>
#include "pattern_cc.hpp"

// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes):
// a Launchpad Mini MK3 in Programmer mode sends each pad as a MIDI note. One
// pad note names one track and one pattern, like a pattern_cc control change:
// column c (0 to 7) is track c + 1 in the current bank, row r (0 to 7, top row
// first) is pattern r + 1 on the current page. The top arrows select pages and
// banks in Pattern view: Up (CC 91) and Down (CC 92) select page 0 (patterns 1
// to 8) or page 1 (patterns 9 to 16), and Left (CC 93) and Right (CC 94)
// select track bank 0 (tracks 1 to 8) or bank 1 (tracks 9 to 16); in Keys mode
// Up and Down shift the selected track's own octave (track 3 starts one octave
// down). The right column (CC 19 to 89 by tens) selects track 1 to 8 in Keys
// mode; the top button (89) is track 1. In Pattern view the right column has
// its own controls: the top four buttons (CC 89, 79, 69, 59) set a held
// pattern's length to 1 to 4 bars (their LEDs are off unless a pattern pad is
// held, then show its length and pulse the active bar), the sixth button
// (CC 39) is amber and held to mute or unmute a track's pattern, and the
// bottom button (CC 19) is red and held to delete a pressed pattern. A pad for
// the pattern already current on its track does not mute;
// a pad just below the track's last pattern creates and launches the next
// pattern. Session (CC 95) selects Pattern view, Keys (CC 97) selects Keys
// mode, and User (CC 98) selects the pad settings mode. On a drum track in Keys
// mode the rightmost column is a volume slider for held drum pads and muted
// drum pads are red. Keys mode keeps one octave per track (track 3 starts one
// octave down); chromatic scale shows notes outside the stock Brain scale dim
// white. A pattern change keeps a track's mute state; all its existing pattern
// pads show amber while muted. When Launch XY is off, notes and controls pass
// through to stock unchanged, except the User button can still open the
// settings mode to turn Launch XY on again.
namespace opxy { namespace platform { namespace pattern_notes {

// Two pages of eight rows: page 0 is patterns 1 to 8 and page 1 is 9 to 16.
const u32 kPages = 2, kRowsPerPage = 8;
const u32 kPads = 64;

// The Launchpad Mini MK3 top buttons in Programmer mode.
const u32 kArrowUp = 91, kArrowDown = 92, kArrowLeft = 93, kArrowRight = 94,
          kSession = 95, kKeys = 97, kUser = 98;
// The right column buttons: 89 (top) is track 1 and 19 (bottom) is track 8.
const u32 kTrackTopCc = 89, kTrackBottomCc = 19, kTrackStep = 10, kTracksSelectable = 8;
// In Pattern view the right column sets pattern length (top four bars 1 to 4),
// toggles mute while held (sixth), and deletes while held (bottom).
const u32 kPatternDeleteCc = 19, kPatternMuteCc = 39, kPatternLengthBars = 4;
const u32 kPatternModifierDelete = 1, kPatternModifierMute = 2;
inline bool pattern_length_bar(u32 number, u32& bars) {
    if (number > kTrackTopCc || (kTrackTopCc - number) % kTrackStep) return false;
    const u32 index = (kTrackTopCc - number) / kTrackStep;
    if (index >= kPatternLengthBars) return false;
    bars = index + 1;
    return true;
}
// Pattern view has two banks of eight tracks: bank 0 is tracks 1 to 8 and
// bank 1 is tracks 9 to 16.
const u32 kTrackBanks = 2, kTracksPerBank = 8;

// Pattern view, Keys mode, or User pad settings mode.
using opxy::pattern_notes::kModePatterns;
using opxy::pattern_notes::kModeKeys;
using opxy::pattern_notes::kModeSettings;
using opxy::pattern_notes::kLedWhiteKey;
using opxy::pattern_notes::kLedBlackKey;
using opxy::pattern_notes::kLedScale;
using opxy::pattern_notes::kLedQuant;
using opxy::pattern_notes::kLedBrain;
using opxy::pattern_notes::kLedEnable;
using opxy::pattern_notes::kLedOutOfScale;
const u32 kModes = 3;

// Keys mode has one octave per track. Track 3 (index 2) starts one octave down,
// where stock usually puts a bass track; every other track starts at 0. The
// octave range is in octaves from the root's base octave (MIDI 48).
const i32 kOctaveMin = -4, kOctaveMax = 6;
const u32 kDefaultOctaveTrack = 2;
inline i32 default_key_octave(u32 track) {
    return track == kDefaultOctaveTrack ? -1 : 0;
}

// Grid note -> column 0..7 and row_up 0..7 (0 is the bottom row). False for a
// note outside the 8x8 grid.
inline bool grid_cell(u32 note, u32& column, u32& row_up) {
    const u32 tens = note / 10, units = note % 10;
    if (tens < 1 || tens > 8 || units < 1 || units > 8) return false;
    row_up = tens - 1;
    column = units - 1;
    return true;
}

// One pad note -> track and pattern index on a page in a track bank. False
// for any other note, an invalid page or bank, or a note outside the grid,
// leaving the outputs alone.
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

// The page an arrow control change selects. Value 0 is the button release and
// keeps the page; the up arrow selects page 0 (patterns 1 to 8) and the down
// arrow page 1 (patterns 9 to 16).
inline u32 page_after(u32 number, u32 value, u32 current) {
    if (!value) return current;
    if (number == kArrowUp) return 0;
    if (number == kArrowDown) return 1;
    return current;
}

// The track bank an arrow control change selects in Pattern view. Value 0 is
// the release and keeps the bank; Left selects bank 0 (tracks 1 to 8) and Right
// selects bank 1 (tracks 9 to 16).
inline u32 bank_after(u32 number, u32 value, u32 current) {
    if (!value) return current;
    if (number == kArrowLeft) return 0;
    if (number == kArrowRight) return 1;
    return current;
}

// The mode a top button selects. Value 0 is the release and keeps the mode.
inline u32 mode_after(u32 number, u32 value, u32 current) {
    if (!value) return current;
    if (number == kSession) return kModePatterns;
    if (number == kKeys) return kModeKeys;
    if (number == kUser) return kModeSettings;
    return current;
}

// The track a right-column control change selects (0..7), or false for any
// other control. Value 0 is the release and keeps the track.
inline bool track_for_cc(u32 number, u32 value, u32& track) {
    if (!value || number < kTrackBottomCc || number > kTrackTopCc) return false;
    if ((number - kTrackBottomCc) % kTrackStep != 0) return false;
    track = (kTrackTopCc - number) / kTrackStep;
    return track < kTracksSelectable;
}

// Keys mode octave for one track after an arrow press. Value 0 keeps it; up
// raises and down lowers one octave within the allowed range. Other controls
// keep it. Each track keeps its own octave; track 3 starts one octave down.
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

// User pad settings mode (row_up 0 is the bottom row):
//   top row 7   : blank C# D# F# G# A# blank Brain (col 7)
//   row 6       : white keys C D E F G A B in cols 0..6
//   row 5       : chromatic, major, dorian, phrygian, lydian, mixolydian,
//                 minor, locrian in cols 0..7
//   row 2       : quantization off, 1/32, 1/16, 1/8, 1/4, 1/2, 1 bar,
//                 pattern in cols 0..7
//   row 0 col 0 : Launch XY enable toggle
// Other cells are dark and do nothing.
const u32 kSettingsBrainColumn = 7, kSettingsBrainRow = 7;
const u32 kSettingsQuantRow = 2;
inline bool settings_root_cell(u32 column, u32 row_up, u32& pitch) {
    if (row_up == 6 && column < 7) {
        static const u8 white[7] = {0, 2, 4, 5, 7, 9, 11};
        pitch = white[column];
        return true;
    }
    if (row_up == 7) {
        if (column == 1) pitch = 1;
        else if (column == 2) pitch = 3;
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
inline bool settings_quant_cell(u32 column, u32 row_up, u32& quantization) {
    if (row_up != kSettingsQuantRow || column >= pattern_cc::kQuantizationChoices) return false;
    quantization = column;
    return true;
}
inline bool settings_enable_cell(u32 column, u32 row_up) {
    return column == 0 && row_up == 0;
}

// Decode stock's Brain triple (parent root, key, parent family 0/1) into the
// key pitch class, the seven pitch classes relative to that key, and the
// stock mode index (0 major .. 6 locrian). False for an unavailable or
// malformed triple.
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

// True when a MIDI note's pitch class is in a scale mask relative to root.
inline bool pitch_in_mask(u32 note, u32 root, u32 mask) {
    if (root >= 12) return false;
    return ((mask >> ((note + 12u - root) % 12u)) & 1u) != 0;
}

// The MIDI note on a Keys pad with an arbitrary seven-note scale mask relative
// to root (bit 0 is the root). Chromatic uses the semitone layout. The root
// starts at MIDI 48 + root pitch class and octave shifts it by 12 semitones;
// a scale moves one scale degree right and three scale degrees up, so each row
// above starts on the fourth scale degree above the root. The mask 0 selects
// chromatic. Returns 0xffffffff for invalid arguments or a note outside MIDI.
inline u32 key_note_mask(u32 column, u32 row_up, u32 root, u32 mask, i32 octave = 0) {
    if (column >= 8 || row_up >= 8 || root >= 12) return 0xffffffffu;
    if (octave < kOctaveMin || octave > kOctaveMax) return 0xffffffffu;
    u32 offset;
    if (!mask) {
        offset = column + 5u * row_up;
    } else {
        u8 steps[7];
        u32 count = 0;
        for (u32 i = 0; i < 12; ++i)
            if ((mask & (1u << i)) && count < 7) steps[count++] = static_cast<u8>(i);
        if (count != 7 || steps[0] != 0) return 0xffffffffu;
        const u32 degree = column + 3u * row_up;
        offset = (degree / 7u) * 12u + steps[degree % 7u];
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

// The first 12 percussion punch-in FX are MIDI 53 to 64 on the punch-in FX
// track (track 9, 0-based). On a drum track they sit in a 6-column by 2-row
// group at the top-left of the grid, row by row from the top.
const u32 kPunchInTrack = 9, kPunchFirstNote = 53, kPunchNotes = 12,
          kPunchColumns = 6, kPunchRows = 2;
inline bool punch_cell(u32 column, u32 row_up, u32& note) {
    if (column >= kPunchColumns || row_up < 8 - kPunchRows || row_up >= 8) return false;
    note = kPunchFirstNote + (8 - 1 - row_up) * kPunchColumns + column;
    return true;
}

// The drum volume slider is the rightmost column (column 7) of Keys mode on a
// drum track. Its eight pads are an 8-step slider counted from the top: row 0
// is +6 dB, row 3 is the 0 dB default, and row 7 is off/muted. A slider press
// sets every held drum pad; the bottom unmutes all held pads when all are
// muted, otherwise it mutes them. Muted stores stock's -30 dB floor and the
// capability also silences the live hit.
const u32 kVolumeColumn = 7, kVolumeRows = 8, kVolumeDefaultRow = 3;
const i32 kVolumeTopDb = 6, kVolumeMutedDb = -30;
inline bool volume_cell(u32 column, u32 row_up, u32& index) {
    if (column != kVolumeColumn || row_up >= 8) return false;
    index = 7 - row_up;
    return true;
}
inline i32 volume_db(u32 index) {
    static const i8 levels[kVolumeRows] = {6, 4, 2, 0, -4, -8, -16, -30};
    return index < kVolumeRows ? levels[index] : 0;
}
inline bool volume_muted(i32 db) { return db <= kVolumeMutedDb; }
inline u32 volume_row(i32 db) {
    if (volume_muted(db)) return kVolumeRows - 1;
    u32 best = kVolumeDefaultRow;
    i32 best_delta = 1000;
    for (u32 i = 0; i + 1 < kVolumeRows; ++i) {
        const i32 level = volume_db(i);
        const i32 delta = level >= db ? level - db : db - level;
        if (delta < best_delta) {
            best = i;
            best_delta = delta;
        }
    }
    return best;
}
inline i32 volume_after(u32 index, i32 current_db) {
    if (index == kVolumeRows - 1) return volume_muted(current_db) ? 0 : kVolumeMutedDb;
    return volume_db(index < kVolumeRows ? index : kVolumeDefaultRow);
}

// Stock's scene flag byte marks a muted track with this bit; stock's own mute
// setter writes exactly 2 when muted and 0 when unmuted.
const u32 kMuteFlag = 0x02;
inline bool is_muted(u32 flags) { return (flags & kMuteFlag) != 0; }
inline u32 mute_after(u32 flags) { return is_muted(flags) ? 0 : kMuteFlag; }

// A MIDI note-on record arrived (MIDI task). In Pattern view a grid note is
// changed to a release so stock plays nothing: with the delete button held it
// queues deleting that pattern, with the mute button held it toggles the
// track's mute in the current scene, with a length button held it sets the
// pattern's length, on the create pad it creates and launches the next
// pattern, otherwise it queues a launch on the current page. In Keys mode the
// grid note is mapped to its key note (or drum note on a drum track) and passed
// to stock's normal note path on the selected track. A drum track's top-left
// 6x2 group maps to the first 12 punch-in FX (MIDI 53 to 64) on the punch-in FX
// track (track 9). Any other message is left as it came.
// Returns the stock channel/track to use.
u32 note_on(u8* record);
u32 note_off(u8* record);

// The current pad page (0 or 1), track bank (0 tracks 1..8, 1 tracks 9..16),
// view mode (0 Pattern view, 1 Keys mode, 2 User settings), and selected track (0..7).
u32 page();
void set_page(u32 value);
u32 track_bank();
void set_track_bank(u32 value);
u32 mode();
void set_mode(u32 value);
u32 selected_track();
// Pad LED state. Keys: bit 0 in range, bit 1 root pitch class, bit 2 held,
// bit 3 drum pad, bit 4 punch-in FX pad, bit 5 muted drum pad (red),
// bit 6 volume slider pad, bit 7 current volume slider position, bit 8 a note
// sounding on the selected track (red on a keys pad, white on a drum pad), bit
// 15 a chromatic-mode note outside the stock Brain scale (dim white). User
// settings: bit 9 white piano key, bit 10 black piano key, bit 11 scale pad,
// bit 12 quantization pad, bit 13 Brain pad, bit 14 enable pad; bit 1 marks
// the selected (or enabled) pad.
// key_states fills 64 states indexed row_up * 8 + column in one pass, so the
// track's drum or scale state is resolved once per frame.
u32 key_state(u32 column, u32 row_up);
void key_states(u32* states);
u32 key_octave();
bool drum_track();
bool enabled();
u32 brain_note(u32 track, u32 note, const void* flags);

// Call once per update (for example from motion): applies a queued User pad
// settings change and shows its stock popup. Returns at once when none waits.
void settings_poll();

}}}
