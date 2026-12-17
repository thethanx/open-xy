#pragma once
#include <opxy/types.hpp>

// The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes):
// the Launchpad Mini MK3 pad page (0: patterns 1 to 8, 1: patterns 9 to 16), the
// view mode (0 Pattern view, 1 Keys mode), the selected track (0..7, chosen by
// the right column CCs 19..89), and the Keys pad LED state. An extension that
// turns on pattern_notes can show/reset the page, mode and track, read the Keys
// pad state, and drive the inline Launch XY options menu on the COM screen.
namespace opxy { namespace pattern_notes {

// Launch XY on or off (the enable setting). Off, the extension blanks LEDs.
u32 enabled() __asm__("sdk_pattern_notes_enabled");

u32 page() __asm__("sdk_pattern_notes_page");
void set_page(u32 value) __asm__("sdk_pattern_notes_set_page");

// 0 is Pattern view (selected by the Session button) and 1 is Keys mode
// (selected by the Keys button).
u32 mode() __asm__("sdk_pattern_notes_mode");
void set_mode(u32 value) __asm__("sdk_pattern_notes_set_mode");

// The selected track 0..7 (track 1..8). The right column selects it, and stock's
// selected-track byte follows it so pattern and Keys routing use that track.
u32 selected_track() __asm__("sdk_pattern_notes_selected_track");

// Keys mode LED state for a pad at column 0..7 and row_up 0..7 (0 bottom):
// bit 0 = note in range, bit 1 = root pitch class, bit 2 = held,
// bit 3 = drum pad (bottom-left 6x4 box on a drum track),
// bit 4 = punch-in FX pad (top-left 4x3 group on a drum track).
u32 key_state(u32 column, u32 row_up) __asm__("sdk_pattern_notes_key_state");

// Kept for the extension API. Keys on the COM screen are handled by the
// pattern_notes controller hooks: encoder 4 click (key 13) opens the stock-
// style Launch XY menu; M1 or another encoder 4 click closes it; another key
// closes it and reaches stock. The encoders drive sections, settings and
// values. This function does nothing.
void settings_key(u32 key, bool pressed) __asm__("sdk_pattern_notes_settings_key");
// Call once per update (for example from motion); closes the menu when the COM
// screen is no longer active.
void settings_poll() __asm__("sdk_pattern_notes_settings_poll");

}}
