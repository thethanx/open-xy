/* The pattern_notes capability's three sites (pattern_notes.cpp).
 *
 * 8d58e4b6 sits in stock's note-on handler (8d58e4a4), after its frame, its
 * 8d58e2fa call and R7 = 0x301, before it reads the record's flags and
 * velocity. P0 is the message record. The stub does stock's two loads (R1 from
 * the flags, then the EXTRACT of bit 0) after C++ has looked at the record. For
 * a Launchpad grid note in Pattern view C++ zeroes the record's velocity, so
 * stock takes its release path instead of playing the note; in Keys mode C++
 * rewrites the note and leaves it for stock's live note path; every other
 * message is unchanged.
 *
 * 8d58e462 sits in stock's note-off handler (8d58e44a), before it reads the
 * record's note byte into R1. Keys mode maps that pad note back to the MIDI
 * note it started, then the stub redoes the stock load.
 */
.section .text
.include "sdk/platform/opxy-1.2.1/hook.inc"
.align 2
.extern sdk_pattern_notes_note_on
.extern sdk_pattern_notes_note_off

.global sdk_pattern_notes_note_on_hook
.type sdk_pattern_notes_note_on_hook, STT_FUNC
sdk_pattern_notes_note_on_hook:
    HOOK_SAVE;
    R0 = P0;
    CALL sdk_pattern_notes_note_on;
    HOOK_RESTORE;
    R1 = B [P0 + 0x11] (Z);
    R1 = EXTRACT (R1, R7.L) (Z);
    RTS;
.size sdk_pattern_notes_note_on_hook, .-sdk_pattern_notes_note_on_hook

.global sdk_pattern_notes_note_off_hook
.type sdk_pattern_notes_note_off_hook, STT_FUNC
sdk_pattern_notes_note_off_hook:
    HOOK_SAVE;
    R0 = P0;
    CALL sdk_pattern_notes_note_off;
    HOOK_RESTORE;
    R1 = B [P0 + 0x1] (Z);
    RTS;
.size sdk_pattern_notes_note_off_hook, .-sdk_pattern_notes_note_off_hook
