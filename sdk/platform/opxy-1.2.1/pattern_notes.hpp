#pragma once
#include <opxy/types.hpp>

// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes):
// a Launchpad Mini MK3 in Programmer mode sends each pad as a MIDI note. One
// pad note names one track and one pattern, like a pattern_cc control change:
// column c (0 to 7) is track c + 1, row r (0 to 7, top row first) is pattern
// r + 1 on the current page. The top arrows (CC 91 up, CC 92 down) select page
// 0 (patterns 1 to 8) or page 1 (patterns 9 to 16): up is 1 to 8, down is 9 to
// 16. The note itself is silenced, so the track does not play it. A pad for the
// pattern already current on its track toggles that track's mute in the current
// scene instead of launching; pressing it again unmutes. A pad just below the
// track's last pattern creates and launches the next pattern. Session (CC 95)
// selects Pattern view and Keys (CC 97) selects Keys mode. When Launch XY is off
// in the options, notes and controls pass through to stock unchanged.
namespace opxy { namespace platform { namespace pattern_notes {

// Two pages of eight rows: page 0 is patterns 1 to 8 and page 1 is 9 to 16.
const u32 kPages = 2, kRowsPerPage = 8;
const u32 kPads = 64;

// The Launchpad Mini MK3 top buttons in Programmer mode.
const u32 kArrowUp = 91, kArrowDown = 92, kSession = 95, kKeys = 97;

// Grid view vs Keys mode.
const u32 kModePatterns = 0, kModeKeys = 1, kModes = 2;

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

// Keys mode scale layouts: chromatic, major, or minor (the resolved scale).
enum KeyScale { kChromatic = 0, kMajor = 1, kMinor = 2 };

// The MIDI note on a Keys pad, 48 + root plus the layout offset. Chromatic
// moves one semitone right and five up the row; major and minor move one scale
// degree right and four scale degrees up (a fourth), as Launchpad97 does.
// Returns 0xffffffff for invalid arguments or a note outside MIDI range.
inline u32 key_note(u32 column, u32 row_up, u32 root, u32 scale) {
    if (column >= 8 || row_up >= 8 || root >= 12 || scale > kMinor) return 0xffffffffu;
    u32 offset;
    if (scale == kChromatic) {
        offset = column + 5u * row_up;
    } else {
        static const u8 major[7] = {0, 2, 4, 5, 7, 9, 11};
        static const u8 minor[7] = {0, 2, 3, 5, 7, 8, 10};
        const u8* steps = scale == kMajor ? major : minor;
        const u32 degree = column + 4u * row_up;
        offset = (degree / 7u) * 12u + steps[degree % 7u];
    }
    const u32 note = 48u + root + offset;
    return note <= 127u ? note : 0xffffffffu;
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
// In Keys mode the grid note is mapped to its key note and passed to stock's
// normal note path. Any other message is left as it came. Launches use the
// pattern_cc queue and paste, so a build enables both pattern_cc and
// pattern_notes.
void note_on(u8* record);
void note_off(u8* record);

// The current pad page (0 or 1), view mode (0 Pattern view, 1 Keys mode), and
// the Keys pad LED state: bit 0 in range, bit 1 root pitch class, bit 2 held.
u32 page();
void set_page(u32 value);
u32 mode();
void set_mode(u32 value);
u32 key_state(u32 column, u32 row_up);

}}}
