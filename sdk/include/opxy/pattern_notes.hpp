#pragma once
#include <opxy/types.hpp>

// The pattern_notes build capability (docs/extensions.md#patterns-from-pad-notes):
// the Launchpad Mini MK3 pad page (0: patterns 1 to 8, 1: patterns 9 to 16).
// An extension that turns on pattern_notes can show the page and reset it.
namespace opxy { namespace pattern_notes {

u32 page() __asm__("sdk_pattern_notes_page");
void set_page(u32 value) __asm__("sdk_pattern_notes_set_page");

}}
