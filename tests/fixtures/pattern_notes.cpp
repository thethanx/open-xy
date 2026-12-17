// The pattern_notes capability's pure part (pattern_notes.hpp): which pad note
// names which track and pattern, and which notes are not grid cells.
#include <cstdio>
#include <cstdlib>
#include "pattern_notes.hpp"

using namespace opxy;
namespace pn = opxy::platform::pattern_notes;

namespace {
void require(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}
bool taken(u32 note, u32 expected_track, u32 expected_pattern) {
    u32 track = 0xffffffff, pattern = 0xffffffff;
    if (!pn::request_for(note, track, pattern)) return false;
    return track == expected_track && pattern == expected_pattern;
}
}

int main() {
    // The four corners of the 8x8 grid: top-left is track 0, pattern 0; the
    // bottom-right is track 7, pattern 7.
    require(taken(81, 0, 0), "note 81 is not track 1 pattern 1");
    require(taken(88, 7, 0), "note 88 is not track 8 pattern 1");
    require(taken(11, 0, 7), "note 11 is not track 1 pattern 8");
    require(taken(18, 7, 7), "note 18 is not track 8 pattern 8");
    // Every grid cell names its own column and row.
    for (u32 row = 0; row < 8; ++row)
        for (u32 column = 0; column < 8; ++column)
            require(taken((7 - row) * 10 + column + 11, column, row), "a grid cell named the wrong pattern");
    // Notes outside the grid take nothing and leave the outputs alone.
    const u32 outside[] = {0, 10, 19, 20, 29, 79, 80, 89, 90, 91, 99, 100, 127};
    for (u32 note : outside) {
        u32 track = 0x1234, pattern = 0x5678;
        require(!pn::request_for(note, track, pattern), "a note outside the grid was taken");
        require(track == 0x1234 && pattern == 0x5678, "a refused note wrote an output");
    }
    std::printf("ok\n");
    return 0;
}
