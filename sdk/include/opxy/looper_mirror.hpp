// Found Motive patch (Looper 004a): a read-only mirror of the Aux 5 looper's state
// on the audio board, written by the looper extension's audio side once a block and
// read by the Looper screen machine's track stage on the same board, which sends it
// to its own screen through the SDK's audio snapshots (docs/display.md). The two
// boards share no memory: the mirror is only ever used on the audio board.
// The array is defined in registration.cpp, which every build links, so either
// part links without the other (an absent looper leaves it all zero).
#pragma once
#include <opxy/core/Types.hpp>

namespace opxy { namespace looper_mirror {
const u32 words = 14;
// Word 0: a count of the looper's audio blocks (moves while Aux 5 processes).
// Word 1: bit 0 playing, bits 1-2 the selected loop, bits 4-15 tempo (tenths of
// BPM), bits 16-31 the bar counter.
// Words 2 + 3 i (loop i): bits 0-1 state (0 empty, 1 armed, 2 rec, 3 loop), bits 2-3
// mode (0 stop, 1 play, 2 overdub), bit 4 will play when the transport starts,
// bit 5 waiting for memory, bits 8-12 loop bars, bits 16-20 armed bars, bits
// 24-28 the next take's bars. Words 3 + 3 i: the play position (loop) or frames
// recorded (rec). Words 4 + 3 i: the loop length (loop) or the take's length (rec).
const u32 kEmpty = 0, kArmed = 1, kRec = 2, kLoop = 3;
// 004d: the screen board's copy (gui()): the 14 words above, rebuilt by the looper
// extension's GUI tick from the card route (word 0 moves on every tick while the
// route is fresh), then word 14 the card route's reads that brought new data and
// word 15 the GUI ticks. Words 3 + 3 i and 4 + 3 i count GUI ticks within the loop
// and the loop's length in ticks (only their ratio is drawn).
const u32 gui_words = 16;
// 004d: the Looper screen's audio snapshot adds word 14, its track stage's own block
// count, and word 15, kStageMark, so the screen can tell which link breaks.
const u32 snapshot_words = 16, kStageMark = 0x4c4f4f50u;
const u32 kStop = 0, kPlay = 1, kDub = 2;
// 004g: the Looper screen's own words on the screen board (screen()): word 0 counts
// the frames it draws, word 1 is 1 while a link is live, words 2-15 the 14 words it
// draws from (either route), for the looper's engine-page controls.
const u32 screen_words = 2 + words;
// 004h: more of a loop's word: bit 6 reversed (or to be, once recorded), bit 7 the loop
// (or the take) is 1/2 bar (its bars field says 1), bit 13 the next take is 1/2 bar.
const u32 kReverse = 1u << 6, kHalf = 1u << 7, kNextHalf = 1u << 13;
// 004h: an extension takes the Looper screen's unshifted encoder turns (tracks 1-8,
// engine page) by setting engine_turn(): steps signed detents; true takes the turn.
using EngineTurn = bool (*)(u32 track, u32 position, i32 steps);
inline u32 slot_word(u32 state, u32 mode, bool will_play, bool waiting, u32 loop_bars, u32 armed_bars, u32 next_bars) {
    return (state & 3u) | (mode & 3u) << 2 | (will_play ? 16u : 0u) | (waiting ? 32u : 0u) |
           (loop_bars & 31u) << 8 | (armed_bars & 31u) << 16 | (next_bars & 31u) << 24;
}
inline u32 head_word(bool playing, u32 slot, u32 bpm_x10, u32 bar) {
    return (playing ? 1u : 0u) | (slot & 3u) << 1 | (bpm_x10 < 4096 ? bpm_x10 : 4095u) << 4 | (bar & 0xffffu) << 16;
}
}}

#if defined(__bfin__)
extern "C" volatile opxy::u32 sdk_fm_looper_mirror[opxy::looper_mirror::words] __asm__("sdk_fm_looper_mirror");
extern "C" volatile opxy::u32 sdk_fm_looper_gui[opxy::looper_mirror::gui_words] __asm__("sdk_fm_looper_gui");
extern "C" volatile opxy::u32 sdk_fm_looper_screen[opxy::looper_mirror::screen_words] __asm__("sdk_fm_looper_screen");
namespace opxy { namespace looper_mirror {
inline volatile u32* mirror() { return sdk_fm_looper_mirror; }
inline volatile u32* gui() { return sdk_fm_looper_gui; }
// 004g: the Looper screen's frame count (screen board), for the engine-page controls.
inline volatile u32* screen() { return sdk_fm_looper_screen; }
}}
extern "C" opxy::looper_mirror::EngineTurn sdk_fm_engine_turn __asm__("sdk_fm_engine_turn");
namespace opxy { namespace looper_mirror {
inline EngineTurn& engine_turn() { return sdk_fm_engine_turn; }
}}
#else
namespace opxy { namespace looper_mirror {
// Host and browser builds: a local stand-in (no looper there).
inline volatile u32* mirror() { static volatile u32 local[words]; return local; }
inline volatile u32* gui() { static volatile u32 local[gui_words]; return local; }
inline volatile u32* screen() { static volatile u32 local[screen_words]; return local; }
inline EngineTurn& engine_turn() { static EngineTurn local; return local; }
}}
#endif
