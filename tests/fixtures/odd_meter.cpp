// Host checks for the odd_meter projection, length and scale rules.
#include "odd_meter.hpp"
#include "note_container.hpp"
#include <cstdio>
using namespace opxy;
using namespace opxy::platform;
using namespace opxy::platform::odd_meter;

#define CHECK(v) do { if (!(v)) { std::printf("line %d: %s\n", __LINE__, #v); return 1; } } while (false)

static notes::Note note(i32 position, u8 pitch = 60, u32 length = 240) {
    return notes::Note{position, length, pitch, 100, 0, 0};
}
static notes::Container list(notes::Note* items, u32 count) {
    notes::Container c = {};
    for (u32 i = 0; i < count; ++i) c.slots[i].note = items[i];
    for (u32 i = 0; i < count; ++i) {
        c.slots[i].previous = i ? static_cast<i16>(i - 1) : -1;
        c.slots[i].next = i + 1 < count ? static_cast<i16>(i + 1) : -1;
    }
    for (u32 i = count; i < notes::capacity; ++i) c.slots[i].next = i + 1 < notes::capacity ? static_cast<i16>(i + 1) : -1;
    c.head = count ? 0 : -1;
    c.tail = count ? static_cast<i16>(count - 1) : -1;
    c.free = count < notes::capacity ? static_cast<i16>(count) : -1;
    c.count = static_cast<i16>(count);
    return c;
}

int main() {
    CHECK(bar_steps(kThreeFour) == 12);
    CHECK(bar_steps(kFourFour) == 16);
    CHECK(bar_steps(kFiveFour) == 10);
    CHECK(bar_steps(kSixEight) == 12);
    CHECK(bar_steps(kSevenEight) == 14);
    CHECK(bar_steps(kTwelveEight) == 12);
    CHECK(bar_steps(0) == 12 && bar_steps(0xff) == 16 &&
          !active(kFourFour) && active(kSevenEight));

    CHECK(effective_length(64, kFourFour) == 64);
    CHECK(effective_length(64, kThreeFour) == 48);
    CHECK(effective_length(64, kFiveFour) == 40);
    CHECK(effective_length(64, kSevenEight) == 56);
    CHECK(effective_length(12, kThreeFour) == 12);
    CHECK(effective_length(20, kThreeFour) == 16);
    CHECK(effective_length(0, kThreeFour) == 0);

    CHECK(effective_scale(kScaleOne, kFourFour) == kScaleOne);
    CHECK(effective_scale(kScaleOne, kFiveFour) == kScaleHalf);
    CHECK(effective_scale(kScaleOne, kTwelveEight) == kScaleHalf);
    CHECK(effective_scale(kScaleOne, kSevenEight) == kScaleOne);
    CHECK(effective_scale(4, kFiveFour) == 4);


    // 3/4: keep steps 0..11 of each bar, drop 12..15, shift bar 2 left by 4.
    notes::Note in[6] = {
        note(0, 60), note(11 * 480, 61), note(12 * 480, 62),
        note(16 * 480, 63), note(27 * 480, 64), note(28 * 480, 65),
    };
    notes::Container source = list(in, 6);
    notes::Container out = {};
    CHECK(project(source, kThreeFour, out));
    CHECK(out.count == 4);
    CHECK(out.slots[0].note.position == 0 && out.slots[0].note.pitch == 60);
    CHECK(out.slots[1].note.position == 11 * 480 && out.slots[1].note.pitch == 61);
    CHECK(out.slots[2].note.position == 12 * 480 && out.slots[2].note.pitch == 63);
    CHECK(out.slots[3].note.position == 23 * 480 && out.slots[3].note.pitch == 64);
    bool used[notes::capacity];
    CHECK(notes::valid(out, used));

    // 5/4: 10 steps; a two-bar pattern keeps step 9 of bar 2 at 10 + 9 = 19.
    notes::Note five[3] = {note(9 * 480, 70), note(10 * 480, 71), note(25 * 480, 72)};
    notes::Container fivein = list(five, 3);
    CHECK(project(fivein, kFiveFour, out));
    CHECK(out.count == 2);
    CHECK(out.slots[0].note.pitch == 70 && out.slots[0].note.position == 9 * 480);
    CHECK(out.slots[1].note.pitch == 72 && out.slots[1].note.position == 19 * 480);

    // 7/8: 14 steps.
    notes::Note seven[2] = {note(13 * 480, 80), note(14 * 480, 81)};
    notes::Container sevenin = list(seven, 2);
    CHECK(project(sevenin, kSevenEight, out));
    CHECK(out.count == 1 && out.slots[0].note.pitch == 80);

    // 4/4 is left untouched.
    CHECK(!project(source, kFourFour, out));
    return 0;
}
