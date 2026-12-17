#pragma once
#include <opxy/types.hpp>

// The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes):
// the Launchpad Mini MK3 pad page (0: patterns 1 to 8, 1: patterns 9 to 16), the
// view mode (0 Pattern view, 1 Keys mode), and the Keys pad LED state. An
// extension that turns on pattern_notes can show/reset the page and mode, read
// the Keys pad state, and open the Launch XY options menu from the COM screen.
namespace opxy { namespace pattern_notes {

u32 page() __asm__("sdk_pattern_notes_page");
void set_page(u32 value) __asm__("sdk_pattern_notes_set_page");

// 0 is Pattern view (selected by the Session button) and 1 is Keys mode
// (selected by the Keys button).
u32 mode() __asm__("sdk_pattern_notes_mode");
void set_mode(u32 value) __asm__("sdk_pattern_notes_set_mode");

// Keys mode LED state for a pad at column 0..7 and row_up 0..7 (0 bottom):
// bit 0 = note in MIDI range, bit 1 = root pitch class, bit 2 = held.
u32 key_state(u32 column, u32 row_up) __asm__("sdk_pattern_notes_key_state");

// Call from queued_control with every queued key: on the COM screen, encoder 4
// click (key 13) opens the Launch XY options selector.
void settings_key(u32 key, bool pressed) __asm__("sdk_pattern_notes_settings_key");
// Call once per update (for example from motion): reopens the options selector
// with the changed value after a choice, when stock has closed the previous one.
void settings_poll() __asm__("sdk_pattern_notes_settings_poll");

}}
