// The pattern_notes capability's pure part (pattern_notes.hpp): which pad note
// names which track and pattern on each page, which notes are not grid cells,
// which arrow control changes select which page, and the mute flag toggle.
#include <cstdio>
#include <cstdlib>
#include "pattern_notes.hpp"

using namespace opxy;
namespace pn = opxy::platform::pattern_notes;

namespace {
void require(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}
bool taken(u32 note, u32 page, u32 expected_track, u32 expected_pattern) {
    u32 track = 0xffffffff, pattern = 0xffffffff;
    if (!pn::request_for(note, page, track, pattern)) return false;
    return track == expected_track && pattern == expected_pattern;
}
}

int main() {
    // Page 0: top-left is track 0, pattern 0; bottom-right is track 7, pattern 7.
    require(taken(81, 0, 0, 0), "note 81 on page 0 is not track 1 pattern 1");
    require(taken(88, 0, 7, 0), "note 88 on page 0 is not track 8 pattern 1");
    require(taken(11, 0, 0, 7), "note 11 on page 0 is not track 1 pattern 8");
    require(taken(18, 0, 7, 7), "note 18 on page 0 is not track 8 pattern 8");
    // Page 1: the same pads are patterns 9 to 16.
    require(taken(81, 1, 0, 8), "note 81 on page 1 is not track 1 pattern 9");
    require(taken(88, 1, 7, 8), "note 88 on page 1 is not track 8 pattern 9");
    require(taken(11, 1, 0, 15), "note 11 on page 1 is not track 1 pattern 16");
    require(taken(18, 1, 7, 15), "note 18 on page 1 is not track 8 pattern 16");
    // Every grid cell names its own column and row on both pages.
    for (u32 page = 0; page < pn::kPages; ++page)
        for (u32 row = 0; row < 8; ++row)
            for (u32 column = 0; column < 8; ++column)
                require(taken((7 - row) * 10 + column + 11, page, column, page * 8 + row),
                        "a grid cell named the wrong pattern");
    // Notes outside the grid and invalid pages take nothing and leave the
    // outputs alone.
    const u32 outside[] = {0, 10, 19, 20, 29, 79, 80, 89, 90, 91, 99, 100, 127};
    for (u32 page = 0; page < pn::kPages; ++page) {
        for (u32 note : outside) {
            u32 track = 0x1234, pattern = 0x5678;
            require(!pn::request_for(note, page, track, pattern), "a note outside the grid was taken");
            require(track == 0x1234 && pattern == 0x5678, "a refused note wrote an output");
        }
    }
    for (u32 page = pn::kPages; page < pn::kPages + 3; ++page) {
        u32 track = 0x1234, pattern = 0x5678;
        require(!pn::request_for(81, page, track, pattern), "an invalid page was taken");
        require(track == 0x1234 && pattern == 0x5678, "an invalid page wrote an output");
    }
    // Arrows: up selects page 0 (patterns 1 to 8) and down page 1 (patterns 9
    // to 16) on a press; a release (value 0) and every other control keep the
    // page.
    require(pn::page_after(pn::kArrowUp, 127, 1) == 0, "up arrow did not select page 0");
    require(pn::page_after(pn::kArrowDown, 127, 0) == 1, "down arrow did not select page 1");
    require(pn::page_after(pn::kArrowUp, 0, 0) == 0, "up arrow release changed the page");
    require(pn::page_after(pn::kArrowDown, 0, 1) == 1, "down arrow release changed the page");
    require(pn::page_after(93, 127, 0) == 0, "left arrow changed the page");
    require(pn::page_after(94, 127, 1) == 1, "right arrow changed the page");
    require(pn::page_after(95, 127, 0) == 0, "Session button changed the page");
    // Mute: bit 0x02 marks a muted track; toggling writes 2 or 0 as stock does.
    require(pn::is_muted(2) && pn::is_muted(3), "the mute bit was not read");
    require(!pn::is_muted(0) && !pn::is_muted(1), "a clear mute bit was read as muted");
    require(pn::mute_after(0) == 2 && pn::mute_after(1) == 2, "unmuted did not mute with 2");
    require(pn::mute_after(2) == 0 && pn::mute_after(3) == 0, "muted did not clear to 0");
    std::printf("ok\n");
    return 0;
}
