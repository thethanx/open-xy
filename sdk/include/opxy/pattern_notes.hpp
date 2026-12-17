#pragma once
#include <opxy/types.hpp>

// The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes):
// the Launchpad Mini MK3 pad page (0: patterns 1 to 8, 1: patterns 9 to 16).
// An extension that turns on pattern_notes can show the page and reset it, and
// can open the Launch XY options menu from the COM screen.
namespace opxy { namespace pattern_notes {

u32 page() __asm__("sdk_pattern_notes_page");
void set_page(u32 value) __asm__("sdk_pattern_notes_set_page");

// Call from queued_control with every queued key: on the COM screen, encoder 4
// click (key 13) opens the Launch XY options selector.
void settings_key(u32 key, bool pressed) __asm__("sdk_pattern_notes_settings_key");
// Call once per update (for example from motion): reopens the options selector
// with the changed value after a choice, when stock has closed the previous one.
void settings_poll() __asm__("sdk_pattern_notes_settings_poll");

}}
