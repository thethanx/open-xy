// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes): a
// Launchpad pad note launches the pattern its grid cell names, through the
// pattern_cc queue and paste, and the note does not reach the instrument.
//
// The note hook runs on the MIDI task, so it only queues. Stock's paste and
// publish run from the pattern_cc controller update, as they do for a CC.
#include "pattern_notes.hpp"
#include "pattern_cc.hpp"

// The hook the assembly stub calls (pattern_notes_hooks.s).
extern "C" {
void sdk_pattern_notes_note_on(opxy::u8* record) __asm__("sdk_pattern_notes_note_on");
}

namespace opxy { namespace platform { namespace pattern_notes {

void note_on(u8* record) {
    // The message record: status at +0, note at +1, velocity at +2, and the
    // note handler's flags at +0x11 (bit 0 uses velocity 0x7f whatever the
    // record holds). Only a channel 1 note on (0x90) can be a pad.
    if (!record || record[0] != 0x90) return;
    u32 track, pattern;
    if (!request_for(record[1], track, pattern)) return;
    const u8 velocity = record[2];
    // Stock's note-on handler reads this velocity next: 0 sends the message to
    // the release path, which finds no held note. Clear bit 0 of the flags so
    // stock reads the velocity byte instead of 0x7f.
    record[2] = 0;
    record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
    if (velocity) pattern_cc::control_change(pattern_cc::kFirstCc + track, pattern + 1);
}

}}}

void sdk_pattern_notes_note_on(opxy::u8* record) {
    opxy::platform::pattern_notes::note_on(record);
}
