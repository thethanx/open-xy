#pragma once
#include <opxy/types.hpp>

// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes):
// a Launchpad Mini MK3 in Programmer mode sends each pad as a MIDI note. One
// pad note names one track and one pattern, like a pattern_cc control change:
// column c (0 to 7) is track c + 1, row r (0 to 7, top row first) is pattern
// r + 1 on the current page. The top arrows (CC 91 up, CC 92 down) select page
// 0 (patterns 1 to 8) or page 1 (patterns 9 to 16) in Pattern view, and shift
// Keys mode notes up or down an octave. The right column (CC 19 to 89 by tens)
// selects track 1 to 8; the top button (89) is track 1. The note itself is
// silenced, so the track does not play it. A pad for the pattern already
// current on its track toggles that track's mute in the current scene instead
// of launching; pressing it again unmutes. A pad just below the track's last
// pattern creates and launches the next pattern. Session (CC 95) selects
// Pattern view and Keys (CC 97) selects Keys mode. When Launch XY is off in
// the options, notes and controls pass through to stock unchanged.
namespace opxy { namespace platform { namespace pattern_notes {

// Two pages of eight rows: page 0 is patterns 1 to 8 and page 1 is 9 to 16.
const u32 kPages = 2, kRowsPerPage = 8;
const u32 kPads = 64;

// The Launchpad Mini MK3 top buttons in Programmer mode.
const u32 kArrowUp = 91, kArrowDown = 92, kSession = 95, kKeys = 97;
// The right column buttons: 89 (top) is track 1 and 19 (bottom) is track 8.
const u32 kTrackTopCc = 89, kTrackBottomCc = 19, kTrackStep = 10, kTracksSelectable = 8;

// Grid view vs Keys mode.
const u32 kModePatterns = 0, kModeKeys = 1, kModes = 2;

// Keys mode octave range in octaves from the root's base octave (MIDI 48).
const i32 kOctaveMin = -4, kOctaveMax = 6;

// Grid note -> column 0..7 and row_up 0..7 (0 is the bottom row). False for a
// note outside the 8x8 grid.
inline bool grid_cell(u32 note, u32& column, u32& row_up) {
    const u32 tens = note / 10, units = note % 10;
    if (tens < 1 || tens > 8 || units < 1 || units > 8) return false;
    row_up = tens - 1;
    column = units - 1;
    return true;
}

// One pad note -> track and pattern index on a page. False for any other note,
// an invalid page, or a note outside the grid, leaving the outputs alone.
inline bool request_for(u32 note, u32 page, u32& track, u32& pattern) {
    u32 column, row_up;
    if (!grid_cell(note, column, row_up) || page >= kPages) return false;
    track = column;
    pattern = page * kRowsPerPage + (7 - row_up);
    return true;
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

// The mode a top button selects. Value 0 is the release and keeps the mode.
inline u32 mode_after(u32 number, u32 value, u32 current) {
    if (!value) return current;
    if (number == kSession) return kModePatterns;
    if (number == kKeys) return kModeKeys;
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

// Keys mode octave after an arrow press. Value 0 keeps it; up raises and down
// lowers one octave within the allowed range. Other controls keep it.
inline i32 octave_after(u32 number, u32 value, i32 current) {
    if (!value) return current;
    if (number == kArrowUp) return current < kOctaveMax ? current + 1 : current;
    if (number == kArrowDown) return current > kOctaveMin ? current - 1 : current;
    return current;
}

// Keys mode scale layouts: chromatic, major, or minor (the resolved scale).
enum KeyScale { kChromatic = 0, kMajor = 1, kMinor = 2 };
// The 12-bit pitch-class sets of stock's two Brain families. A triad-family
// scale can be rotated to any member note; Brain stores the parent root and
// the key as two words, so the seven notes come from the family set.
const u32 kBrainMajorMask = 0x0ab5u, kBrainMinorMask = 0x0b35u;
const u32 kMajorMask = 0x0ab5u, kMinorMask = 0x05adu;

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

// Rotate a seven-note pitch-class mask to a new root.
inline u32 rotate_mask(u32 mask, u32 semitones) {
    semitones %= 12u;
    if (!semitones) return mask & 0x0fffu;
    return ((mask >> semitones) | (mask << (12u - semitones))) & 0x0fffu;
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

// The MIDI note on a Keys pad. The root starts at MIDI 48 + root pitch class
// and octave shifts it by 12 semitones. Chromatic moves one semitone right and
// five up the row; major and minor move one scale degree right and three scale
// degrees up, so each row above starts on the fourth scale degree above the
// root. Returns 0xffffffff for invalid arguments or a note outside MIDI range.
inline u32 key_note(u32 column, u32 row_up, u32 root, u32 scale, i32 octave = 0) {
    if (scale > kMinor) return 0xffffffffu;
    if (scale == kChromatic) return key_note_mask(column, row_up, root, 0, octave);
    return key_note_mask(column, row_up, root, scale == kMajor ? kMajorMask : kMinorMask, octave);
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
// track (track 9, 0-based). On a drum track they sit in a 4-column by 3-row
// group at the top-left of the grid, row by row from the top.
const u32 kPunchInTrack = 9, kPunchFirstNote = 53, kPunchNotes = 12,
          kPunchColumns = 4, kPunchRows = 3;
inline bool punch_cell(u32 column, u32 row_up, u32& note) {
    if (column >= kPunchColumns || row_up < 8 - kPunchRows || row_up >= 8) return false;
    note = kPunchFirstNote + (8 - 1 - row_up) * kPunchColumns + column;
    return true;
}

// Stock's scene flag byte marks a muted track with this bit; stock's own mute
// setter writes exactly 2 when muted and 0 when unmuted.
const u32 kMuteFlag = 0x02;
inline bool is_muted(u32 flags) { return (flags & kMuteFlag) != 0; }
inline u32 mute_after(u32 flags) { return is_muted(flags) ? 0 : kMuteFlag; }

// A MIDI note-on record arrived (MIDI task). In Pattern view a grid note is
// changed to a release so stock plays nothing: if it names its track's current
// pattern it toggles the track's mute, if it is the create pad it creates and
// launches the next pattern, otherwise it queues a launch on the current page.
// In Keys mode the grid note is mapped to its key note (or drum note on a drum
// track) and passed to stock's normal note path on the selected track. A drum
// track's top-left 4x3 group maps to the first 12 punch-in FX (MIDI 53 to 64)
// on the punch-in FX track (track 9). Any other message is left as it came.
// Returns the stock channel/track to use.
u32 note_on(u8* record);
u32 note_off(u8* record);

// The current pad page (0 or 1), view mode (0 Pattern view, 1 Keys mode), the
// selected track (0..7), and the Keys pad LED state: bit 0 in range, bit 1
// root pitch class, bit 2 held, bit 3 drum pad, bit 4 punch-in FX pad.
u32 page();
void set_page(u32 value);
u32 mode();
void set_mode(u32 value);
u32 selected_track();
u32 key_state(u32 column, u32 row_up);
u32 key_octave();
bool drum_track();
bool enabled();
u32 brain_note(u32 track, u32 note, const void* flags);

// The COM-screen inline menu state and controls (called by the extension and
// the stock hooks): dark grey (encoder 0) scrolls sections, mid grey
// (encoder 1) scrolls settings, and light grey or white (encoders 2 and 3)
// changes the selected value. M1 or encoder 4 click closes; other keys close
// and reach stock.
void settings_key(u32 key, bool pressed);
void settings_poll();
void com_frame(void* screen, u32 selected);
u32 encoder_turn(u32 encoder, const u32* event);

}}}
