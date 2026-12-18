// The real pattern_notes.cpp paths on the host: tap-latched fader pages with
// persistent values, held single temporary faders with restore, scene save
// gestures, pattern select, Performance mode and the held-note Brain bypass.
// Stock functions and memory are doubles mapped through host_stock_address.
#include "stock.hpp"
#include "pattern_notes.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace opxy { namespace platform {
namespace pattern_cc {
static bool on = true;
static u32 root = 0, scale_value = 0, quant = 0, order = 0;
static u32 scene_quant = 0;
static u32 queued_scenes[64], queued_scene_count;
static bool brain_on = false;
u32 launches;
void ensure_settings() {}
bool enabled() { return on; }
void set_enabled(bool value) { on = value; }
u32 quantization() { return quant; }
void set_quantization(u32 value) { quant = value; }
u32 scene_quantization() { return scene_quant; }
void set_scene_quantization(u32 value) { scene_quant = value; }
void queue_scene(u32 scene) {
    if (queued_scene_count < 64) queued_scenes[queued_scene_count++] = scene;
}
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
void control_change(u32, u32) { ++launches; }
void controller_update(u32) {}
}
}}

extern "C" {
opxy::u32 sdk_pattern_notes_note_on(opxy::u8*) __asm__("sdk_pattern_notes_note_on");
opxy::u32 sdk_pattern_notes_note_off(opxy::u8*) __asm__("sdk_pattern_notes_note_off");
opxy::u32 sdk_pattern_notes_send_mode() __asm__("sdk_pattern_notes_send_mode");
opxy::u32 sdk_pattern_notes_send_fader(opxy::u32) __asm__("sdk_pattern_notes_send_fader");
opxy::u32 sdk_pattern_notes_active_pattern() __asm__("sdk_pattern_notes_active_pattern");
opxy::u32 sdk_pattern_notes_selected_pattern() __asm__("sdk_pattern_notes_selected_pattern");
opxy::u32 sdk_pattern_notes_mode() __asm__("sdk_pattern_notes_mode");
void sdk_pattern_notes_set_mode(opxy::u32) __asm__("sdk_pattern_notes_set_mode");
opxy::u32 sdk_pattern_notes_key_state(opxy::u32, opxy::u32)
    __asm__("sdk_pattern_notes_key_state");
void sdk_pattern_notes_settings_poll(opxy::u32) __asm__("sdk_pattern_notes_settings_poll");
void sdk_pattern_notes_control_change_hook(opxy::u8*)
    __asm__("sdk_pattern_notes_control_change_hook");
void sdk_pattern_notes_reset() __asm__("sdk_pattern_notes_reset");
opxy::u32 sdk_pattern_notes_brain_start(opxy::u32, opxy::u32, const void*)
    __asm__("sdk_pattern_notes_brain_start");
}

namespace {
using namespace opxy;
using namespace opxy::platform;
namespace pn = opxy::platform::pattern_notes;
const u32 kProjectAt = 0xa0000000;
const u32 kParameters = 0x86bd027c + 0x4080;
const u32 kNoteControllerAt = 0x860c6adc, kNoteMapAt = 0x86bda258;
u32 project_word = kProjectAt, loading, generation = 1;
u32 engine_id;
u8 selected = 0;
u8 project_bytes[0x1000];
u8 note_map[8 * 128];
u8 note_controller[0x3100];
u8 brain_resolved[0x100];
i32 live_word[pattern_cc::kTracks][58], stored_word[pattern_cc::kTracks][58];
u32 live_sets, stored_sets, mute_sets, passed_cc, dirty_marks, last_stored_index;
u8 last_on_note, last_on_velocity;
u32 bend_calls, bend_controller, bend_track, bend_source;
i32 bend_pressure;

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
    (void)flags;
    ++mute_sets;
}
void stock_cc_pass(const void*) { ++passed_cc; }
void stock_dirty() { ++dirty_marks; }
u32 stock_engine(u32) { return engine_id; }
u32 stock_drum(u32 engine) { return engine == 3u || engine == 4u; }
void stock_pitch_bend(u32 controller, u32 track, i32 pressure, u32 source) {
    ++bend_calls;
    bend_controller = controller;
    bend_track = track;
    bend_pressure = pressure;
    bend_source = source;
}
void* stock_pad_region(u32, u32, u32*, u32) { return nullptr; }
u32 stock_brain_map(u32, u32 note, const void*) { return (note + 1u) & 0xffu; }
void stock_popup(const char*, u32, u32, u32) {}

void cc(u8 number, u8 value) {
    u8 record[3] = {0xb0, number, value};
    sdk_pattern_notes_control_change_hook(record);
}
void tap_cc(u8 number) { cc(number, 127); cc(number, 0); }
u32 pad(u8 note) {
    u8 record[0x14] = {};
    record[0] = 0x90;
    record[1] = note;
    record[2] = 127;
    last_on_note = record[1];
    last_on_velocity = record[2];
    const u32 track = sdk_pattern_notes_note_on(record);
    last_on_note = record[1];
    last_on_velocity = record[2];
    if (record[2] == 0) {
        // Stock's note-on handler takes its release path for a silenced press.
        record[0] = 0x90;
        sdk_pattern_notes_note_off(record);
    }
    return track;
}
u32 release_pad(u8 note) {
    u8 record[0x14] = {};
    record[0] = 0x80;
    record[1] = note;
    record[2] = 0;
    const u32 track = sdk_pattern_notes_note_off(record);
    require(record[1] != note || track == pn::kPunchInTrack);
    return track;
}
u32 release_pad_note_on(u8 note) {
    u8 record[0x14] = {};
    record[0] = 0x90;
    record[1] = note;
    record[2] = 0;
    sdk_pattern_notes_note_on(record);
    return sdk_pattern_notes_note_off(record);
}
void hold_button(u8 number) {
    cc(number, 127);
    sdk_pattern_notes_settings_poll(1000);
    sdk_pattern_notes_settings_poll(501000);
}
void reset_memory() {
    sdk_pattern_notes_reset();
    project_word = kProjectAt;
    loading = 0;
    generation = 1;
    selected = 0;
    std::memset(project_bytes, 0, sizeof project_bytes);
    std::memset(note_map, 0, sizeof note_map);
    std::memset(note_controller, 0, sizeof note_controller);
    std::memset(brain_resolved, 0, sizeof brain_resolved);
    brain_resolved[0x78] = 1;  // resolved key C# is not in its C major parent

    for (u32 track = 0; track < pattern_cc::kTracks; ++track)
        for (u32 index = 0; index < 58; ++index) {
            live_word[track][index] = static_cast<i32>(0x10000000u + track * 0x100u + index);
            stored_word[track][index] = live_word[track][index];
        }
    live_sets = stored_sets = mute_sets = passed_cc = dirty_marks = last_stored_index = 0;
    pattern_cc::launches = 0;
    pattern_cc::queued_scene_count = 0;
    pattern_cc::scene_quant = 0;
    engine_id = 0;
    bend_calls = bend_controller = bend_track = bend_source = 0;
    bend_pressure = 0;
    sdk_pattern_notes_reset();
    sdk_pattern_notes_set_mode(pn::kModePatterns);
    sdk_pattern_notes_settings_poll(0);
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
    if (address >= kNoteMapAt && address < kNoteMapAt + sizeof note_map)
        return reinterpret_cast<Address>(note_map) + (address - kNoteMapAt);
    if (address >= kNoteControllerAt && address < kNoteControllerAt + sizeof note_controller)
        return reinterpret_cast<Address>(note_controller) + (address - kNoteControllerAt);
    if (address >= 0x860bf520 && address < 0x860bf520 + sizeof brain_resolved)
        return reinterpret_cast<Address>(brain_resolved) + (address - 0x860bf520);
    if (address == 0x8d5acea8) return reinterpret_cast<Address>(&stock_live_set);
    if (address == 0x8d5acf28) return reinterpret_cast<Address>(&stock_stored_set);
    if (address == 0x8d5934fc) return reinterpret_cast<Address>(&stock_mute);
    if (address == 0x8d58e708) return reinterpret_cast<Address>(&stock_cc_pass);
    if (address == 0x8d585ee8) return reinterpret_cast<Address>(&stock_dirty);
    if (address == 0x8d58781c) return reinterpret_cast<Address>(&stock_engine);
    if (address == 0x8d5b79f0) return reinterpret_cast<Address>(&stock_drum);
    if (address == 0x8d5974e0) return reinterpret_cast<Address>(&stock_pitch_bend);
    if (address == 0x8d58926c) return reinterpret_cast<Address>(&stock_pad_region);
    if (address == 0x8d58c250) return reinterpret_cast<Address>(&stock_brain_map);
    if (address == 0x8d549168) return reinterpret_cast<Address>(&stock_popup);
    std::abort();
}

int main() {
    reset_memory();
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);

    // A tap on the mixer opens the latched volume faders and a second tap
    // closes them. Values sent while open are stored and persist on close.
    reset_memory();
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeVolume);
    pad(51);  // column 0, row_up 4 (-15 dB)
    require(stored_sets == 1 && last_stored_index == 41 && mute_sets == 0);
    require(stored_word[0][41] == pn::pattern_volume_level_word(4));
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(stored_word[0][41] == pn::pattern_volume_level_word(4));
    require(live_word[0][41] == stored_word[0][41]);
    // Tapping pattern select closes a latched page immediately.
    tap_cc(pn::kPatternSend1Cc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeFx1);
    pad(51);  // row_up 4 on track 0 FX I
    require(stored_sets == 2 && last_stored_index == 22);
    require(stored_word[0][22] == pn::pattern_send_level_word(4));
    cc(pn::kPatternSelectCc, 127);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    cc(pn::kPatternSelectCc, 0);
    require(stored_word[0][22] == pn::pattern_send_level_word(4));
    // A different send/mixer tap switches the open page.
    tap_cc(pn::kPatternSend1Cc);
    tap_cc(pn::kPatternSend2Cc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeFx2);
    tap_cc(pn::kPatternSend2Cc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(passed_cc == 0 && pattern_cc::launches == 0);

    // Holding send 1 turns every track column into a temporary fader. It
    // changes each track's live word, refreshes it after stock's bar reload,
    // and restores all saved live words on release.
    reset_memory();
    const i32 saved0 = live_word[0][22], saved1 = live_word[1][22];
    hold_button(pn::kPatternSend1Cc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeFx1);
    pad(51);  // column 0, row_up 4: track 1
    require(sdk_pattern_notes_send_fader(0) == 4);
    require(live_word[0][22] == pn::pattern_send_level_word(4));
    require(stored_word[0][22] == saved0 && stored_sets == 0);
    pad(52);  // column 1, row_up 4: track 2
    require(sdk_pattern_notes_send_fader(1) == 4);
    require(live_word[1][22] == pn::pattern_send_level_word(4));
    require(stored_word[1][22] == saved1 && stored_sets == 0);
    live_word[0][22] = saved0;  // stock's per-bar reload
    sdk_pattern_notes_settings_poll(502000);
    require(live_word[0][22] == pn::pattern_send_level_word(4));
    cc(pn::kPatternSend1Cc, 0);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(live_word[0][22] == saved0 && live_word[1][22] == saved1);
    require(stored_word[0][22] == saved0 && stored_word[1][22] == saved1);

    // Holding the mixer turns every track column into a temporary volume fader
    // and mute pad; volume restores on release and the mute toggle persists.
    reset_memory();
    const i32 saved_volume0 = live_word[0][41], saved_volume1 = live_word[1][41];
    hold_button(pn::kPatternMixerCc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeVolume);
    pad(51);  // column 0, row_up 4: track 1 volume
    require(live_word[0][41] == pn::pattern_volume_level_word(4));
    require(stored_word[0][41] == saved_volume0);
    require(sdk_pattern_notes_send_fader(0) == 4);
    pad(12);  // column 1, bottom row: track 2 mute pad
    require(mute_sets == 1);
    cc(pn::kPatternMixerCc, 0);
    require(live_word[0][41] == saved_volume0 && live_word[1][41] == saved_volume1);
    require(mute_sets == 1);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);

    // A same-buffer project reload bumps the generation: polling ends the
    // held fader without restoring old saved words into the new project.
    reset_memory();
    const i32 before_reload = live_word[1][22];
    hold_button(pn::kPatternSend1Cc);
    pad(52);
    const i32 target = pn::pattern_send_level_word(4);
    const u32 before_live = live_sets;
    ++generation;
    sdk_pattern_notes_settings_poll(503000);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(live_sets == before_live);
    require(live_word[1][22] == target && stored_word[1][22] == before_reload);

    // Disconnect reset while a temporary fader is held restores the saved word.
    reset_memory();
    const i32 saved_reset = live_word[0][22];
    hold_button(pn::kPatternSend1Cc);
    pad(51);
    sdk_pattern_notes_reset();
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(live_word[0][22] == saved_reset && stored_word[0][22] == saved_reset);

    // Scene button hold: tapping an empty scene saves the active scene there;
    // holding Scene and tapping Session saves it to the next empty slot;
    // releasing Scene after a save returns to Pattern view. A normal Scene tap
    // queues scene selection; a long press enters delete view and a pad deletes
    // that scene. Pressing Scene again or Keys leaves delete view.
    reset_memory();
    project_bytes[6] = 0;
    project_bytes[0x98 + 1] = 7;
    cc(pn::kScene, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeScenes);
    pad(11);  // descending bottom-left: scene 56
    require(project_bytes[0x98 + 56 * 33 + 0x20] == 1);
    require(project_bytes[0x98 + 56 * 33 + 1] == 7);
    cc(pn::kScene, 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    // Hold Scene, tap Session: saves the current scene to lowest free slot 1.
    cc(pn::kScene, 127);
    cc(pn::kSession, 127);
    require(project_bytes[0x98 + 1 * 33 + 0x20] == 1);
    require(project_bytes[0x98 + 1 * 33 + 1] == 7);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeScenes);
    cc(pn::kSession, 0);
    cc(pn::kScene, 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    // A normal Scene tap selects a used scene through pattern_cc.
    cc(pn::kScene, 127);
    cc(pn::kScene, 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeScenes);
    pad(11);
    require(pattern_cc::queued_scene_count == 1 && pattern_cc::queued_scenes[0] == 56);
    // Long press Scene enters delete view: used scenes show the delete bit.
    hold_button(pn::kScene);
    require((sdk_pattern_notes_key_state(0, 0) & pn::kLedSceneDelete) != 0);
    pad(11);  // delete scene 56
    require(project_bytes[0x98 + 56 * 33 + 0x20] == 0);
    require(sdk_pattern_notes_key_state(0, 0) == 0);
    cc(pn::kScene, 127);  // leave delete view
    cc(pn::kScene, 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeScenes);
    require((sdk_pattern_notes_key_state(1, 7) & pn::kLedSceneDelete) == 0);
    // Delete view also ends when another mode button (Keys) is pressed.
    sdk_pattern_notes_settings_poll(0);
    hold_button(pn::kScene);
    cc(pn::kScene, 0);
    require((sdk_pattern_notes_key_state(1, 7) & pn::kLedSceneDelete) != 0);
    cc(pn::kKeys, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    cc(pn::kKeys, 0);
    cc(pn::kScene, 127);
    cc(pn::kScene, 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeScenes);
    require((sdk_pattern_notes_key_state(1, 7) & pn::kLedSceneDelete) == 0);

    // Pattern select: holding the purple CC 19 and tapping a pattern selects
    // it for the bars without launching it; its pad shows purple until a
    // normal launch clears the explicit selection.
    reset_memory();
    require(sdk_pattern_notes_active_pattern() == 1);
    require(sdk_pattern_notes_selected_pattern() == 0);
    cc(pn::kPatternSelectCc, 127);
    pad(71);  // track 1, pattern 2 (page 0, row 1)
    require(pattern_cc::launches == 0);
    require(sdk_pattern_notes_active_pattern() == 2);
    require(sdk_pattern_notes_selected_pattern() == 2);
    cc(pn::kPatternSelectCc, 0);
    pad(71);
    require(pattern_cc::launches == 1);
    require(sdk_pattern_notes_active_pattern() == 2);
    require(sdk_pattern_notes_selected_pattern() == 0);

    // Pressing Session while already in Pattern view opens Performance mode;
    // the bottom three rows hold the 24 punch-in FX and pressing one triggers
    // it on track 9. Pressing Session again returns to Pattern view.
    reset_memory();
    cc(pn::kSession, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePerformance);
    cc(pn::kSession, 0);
    require(sdk_pattern_notes_key_state(0, 2) == (1u | 16u));
    require(sdk_pattern_notes_key_state(3, 2) == (1u | 16u));
    require(sdk_pattern_notes_key_state(4, 2) == (1u | 16u));
    require(sdk_pattern_notes_key_state(0, 3) ==
            (1u | opxy::pattern_notes::kLedPerformanceTape));
    require(sdk_pattern_notes_key_state(7, 5) ==
            (1u | opxy::pattern_notes::kLedPerformanceTape));
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedPerformanceSendLow));
    require(sdk_pattern_notes_key_state(7, 7) ==
            (1u | opxy::pattern_notes::kLedPerformanceSendHigh));
    require(pad(31) == pn::kPunchInTrack && last_on_velocity == 127 &&
            last_on_note == 53);  // bottom-left drum group, top row
    require((sdk_pattern_notes_key_state(0, 2) & 4u) != 0);
    require(release_pad(31) == pn::kPunchInTrack);
    require((sdk_pattern_notes_key_state(0, 2) & 4u) == 0);
    // Tape keys play on track 13 (track 14) with velocity and keep their note
    // through the Brain map. Bottom-left is MIDI 53.
    require(pad(41) == pn::kTapeTrack && last_on_note == 53 &&
            last_on_velocity == 127);
    require((sdk_pattern_notes_key_state(0, 3) & 4u) != 0);
    require(sdk_pattern_notes_brain_start(pn::kTapeTrack, 53, nullptr) == 53);
    require(release_pad(41) == pn::kTapeTrack);
    require(sdk_pattern_notes_brain_start(pn::kTapeTrack, 53, nullptr) == 54);
    require(pad(68) == pn::kTapeTrack && last_on_note == 76 &&
            last_on_velocity == 127);  // top-right tape key
    require(release_pad(68) == pn::kTapeTrack);
    // Send rows: lower top row (row_up 6) sets tracks 1 to 8 to 30%, top row
    // (row_up 7) to 75%, on both FX I and FX II; the press plays no note.
    require(pad(71) == 0 && last_on_velocity == 0);
    // row_up 6, column 0: track 1, 30%
    require(stored_word[0][22] == 0x26666666 &&
            stored_word[0][23] == 0x26666666);
    require(pad(88) == 0 && last_on_velocity == 0);
    // row_up 7, column 7: track 8, 75%
    require(stored_word[7][22] == 0x60000000 &&
            stored_word[7][23] == 0x60000000);
    require(stored_sets == 4);
    cc(pn::kSession, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    cc(pn::kSession, 0);

    // Stuck-note guard: a Launchpad Keys note keeps its mapped pitch through
    // stock's Brain map (start and per-tick remap) so its release matches;
    // other notes still take the stock map.
    reset_memory();
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require(pad(81) == 0);  // top-left chromatic: MIDI 83, track 1
    require(sdk_pattern_notes_brain_start(0, 83, nullptr) == 83);
    require(sdk_pattern_notes_brain_start(0, 60, nullptr) == 61);
    release_pad(81);
    require(sdk_pattern_notes_brain_start(0, 83, nullptr) == 84);
    // Two pads that map to the same pitch: the second press is suppressed and
    // does not own the note. The owner's release must release the note even
    // when the suppressed pad's release is missing.
    reset_memory();
    tap_cc(pn::kKeys);
    require(pad(21) == 0);  // column 0, row_up 1: MIDI 53
    require(pad(16) == 0 && last_on_velocity == 0);  // same pitch, suppressed
    {
        u8 record[0x14] = {};
        record[0] = 0x80;
        record[1] = 21;
        require(sdk_pattern_notes_note_off(record) == 0);
        require(record[1] == 53);
        require((record[0x11] & 1u) != 0);
        // Pad 16 is still down with no release. A new press of pad 21 must
        // start the note, and pad 16's late release must not cut it.
        require(pad(21) == 0 && last_on_velocity == 127 && last_on_note == 53);
        record[0] = 0x80;
        record[1] = 16;
        require(sdk_pattern_notes_note_off(record) == 0);
        require(record[1] != 53);
        record[0] = 0x80;
        record[1] = 21;
        require(sdk_pattern_notes_note_off(record) == 0);
        require(record[1] == 53);
    }

    // Hybrid Keys mode on an instrument track: pressing Keys again in Keys
    // mode shrinks the isomorphic grid to 6x6, puts the 12 melodic punch-in
    // FX in the top 6x2 box, sets pitch bend pads in the bottom two rows of
    // column 7 and a track volume slider in column 8. Pressing Keys again
    // returns to the full 8x8 grid.
    reset_memory();
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require((sdk_pattern_notes_key_state(0, 7) & 16u) == 0);
    require((sdk_pattern_notes_key_state(7, 7) & 64u) == 0);
    tap_cc(pn::kKeys);
    // 6x6 grid: bottom-left still C (MIDI 48), top-right of the grid MIDI 78;
    // cells outside the grid and not controls are dark.
    require(sdk_pattern_notes_key_state(0, 0) == 3u);
    require(sdk_pattern_notes_key_state(5, 5) == 1u);
    require(sdk_pattern_notes_key_state(6, 2) == 0);
    require(sdk_pattern_notes_key_state(6, 7) == 0);
    require((sdk_pattern_notes_key_state(7, 7) & 64u) != 0);
    // Top 6x2 box: melodic punch-in FX MIDI 65..76 on track 9.
    require(sdk_pattern_notes_key_state(0, 7) == (1u | 16u));
    require(sdk_pattern_notes_key_state(5, 6) == (1u | 16u));
    require(pad(81) == pn::kPunchInTrack && last_on_note == 65 &&
            last_on_velocity == 127);
    require((sdk_pattern_notes_key_state(0, 7) & 4u) != 0);
    require(release_pad(81) == pn::kPunchInTrack);
    require(pad(76) == pn::kPunchInTrack && last_on_note == 76);
    require(release_pad(76) == pn::kPunchInTrack);
    require(pad(11) == 0 && last_on_note == 48 && last_on_velocity == 127);
    release_pad(11);
    require(pad(66) == 0 && last_on_note == 78 && last_on_velocity == 127);
    release_pad(66);
    require(pad(37) == 0 && last_on_velocity == 0);  // column 6, row_up 2: dark
    // Far right column: track volume slider uses the track volume levels;
    // pressing a pad sets the selected track's stored and live volume.
    live_word[0][41] = pn::track_volume_slider_word(2);
    require(sdk_pattern_notes_key_state(7, 5) == (1u | 64u | 128u));
    require(sdk_pattern_notes_key_state(7, 7) == (1u | 64u));
    stored_sets = 0;
    require(pad(88) == 0 && last_on_velocity == 0);  // top: maximum
    require(stored_sets == 1 && last_stored_index == 41);
    require(stored_word[0][41] == pn::track_volume_slider_word(0));
    require(live_word[0][41] == pn::track_volume_slider_word(0));
    require(pad(68) == 0 && last_on_velocity == 0);  // row 2: 0 dB
    require(stored_word[0][41] == pn::track_volume_slider_word(2));
    require(pad(18) == 0 && last_on_velocity == 0);  // bottom: off
    require(stored_word[0][41] == pn::track_volume_slider_word(7));
    // Column 7 bottom two pads: row 0 bends down, row 1 bends up, full range;
    // release returns to center. Both Release forms clear the bend.
    bend_calls = 0;
    require(pad(17) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(1000);
    require(bend_calls == 1 && bend_controller == 0x860c6adc &&
            bend_track == 0 && bend_pressure == -8191 && bend_source == 0);
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown | 4u));
    release_pad_note_on(17);
    sdk_pattern_notes_settings_poll(2000);
    require(bend_calls == 2 && bend_track == 0 && bend_pressure == 0);
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown));
    require(pad(27) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(3000);
    require(bend_calls == 3 && bend_pressure == 8191);
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp | 4u));
    release_pad(27);
    sdk_pattern_notes_settings_poll(4000);
    require(bend_calls == 4 && bend_track == 0 && bend_pressure == 0);
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp));
    // Changing track while a bend is held clears the bend on the old track.
    require(pad(17) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(5000);
    require(bend_pressure == -8191 && bend_track == 0);
    tap_cc(79);  // select track 2 (CC 89 - 10)
    sdk_pattern_notes_settings_poll(6000);
    require(bend_track == 0 && bend_pressure == 0);
    release_pad_note_on(17);
    // Pressing Keys again returns to the full 8x8 grid; leaving Keys mode
    // clears hybrid so the next Keys entry starts on the full grid.
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(0, 7) & 16u) == 0);
    require((sdk_pattern_notes_key_state(7, 7) & 64u) == 0);
    require((sdk_pattern_notes_key_state(7, 7) & 1u) != 0);
    require((sdk_pattern_notes_key_state(6, 0) &
             (opxy::pattern_notes::kLedPitchBendDown |
              opxy::pattern_notes::kLedPitchBendUp)) == 0);
    require((sdk_pattern_notes_key_state(6, 0) & 1u) != 0);
    tap_cc(pn::kKeys);  // hybrid on
    require((sdk_pattern_notes_key_state(0, 7) & 16u) != 0);
    tap_cc(pn::kSession);  // leave Keys for Pattern view
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    tap_cc(pn::kKeys);  // Keys again: normal grid
    require((sdk_pattern_notes_key_state(0, 7) & 16u) == 0);
    // On a drum track pressing Keys again keeps the drum layout.
    reset_memory();
    engine_id = 3;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require((sdk_pattern_notes_key_state(0, 0) & 8u) != 0);
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(0, 0) & 8u) != 0);
    require((sdk_pattern_notes_key_state(6, 0) &
             (opxy::pattern_notes::kLedPitchBendDown |
              opxy::pattern_notes::kLedPitchBendUp)) == 0);
    require(sdk_pattern_notes_key_state(6, 0) == 0);

    // User settings: launch quantization and scene launch quantization are
    // single cycle buttons; scene order toggles next to scene launch quant.
    reset_memory();
    cc(pn::kUser, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeSettings);
    pattern_cc::quant = 0;
    pattern_cc::scene_quant = 0;
    pattern_cc::order = 0;
    pad(31);  // launch quantization: column 0, row_up 2
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::quant == 1);
    pad(31);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::quant == 2);
    pattern_cc::quant = opxy::platform::pattern_cc::kQuantizationChoices - 1;
    pad(31);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::quant == 0);
    pad(21);  // scene launch quantization: column 0, row_up 1
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::scene_quant == 1);
    pad(21);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::scene_quant == 2);
    pad(22);  // scene order: column 1, row_up 1
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::order == 1);
    pad(22);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::order == 0);
    pad(11);  // enable: column 0, row_up 0
    sdk_pattern_notes_settings_poll(0);
    require(!pattern_cc::enabled());
    pad(11);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::enabled());
    cc(pn::kUser, 0);

    // USB-MIDI cable 1 duplicates: keep cable 0 events and put a cable 1
    // sentinel after them so stock's parser stops after the kept events.
    {
        u8 data[16] = {0x09, 0x90, 0x18, 0x00, 0x19, 0x90, 0x18, 0x00,
                       0x09, 0x90, 0x1a, 0x00, 0x19, 0x90, 0x1a, 0x00};
        pn::compact_usb_midi_packets(data, sizeof data);
        require(data[0] == 0x09 && data[1] == 0x90 && data[2] == 0x18 && data[3] == 0x00);
        require(data[4] == 0x09 && data[5] == 0x90 && data[6] == 0x1a && data[7] == 0x00);
        require(data[8] == 0x19 && data[9] == 0x00 && data[10] == 0x00 && data[11] == 0x00);
        u8 one[8] = {0x09, 0x90, 0x1a, 0x7f, 0x19, 0x90, 0x1a, 0x7f};
        pn::compact_usb_midi_packets(one, sizeof one);
        require(one[0] == 0x09 && one[1] == 0x90 && one[2] == 0x1a && one[3] == 0x7f);
        require(one[4] == 0x19 && one[5] == 0x00 && one[6] == 0x00 && one[7] == 0x00);
        u8 clean[8] = {0x09, 0x90, 0x18, 0x00, 0x09, 0x90, 0x1a, 0x00};
        pn::compact_usb_midi_packets(clean, sizeof clean);
        require(clean[0] == 0x09 && clean[4] == 0x09 && clean[6] == 0x1a);
        u8 none[8] = {0x19, 0x90, 0x18, 0x00, 0x19, 0x90, 0x1a, 0x00};
        pn::compact_usb_midi_packets(none, sizeof none);
        require(none[0] == 0x19 && none[1] == 0x00 && none[2] == 0x00 && none[3] == 0x00);
    }

    std::puts("ok");
    return 0;
}
