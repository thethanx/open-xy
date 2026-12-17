/* The pattern_notes capability's hook sites (pattern_notes.cpp).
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
 *
 * 8d595c26 and 8d58c4fc replace stock's Brain note map calls with a C++ wrapper
 * that keeps drum-track sample notes chromatic while Launch XY is on.
 */
.section .text
.include "sdk/platform/opxy-1.2.1/hook.inc"
.align 2
.extern sdk_pattern_notes_note_on
.extern sdk_pattern_notes_note_off
.extern sdk_pattern_notes_com_screen
.extern sdk_pattern_notes_com_rows
.extern sdk_pattern_notes_press_controller
.extern sdk_pattern_notes_shift_controller
.extern sdk_pattern_notes_release_controller
.extern sdk_pattern_notes_encoder_controller
.extern sdk_pattern_notes_brain_start
.extern sdk_pattern_notes_brain_remap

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


/* 8d52ac8e and 8d52ac96: the COM frame's stock screen draw (8d51fe1c(screen, 0))
 * and its stock row-widget draw (8d56abcc(widget)). While the Launch XY menu is
 * open both stock draws are skipped and the menu overlay is drawn in place of
 * the row widget, so the COM screen cannot overlap the menu. Closed, the stubs
 * run the same stock draws. */
.global sdk_pattern_notes_com_screen_hook
.type sdk_pattern_notes_com_screen_hook, STT_FUNC
sdk_pattern_notes_com_screen_hook:
    HOOK_SAVE;
    R0 = R7;
    CALL sdk_pattern_notes_com_screen;
    HOOK_RESTORE;
    RTS;
.size sdk_pattern_notes_com_screen_hook, .-sdk_pattern_notes_com_screen_hook

.global sdk_pattern_notes_com_rows_hook
.type sdk_pattern_notes_com_rows_hook, STT_FUNC
sdk_pattern_notes_com_rows_hook:
    HOOK_SAVE;
    R0 = R7;
    CALL sdk_pattern_notes_com_rows;
    HOOK_RESTORE;
    RTS;
.size sdk_pattern_notes_com_rows_hook, .-sdk_pattern_notes_com_rows_hook

/* 8d595c26 and 8d58c4fc: stock's two calls of its Brain note map
 * (8d58c250(track, pitch, flags)). The stubs replace each call with the C++
 * wrapper, which returns the pitch unchanged on a drum track while Launch XY
 * is on and otherwise calls stock's map. R0 is the track, R1 the pitch and R2
 * the flags pointer; the mapped pitch returns in R0. */
.global sdk_pattern_notes_brain_start_hook
.type sdk_pattern_notes_brain_start_hook, STT_FUNC
sdk_pattern_notes_brain_start_hook:
    HOOK_SAVE;
    CALL sdk_pattern_notes_brain_start;
    HOOK_RESULT R0;
    HOOK_RESTORE;
    RTS;
.size sdk_pattern_notes_brain_start_hook, .-sdk_pattern_notes_brain_start_hook

.global sdk_pattern_notes_brain_remap_hook
.type sdk_pattern_notes_brain_remap_hook, STT_FUNC
sdk_pattern_notes_brain_remap_hook:
    HOOK_SAVE;
    CALL sdk_pattern_notes_brain_remap;
    HOOK_RESULT R0;
    HOOK_RESTORE;
    RTS;
.size sdk_pattern_notes_brain_remap_hook, .-sdk_pattern_notes_brain_remap_hook

/* 8c0b5b30, 8c0b5b8c, 8c0b5bc8 and 8c0b5c64: the four GUI input-dispatch calls
 * to the top-controller getter (8c0944b0). Each stub returns the stock
 * controller, or the fake menu controller while the COM menu is open (or for a
 * click of key 13 on the COM screen), so stock dispatch runs all its own
 * bookkeeping and its callbacks never reach the stock COM controller while the
 * menu is open. For the key press and shift calls R7 is the key event record
 * (the key number is its first word); for release R7 is the key number; for
 * the encoder turn R7 is the encoder index and R6 the event pointer. The eight-byte site covers the call
 * and the following P1 = R0 and R1 = R7 instructions; after the hook returns
 * the stub redoes those two loads and stock continues at the vtable load. */
.global sdk_pattern_notes_press_controller_hook
.type sdk_pattern_notes_press_controller_hook, STT_FUNC
sdk_pattern_notes_press_controller_hook:
    HOOK_SAVE;
    R0 = R7;
    CALL sdk_pattern_notes_press_controller;
    HOOK_RESULT R0;
    HOOK_RESTORE;
    P1 = R0;
    R1 = R7;
    RTS;
.size sdk_pattern_notes_press_controller_hook, .-sdk_pattern_notes_press_controller_hook

.global sdk_pattern_notes_shift_controller_hook
.type sdk_pattern_notes_shift_controller_hook, STT_FUNC
sdk_pattern_notes_shift_controller_hook:
    HOOK_SAVE;
    R0 = R7;
    CALL sdk_pattern_notes_shift_controller;
    HOOK_RESULT R0;
    HOOK_RESTORE;
    P1 = R0;
    R1 = R7;
    RTS;
.size sdk_pattern_notes_shift_controller_hook, .-sdk_pattern_notes_shift_controller_hook

.global sdk_pattern_notes_release_controller_hook
.type sdk_pattern_notes_release_controller_hook, STT_FUNC
sdk_pattern_notes_release_controller_hook:
    HOOK_SAVE;
    R0 = R7;
    CALL sdk_pattern_notes_release_controller;
    HOOK_RESULT R0;
    HOOK_RESTORE;
    P1 = R0;
    R1 = R7;
    RTS;
.size sdk_pattern_notes_release_controller_hook, .-sdk_pattern_notes_release_controller_hook

.global sdk_pattern_notes_encoder_controller_hook
.type sdk_pattern_notes_encoder_controller_hook, STT_FUNC
sdk_pattern_notes_encoder_controller_hook:
    HOOK_SAVE;
    R0 = R7;
    R1 = R6;
    CALL sdk_pattern_notes_encoder_controller;
    HOOK_RESULT R0;
    HOOK_RESTORE;
    P1 = R0;
    R1 = R7;
    RTS;
.size sdk_pattern_notes_encoder_controller_hook, .-sdk_pattern_notes_encoder_controller_hook
