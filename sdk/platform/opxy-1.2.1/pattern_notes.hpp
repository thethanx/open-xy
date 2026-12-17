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
// scene instead of launching; pressing it again unmutes. When Launch XY is off
// in the options, notes and arrows pass through to stock unchanged.
namespace opxy { namespace platform { namespace pattern_notes {

// Two pages of eight rows: page 0 is patterns 1 to 8 and page 1 is 9 to 16.
const u32 kPages = 2, kRowsPerPage = 8;

// The Launchpad Mini MK3 top arrows in Programmer mode.
const u32 kArrowUp = 91, kArrowDown = 92;

// The Launchpad Mini MK3 grid notes: bottom row 11 to 18, top row 81 to 88.
// Returns false for any other note, an invalid page, or a note outside the
// grid, and leaves the outputs alone.
inline bool request_for(u32 note, u32 page, u32& track, u32& pattern) {
    const u32 tens = note / 10, units = note % 10;
    if (tens < 1 || tens > 8 || units < 1 || units > 8) return false;
    if (page >= kPages) return false;
    track = units - 1;
    pattern = page * kRowsPerPage + (8 - tens);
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

// Stock's scene flag byte marks a muted track with this bit; stock's own mute
// setter writes exactly 2 when muted and 0 when unmuted.
const u32 kMuteFlag = 0x02;
inline bool is_muted(u32 flags) { return (flags & kMuteFlag) != 0; }
inline u32 mute_after(u32 flags) { return is_muted(flags) ? 0 : kMuteFlag; }

// A MIDI note-on record arrived (MIDI task). A grid note is changed to a
// release so stock plays nothing: if it names its track's current pattern it
// toggles the track's mute, otherwise it queues a launch on the current page.
// Any other message is left as it came. Launches use the pattern_cc queue and
// paste, so a build enables both pattern_cc and pattern_notes.
void note_on(u8* record);

// The current pad page (0 or 1).
u32 page();
void set_page(u32 value);

}}}
