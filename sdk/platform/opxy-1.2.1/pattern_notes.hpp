#pragma once
#include <opxy/types.hpp>

// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes):
// a Launchpad Mini MK3 in Programmer mode sends each pad as a MIDI note. One
// pad note names one track and one pattern, like a pattern_cc control change:
// column c (0 to 7) is track c + 1, row r (0 to 7, top row first) is pattern
// r + 1. The note itself is silenced, so the track does not play it.
namespace opxy { namespace platform { namespace pattern_notes {

// The Launchpad Mini MK3 grid notes: bottom row 11 to 18, top row 81 to 88.
// Returns false for any other note and leaves the outputs alone.
inline bool request_for(u32 note, u32& track, u32& pattern) {
    const u32 tens = note / 10, units = note % 10;
    if (tens < 1 || tens > 8 || units < 1 || units > 8) return false;
    track = units - 1;
    pattern = 8 - tens;
    return true;
}

// A MIDI note-on record arrived (MIDI task). A grid note queues its launch and
// is changed to a release so stock plays nothing; any other message is left as
// it came. This uses the pattern_cc queue and paste, so a build enables both
// pattern_cc and pattern_notes.
void note_on(u8* record);

}}}
