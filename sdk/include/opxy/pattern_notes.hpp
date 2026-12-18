#pragma once
#include <opxy/types.hpp>

// The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes):
// the Launchpad Mini MK3 pad page (0: patterns 1 to 8, 1: patterns 9 to 16),
// track bank (0: tracks 1 to 8, 1: tracks 9 to 16), the view mode (0 Pattern
// view, 1 Keys mode, 2 User pad settings), the selected track (0..7, chosen by
// the right column CCs 19..89 in Keys mode), and the pad LED state. In Pattern
// view the right column sets pattern length (top four buttons, bars 1 to 4),
// toggles mute while the sixth button is held, and deletes a pressed pattern
// while the bottom button is held. An extension that turns on pattern_notes
// can show/reset the page, bank, mode and track, read one or all 64 pad states,
// and poll queued User settings actions.
namespace opxy { namespace pattern_notes {

// Mode values for mode() and set_mode().
const u32 kModePatterns = 0, kModeKeys = 1, kModeSettings = 2;
// Keys mode state bit: a chromatic-mode note outside the stock Brain scale
// (shown dim white; the root stays light blue).
const u32 kLedOutOfScale = 32768;
// User settings pad role bits in key_state().
const u32 kLedWhiteKey = 512, kLedBlackKey = 1024, kLedScale = 2048,
          kLedQuant = 4096, kLedBrain = 8192, kLedEnable = 16384;

// Launch XY on or off (the enable setting). Off, the extension blanks LEDs.
u32 enabled() __asm__("sdk_pattern_notes_enabled");

u32 page() __asm__("sdk_pattern_notes_page");
void set_page(u32 value) __asm__("sdk_pattern_notes_set_page");

// Pattern view track bank: 0 is tracks 1 to 8, 1 is tracks 9 to 16. Left and
// Right arrows select them; connect and turning Launch XY off reset to 0.
u32 track_bank() __asm__("sdk_pattern_notes_track_bank");
void set_track_bank(u32 value) __asm__("sdk_pattern_notes_set_track_bank");

// 0 is Pattern view (Session button), 1 is Keys mode (Keys button) and 2 is
// the User pad settings mode (User button).
u32 mode() __asm__("sdk_pattern_notes_mode");
void set_mode(u32 value) __asm__("sdk_pattern_notes_set_mode");

// The selected track 0..7 (track 1..8). The right column selects it in Keys
// mode, and stock's selected-track byte follows it so pattern and Keys routing
// use that track.
u32 selected_track() __asm__("sdk_pattern_notes_selected_track");

// Pattern view LED data. The held pattern pad as track * 16 + pattern + 1, or
// 0 when no pattern pad is held. A pattern's length in bars (1..4), or 0 for
// an invalid track or pattern. The active bar (1..4) of the track's current
// pattern while playing, or 0 while stopped or unavailable.
u32 held_pattern() __asm__("sdk_pattern_notes_held_pattern");
u32 pattern_bars(u32 track, u32 pattern) __asm__("sdk_pattern_notes_pattern_bars");
u32 pattern_playing_bar(u32 track) __asm__("sdk_pattern_notes_pattern_playing_bar");

// Pad LED state for a pad at column 0..7 and row_up 0..7 (0 bottom). Keys
// mode: bit 0 = note in range, bit 1 = root pitch class, bit 2 = held,
// bit 3 = drum pad (bottom-left 6x4 box on a drum track), bit 4 = punch-in FX
// pad (top-left 6x2 group on a drum track), bit 5 = muted drum pad, bit 6 =
// volume slider pad, bit 7 = current volume slider position, bit 8 = a note is
// sounding on the selected track, bit 15 = a chromatic note outside the stock
// Brain scale (dim white). User settings mode: bit 9 = white piano key,
// bit 10 = black piano key, bit 11 = scale pad, bit 12 = quantization pad,
// bit 13 = Brain pad, bit 14 = enable pad; bit 1 marks the selected or
// enabled pad.
u32 key_state(u32 column, u32 row_up) __asm__("sdk_pattern_notes_key_state");
// Fills all 64 pad states in one pass (index row_up * 8 + column). Use this
// instead of 64 key_state calls when redrawing a frame.
void key_states(u32* states) __asm__("sdk_pattern_notes_key_states");

// Call once per update (for example from motion): applies a queued User pad
// setting change, saves it and shows the stock popup.
void settings_poll() __asm__("sdk_pattern_notes_settings_poll");

}}
