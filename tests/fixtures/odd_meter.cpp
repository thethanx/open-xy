// Host checks for the odd_meter note filter, position jump and scale rules.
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
    CHECK(effective_length(30, kSevenEight) == 28);
    CHECK(effective_length(31, kSevenEight) == 28);

    CHECK(effective_scale(kScaleOne, kFourFour) == kScaleOne);
    CHECK(effective_scale(kScaleOne, kFiveFour) == kScaleHalf);
    CHECK(effective_scale(kScaleOne, kTwelveEight) == kScaleHalf);
    CHECK(effective_scale(kScaleOne, kSevenEight) == kScaleOne);
    CHECK(effective_scale(4, kFiveFour) == 4);

    // Position jump: played steps stay, dropped steps go to the next bar start.
    const i32 s = static_cast<i32>(kStepUnits);
    CHECK(jump_position(0, kSevenEight) == 0);
    CHECK(jump_position(13 * s, kSevenEight) == 13 * s);
    CHECK(jump_position(14 * s, kSevenEight) == 16 * s);
    CHECK(jump_position(15 * s + 100, kSevenEight) == 17 * s + 100);
    CHECK(jump_position(30 * s, kSevenEight) == 32 * s);
    CHECK(jump_position(29 * s + 5, kSevenEight) == 29 * s + 5);
    CHECK(jump_position(12 * s, kThreeFour) == 16 * s);
    CHECK(jump_position(28 * s, kThreeFour) == 32 * s);
    CHECK(jump_position(10 * s, kFiveFour) == 16 * s);
    CHECK(jump_position(14 * s, kFourFour) == 14 * s);
    CHECK(jump_position(14 * s, 0xff) == 14 * s);
    CHECK(jump_position(-5, kSevenEight) == -5);
    CHECK(jump_position(32 * s, kSevenEight) == 32 * s);
    CHECK(jump_position(16 * s + 13 * s, kThreeFour) == 33 * s);

    // 3/4: keep steps 0..11 of each bar, drop 12..15; positions are unchanged.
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
    CHECK(out.slots[2].note.position == 16 * 480 && out.slots[2].note.pitch == 63);
    CHECK(out.slots[3].note.position == 27 * 480 && out.slots[3].note.pitch == 64);
    bool used[notes::capacity];
    CHECK(notes::valid(out, used));

    // 5/4: 10 steps; bar 2 step 1 stays at 16, step 9 stays at 25.
    notes::Note five[3] = {note(9 * 480, 70), note(10 * 480, 71), note(25 * 480, 72)};
    notes::Container fivein = list(five, 3);
    CHECK(project(fivein, kFiveFour, out));
    CHECK(out.count == 2);
    CHECK(out.slots[0].note.pitch == 70 && out.slots[0].note.position == 9 * 480);
    CHECK(out.slots[1].note.pitch == 72 && out.slots[1].note.position == 25 * 480);

    // 7/8: 14 steps.
    notes::Note seven[3] = {note(13 * 480, 80), note(14 * 480, 81), note(30 * 480, 82)};
    notes::Container sevenin = list(seven, 3);
    CHECK(project(sevenin, kSevenEight, out));
    CHECK(out.count == 1 && out.slots[0].note.pitch == 80);

    // 4/4 is left untouched.
    CHECK(!project(source, kFourFour, out));
    return 0;
}
