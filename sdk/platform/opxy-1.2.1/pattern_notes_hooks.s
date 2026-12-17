/* The pattern_notes capability's hook stubs (pattern_notes.cpp).
 *
 * 8d58e4b6 sits in stock's note-on handler (8d58e4a4), after its frame and its
 * 8d58e2fa channel call, before it reads the record's flags and velocity. P0 is
 * the message record. The stub returns the channel/track in R0, then redoes the
 * two stock loads (R1 from the flags, then the EXTRACT of bit 0). For a
 * Launchpad grid note in Pattern view C++ zeroes the record's velocity, so
 * stock takes its release path instead of playing the note; in Keys mode C++
 * rewrites the note and leaves it for stock's live note path on the selected
 * track; every other message is unchanged.
 *
 * 8d58e452 replaces stock's note release handler's channel call (8d58e44a).
 * C++ maps the pad note back to the MIDI note it started and returns the
 * channel/track in R0, then the stock release handler continues.
 *
 * 8d52ac86 replaces the COM screen frame's row selector call (8d52a8d4). The
 * hook draws the Launch XY inline menu on COM's four-row renderer while it is
 * open, and otherwise runs stock's own row selector.
 *
 * 8c0b5c0c is the GUI encoder turn handler entry. The absolute eight-byte call
 * replaces LINK 0; [--SP] = (R7:5); SP += -0xc. The stub delivers turns to the
 * inline menu, then redoes that prologue and returns to 8c0b5c14.
 */
.section .text
.include "sdk/platform/opxy-1.2.1/hook.inc"
.align 2
.extern sdk_pattern_notes_note_on
.extern sdk_pattern_notes_note_off
.extern sdk_pattern_notes_com_frame
.extern sdk_pattern_notes_encoder_turn

.global sdk_pattern_notes_note_on_hook
.type sdk_pattern_notes_note_on_hook, STT_FUNC
sdk_pattern_notes_note_on_hook:
    HOOK_SAVE;
    R0 = P0;
    CALL sdk_pattern_notes_note_on;
    HOOK_RESULT R0;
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
    HOOK_RESULT R0;
    HOOK_RESTORE;
    RTS;
.size sdk_pattern_notes_note_off_hook, .-sdk_pattern_notes_note_off_hook

.global sdk_pattern_notes_com_frame_hook
.type sdk_pattern_notes_com_frame_hook, STT_FUNC
sdk_pattern_notes_com_frame_hook:
    HOOK_SAVE;
    R0 = R7;
    R1 = R6;
    CALL sdk_pattern_notes_com_frame;
    HOOK_RESTORE;
    RTS;
.size sdk_pattern_notes_com_frame_hook, .-sdk_pattern_notes_com_frame_hook

.global sdk_pattern_notes_encoder_turn_hook
.type sdk_pattern_notes_encoder_turn_hook, STT_FUNC
sdk_pattern_notes_encoder_turn_hook:
    HOOK_SAVE;
    CALL sdk_pattern_notes_encoder_turn;
    HOOK_RESTORE;
    LINK 0;
    [--SP] = (R7:5);
    SP += -0xc;
    RTS;
.size sdk_pattern_notes_encoder_turn_hook, .-sdk_pattern_notes_encoder_turn_hook
