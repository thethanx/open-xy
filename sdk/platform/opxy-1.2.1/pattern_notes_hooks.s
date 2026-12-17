/* The pattern_notes capability's five hook sites (pattern_notes.cpp).
 *
 * 8d58e4b6 sits in stock's note-on handler (8d58e4a4), after its frame, its
 * 8d58e2fa call and R7 = 0x301, before it reads the record's flags and
 * velocity. P0 is the message record. The stub returns the channel/track in R0,
 * then redoes stock's two loads (R1 from the flags, then the EXTRACT of bit 0).
 * For a Launchpad grid note in Pattern view C++ zeroes the record's velocity,
 * so stock takes its release path instead of playing the note; in Keys mode
 * C++ rewrites the note and leaves it for stock's live note path on the
 * selected track; every other message is unchanged.
 *
 * 8d58e452 replaces stock's note release handler's channel call (8d58e2fa).
 * C++ maps the pad note back to the MIDI note it started and returns the
 * channel/track in R0, then the stock release handler continues.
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
    P1 = P0;
    R1 = B [P0 + 0x11] (Z);
    R1 = R1 << 0x1f;
    CC = R1 == 0x0;
    IF CC JUMP .Lnote_off_p1;
    P1 = 0x840a0534;
.Lnote_off_p1:
    RTS;
.size sdk_pattern_notes_note_off_hook, .-sdk_pattern_notes_note_off_hook


/* 8d52ac86: stock COM frame's row-selector call (8d52a8d4(screen, selected)).
 * The stub runs the inline Launch XY menu, or stock's row selector when the
 * menu is closed, then returns to the rest of the COM frame. */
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

/* 8c0b5c14: the GUI encoder-turn handler (8c0b5c0c), just after its prologue
 * (LINK 0; [--SP] = (R7:5); SP += -0xc), replacing P1 = 0x08023c48. R0 is the
 * raw encoder index 0..3 and R1 the event pointer. When the inline menu takes
 * the turn, unwind the handler's frame and return to its caller; otherwise
 * redo the P1 load and continue inside the handler. */
.global sdk_pattern_notes_encoder_turn_hook
.type sdk_pattern_notes_encoder_turn_hook, STT_FUNC
sdk_pattern_notes_encoder_turn_hook:
    HOOK_SAVE;
    CALL sdk_pattern_notes_encoder_turn;
    HOOK_RESULT_R3 R0;
    HOOK_RESTORE;
    CC = R3 == 0x0;
    IF CC JUMP .Lencoder_pass;
    SP += 0x4;
    SP += 0xc;
    (R7:5) = [SP++];
    UNLINK;
    RTS;
.Lencoder_pass:
    P1.L = 0x3c48;
    P1.H = 0x0802;
    RTS;
.size sdk_pattern_notes_encoder_turn_hook, .-sdk_pattern_notes_encoder_turn_hook
