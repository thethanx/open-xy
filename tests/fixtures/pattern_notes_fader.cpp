// The real pattern_notes.cpp fader paths on the host: CC 29 tap enters and
// leaves volume mode without muting, sends save/refresh/restore live words,
// a changed project generation or pointer skips restore, and reset (disconnect)
// ends a held fader and restores its send. Stock functions and memory are
// doubles mapped through host_stock_address.
#include "stock.hpp"
#include "pattern_notes.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace opxy { namespace platform {
namespace pattern_cc {
static bool on = true;
static u32 root = 0, scale_value = 0, quant = 0, order = 0;
static bool brain_on = false;
void ensure_settings() {}
bool enabled() { return on; }
void set_enabled(bool value) { on = value; }
u32 quantization() { return quant; }
void set_quantization(u32 value) { quant = value; }
u32 root_note() { return root; }
void set_root_note(u32 value) { root = value; }
u32 scale() { return scale_value; }
void set_scale(u32 value) { scale_value = value; }
bool brain() { return brain_on; }
void set_brain(bool value) { brain_on = value; }
u32 scene_order() { return order; }
void set_scene_order(u32 value) { order = value; }
u32 pattern_count(u32 track) { return track < kTracks ? 16 : 0; }
u32 pattern_bars(u32, u32) { return 1; }
u32 pattern_playing_bar(u32) { return 0; }
u32 queued(u32) { return 0; }
void queue_create(u32) {}
void queue_length(u32, u32, u32) {}
void control_change(u32, u32) {}
void controller_update(u32) {}
}
}}

extern "C" {
opxy::u8 sdk_pattern_notes_note_on(opxy::u8*) __asm__("sdk_pattern_notes_note_on");
opxy::u32 sdk_pattern_notes_send_mode() __asm__("sdk_pattern_notes_send_mode");
opxy::u32 sdk_pattern_notes_send_fader(opxy::u32) __asm__("sdk_pattern_notes_send_fader");
void sdk_pattern_notes_settings_poll(opxy::u32) __asm__("sdk_pattern_notes_settings_poll");
void sdk_pattern_notes_control_change_hook(opxy::u8*)
    __asm__("sdk_pattern_notes_control_change_hook");
void sdk_pattern_notes_reset() __asm__("sdk_pattern_notes_reset");
}

namespace {
using namespace opxy;
using namespace opxy::platform;
namespace pn = opxy::platform::pattern_notes;
const u32 kProjectAt = 0xa0000000;
const u32 kParameters = 0x86bd027c + 0x4080;
u32 project_word = kProjectAt, loading, generation = 1;
u8 selected = 0;
u8 project_bytes[0x300];
i32 live_word[pattern_cc::kTracks][58], stored_word[pattern_cc::kTracks][58];
u32 live_sets, stored_sets, mute_sets, passed_cc, last_stored_index;

void require_at(bool ok, int line) {
    if (!ok) { std::fprintf(stderr, "line %d\n", line); std::abort(); }
}
#define require(ok) require_at(ok, __LINE__)

void stock_live_set(u32 project, u32 track, u32 index, i32 value) {
    require(project == 0x86bd027c && track < pattern_cc::kTracks && index < 58);
    live_word[track][index] = value;
    ++live_sets;
}
void stock_stored_set(u32 project, u32 track, u32 index, i32 value) {
    require(project == 0x86bd027c && track < pattern_cc::kTracks && index < 58);
    stored_word[track][index] = value;
    live_word[track][index] = value;
    last_stored_index = index;
    ++stored_sets;
}
void stock_mute(u32 controller, u32 track, u32 flags) {
    require(controller == 0x860c6adc && track < pattern_cc::kTracks);
    ++mute_sets;
    (void)flags;
}
void stock_cc_pass(const void*) { ++passed_cc; }

void cc(u8 number, u8 value) {
    u8 record[3] = {0xb0, number, value};
    sdk_pattern_notes_control_change_hook(record);
}
void pad(u8 note) {
    u8 record[0x14] = {};
    record[0] = 0x90;
    record[1] = note;
    record[2] = 127;
    sdk_pattern_notes_note_on(record);
}
void reset_memory() {
    project_word = kProjectAt;
    loading = 0;
    generation = 1;
    selected = 0;
    std::memset(project_bytes, 0, sizeof project_bytes);
    for (u32 track = 0; track < pattern_cc::kTracks; ++track)
        for (u32 index = 0; index < 58; ++index) {
            live_word[track][index] = static_cast<i32>(0x10000000u + track * 0x100u + index);
            stored_word[track][index] = live_word[track][index];
        }
    live_sets = stored_sets = mute_sets = passed_cc = last_stored_index = 0;
    sdk_pattern_notes_reset();
}
}

Address opxy::platform::host_stock_address(Address address) {
    if (address == 0x840a0524) return reinterpret_cast<Address>(&project_word);
    if (address == 0x840a0528) return reinterpret_cast<Address>(&loading);
    if (address == 0x840a0534) return reinterpret_cast<Address>(&selected);
    if (address == 0x840a0538) return reinterpret_cast<Address>(&generation);
    if (address >= kParameters && address < kParameters + sizeof live_word)
        return reinterpret_cast<Address>(live_word) + (address - kParameters);
    if (address >= kProjectAt && address < kProjectAt + sizeof project_bytes)
        return reinterpret_cast<Address>(project_bytes) + (address - kProjectAt);
    if (address == 0x8d5acea8) return reinterpret_cast<Address>(&stock_live_set);
    if (address == 0x8d5acf28) return reinterpret_cast<Address>(&stock_stored_set);
    if (address == 0x8d5934fc) return reinterpret_cast<Address>(&stock_mute);
    if (address == 0x8d58e708) return reinterpret_cast<Address>(&stock_cc_pass);
    std::abort();
}

int main() {
    reset_memory();
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);

    // A mixer tap enters volume mode on press and leaves it on release. It
    // consumes both messages, reaches no mute setter and no stock CC handler.
    cc(pn::kPatternMixerCc, 127);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeVolume);
    cc(pn::kPatternMixerCc, 0);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(mute_sets == 0 && passed_cc == 0 && live_sets == 0);

    // Holding the mixer turns a grid pad into track volume (parameter 41) and
    // does not mute. Note 51 is column 0, row_up 4 (-15 dB).
    cc(pn::kPatternMixerCc, 127);
    pad(51);
    require(stored_sets == 1 && last_stored_index == 41 && mute_sets == 0);
    require(stored_word[0][41] == pn::pattern_volume_level_word(4));
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeVolume);
    cc(pn::kPatternMixerCc, 0);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);

    // Send 1 saves all tracks' live words, a pad writes row 4 to track 0, and
    // settings_poll reapplies the target after stock's bar reload resets the
    // live word. Releasing restores the saved live word; stored words stay.
    reset_memory();
    const i32 saved = live_word[0][22];
    cc(pn::kPatternSend1Cc, 127);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeFx1);
    pad(51);
    require(sdk_pattern_notes_send_fader(0) == 4);
    require(live_word[0][22] == pn::pattern_send_level_word(4));
    require(stored_word[0][22] == saved);
    live_word[0][22] = saved;  // stock's per-bar reload
    sdk_pattern_notes_settings_poll(0);
    require(live_word[0][22] == pn::pattern_send_level_word(4));
    require(live_sets == 2 && stored_sets == 0);
    cc(pn::kPatternSend1Cc, 0);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(live_word[0][22] == saved && stored_word[0][22] == saved);
    require(live_sets == 3);

    // A same-buffer project reload bumps the generation: polling ends the
    // fader without restoring old saved words into the new project.
    reset_memory();
    cc(pn::kPatternSend1Cc, 127);
    pad(51);
    live_word[0][22] = pn::pattern_send_level_word(4);
    const u32 before = live_sets;
    ++generation;
    sdk_pattern_notes_settings_poll(0);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(live_sets == before);
    require(live_word[0][22] == pn::pattern_send_level_word(4));
    require(stored_word[0][22] == saved);

    // Disconnect reset while a send is held restores the saved live word.
    reset_memory();
    cc(pn::kPatternSend1Cc, 127);
    pad(51);
    live_word[0][22] = pn::pattern_send_level_word(4);
    const u32 before_reset = live_sets;
    sdk_pattern_notes_reset();
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(live_word[0][22] == saved && stored_word[0][22] == saved);
    require(live_sets == before_reset + 1);

    std::puts("ok");
    return 0;
}
