// The real pattern_notes.cpp paths on the host: tap-latched fader pages with
// persistent values, held single temporary faders with restore, scene save
// gestures, the Shift pad, Performance mode and the held-note Brain bypass.
// Stock functions and memory are doubles mapped through host_stock_address.
#include "Stock.hpp"
#include "PatternNotes.hpp"
#include "NoteContainer.hpp"
#include "MachineRecord.hpp"
#include <opxy/detail/LooperMirror.hpp>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace opxy { namespace platform {
namespace pattern_cc {
static bool on = true;
static u32 root = 0, scale_value = 0, quant = 0, order = 0;
static u32 custom_mask_value = 0xfff;
static u32 scene_quant = 0, new_bars = 1;
static u32 queued_scenes[64], queued_scene_count, queued_scene_value;
static bool brain_on = false, empty_pattern = true;
static bool pattern_filled[16];
static u32 pattern_count_value = 16, bars_value = 1, playing_bar_value = 0;
static u32 copy_calls, last_copy_track, last_copy_source, last_copy_target;
static u32 length_calls, last_length_track, last_length_pattern, last_length_bars;
static u32 delete_calls, last_delete_track, last_delete_pattern;
static u32 create_calls;
u32 launches;
void ensure_settings() {}
bool enabled() { return on; }
void set_enabled(bool value) { on = value; }
u32 quantization() { return quant; }
void set_quantization(u32 value) { quant = value; }
u32 scene_quantization() { return scene_quant; }
void set_scene_quantization(u32 value) { scene_quant = value; }
u32 new_pattern_length() { return new_bars; }
void set_new_pattern_length(u32 value) { new_bars = value; }
u32 default_key_mode() { return opxy::platform::pattern_cc::kKeyModeKeysPage; }
void set_default_key_mode(u32) {}
void queue_scene(u32 scene) {
    if (queued_scene_count < 64) queued_scenes[queued_scene_count++] = scene;
}
u32 queued_scene() { return queued_scene_value; }
u32 root_note() { return root; }
void set_root_note(u32 value) { root = value; brain_on = false; }
u32 scale() { return scale_value; }
void set_scale(u32 value) { scale_value = value; brain_on = false; }
u32 custom_mask() { return (custom_mask_value & 0xfff) | 1u; }
void set_custom_mask(u32 value) { custom_mask_value = (value & 0xfff) | 1u; }
void set_custom_key(u32 value_root, u32 value_mask) {
    root = value_root;
    custom_mask_value = (value_mask & 0xfff) | 1u;
    scale_value = kScaleCustom;
    brain_on = false;
}
bool brain() { return brain_on; }
void set_brain(bool value) { brain_on = value; }
u32 scene_order() { return order; }
void set_scene_order(u32 value) { order = value; }
u32 pattern_count(u32 track) { return track < kTracks ? pattern_count_value : 0; }
u32 pattern_bars(u32, u32) { return bars_value; }
u32 pattern_playing_bar(u32) { return playing_bar_value; }
u32 queued(u32) { return 0; }
bool pattern_empty(u32, u32 pattern) {
    return empty_pattern && (pattern >= 16 || !pattern_filled[pattern]);
}
void queue_create(u32) { ++create_calls; }
void queue_length(u32 track, u32 pattern, u32 bars) {
    ++length_calls; last_length_track = track; last_length_pattern = pattern; last_length_bars = bars;
}
void queue_delete(u32 track, u32 pattern) {
    ++delete_calls; last_delete_track = track; last_delete_pattern = pattern;
}
void queue_copy(u32 track, u32 source, u32 target) {
    ++copy_calls; last_copy_track = track; last_copy_source = source; last_copy_target = target;
}
static u32 last_launch_number, last_launch_value;
void control_change(u32 number, u32 value) {
    ++launches;
    last_launch_number = number;
    last_launch_value = value;
}
void controller_update(u32) {}
}
}}

extern "C" {
opxy::u32 sdk_pattern_notes_note_on(opxy::u8*) __asm__("sdk_pattern_notes_note_on");
opxy::u32 sdk_pattern_notes_note_off(opxy::u8*) __asm__("sdk_pattern_notes_note_off");
opxy::u32 sdk_pattern_notes_send_mode() __asm__("sdk_pattern_notes_send_mode");
opxy::u32 sdk_pattern_notes_selected_track() __asm__("sdk_pattern_notes_selected_track");
opxy::u32 sdk_pattern_notes_keys_track() __asm__("sdk_pattern_notes_keys_track");
opxy::u32 sdk_pattern_notes_keys_recording() __asm__("sdk_pattern_notes_keys_recording");
opxy::u32 sdk_pattern_notes_send_fader(opxy::u32) __asm__("sdk_pattern_notes_send_fader");
opxy::u32 sdk_pattern_notes_active_pattern() __asm__("sdk_pattern_notes_active_pattern");
opxy::u32 sdk_pattern_notes_pattern_delete_view()
    __asm__("sdk_pattern_notes_pattern_delete_view");
opxy::u32 sdk_pattern_notes_pattern_delete_hold()
    __asm__("sdk_pattern_notes_pattern_delete_hold");
opxy::u32 sdk_pattern_notes_pattern_length_hold()
    __asm__("sdk_pattern_notes_pattern_length_hold");
opxy::u32 sdk_pattern_notes_mode() __asm__("sdk_pattern_notes_mode");
void sdk_pattern_notes_set_mode(opxy::u32) __asm__("sdk_pattern_notes_set_mode");
opxy::u32 sdk_pattern_notes_keys_loopview() __asm__("sdk_pattern_notes_keys_loopview");
opxy::u32 sdk_pattern_notes_keys_corner() __asm__("sdk_pattern_notes_keys_corner");
opxy::u32 sdk_pattern_notes_keys_column8() __asm__("sdk_pattern_notes_keys_column8");
opxy::u32 sdk_pattern_notes_keys_column8_fader()
    __asm__("sdk_pattern_notes_keys_column8_fader");
opxy::u32 sdk_pattern_notes_pattern_create_shift()
    __asm__("sdk_pattern_notes_pattern_create_shift");
opxy::u32 sdk_pattern_notes_key_state(opxy::u32, opxy::u32)
    __asm__("sdk_pattern_notes_key_state");
void sdk_pattern_notes_settings_poll(opxy::u32) __asm__("sdk_pattern_notes_settings_poll");
void sdk_pattern_notes_control_change_hook(opxy::u8*)
    __asm__("sdk_pattern_notes_control_change_hook");
void sdk_pattern_notes_reset() __asm__("sdk_pattern_notes_reset");
opxy::u32 sdk_pattern_notes_brain_start(opxy::u32, opxy::u32, const void*)
    __asm__("sdk_pattern_notes_brain_start");
}

static int loopview_name_matches(const void* value) {
    const unsigned char* name = static_cast<const unsigned char*>(value);
    const char expected[] = "loopview";
    const opxy::u32 length = *reinterpret_cast<const opxy::u32*>(name + 20);
    if (length != 8u) return 0;
    for (opxy::u32 i = 0; i < 8u; ++i)
        if (name[4 + i] != static_cast<unsigned char>(expected[i])) return 0;
    return 1;
}
static opxy::platform::MachineRecord loopview_record;
const opxy::platform::MachineRecord* const sdk_machine_records[] = {&loopview_record};
const opxy::u32 sdk_machine_record_count = 1;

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
u8 record_armed = 0, record_held = 0;
char last_popup[48];
u8 project_bytes[0x55000];
u8 note_map[16 * 128];
u8 note_controller[0x4700];  // includes the stock undo identity at +0x4610
u8 brain_resolved[0x100];
i32 live_word[pattern_cc::kTracks][58], stored_word[pattern_cc::kTracks][58];
u32 live_sets, stored_sets, mute_sets, passed_cc, dirty_marks, last_stored_index;
u32 publish_calls, last_publish_note;
u32 refresh_calls, publish_track_calls, last_refresh_track, last_publish_track;
u32 arp_all_off_calls;
void* player_objects[16];
void fake_player_all_off(void*) { ++arp_all_off_calls; }
void* fake_player_vtable[16];
alignas(8) u8 fake_player_object[16];
u8 last_on_note, last_on_velocity;
u32 bend_calls, bend_controller, bend_track, bend_source;
i32 bend_pressure;
alignas(8) u8 drum_records[24][128];
u32 arp_types[16], arp_on_flags[16], arp_on_sets, arp_type_sets, arp_ensure_calls,
    arp_rebuild_calls, arp_param_sets, last_arp_track, last_arp_set_on, last_arp_type,
    last_arp_slot;
i32 arp_params[16][8], last_arp_param;
u32 filter_types[pattern_cc::kTracks], filter_ons[pattern_cc::kTracks];
u32 filter_type_sets, filter_on_sets, filter_publish_calls;
u32 last_filter_type, last_filter_on, last_filter_publish_track,
    last_filter_publish_type, last_filter_publish_on;
u32 automation_resets, clear_undo_calls, undo_calls;
u32 live_side_calls, live_side_payloads[16], live_side_count;
bool live_side_accept = true;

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
void stock_note_off_handler(u8* record) { (void)record; }
void stock_cc_pass(const void*) { ++passed_cc; }
void stock_dirty() { ++dirty_marks; }
void stock_publish_pad(u32 note) { ++publish_calls; last_publish_note = note; }
void stock_refresh_track(u32 track) { ++refresh_calls; last_refresh_track = track; }
void stock_publish_track(u32 controller, u32 track) {
    require(controller == 0x860c6adc);
    ++publish_track_calls;
    last_publish_track = track;
}
u32 stock_engine(u32) { return engine_id; }
u32 stock_drum(u32 engine) { return engine == 3u || engine == 4u; }
void stock_pitch_bend(u32 controller, u32 track, i32 pressure, u32 source) {
    ++bend_calls;
    bend_controller = controller;
    bend_track = track;
    bend_pressure = pressure;
    bend_source = source;
}
void* stock_pad_region(u32, u32 note, u32*, u32) {
    if (note < 53 || note >= 77) return nullptr;
    return drum_records[note - 53];
}
u32 stock_player_on_get(u32 track) { return track < 16 ? arp_on_flags[track] : 0; }
u32 stock_player_type(u32 track) { return track < 16 ? arp_types[track] : 0; }
void stock_set_player_type(u32 track, u32 type) {
    if (track < 16) arp_types[track] = type;
    ++arp_type_sets; last_arp_track = track; last_arp_type = type;
}
void stock_set_player_on(u32 track, u32 value) {
    if (track < 16) arp_on_flags[track] = value ? 1u : 0u;
    ++arp_on_sets; last_arp_set_on = value;
}
void stock_player_ensure(u32 track) { (void)track; ++arp_ensure_calls; }
void stock_player_rebuild(u32 track, u32 type, u32) {
    ++arp_rebuild_calls;
    if (track < 16) arp_types[track] = type;
}
const i32* stock_player_params(u32 track) { return track < 16 ? arp_params[track] : nullptr; }
void stock_set_player_param(u32 track, u32 slot, i32 value) {
    if (track < 16 && slot < 8) arp_params[track][slot] = value;
    ++arp_param_sets; last_arp_track = track; last_arp_slot = slot; last_arp_param = value;
}
u32 stock_brain_map(u32, u32 note, const void*) { return (note + 1u) & 0xffu; }
void stock_popup(const char* text, u32 line, u32, u32) {
    if (line != 0) { last_popup[0] = 0; return; }
    u32 i = 0;
    if (text) for (; i + 1 < sizeof last_popup && text[i]; ++i) last_popup[i] = text[i];
    last_popup[i] = 0;
}
u32 stock_filter_type_get(u32 track) { return track < pattern_cc::kTracks ? filter_types[track] : 0u; }
void stock_filter_type_set(u32 track, u32 type) {
    if (track < pattern_cc::kTracks) filter_types[track] = type;
    ++filter_type_sets;
    last_filter_type = type;
}
u32 stock_filter_on_get(u32 track) { return track < pattern_cc::kTracks ? filter_ons[track] : 0u; }
void stock_filter_on_set(u32 track, u32 on) {
    if (track < pattern_cc::kTracks) filter_ons[track] = on;
    ++filter_on_sets;
    last_filter_on = on;
}
void stock_filter_publish(u32 track, u32 type, u32 on) {
    ++filter_publish_calls;
    last_filter_publish_track = track;
    last_filter_publish_type = type;
    last_filter_publish_on = on;
}
void stock_reset_automation(u32 record) {
    require(record >= kProjectAt && record < kProjectAt + sizeof project_bytes);
    u8* const r = project_bytes + (record - kProjectAt);
    *reinterpret_cast<u32*>(r + 0x4f04) = 0;
    *reinterpret_cast<u32*>(r + 0x5108) = 0;
    *reinterpret_cast<u32*>(r + 0x530c) = 0;
    *reinterpret_cast<u32*>(r + 0x5390) = 0;
    ++automation_resets;
}
void stock_clear_undo(u32 controller) {
    require(controller == 0x860c6adc);
    *reinterpret_cast<u32*>(note_controller + 0x4610) = 0xffffffffu;
    note_controller[0x4618] = 0;
    note_controller[0x4619] = 0;
    ++clear_undo_calls;
}
u32 stock_undo(u32 controller) {
    require(controller == 0x860c6adc);
    ++undo_calls;
    const u32 track = *reinterpret_cast<const u32*>(note_controller + 0x4610);
    if (track == 0xffffffffu || note_controller[0x4618] != 0) return 0;
    note_controller[0x4618] = 1;
    return 1;
}

void cc(u8 number, u8 value) {
    u8 record[3] = {0xb0, number, value};
    sdk_pattern_notes_control_change_hook(record);
}
void tap_cc(u8 number) { cc(number, 127); cc(number, 0); }
void tap_arrow_shifted(u8 number) {
    cc(pn::kPatternShiftPadCc, 127);
    tap_cc(number);
    cc(pn::kPatternShiftPadCc, 0);
}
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
    sdk_pattern_notes_settings_poll(401000);
}
void reset_memory() {
    sdk_pattern_notes_reset();
    project_word = kProjectAt;
    loading = 0;
    generation = 1;
    selected = 0;
    record_armed = 0;
    record_held = 0;
    last_popup[0] = 0;
    std::memset(project_bytes, 0, sizeof project_bytes);
    std::memset(note_map, 0, sizeof note_map);
    std::memset(note_controller, 0, sizeof note_controller);
    *reinterpret_cast<u32*>(note_controller + 0x4610) = 0xffffffffu;
    std::memset(brain_resolved, 0, sizeof brain_resolved);
    brain_resolved[0x78] = 1;  // resolved key C# is not in its C major parent

    for (u32 track = 0; track < pattern_cc::kTracks; ++track)
        for (u32 index = 0; index < 58; ++index) {
            live_word[track][index] = static_cast<i32>(0x10000000u + track * 0x100u + index);
            stored_word[track][index] = live_word[track][index];
        }
    live_sets = stored_sets = mute_sets = passed_cc = dirty_marks = last_stored_index = 0;
    publish_calls = last_publish_note = 0;
    refresh_calls = publish_track_calls = last_refresh_track = last_publish_track = 0;
    arp_all_off_calls = 0;
    for (u32 i = 0; i < 16; ++i) player_objects[i] = nullptr;
    pattern_cc::launches = 0;
    pattern_cc::queued_scene_count = 0;
    pattern_cc::queued_scene_value = 0;
    pattern_cc::root = 0;
    pattern_cc::scale_value = 0;
    pattern_cc::custom_mask_value = 0xfff;
    pattern_cc::brain_on = false;
    pattern_cc::quant = 0;
    pattern_cc::order = 0;
    pattern_cc::scene_quant = 0;
    pattern_cc::new_bars = 1;
    pattern_cc::empty_pattern = true;
    std::memset(pattern_cc::pattern_filled, 0, sizeof pattern_cc::pattern_filled);
    pattern_cc::last_launch_number = pattern_cc::last_launch_value = 0;
    pattern_cc::pattern_count_value = 16;
    pattern_cc::bars_value = 1;
    pattern_cc::playing_bar_value = 0;
    pattern_cc::copy_calls = pattern_cc::length_calls = pattern_cc::create_calls = 0;
    pattern_cc::delete_calls = 0;
    pattern_cc::last_delete_track = pattern_cc::last_delete_pattern = 0;
    pattern_cc::last_copy_track = pattern_cc::last_copy_source = pattern_cc::last_copy_target = 0;
    pattern_cc::last_length_track = pattern_cc::last_length_pattern = pattern_cc::last_length_bars = 0;
    for (u32 track = 0; track < 16; ++track) {
        arp_types[track] = 0;
        arp_on_flags[track] = 0;
        for (u32 slot = 0; slot < 8; ++slot) arp_params[track][slot] = 0;
    }
    arp_on_sets = arp_type_sets = arp_ensure_calls = arp_rebuild_calls = arp_param_sets = 0;
    last_arp_track = last_arp_set_on = last_arp_type = last_arp_slot = 0;
    last_arp_param = 0;
    for (u32 i = 0; i < 24; ++i) {
        std::memset(drum_records[i], 0, sizeof drum_records[i]);
        *reinterpret_cast<u32*>(drum_records[i]) = 1;  // one sample frame: key has a sample
    }
    engine_id = 0;
    bend_calls = bend_controller = bend_track = bend_source = 0;
    bend_pressure = 0;
    loopview_record.name_matches = loopview_name_matches;
    loopview_record.number = reinterpret_cast<const char*>(static_cast<Address>(144));
    for (u32 track = 0; track < pattern_cc::kTracks; ++track) {
        filter_types[track] = 10u;
        filter_ons[track] = 0u;
    }
    filter_type_sets = filter_on_sets = filter_publish_calls = 0;
    last_filter_type = last_filter_on = last_filter_publish_track = 0;
    last_filter_publish_type = last_filter_publish_on = 0;
    automation_resets = clear_undo_calls = undo_calls = 0;
    live_side_calls = live_side_count = 0;
    live_side_accept = true;
    for (u32 i = 0; i < 16; ++i) live_side_payloads[i] = 0u;
    volatile u32* gui = opxy::looper_mirror::gui();
    for (u32 i = 0; i < opxy::looper_mirror::gui_words; ++i) gui[i] = 0u;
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
    if (address == 0x860c9b3b) return reinterpret_cast<Address>(&record_armed);
    if (address == 0x860c9b3c) return reinterpret_cast<Address>(&record_held);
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
    if (address == 0x8d58e44a) return reinterpret_cast<Address>(&stock_note_off_handler);
    if (address == 0x8d58e708) return reinterpret_cast<Address>(&stock_cc_pass);
    if (address == 0x8d585ee8) return reinterpret_cast<Address>(&stock_dirty);
    if (address == 0x8d4d5f18) return reinterpret_cast<Address>(&stock_publish_pad);
    if (address == 0x8d587668) return reinterpret_cast<Address>(&stock_refresh_track);
    if (address == 0x8d597730) return reinterpret_cast<Address>(&stock_publish_track);
    if (address >= 0x84efc768 && address < 0x84efc768 + 16u * sizeof(void*))
        return reinterpret_cast<Address>(player_objects) + (address - 0x84efc768);
    if (address == 0x8d58781c) return reinterpret_cast<Address>(&stock_engine);
    if (address == 0x8d5b79f0) return reinterpret_cast<Address>(&stock_drum);
    if (address == 0x8d5974e0) return reinterpret_cast<Address>(&stock_pitch_bend);
    if (address == 0x8d586150) return reinterpret_cast<Address>(&stock_player_on_get);
    if (address == 0x8d586298) return reinterpret_cast<Address>(&stock_player_type);
    if (address == 0x8d5861f0) return reinterpret_cast<Address>(&stock_set_player_type);
    if (address == 0x8d5860a8) return reinterpret_cast<Address>(&stock_set_player_on);
    if (address == 0x8d57ef3c) return reinterpret_cast<Address>(&stock_player_ensure);
    if (address == 0x8d57f114) return reinterpret_cast<Address>(&stock_player_rebuild);
    if (address == 0x8d5863d8) return reinterpret_cast<Address>(&stock_player_params);
    if (address == 0x8d586474) return reinterpret_cast<Address>(&stock_set_player_param);
    if (address == 0x8d58926c) return reinterpret_cast<Address>(&stock_pad_region);
    if (address == 0x8d58c250) return reinterpret_cast<Address>(&stock_brain_map);
    if (address == 0x8d549168) return reinterpret_cast<Address>(&stock_popup);
    if (address == 0x8d5878d4) return reinterpret_cast<Address>(&stock_filter_type_get);
    if (address == 0x8d58789c) return reinterpret_cast<Address>(&stock_filter_type_set);
    if (address == 0x8d587970) return reinterpret_cast<Address>(&stock_filter_on_get);
    if (address == 0x8d587934) return reinterpret_cast<Address>(&stock_filter_on_set);
    if (address == 0x8d4dc6dc) return reinterpret_cast<Address>(&stock_filter_publish);
    if (address == 0x8d587a68) return reinterpret_cast<Address>(&stock_reset_automation);
    if (address == 0x8d591948) return reinterpret_cast<Address>(&stock_clear_undo);
    if (address == 0x8d5929f0) return reinterpret_cast<Address>(&stock_undo);
    std::abort();
}

extern "C" bool sdk_live_input_side(opxy::u32 payload) __asm__("sdk_live_input_side");
extern "C" bool sdk_live_input_side(opxy::u32 payload) {
    ++live_side_calls;
    if (!live_side_accept) return false;
    if (live_side_count < 16) live_side_payloads[live_side_count++] = payload;
    return true;
}
extern "C" int kit_absent() __asm__("kit_absent");
extern "C" int kit_absent() { return 0; }

int main() {
    reset_memory();
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    // Stock's record flags: held or latched recording reports active.
    require(sdk_pattern_notes_keys_recording() == 0);
    record_held = 1;
    require(sdk_pattern_notes_keys_recording() == 1);
    record_held = 0;
    record_armed = 1;
    require(sdk_pattern_notes_keys_recording() == 1);
    record_armed = 0;
    require(sdk_pattern_notes_keys_recording() == 0);

    // A tap on the mixer opens the latched volume faders and a second tap
    // closes them. Values sent while open are stored and persist on close.
    reset_memory();
    cc(pn::kPatternMixerCc, 127);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeVolume);
    cc(pn::kPatternMixerCc, 0);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeVolume);
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeVolume);
    pad(51);  // column 0, row_up 4 (-15 dB)
    require(stored_sets == 1 && last_stored_index == 41 && mute_sets == 0);
    require(stored_word[0][41] == pn::pattern_volume_level_word(4));
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(stored_word[0][41] == pn::pattern_volume_level_word(4));
    require(live_word[0][41] == stored_word[0][41]);
    // The Shift pad leaves a latched page open.
    tap_cc(pn::kPatternSend1Cc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeFx1);
    pad(51);  // row_up 4 on track 0 FX I
    require(stored_sets == 2 && last_stored_index == 22);
    require(stored_word[0][22] == pn::pattern_send_level_word(4));
    cc(pn::kPatternShiftPadCc, 127);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeFx1);
    cc(pn::kPatternShiftPadCc, 0);
    require(stored_word[0][22] == pn::pattern_send_level_word(4));
    // A different send/mixer tap switches the open page.
    tap_cc(pn::kPatternSend1Cc);
    tap_cc(pn::kPatternSend2Cc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeFx2);
    tap_cc(pn::kPatternSend2Cc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    require(passed_cc == 0 && pattern_cc::launches == 0);

    // Pressing send 1 immediately opens a temporary fader page. Changing a
    // level while held changes only the live words and refreshes them after
    // stock's bar reload; release restores all saved live words and does not
    // latch the page.
    reset_memory();
    const i32 saved0 = live_word[0][22], saved1 = live_word[1][22];
    cc(pn::kPatternSend1Cc, 127);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeFx1);
    sdk_pattern_notes_settings_poll(1000);
    sdk_pattern_notes_settings_poll(401000);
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
    // A queued scene pad shows the queued bit (used, purple pulse); an unused
    // queued scene still shows the queued bit so it can pulse too.
    pattern_cc::queued_scene_value = 57;
    const u32 queued_state = sdk_pattern_notes_key_state(0, 0);
    require((queued_state & pn::kLedSceneQueued) != 0 &&
            (queued_state & pn::kLedSceneUsed) != 0 &&
            (queued_state & pn::kLedSceneCurrent) == 0);
    pattern_cc::queued_scene_value = 3;
    require(sdk_pattern_notes_key_state(2, 7) == (1u | pn::kLedSceneQueued));
    pattern_cc::queued_scene_value = 0;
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

    // The Shift pad is a modifier only: holding Launchpad CC 19 and tapping a
    // pattern pad launches the pattern normally.
    reset_memory();
    cc(pn::kPatternShiftPadCc, 127);
    pad(71);  // track 1, pattern 2 (page 0, row 1)
    require(pattern_cc::launches == 1 && pattern_cc::last_launch_value == 2);
    require(sdk_pattern_notes_active_pattern() == 2);
    cc(pn::kPatternShiftPadCc, 0);
    // Selecting another track, from the XY or the Launchpad, drops the last
    // triggered pattern so the bar display follows the selected track's
    // current pattern instead of keeping the old track's pattern.
    selected = 1;  // XY selects track 2
    sdk_pattern_notes_settings_poll(1000);
    require(sdk_pattern_notes_selected_track() == 1);
    require(sdk_pattern_notes_active_pattern() == 17);  // track 2 pattern 1
    selected = 15;  // XY selects track 16
    sdk_pattern_notes_settings_poll(2000);
    require(sdk_pattern_notes_selected_track() == 15);
    require(sdk_pattern_notes_active_pattern() == 241);  // track 16 pattern 1
    reset_memory();
    selected = 4;
    require(sdk_pattern_notes_selected_track() == 4);
    selected = 200;  // invalid stock byte falls back to the chosen track
    require(sdk_pattern_notes_selected_track() == 0);
    reset_memory();
    pad(71);
    require(sdk_pattern_notes_active_pattern() == 2);
    selected = 1;  // XY selects track 2
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_track() == 1);
    require(sdk_pattern_notes_selected_track() == 1);
    require(sdk_pattern_notes_active_pattern() == 2);  // Pattern view cache unchanged
    // The right column no longer selects a Keys track: CC 79 is bar 2 and acts
    // on the active track. The first tap arms the target; a second tap confirms.
    pattern_cc::length_calls = 0;
    cc(79, 127);
    require(sdk_pattern_notes_pattern_length_hold() == 2);
    require(pattern_cc::length_calls == 0);
    cc(79, 0);
    require(sdk_pattern_notes_pattern_length_hold() == 2);
    require(pattern_cc::length_calls == 0);
    cc(79, 127);
    require(pattern_cc::length_calls == 1 &&
            pattern_cc::last_length_track == 1 &&
            pattern_cc::last_length_bars == 2);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(79, 0);
    require(sdk_pattern_notes_keys_track() == 1);
    require(sdk_pattern_notes_selected_track() == 1);

    // Keys view follows the XY's active track, including tracks 9 to 16.
    // Keys notes route there; column 8 bars and keys page bars act on that
    // track's current pattern. Changing the XY track resets the column 8 view.
    reset_memory();
    project_bytes[0x98 + 1] = 2;  // track 2 current pattern 3 (index 2)
    project_bytes[0x98 + 4] = 1;  // track 5 current pattern 2 (index 1)
    selected = 1;  // XY active track 2
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_track() == 1);
    require(sdk_pattern_notes_selected_track() == 1);
    require(pad(11) == 1 && last_on_velocity == 127);  // plays on track 2
    release_pad(11);
    selected = 4;  // XY selects track 5 while Keys view is open
    sdk_pattern_notes_settings_poll(1000);
    require(sdk_pattern_notes_keys_track() == 4);
    require(sdk_pattern_notes_selected_track() == 4);
    require(pad(11) == 4 && last_on_velocity == 127);  // plays on track 5
    release_pad(11);
    selected = 15;  // XY selects track 16 (aux track)
    sdk_pattern_notes_settings_poll(2000);
    require(sdk_pattern_notes_keys_track() == 15);
    require(pad(11) == 15 && last_on_velocity == 127);  // plays on track 16
    release_pad(11);
    // The active instrument track is already on the hybrid keys page.
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    pattern_cc::length_calls = 0;
    cc(pn::kTrackTopCc - 10, 127);  // right-column bar 2 first tap
    require(sdk_pattern_notes_pattern_length_hold() == 2);
    require(pattern_cc::length_calls == 0);
    cc(pn::kTrackTopCc - 10, 0);
    cc(pn::kTrackTopCc - 10, 127);  // second tap confirms
    require(pattern_cc::length_calls == 1 &&
            pattern_cc::last_length_track == 15 &&
            pattern_cc::last_length_pattern == 0 &&
            pattern_cc::last_length_bars == 2);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 10, 0);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 2) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    require(sdk_pattern_notes_key_state(4, 7) == 0);
    // The top-left column 2 row 1 cell is now the arpeggiator rate-up pad.
    arp_on_flags[15] = 1;
    const u32 arp_sets_before = arp_param_sets;
    require(pad(82) == 15 && last_on_velocity == 0);
    require(arp_param_sets > arp_sets_before && last_arp_track == 15 &&
            last_arp_slot == 0);
    // Return to XY track 2: the active track's current pattern is pattern 3.
    selected = 1;
    sdk_pattern_notes_settings_poll(3000);
    require(sdk_pattern_notes_keys_track() == 1);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | opxy::pattern_notes::kLedClear));
    pattern_cc::length_calls = 0;
    cc(pn::kTrackTopCc - 10, 127);
    require(sdk_pattern_notes_pattern_length_hold() == 2);
    cc(pn::kTrackTopCc - 10, 0);
    cc(pn::kTrackTopCc - 10, 127);
    require(pattern_cc::length_calls == 1 &&
            pattern_cc::last_length_track == 1 &&
            pattern_cc::last_length_pattern == 2 &&
            pattern_cc::last_length_bars == 2);
    cc(pn::kTrackTopCc - 10, 0);
    // Leaving and re-entering Keys follows the XY track chosen in Pattern view.
    tap_cc(pn::kSession);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    selected = 4;
    sdk_pattern_notes_settings_poll(4000);
    require(sdk_pattern_notes_selected_track() == 4);
    require(sdk_pattern_notes_active_pattern() == 4u * 16u + 2u);
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require(sdk_pattern_notes_keys_track() == 4);
    require(sdk_pattern_notes_selected_track() == 4);

    // Pattern copy: hold a used pattern pad and press an empty pad in the same
    // track. The target queues a copy and does not launch; the physical release
    // of the source ends the copy chord.
    reset_memory();
    require(sdk_pattern_notes_active_pattern() == 1);
    pattern_cc::copy_calls = 0;
    require(pad(81) == 0 && last_on_velocity == 0);  // source: track 1 pattern 1
    require(pattern_cc::copy_calls == 0);
    require(pad(71) == 0 && last_on_velocity == 0);  // empty pattern 2
    require(pattern_cc::copy_calls == 1 && pattern_cc::last_copy_track == 0 &&
            pattern_cc::last_copy_source == 0 && pattern_cc::last_copy_target == 1);
    require(pattern_cc::launches == 1);
    release_pad_note_on(81);
    require(pad(71) == 0 && last_on_velocity == 0);  // no source held: normal launch
    require(pattern_cc::copy_calls == 1 && pattern_cc::launches == 2);
    // Copying to the next slot past the count uses the create pad without
    // creating an empty pattern first.
    reset_memory();
    pattern_cc::pattern_count_value = 2;
    require(pad(81) == 0 && last_on_velocity == 0);
    require(pad(61) == 0 && last_on_velocity == 0);  // pattern 3 is the next slot
    require(pattern_cc::copy_calls == 1 && pattern_cc::last_copy_target == 2 &&
            pattern_cc::create_calls == 0 && pattern_cc::launches == 1);
    // Pattern creation needs Shift: without it a pad past the last existing
    // pattern does nothing, and with the Shift pad held only the next pattern
    // pad creates and makes active.
    reset_memory();
    pattern_cc::pattern_count_value = 2;
    require(sdk_pattern_notes_pattern_create_shift() == 0);
    require(pad(61) == 0 && last_on_velocity == 0);  // pattern 3, no Shift
    require(pattern_cc::create_calls == 0 && pattern_cc::launches == 0);
    cc(pn::kPatternShiftPadCc, 127);
    require(sdk_pattern_notes_pattern_create_shift() == 1);
    require(pad(61) == 0 && last_on_velocity == 0);  // pattern 3 creates pattern 3
    require(pattern_cc::create_calls == 1);
    pattern_cc::pattern_count_value = 3;  // stock adds the new pattern
    require(sdk_pattern_notes_active_pattern() == 3);
    require(pad(51) == 0 && last_on_velocity == 0);  // pattern 4 also creates the next
    require(pattern_cc::create_calls == 2);
    require(pad(41) == 0 && last_on_velocity == 0);  // pattern 5 is beyond the next slot
    require(pattern_cc::create_calls == 2);
    pattern_cc::pattern_count_value = 4;
    require(pad(31) == 0 && last_on_velocity == 0);  // pattern 6 is beyond the next slot
    require(pattern_cc::create_calls == 2);
    require(sdk_pattern_notes_active_pattern() == 4);
    cc(pn::kPatternShiftPadCc, 0);
    require(sdk_pattern_notes_pattern_create_shift() == 0);
    // A non-empty pattern is not overwritten: the pad launches it normally.
    reset_memory();
    pattern_cc::empty_pattern = false;
    require(pad(81) == 0 && last_on_velocity == 0);
    require(pad(71) == 0 && last_on_velocity == 0);
    require(pattern_cc::copy_calls == 0 && pattern_cc::launches == 2);

    // Pattern view length buttons arm on the first tap and confirm on the
    // second tap of the same pulsing button. A release does not apply the
    // length, and pressing a pattern pad while a length is armed launches it
    // normally without changing its length.
    reset_memory();
    pattern_cc::length_calls = 0;
    cc(pn::kTrackTopCc - 20, 127);  // first tap bar 3: arms
    require(pattern_cc::length_calls == 0);
    require(sdk_pattern_notes_pattern_length_hold() == 3);
    // A repeated press value from the same held button does not confirm.
    cc(pn::kTrackTopCc - 20, 127);
    require(pattern_cc::length_calls == 0);
    cc(pn::kTrackTopCc - 20, 0);  // release changes nothing
    require(pattern_cc::length_calls == 0);
    require(sdk_pattern_notes_pattern_length_hold() == 3);
    cc(pn::kTrackTopCc - 20, 127);  // second tap on the pulsing pad confirms
    require(pattern_cc::length_calls == 1 &&
            pattern_cc::last_length_track == 0 &&
            pattern_cc::last_length_pattern == 0 &&
            pattern_cc::last_length_bars == 3);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 20, 0);
    // Pressing another bar button replaces the armed target.
    cc(pn::kTrackTopCc, 127);  // arm bar 1
    require(sdk_pattern_notes_pattern_length_hold() == 1);
    cc(pn::kTrackTopCc, 0);
    cc(pn::kTrackTopCc - 30, 127);  // arm bar 4 instead
    require(sdk_pattern_notes_pattern_length_hold() == 4);
    cc(pn::kTrackTopCc - 30, 0);
    require(pattern_cc::length_calls == 1);
    cc(pn::kTrackTopCc - 30, 127);  // confirm bar 4
    require(pattern_cc::length_calls == 2 && pattern_cc::last_length_bars == 4);
    cc(pn::kTrackTopCc - 30, 0);
    // Shift pad held at the first tap arms bars 5 to 8 (bit 4, pink).
    cc(pn::kPatternShiftPadCc, 127);
    cc(pn::kTrackTopCc - 20, 127);
    require(sdk_pattern_notes_pattern_length_hold() == (3u | 0x10u));
    cc(pn::kTrackTopCc - 20, 0);
    // Releasing Shift after the first tap keeps the armed high target.
    cc(pn::kPatternShiftPadCc, 0);
    require(sdk_pattern_notes_pattern_length_hold() == (3u | 0x10u));
    cc(pn::kTrackTopCc - 20, 127);
    require(pattern_cc::length_calls == 3 &&
            pattern_cc::last_length_bars == 7);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 20, 0);
    // Shift held at the second tap on a low target still confirms the low bars.
    cc(pn::kTrackTopCc, 127);
    require(sdk_pattern_notes_pattern_length_hold() == 1);
    cc(pn::kTrackTopCc, 0);
    cc(pn::kPatternShiftPadCc, 127);
    cc(pn::kTrackTopCc, 127);
    require(pattern_cc::length_calls == 4 &&
            pattern_cc::last_length_bars == 1);
    cc(pn::kTrackTopCc, 0);
    cc(pn::kPatternShiftPadCc, 0);
    // Pressing a pattern pad while a length is armed launches it normally and
    // does not queue a length change.
    reset_memory();
    cc(pn::kPatternShiftPadCc, 127);
    cc(pn::kTrackTopCc - 20, 127);  // arm 7 bars for pattern 1
    require(pattern_cc::length_calls == 0);
    require(pad(71) == 0 && last_on_velocity == 0);  // launches pattern 2
    require(pattern_cc::length_calls == 0 && pattern_cc::launches == 1);
    require(sdk_pattern_notes_active_pattern() == 2);
    // The armed target belonged to pattern 1: the next tap arms a new target.
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 20, 0);
    cc(pn::kTrackTopCc - 20, 127);
    require(pattern_cc::length_calls == 0);
    require(sdk_pattern_notes_pattern_length_hold() == (3u | 0x10u));
    cc(pn::kTrackTopCc - 20, 0);
    cc(pn::kTrackTopCc - 20, 127);
    require(pattern_cc::length_calls == 1 &&
            pattern_cc::last_length_track == 0 &&
            pattern_cc::last_length_pattern == 1 &&
            pattern_cc::last_length_bars == 7);
    cc(pn::kTrackTopCc - 20, 0);
    cc(pn::kPatternShiftPadCc, 0);

    // Returning to the pattern that was armed before a pattern switch must not
    // confirm the old target on its first tap.
    reset_memory();
    cc(pn::kTrackTopCc - 20, 127);  // arm bar 3 for pattern 1
    require(sdk_pattern_notes_pattern_length_hold() == 3);
    cc(pn::kTrackTopCc - 20, 0);
    require(pad(71) == 0 && last_on_velocity == 0);  // launches pattern 2
    release_pad_note_on(71);  // end the held-source copy candidate
    require(sdk_pattern_notes_active_pattern() == 2);
    sdk_pattern_notes_settings_poll(0);
    require(sdk_pattern_notes_active_pattern() == 2);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    require(pad(81) == 0 && last_on_velocity == 0);  // return to pattern 1
    require(sdk_pattern_notes_active_pattern() == 1);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 20, 127);  // first tap arms again, no length change
    require(pattern_cc::length_calls == 0);
    require(sdk_pattern_notes_pattern_length_hold() == 3);
    cc(pn::kTrackTopCc - 20, 0);
    cc(pn::kTrackTopCc - 20, 127);  // second tap confirms 3 bars
    require(pattern_cc::length_calls == 1 &&
            pattern_cc::last_length_track == 0 &&
            pattern_cc::last_length_pattern == 0 &&
            pattern_cc::last_length_bars == 3);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 20, 0);

    // Pressing Session while already in Pattern view switches to Performance
    // mode on release; the bottom three rows hold the 24 punch-in FX and
    // pressing one triggers it on track 9. Releasing Session again returns to
    // Pattern view.
    reset_memory();
    cc(pn::kSession, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    cc(pn::kSession, 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePerformance);
    require(sdk_pattern_notes_key_state(0, 2) ==
            (1u | 16u | opxy::pattern_notes::kLedPerformancePercussion));
    require(sdk_pattern_notes_key_state(3, 2) ==
            (1u | 16u | opxy::pattern_notes::kLedPerformancePercussion));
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
    // Send rows: lower row (row_up 6) previews tracks 1 to 8 at 40%, top row
    // (row_up 7) at 80%, on both FX I and FX II. The press plays no note, the
    // preview changes live words only, and release restores the previous
    // values.
    const i32 perf_saved22 = live_word[0][22], perf_saved23 = live_word[0][23];
    const i32 perf_saved7_22 = live_word[7][22], perf_saved7_23 = live_word[7][23];
    const u32 stored_before = stored_sets;
    require(pad(71) == 0 && last_on_velocity == 0);
    // row_up 6, column 0: track 1, 40%
    require(live_word[0][22] == 0x33333333 &&
            live_word[0][23] == 0x33333333);
    require(stored_word[0][22] == perf_saved22 &&
            stored_word[0][23] == perf_saved23);
    require(release_pad(71) == 0);
    require(live_word[0][22] == perf_saved22 && live_word[0][23] == perf_saved23);
    require(pad(88) == 0 && last_on_velocity == 0);
    // row_up 7, column 7: track 8, 80%
    require(live_word[7][22] == 0x66666666 &&
            live_word[7][23] == 0x66666666);
    require(release_pad(88) == 0);
    require(live_word[7][22] == perf_saved7_22 &&
            live_word[7][23] == perf_saved7_23);
    // Two send pads held on the same track restore the original values only
    // when the last one releases.
    require(pad(71) == 0 && last_on_velocity == 0);
    require(pad(81) == 0 && last_on_velocity == 0);  // top send pad, track 1
    require(live_word[0][22] == 0x66666666 && live_word[0][23] == 0x66666666);
    require(release_pad(71) == 0);
    require(live_word[0][22] == 0x66666666 && live_word[0][23] == 0x66666666);
    require(release_pad(81) == 0);
    require(live_word[0][22] == perf_saved22 && live_word[0][23] == perf_saved23);
    // Disconnect reset restores an active performance send preview too.
    require(pad(71) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_reset();
    require(live_word[0][22] == perf_saved22 && live_word[0][23] == perf_saved23);
    require(stored_sets == stored_before);
    cc(pn::kSession, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePerformance);
    cc(pn::kSession, 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);

    // Pattern delete view: holding Session 0.4 s in Pattern view enters it;
    // right-column controls are inert and a pattern pad deletes only after a
    // 0.4 s long press and release. Releasing Session keeps delete view;
    // pressing Session again leaves it without switching mode.
    reset_memory();
    cc(pn::kSession, 127);
    sdk_pattern_notes_settings_poll(1000);
    sdk_pattern_notes_settings_poll(501000);
    require(sdk_pattern_notes_pattern_delete_view() == 1);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_send_mode() == opxy::pattern_notes::kSendModeOff);
    // A short tap does not delete a pattern.
    sdk_pattern_notes_settings_poll(600000);
    require(pad(81) == 0 && last_on_velocity == 0);  // track 1 pattern 1
    sdk_pattern_notes_settings_poll(700000);
    release_pad_note_on(81);
    require(pattern_cc::delete_calls == 0);
    // A press before the clock starts waits the full hold time.
    sdk_pattern_notes_settings_poll(0);
    require(pad(81) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(1000);
    release_pad_note_on(81);
    require(pattern_cc::delete_calls == 0);
    // A project generation change while the pad is held cancels the delete.
    sdk_pattern_notes_settings_poll(800000);
    require(pad(81) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(1200000);
    ++generation;
    release_pad_note_on(81);
    require(pattern_cc::delete_calls == 0);
    // Holding the pad at least 0.4 s deletes on release.
    sdk_pattern_notes_settings_poll(800000);
    require(pad(81) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(1100000);
    require(pattern_cc::delete_calls == 0);
    sdk_pattern_notes_settings_poll(1200000);
    require(sdk_pattern_notes_pattern_delete_hold() == 1);  // track 1 pattern 1 pulses
    require(pattern_cc::delete_calls == 0);  // still held: delete on release
    release_pad_note_on(81);
    require(sdk_pattern_notes_pattern_delete_hold() == 0);
    require(pattern_cc::delete_calls == 1 && pattern_cc::last_delete_track == 0 &&
            pattern_cc::last_delete_pattern == 0);
    require(sdk_pattern_notes_active_pattern() == 1);  // cache cleared, falls back
    cc(pn::kSession, 0);
    require(sdk_pattern_notes_pattern_delete_view() == 1);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    // A status 0x80 physical release also deletes after the armed hold.
    sdk_pattern_notes_settings_poll(1300000);
    require(pad(81) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(1700000);
    require(sdk_pattern_notes_pattern_delete_hold() == 1);
    {
        u8 record[0x14] = {};
        record[0] = 0x80;
        record[1] = 81;
        sdk_pattern_notes_note_off(record);
    }
    require(sdk_pattern_notes_pattern_delete_hold() == 0);
    require(pattern_cc::delete_calls == 2);
    // Leaving delete view while a pad is held cancels the delete.
    sdk_pattern_notes_settings_poll(1800000);
    require(pad(81) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(2200000);
    cc(pn::kSession, 127);
    cc(pn::kSession, 0);
    require(sdk_pattern_notes_pattern_delete_view() == 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    release_pad_note_on(81);
    require(pattern_cc::delete_calls == 2);
    // A short Session tap still switches to Performance on release.
    cc(pn::kSession, 127);
    cc(pn::kSession, 0);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePerformance);

    // Entering Pattern delete view drops held right-column modifiers, so their
    // releases during delete view do not set length or leave the Shift pad held.
    // Deleting another track's pattern keeps the active pattern on track 1.
    reset_memory();
    cc(pn::kPatternShiftPadCc, 127);
    pad(81);  // Shift pad + launch track 1, pattern 1
    require(pattern_cc::launches == 1);
    require(sdk_pattern_notes_active_pattern() == 1);
    cc(pn::kTrackTopCc, 127);  // hold track 1 length bar 1 with the Shift pad
    cc(pn::kSession, 127);
    sdk_pattern_notes_settings_poll(1000);
    sdk_pattern_notes_settings_poll(501000);
    require(sdk_pattern_notes_pattern_delete_view() == 1);
    cc(pn::kPatternShiftPadCc, 0);  // release while delete view is open
    cc(pn::kTrackTopCc, 0);
    // A short tap on track 2, pattern 1 (pad 82) does not delete it.
    sdk_pattern_notes_settings_poll(600000);
    pad(82);
    sdk_pattern_notes_settings_poll(700000);
    release_pad_note_on(82);
    require(pattern_cc::delete_calls == 0);
    // A long press deletes track 2, pattern 1 on release.
    sdk_pattern_notes_settings_poll(800000);
    pad(82);
    sdk_pattern_notes_settings_poll(1200000);
    release_pad_note_on(82);
    require(pattern_cc::delete_calls == 1 && pattern_cc::last_delete_track == 1 &&
            pattern_cc::last_delete_pattern == 0);
    require(sdk_pattern_notes_active_pattern() == 1);
    cc(pn::kSession, 0);
    require(sdk_pattern_notes_pattern_delete_view() == 1);
    cc(pn::kSession, 127);  // leave delete view
    cc(pn::kSession, 0);
    require(sdk_pattern_notes_pattern_delete_view() == 0);
    const u32 launches_before = pattern_cc::launches;
    const u32 lengths_before = pattern_cc::length_calls;
    pad(81);
    require(pattern_cc::length_calls == lengths_before &&
            pattern_cc::launches == launches_before + 1);

    // Drum page: hold the Shift pad and tap a drum pad to mute it: its level
    // byte is saved and turned down to muted (-30 dB), it is published and the
    // project is marked changed. Tap it again with Shift held to restore the
    // saved level. Clear pads sit at column 7 rows 5 and 6; the two green
    // velocity modifiers sit at column 7 rows 7 and 8.
    reset_memory();
    {
        notes::Container list = {};
        list.slots[0].note = notes::Note{0, 480, 53, 100, 0, 0};
        list.slots[1].note = notes::Note{480, 480, 60, 90, 0, 0};
        list.slots[0].previous = -1;
        list.slots[0].next = 1;
        list.slots[1].previous = 0;
        list.slots[1].next = -1;
        for (u32 i = 2; i < notes::capacity; ++i) {
            list.slots[i].previous = -1;
            list.slots[i].next = i + 1 < notes::capacity ? static_cast<i16>(i + 1) : -1;
        }
        list.head = 0;
        list.tail = 1;
        list.free = 2;
        list.count = 2;
        std::memcpy(project_bytes + 0xd7c + 0x457c, &list, sizeof list);
    }
    engine_id = 3;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 2) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp));
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown));
    // The old top-left bar pads are gone; the default arp page fills those
    // cells. Cells right of the arp grid stay dark.
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    require(sdk_pattern_notes_key_state(1, 7) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(1, 6) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(3, 6) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(4, 7) == 0);
    require(sdk_pattern_notes_key_state(5, 7) == 0);
    require(sdk_pattern_notes_key_state(6, 7) == 0);
    notes::Container* pattern =
        reinterpret_cast<notes::Container*>(project_bytes + 0xd7c + 0x457c);
    // Drum pad note 53 is pad 11; set its saved level to 5 dB.
    drum_records[0][0x1d] = 5;
    dirty_marks = publish_calls = 0;
    cc(pn::kPatternShiftPadCc, 127);
    require(pad(11) == 0 && last_on_velocity == 0);
    cc(pn::kPatternShiftPadCc, 0);
    require(static_cast<signed char>(drum_records[0][0x1d]) == pn::kVolumeMutedDb);
    require(pattern->slots[0].note.velocity == 100 &&
            pattern->slots[0].note.padding == 0);
    require(pattern->slots[1].note.velocity == 90);
    require(dirty_marks == 1 && publish_calls == 1 && last_publish_note == 53);
    require((sdk_pattern_notes_key_state(0, 0) & 32u) != 0);
    // A muted drum pad does not play while muted and no modifier is held.
    require(pad(11) == 0 && last_on_velocity == 0);
    // The muted state follows the pad level byte after a project reload.
    ++generation;
    require((sdk_pattern_notes_key_state(0, 0) & 32u) != 0);
    require(pad(11) == 0 && last_on_velocity == 0);
    // Hold Shift again and tap the muted pad: after the reload the saved level
    // is gone, so unmuting restores 0 dB (the saved default).
    cc(pn::kPatternShiftPadCc, 127);
    require(pad(11) == 0 && last_on_velocity == 0);
    cc(pn::kPatternShiftPadCc, 0);
    require(static_cast<signed char>(drum_records[0][0x1d]) == 0);
    require(pattern->slots[0].note.velocity == 100 &&
            pattern->slots[1].note.velocity == 90);
    require(dirty_marks == 2 && publish_calls == 2);
    require((sdk_pattern_notes_key_state(0, 0) & 32u) == 0);
    // Muting again turns the level down; unmuting restores the 0 dB level.
    cc(pn::kPatternShiftPadCc, 127);
    require(pad(11) == 0);
    require(static_cast<signed char>(drum_records[0][0x1d]) == pn::kVolumeMutedDb);
    require(pad(11) == 0);
    require(static_cast<signed char>(drum_records[0][0x1d]) == 0);
    cc(pn::kPatternShiftPadCc, 0);
    // The two green velocity modifier pads: hold the upper pad (row_up 1) to
    // add 48 and the lower pad (row_up 0) to subtract 48 from the hit velocity.
    // A drum hit defaults to velocity 96 (drum row 5), so upper is 127, lower
    // is 48, and holding both gives the normal 96.
    require(pad(27) == 0 && last_on_velocity == 0);  // upper velocity pad held
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp | 4u));
    require(pad(11) == 0 && last_on_velocity == 127);  // 96 + 48 clamps to 127
    release_pad(11);
    require(pad(17) == 0 && last_on_velocity == 0);  // both modifiers held
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown | 4u));
    require(pad(11) == 0 && last_on_velocity == 96);  // both: normal drum velocity
    release_pad(11);
    release_pad_note_on(27);  // release upper: lower alone
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp));
    require(pad(11) == 0 && last_on_velocity == 48);  // 96 - 48
    release_pad(11);
    release_pad_note_on(17);
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown));
    require(bend_calls == 0);  // drum velocity pads do not bend pitch
    // The drum column 8 velocity view opens at the drum default row 5 (96)
    // and sets the drum hit level separately from the Keys default 127. At
    // 64, upper is 112, lower is 16, and both is 64. At 127, lower is 79.
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Velocity);
    require(sdk_pattern_notes_keys_column8_fader() == 5);
    pad(48);  // column 7, row_up 3: drum velocity 64
    require(sdk_pattern_notes_keys_column8_fader() == 3);
    require(pad(27) == 0 && last_on_velocity == 0);
    require(pad(11) == 0 && last_on_velocity == 112);
    release_pad(11);
    release_pad_note_on(27);
    require(pad(17) == 0 && last_on_velocity == 0);
    require(pad(11) == 0 && last_on_velocity == 16);
    release_pad(11);
    require(pad(27) == 0 && last_on_velocity == 0);
    require(pad(11) == 0 && last_on_velocity == 64);
    release_pad(11);
    release_pad_note_on(17);
    release_pad_note_on(27);
    pad(88);  // column 7, row_up 7: drum velocity 127
    require(sdk_pattern_notes_keys_column8_fader() == 7);
    require(pad(17) == 0 && last_on_velocity == 0);
    require(pad(11) == 0 && last_on_velocity == 79);  // 127 - 48
    release_pad(11);
    release_pad_note_on(17);
    require(sdk_pattern_notes_keys_column8_fader() == 7);
    tap_arrow_shifted(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    // Default top corner is the arp page: col 0 row 1 turns the arp on, col 1
    // row 2 steps the rate down, and col 0 row 1 turns it off again.
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(pad(81) == 0 && last_on_velocity == 0);  // col 0, row 1: arp toggle on
    require(arp_on_flags[0] == 1 && arp_type_sets == 1 && last_arp_type == 2);
    require(pad(72) == 0 && last_on_velocity == 0);  // col 1, row 2: rate down
    require(last_arp_slot == 0 &&
            last_arp_param == pn::arp_option_word(1, pn::kArpSpeedChoices));
    require(pad(81) == 0 && last_on_velocity == 0);  // arp toggle off
    require(arp_on_flags[0] == 0);
    // Right switches to the Filter page; the Clear pads stay active there. The
    // filter on/off, type right and cutoff fader write the drum track's state.
    tap_cc(pn::kArrowRight);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerFilter);
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 2) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp));
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown));
    filter_ons[0] = 0;
    filter_types[0] = 10;
    filter_on_sets = filter_type_sets = stored_sets = 0;
    require(pad(81) == 0 && last_on_velocity == 0);  // col 0 row 1: on/off
    require(filter_on_sets == 1 && filter_ons[0] == 1);
    require(pad(83) == 0 && last_on_velocity == 0);  // col 2 row 1: type right
    require(filter_type_sets == 1 && last_filter_type == 16);
    require(pad(74) == 0 && last_on_velocity == 0);  // col 3 row 6: fader step 3
    require(stored_sets == 1 && last_stored_index == pn::kFilterCutoffParam &&
            stored_word[0][pn::kFilterCutoffParam] ==
                pn::filter_fader_level_word(3));
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerFilter);
    tap_cc(pn::kArrowRight);  // wraps back to the arp page
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);

    // Stuck-note guard: a Launchpad Keys note keeps its mapped pitch through
    // stock's Brain map (start and per-tick remap) so its release matches;
    // other notes still take the stock map.
    reset_memory();
    tap_cc(pn::kKeys);
    tap_cc(pn::kKeys);  // expanded view: top-left pad is MIDI 83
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

    // Keys mode always enters on the hybrid keys page: a 6x6 isomorphic grid,
    // top-corner arpeggiator (default) and filter pages in rows 1 and 2, Clear
    // pads in column 7 rows 5 and 6 and pitch bend pads in column 7 rows 7 and 8.
    reset_memory();
    std::memset(fake_player_vtable, 0, sizeof fake_player_vtable);
    {
        void (*all_off)(void*) = fake_player_all_off;
        std::memcpy(&fake_player_vtable[10], &all_off, sizeof all_off);
    }
    *reinterpret_cast<void**>(fake_player_object) = fake_player_vtable;
    player_objects[0] = fake_player_object;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    // 6x6 grid: bottom-left still C (MIDI 48), top-right of the grid MIDI 78;
    // cells outside the grid and not controls are dark.
    require(sdk_pattern_notes_key_state(0, 0) == 3u);
    require(sdk_pattern_notes_key_state(5, 5) == 1u);
    require(sdk_pattern_notes_key_state(7, 2) == 0);
    require(sdk_pattern_notes_key_state(7, 3) == 0);
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 2) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp));
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown));
    // The default top-corner page is the arpeggiator: column 0 is toggle and
    // hold, columns 1 to 3 are up/down pairs for rate, type and range. There
    // are no top-left bar pads; cells right of the 4x2 arp grid stay dark.
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    require(sdk_pattern_notes_key_state(1, 6) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(1, 7) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(2, 6) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(2, 7) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(3, 6) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(3, 7) ==
            (1u | opxy::pattern_notes::kLedArpOption));
    require(sdk_pattern_notes_key_state(4, 7) == 0);
    require(sdk_pattern_notes_key_state(5, 7) == 0);
    require(sdk_pattern_notes_key_state(6, 7) == 0);
    // Pattern length changes happen on the right-column bars: the first tap
    // arms the target and the second tap confirms it.
    pattern_cc::length_calls = 0;
    cc(pn::kTrackTopCc - 10, 127);
    require(sdk_pattern_notes_pattern_length_hold() == 2);
    require(pattern_cc::length_calls == 0);
    cc(pn::kTrackTopCc - 10, 0);
    cc(pn::kTrackTopCc - 10, 127);
    require(pattern_cc::length_calls == 1 && pattern_cc::last_length_track == 0 &&
            pattern_cc::last_length_pattern == 0 && pattern_cc::last_length_bars == 2);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 10, 0);
    require(pad(81) == 0 && last_on_velocity == 0);  // toggle on
    require(arp_on_flags[0] == 1);
    require(arp_type_sets == 1 && last_arp_track == 0 && last_arp_type == 2);
    require(arp_rebuild_calls == 1 && arp_on_sets == 1 && last_arp_set_on == 1);
    require(arp_param_sets == 8);
    require(arp_params[0][0] == static_cast<i32>(8000u << 16) &&
            arp_params[0][4] == static_cast<i32>(8000u << 16));
    require(arp_params[0][1] == 0 && arp_params[0][2] == 0 && arp_params[0][3] == 0);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedArpToggle | 2u));
    require(sdk_pattern_notes_key_state(1, 6) ==
            (1u | opxy::pattern_notes::kLedArpOption | 2u));
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    // Hold toggles parameter word 3 between off and 0x7fffffff.
    require(pad(71) == 0 && last_on_velocity == 0);  // hold on
    require(last_arp_slot == 3 && last_arp_param == pn::kArpHoldOn &&
            arp_params[0][3] == pn::kArpHoldOn);
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedArpToggle | 2u));
    require(pad(71) == 0 && last_on_velocity == 0);  // hold off
    require(last_arp_slot == 3 && last_arp_param == 0 && arp_params[0][3] == 0);
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    // Rate down and up step and wrap the 9 speed choices.
    require(pad(72) == 0 && last_on_velocity == 0);  // rate down
    require(last_arp_slot == 0 &&
            last_arp_param == pn::arp_option_word(1, pn::kArpSpeedChoices));
    require(pad(82) == 0 && last_on_velocity == 0);  // rate up
    require(last_arp_slot == 0 &&
            last_arp_param == pn::arp_option_word(2, pn::kArpSpeedChoices));
    require(pad(72) == 0 && last_on_velocity == 0);
    require(pad(72) == 0 && last_on_velocity == 0);
    require(last_arp_param == pn::arp_option_word(0, pn::kArpSpeedChoices));
    require(pad(72) == 0 && last_on_velocity == 0);  // wraps to the fastest
    require(last_arp_param == pn::arp_option_word(pn::kArpSpeedChoices - 1,
                                                   pn::kArpSpeedChoices));
    // Type up and down step and wrap the 6 pattern choices.
    require(pad(83) == 0 && last_on_velocity == 0);  // type up
    require(last_arp_slot == 1 &&
            last_arp_param == pn::arp_option_word(1, pn::kArpPatternChoices));
    require(pad(73) == 0 && last_on_velocity == 0);  // type down
    require(last_arp_param == pn::arp_option_word(0, pn::kArpPatternChoices));
    require(pad(73) == 0 && last_on_velocity == 0);  // wraps
    require(last_arp_param == pn::arp_option_word(pn::kArpPatternChoices - 1,
                                                   pn::kArpPatternChoices));
    // Range up and down step and wrap the 4 choices.
    require(pad(84) == 0 && last_on_velocity == 0);  // range up
    require(last_arp_slot == 2 &&
            last_arp_param == pn::arp_option_word(1, pn::kArpRangeChoices));
    require(pad(74) == 0 && last_on_velocity == 0);  // range down
    require(last_arp_param == pn::arp_option_word(0, pn::kArpRangeChoices));
    require(pad(74) == 0 && last_on_velocity == 0);  // wraps
    require(last_arp_param == pn::arp_option_word(pn::kArpRangeChoices - 1,
                                                   pn::kArpRangeChoices));
    const u32 option_sets = arp_param_sets;
    // Turning the arpeggiator off calls the player object's all-notes-off so a
    // note that was still held by the arpeggiator does not stick.
    require(pad(81) == 0 && last_on_velocity == 0);  // toggle off
    require(arp_on_flags[0] == 0 && last_arp_set_on == 0);
    require(arp_rebuild_calls == 1 && arp_type_sets == 1);
    require(arp_all_off_calls == 1);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    require(pad(72) == 0 && last_on_velocity == 0);  // controls ignored while off
    require(arp_param_sets == option_sets);
    require(pad(81) == 0 && last_on_velocity == 0);  // toggle on again, type 2
    require(arp_on_flags[0] == 1 && arp_ensure_calls == 1);
    require(arp_rebuild_calls == 1 && arp_type_sets == 1 &&
            arp_param_sets == option_sets);
    require(sdk_pattern_notes_key_state(1, 6) ==
            (1u | opxy::pattern_notes::kLedArpOption | 2u));
    require(pad(81) == 0 && last_on_velocity == 0);  // off again: all-notes-off too
    require(arp_all_off_calls == 2 && arp_on_flags[0] == 0);
    tap_cc(pn::kArrowRight);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerFilter);
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 2) ==
            (1u | opxy::pattern_notes::kLedClear));
    tap_cc(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);

    // The arpeggiator controls follow the XY's active track in Keys view. A
    // track change resets the top-corner page to the default arpeggiator page.
    reset_memory();
    tap_cc(pn::kKeys);  // hybrid keys page
    selected = 1;  // XY selects track 2
    sdk_pattern_notes_settings_poll(1000);
    require(sdk_pattern_notes_keys_track() == 1);
    require(sdk_pattern_notes_selected_track() == 1);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(pad(81) == 1 && last_on_velocity == 0);  // arp toggle on, track 2
    require(arp_on_flags[1] == 1 && arp_on_flags[0] == 0);
    require(last_arp_track == 1 && arp_type_sets == 1 && last_arp_type == 2);
    require(arp_params[1][0] == static_cast<i32>(8000u << 16) &&
            arp_params[0][0] == 0);
    require(pad(71) == 1 && last_on_velocity == 0);  // hold on
    require(last_arp_track == 1 && arp_params[1][3] == pn::kArpHoldOn &&
            arp_params[0][3] == 0);
    require(pad(72) == 1 && last_on_velocity == 0);  // rate down
    require(last_arp_track == 1);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedArpToggle | 2u));
    require(pad(81) == 1 && last_on_velocity == 0);  // toggle off
    require(arp_on_flags[1] == 0 && arp_on_flags[0] == 0);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedArpToggle));
    // Leaving the arp page for Filter and changing track resets to Arp.
    tap_cc(pn::kArrowRight);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerFilter);
    selected = 0;
    sdk_pattern_notes_settings_poll(2000);
    require(sdk_pattern_notes_keys_track() == 0);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(pad(81) == 0 && last_on_velocity == 0);  // arp toggle on, track 1
    require(arp_on_flags[0] == 1 && last_arp_track == 0 && arp_type_sets == 2);
    require(pad(81) == 0 && last_on_velocity == 0);  // off again for Clear tests
    require(arp_on_flags[0] == 0);
    tap_cc(pn::kArrowRight);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerFilter);
    tap_cc(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);

    // Clear notes / Clear parameters pads: column 7 rows 5 and 6, red. A long
    // press of 0.4 s arms the pad pulsing; pressing the same pad again clears
    // the active pattern's notes (keeping locks) or locks (keeping notes), and
    // pressing the other Clear pad cancels the armed action.
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 2) ==
            (1u | opxy::pattern_notes::kLedClear));
    {
        u8* const record = project_bytes + 0xd7c;
        notes::Container list = {};
        list.slots[0].note = notes::Note{0, 480, 60, 100, 0, 0};
        list.slots[1].note = notes::Note{480, 480, 62, 90, 0, 0};
        list.slots[0].previous = -1;
        list.slots[0].next = 1;
        list.slots[1].previous = 0;
        list.slots[1].next = -1;
        for (u32 i = 2; i < notes::capacity; ++i) {
            list.slots[i].previous = -1;
            list.slots[i].next = i + 1 < notes::capacity ? static_cast<i16>(i + 1) : -1;
        }
        list.head = 0;
        list.tail = 1;
        list.free = 2;
        list.count = 2;
        std::memcpy(record + 0x457c, &list, sizeof list);
        std::memset(record + 0x258, 0x5a, 0x54 * 128);
        std::memset(record + 0x2c58, 0x7f, 8 * 128);
        std::memset(record + 0x3058, 3, 8);
        record[0x3060] = 7;
        *reinterpret_cast<u32*>(record + 0x4f04) = 3;
        *reinterpret_cast<u32*>(record + 0x5108) = 1;
        *reinterpret_cast<u32*>(record + 0x530c) = 2;
        *reinterpret_cast<u32*>(record + 0x5390) = 4;
        notes::Container* pattern = reinterpret_cast<notes::Container*>(record + 0x457c);
        dirty_marks = refresh_calls = publish_track_calls = 0;
        sdk_pattern_notes_settings_poll(2000000);
        require(pad(47) == 0 && last_on_velocity == 0);  // short press: no clear
        sdk_pattern_notes_settings_poll(2100000);
        release_pad_note_on(47);
        require(pattern->count == 2 && dirty_marks == 0);
        // Hold Clear notes 0.4 s and release: the pad pulses armed and the
        // notes stay until the same pad is pressed again.
        sdk_pattern_notes_settings_poll(2200000);
        require(pad(47) == 0 && last_on_velocity == 0);
        sdk_pattern_notes_settings_poll(2600000);
        require(sdk_pattern_notes_key_state(6, 3) ==
                (1u | opxy::pattern_notes::kLedClear | 4u));
        release_pad_note_on(47);
        require(pattern->count == 2 && dirty_marks == 0);
        require(sdk_pattern_notes_key_state(6, 3) ==
                (1u | opxy::pattern_notes::kLedClear | 4u));
        // Pressing the pulsing Clear notes pad again clears the notes and
        // keeps every lock byte.
        require(pad(47) == 0 && last_on_velocity == 0);
        release_pad_note_on(47);
        require(pattern->count == 0);
        require(record[0x258] == 0x5a && record[0x2c58] == 0x7f &&
                record[0x3058] == 3 && record[0x3060] == 7);
        require(*reinterpret_cast<u32*>(record + 0x4f04) == 3);
        require(clear_undo_calls == 1 && automation_resets == 0);
        require(dirty_marks == 1 && refresh_calls == 1 &&
                publish_track_calls == 1 && last_refresh_track == 0 &&
                last_publish_track == 0);
        require(sdk_pattern_notes_key_state(6, 3) ==
                (1u | opxy::pattern_notes::kLedClear));
        // Restore the notes and hold Clear parameters 0.4 s and release: the
        // pad pulses armed, the notes and locks stay unchanged.
        std::memcpy(record + 0x457c, &list, sizeof list);
        std::memset(record + 0x258, 0x5a, 0x54 * 128);
        std::memset(record + 0x2c58, 0x7f, 8 * 128);
        std::memset(record + 0x3058, 3, 8);
        record[0x3060] = 7;
        sdk_pattern_notes_settings_poll(2700000);
        require(pad(37) == 0 && last_on_velocity == 0);
        sdk_pattern_notes_settings_poll(3100000);
        require(sdk_pattern_notes_key_state(6, 2) ==
                (1u | opxy::pattern_notes::kLedClear | 4u));
        release_pad_note_on(37);
        require(pattern->count == 2 && dirty_marks == 1 &&
                record[0x258] == 0x5a && record[0x3060] == 7);
        require(sdk_pattern_notes_key_state(6, 2) ==
                (1u | opxy::pattern_notes::kLedClear | 4u));
        // Pressing the other Clear pad cancels the armed action without
        // clearing the notes or the locks.
        sdk_pattern_notes_settings_poll(3200000);
        require(pad(47) == 0 && last_on_velocity == 0);
        require(sdk_pattern_notes_key_state(6, 2) ==
                (1u | opxy::pattern_notes::kLedClear));
        require(pattern->count == 2 && dirty_marks == 1 &&
                record[0x258] == 0x5a && record[0x3060] == 7);
        release_pad_note_on(47);
        require(pattern->count == 2 && dirty_marks == 1);
        // Hold Clear parameters 0.4 s, release, then press it again: the notes
        // stay and every lock row, mask, union and the slide byte are zeroed.
        sdk_pattern_notes_settings_poll(3300000);
        require(pad(37) == 0 && last_on_velocity == 0);
        sdk_pattern_notes_settings_poll(3700000);
        require(sdk_pattern_notes_key_state(6, 2) ==
                (1u | opxy::pattern_notes::kLedClear | 4u));
        release_pad_note_on(37);
        require(pattern->count == 2 && record[0x258] == 0x5a);
        require(pad(37) == 0 && last_on_velocity == 0);
        release_pad_note_on(37);
        require(pattern->count == 2);
        bool locks_zero = true, masks_zero = true, union_zero = true;
        for (u32 i = 0; i < 0x54 * 128; ++i)
            if (record[0x258 + i] != 0) locks_zero = false;
        for (u32 i = 0; i < 8 * 128; ++i)
            if (record[0x2c58 + i] != 0) masks_zero = false;
        for (u32 i = 0; i < 8; ++i)
            if (record[0x3058 + i] != 0) union_zero = false;
        require(locks_zero && masks_zero && union_zero && record[0x3060] == 0);
        require(*reinterpret_cast<u32*>(record + 0x4f04) == 0 &&
                *reinterpret_cast<u32*>(record + 0x5108) == 0 &&
                *reinterpret_cast<u32*>(record + 0x530c) == 0 &&
                *reinterpret_cast<u32*>(record + 0x5390) == 0);
        require(automation_resets == 1 && clear_undo_calls == 2);
        require(dirty_marks == 2 && refresh_calls == 2 && publish_track_calls == 2);
        // Toggling Keys page/expanded view cancels an armed Clear.
        sdk_pattern_notes_settings_poll(3800000);
        require(pad(47) == 0 && last_on_velocity == 0);
        sdk_pattern_notes_settings_poll(4200000);
        release_pad_note_on(47);
        require(sdk_pattern_notes_key_state(6, 3) ==
                (1u | opxy::pattern_notes::kLedClear | 4u));
        tap_cc(pn::kKeys);  // expanded view hides the controls
        require((sdk_pattern_notes_key_state(6, 3) &
                 opxy::pattern_notes::kLedClear) == 0);
        tap_cc(pn::kKeys);  // back to keys page
        require(sdk_pattern_notes_key_state(6, 3) ==
                (1u | opxy::pattern_notes::kLedClear));
        require(pad(47) == 0 && last_on_velocity == 0);
        release_pad_note_on(47);
        require(pattern->count == 2 && dirty_marks == 2);
        // A project generation change cancels an armed Clear and its pulse.
        sdk_pattern_notes_settings_poll(4300000);
        require(pad(47) == 0 && last_on_velocity == 0);
        sdk_pattern_notes_settings_poll(4700000);
        release_pad_note_on(47);
        require(sdk_pattern_notes_key_state(6, 3) ==
                (1u | opxy::pattern_notes::kLedClear | 4u));
        ++generation;
        sdk_pattern_notes_settings_poll(4800000);
        require(sdk_pattern_notes_key_state(6, 3) ==
                (1u | opxy::pattern_notes::kLedClear));
        require(pad(47) == 0 && last_on_velocity == 0);
        release_pad_note_on(47);
        require(pattern->count == 2 && dirty_marks == 2);
    }
    // Undo pad: column 7 row 4 above the Clear pads. It is dim red when stock
    // undo is not available and bright red when the active track and pattern
    // match the stock snapshot identity. A short press does nothing; a 0.4 s
    // long press pulses and applies stock's undo on release, then dims because
    // the undo is spent. A project generation change cancels an armed hold.
    reset_memory();
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_key_state(6, 4) ==
            (1u | opxy::pattern_notes::kLedUndo));
    *reinterpret_cast<u32*>(note_controller + 0x4610) = 0;  // track 1
    *reinterpret_cast<u32*>(note_controller + 0x4614) = 0;  // pattern 1
    note_controller[0x4618] = 0;  // undo not spent
    require(sdk_pattern_notes_key_state(6, 4) ==
            (1u | opxy::pattern_notes::kLedUndo | 2u));
    sdk_pattern_notes_settings_poll(5000000);
    require(pad(57) == 0 && last_on_velocity == 0);  // short press
    sdk_pattern_notes_settings_poll(5100000);
    release_pad_note_on(57);
    require(undo_calls == 0 && dirty_marks == 0 && refresh_calls == 0);
    require(sdk_pattern_notes_key_state(6, 4) ==
            (1u | opxy::pattern_notes::kLedUndo | 2u));
    // Long press 0.4 s: the pad pulses, release calls stock undo once and
    // marks the project dirty, refreshes and publishes the track.
    sdk_pattern_notes_settings_poll(5200000);
    require(pad(57) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(5600000);
    require(sdk_pattern_notes_key_state(6, 4) ==
            (1u | opxy::pattern_notes::kLedUndo | 2u | 4u));
    release_pad_note_on(57);
    require(undo_calls == 1 && dirty_marks == 1 && refresh_calls == 1 &&
            publish_track_calls == 1 && last_refresh_track == 0 &&
            last_publish_track == 0);
    require(sdk_pattern_notes_key_state(6, 4) ==
            (1u | opxy::pattern_notes::kLedUndo));
    // A mismatched pattern identity stays dim and cannot be undone.
    *reinterpret_cast<u32*>(note_controller + 0x4610) = 0;
    *reinterpret_cast<u32*>(note_controller + 0x4614) = 1;
    note_controller[0x4618] = 0;
    require(sdk_pattern_notes_key_state(6, 4) ==
            (1u | opxy::pattern_notes::kLedUndo));
    // A matching identity arms, but a project generation change cancels it.
    *reinterpret_cast<u32*>(note_controller + 0x4614) = 0;
    sdk_pattern_notes_settings_poll(5700000);
    require(pad(57) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(6100000);
    ++generation;
    sdk_pattern_notes_settings_poll(6200000);
    require(sdk_pattern_notes_key_state(6, 4) ==
            (1u | opxy::pattern_notes::kLedUndo | 2u));
    release_pad_note_on(57);
    require(undo_calls == 1);
    require(pad(11) == 0 && last_on_note == 48 && last_on_velocity == 127);
    release_pad(11);
    require(pad(66) == 0 && last_on_note == 78 && last_on_velocity == 127);
    release_pad(66);
    // Pitch bend pads ramp at 600 cents a second to +/-200 cents and back,
    // send at most every 20 ms, and re-send held pressure every 100 ms.
    reset_memory();
    tap_cc(pn::kSession);
    tap_cc(pn::kKeys);
    bend_calls = 0;
    require(pad(17) == 0 && last_on_velocity == 0);  // bend down held
    sdk_pattern_notes_settings_poll(0);
    sdk_pattern_notes_settings_poll(100000);
    require(bend_calls == 1 && bend_controller == 0x860c6adc &&
            bend_track == 0 && bend_source == 0 &&
            bend_pressure < 0 && bend_pressure > -8191);
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown | 4u));
    sdk_pattern_notes_settings_poll(400000);
    require(bend_calls == 2 && bend_pressure == -8191);
    sdk_pattern_notes_settings_poll(450000);
    require(bend_calls == 2);  // held resend waits for 100 ms
    sdk_pattern_notes_settings_poll(500000);
    require(bend_calls == 3 && bend_track == 0 && bend_pressure == -8191);
    release_pad_note_on(17);
    sdk_pattern_notes_settings_poll(600000);
    require(bend_calls == 4 && bend_pressure < 0 && bend_pressure > -8191);
    sdk_pattern_notes_settings_poll(900000);
    require(bend_calls == 5 && bend_track == 0 && bend_pressure == 0);
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown));
    require(pad(27) == 0 && last_on_velocity == 0);  // bend up held
    sdk_pattern_notes_settings_poll(1000000);
    require(bend_calls == 6 && bend_pressure > 0 && bend_pressure < 8191);
    sdk_pattern_notes_settings_poll(1300000);
    require(bend_calls == 7 && bend_pressure == 8191);
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp | 4u));
    release_pad(27);
    sdk_pattern_notes_settings_poll(1400000);
    require(bend_calls == 8 && bend_pressure > 0 && bend_pressure < 8191);
    sdk_pattern_notes_settings_poll(1700000);
    require(bend_calls == 9 && bend_track == 0 && bend_pressure == 0);
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp));
    // Changing track while a bend is held clears the old track at once; the
    // new track receives the bend on a later update.
    reset_memory();
    tap_cc(pn::kSession);
    tap_cc(pn::kKeys);
    bend_calls = 0;
    require(pad(17) == 0 && last_on_velocity == 0);
    sdk_pattern_notes_settings_poll(0);
    sdk_pattern_notes_settings_poll(100000);
    require(bend_calls == 1 && bend_track == 0 && bend_pressure < 0);
    selected = 1;  // XY selects track 2
    sdk_pattern_notes_settings_poll(105000);
    require(bend_calls == 2 && bend_track == 0 && bend_pressure == 0);
    sdk_pattern_notes_settings_poll(130000);
    require(bend_calls == 3 && bend_track == 1 &&
            bend_pressure < 0 && bend_pressure >= -8191);
    release_pad_note_on(17);
    // Pressing Keys again returns to the expanded 8x8 grid; another press
    // returns to the keys page, and leaving then re-entering Keys starts on the
    // hybrid keys page again.
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) == 0);
    require((sdk_pattern_notes_key_state(0, 7) & 1u) != 0);
    require((sdk_pattern_notes_key_state(6, 0) &
             (opxy::pattern_notes::kLedPitchBendDown |
              opxy::pattern_notes::kLedPitchBendUp)) == 0);
    require((sdk_pattern_notes_key_state(6, 0) & 1u) != 0);
    tap_cc(pn::kKeys);  // keys page on
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) != 0);
    tap_cc(pn::kSession);  // leave Keys for Pattern view
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModePatterns);
    tap_cc(pn::kKeys);  // Keys again: starts on the hybrid keys page
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) != 0);
    // On a drum track pressing Keys again keeps the drum layout.
    reset_memory();
    engine_id = 3;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require((sdk_pattern_notes_key_state(0, 0) & 8u) != 0);
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(0, 0) & 8u) != 0);
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown));
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp));
    // A drum key whose pad record has no frames is dark and silent when it
    // also has no sample path.
    reset_memory();
    engine_id = 3;
    *reinterpret_cast<u32*>(drum_records[0]) = 0;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_key_state(0, 0) == 0);
    require(pad(11) == 0 && last_on_velocity == 0);
    require((sdk_pattern_notes_key_state(1, 0) & 8u) != 0);
    // A fresh project can have the sample path before the frame count:
    // the pad still lights and plays.
    reset_memory();
    engine_id = 3;
    *reinterpret_cast<u32*>(drum_records[0]) = 0;
    std::memcpy(drum_records[0] + 0x20, "/samples/kick.wav", 18);
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(0, 0) & 8u) != 0);
    require(pad(11) == 0 && last_on_velocity == 96);
    release_pad(11);
    // Drumline has no samples on its pads: all 24 drum pads light and play.
    reset_memory();
    engine_id = 4;
    for (u32 i = 0; i < 24; ++i) std::memset(drum_records[i], 0, sizeof drum_records[i]);
    tap_cc(pn::kKeys);
    for (u32 row = 0; row < 4; ++row)
        for (u32 column = 0; column < 6; ++column)
            require((sdk_pattern_notes_key_state(column, row) & 8u) != 0);
    require(pad(11) == 0 && last_on_velocity == 96);
    release_pad(11);

    // Brain with no resolved scale keeps the saved root and lights only the
    // root pitch class; other pads are out of scale and stay dark.
    reset_memory();
    pattern_cc::root = 5;
    pattern_cc::scale_value = opxy::platform::pattern_cc::kScaleMajor;
    pattern_cc::brain_on = true;
    tap_cc(pn::kKeys);
    tap_cc(pn::kKeys);  // expanded view: all 8 columns are notes
    require(sdk_pattern_notes_key_state(0, 0) == 3u);
    require(sdk_pattern_notes_key_state(7, 1) == 3u);
    require(sdk_pattern_notes_key_state(1, 0) ==
            (1u | opxy::pattern_notes::kLedOutOfScale));
    require(sdk_pattern_notes_key_state(0, 1) ==
            (1u | opxy::pattern_notes::kLedOutOfScale));

    // User settings piano keyboard: sharps sit directly above their naturals,
    // and notes outside the chosen key/scale carry kLedOutOfScale (dimmed).
    reset_memory();
    cc(pn::kUser, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeSettings);
    pattern_cc::root = 0;
    pattern_cc::scale_value = opxy::platform::pattern_cc::kScaleMajor;
    pattern_cc::brain_on = false;
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey | 2u));  // C root in scale
    require(sdk_pattern_notes_key_state(2, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey));  // E in scale
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedBlackKey |
             opxy::pattern_notes::kLedOutOfScale));  // C# above C, not in C major
    require(sdk_pattern_notes_key_state(1, 7) ==
            (1u | opxy::pattern_notes::kLedBlackKey |
             opxy::pattern_notes::kLedOutOfScale));  // D# above D, not in C major
    require(sdk_pattern_notes_key_state(2, 7) == 0);  // gap between D# and F#
    pattern_cc::root = 2;  // D major: D E F# G A B C#
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey |
             opxy::pattern_notes::kLedOutOfScale));  // C outside
    require(sdk_pattern_notes_key_state(1, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey | 2u));  // D root
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | opxy::pattern_notes::kLedBlackKey));  // C# in scale
    require(sdk_pattern_notes_key_state(1, 7) ==
            (1u | opxy::pattern_notes::kLedBlackKey |
             opxy::pattern_notes::kLedOutOfScale));  // D# outside
    require(sdk_pattern_notes_key_state(3, 7) ==
            (1u | opxy::pattern_notes::kLedBlackKey));  // F# in scale
    pattern_cc::scale_value = opxy::platform::pattern_cc::kScaleChromatic;
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey));  // chromatic: no dim
    require(sdk_pattern_notes_key_state(1, 7) ==
            (1u | opxy::pattern_notes::kLedBlackKey));
    cc(pn::kUser, 0);

    // User settings: launch quantization (row 6 column 1), new pattern length
    // next to it (row 6 column 2), scene launch quantization in row 6 column 4
    // and scene order in row 6 column 5 toggle on single presses. The old
    // default Keys layout pad in row 6 column 7 is dark and inert.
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
    pattern_cc::new_bars = 1;
    pad(32);  // new pattern length: column 1, row_up 2, 1 to 8 bars
    for (u32 bars = 2; bars <= 8; ++bars) {
        sdk_pattern_notes_settings_poll(0);
        require(pattern_cc::new_bars == bars);
        pad(32);
    }
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::new_bars == 1);
    // The old Keys layout pad in row 6 column 7 is dark and does nothing.
    require(sdk_pattern_notes_key_state(6, 2) == 0);
    last_popup[0] = 0;
    pad(37);  // old default Keys layout pad: column 6, row_up 2
    sdk_pattern_notes_settings_poll(0);
    require(last_popup[0] == 0);
    // Keys mode always starts on the hybrid keys page on an instrument track.
    // Pressing Keys a second time shows expanded view, and pressing Keys again
    // returns to the keys page. Leaving and re-entering Keys resets to the
    // keys page.
    cc(pn::kUser, 0);
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) != 0);
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) == 0);
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) != 0);
    tap_cc(pn::kSession);
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) != 0);
    // Legacy default setter does not make expanded the default on a new Keys
    // entry from another mode.
    pattern_cc::set_default_key_mode(opxy::platform::pattern_cc::kKeyModeExpanded);
    require(pattern_cc::default_key_mode() == opxy::platform::pattern_cc::kKeyModeKeysPage);
    tap_cc(pn::kUser);
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) != 0);
    // A reconnect reset while expanded in Keys mode returns to the hybrid page.
    sdk_pattern_notes_reset();
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) != 0);
    // Changing to another instrument track returns to the hybrid keys page.
    tap_cc(pn::kKeys);  // expanded view
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) == 0);
    selected = 1;  // XY selects track 2
    sdk_pattern_notes_settings_poll(0);
    require(sdk_pattern_notes_keys_track() == 1);
    require((sdk_pattern_notes_key_state(6, 3) &
             opxy::pattern_notes::kLedClear) != 0);
    // A drum track keeps the drum layout.
    reset_memory();
    engine_id = 3;
    tap_cc(pn::kKeys);
    require((sdk_pattern_notes_key_state(0, 0) & 8u) != 0);
    require(sdk_pattern_notes_key_state(6, 0) ==
            (1u | opxy::pattern_notes::kLedPitchBendDown));
    require(sdk_pattern_notes_key_state(6, 1) ==
            (1u | opxy::pattern_notes::kLedPitchBendUp));
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | opxy::pattern_notes::kLedClear));
    require(sdk_pattern_notes_key_state(6, 2) ==
            (1u | opxy::pattern_notes::kLedClear));
    // Return to settings for the remaining setting checks.
    tap_cc(pn::kUser);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeSettings);
    pad(34);  // scene launch quantization: column 3, row_up 2
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::scene_quant == 1);
    pad(34);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::scene_quant == 2);
    pad(35);  // scene order: column 4, row_up 2
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::order == 1);
    pad(35);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::order == 0);
    // The old bottom-left Launch XY enable key is gone and does nothing.
    pad(11);  // column 0, row_up 0
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::enabled());
    pad(11);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::enabled());
    cc(pn::kUser, 0);

    // Custom scale option below Brain: selecting custom while Brain is on
    // copies the Brain key and mask. Holding the custom pad lets the 12-note
    // keyboard show the scale; tapping a note toggles it off, the root cannot
    // be turned off, and release ends the edit.
    reset_memory();
    sdk_pattern_notes_set_mode(pn::kModePatterns);
    *reinterpret_cast<u32*>(brain_resolved + 0x74) = 0;  // parent C
    *reinterpret_cast<u32*>(brain_resolved + 0x78) = 2;  // key D -> D dorian
    *reinterpret_cast<u32*>(brain_resolved + 0x7c) = 0;  // major parent
    pattern_cc::root = 5;
    pattern_cc::scale_value = opxy::platform::pattern_cc::kScaleMajor;
    pattern_cc::brain_on = true;
    cc(pn::kUser, 127);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeSettings);
    require(sdk_pattern_notes_key_state(7, 6) ==
            (1u | opxy::pattern_notes::kLedScale));
    pad(78);  // custom pad below Brain: press and hold
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::scale_value == opxy::platform::pattern_cc::kScaleCustom &&
            pattern_cc::root == 2 && pattern_cc::custom_mask_value == 0x6adu &&
            !pattern_cc::brain_on);
    require(sdk_pattern_notes_key_state(7, 6) ==
            (1u | opxy::pattern_notes::kLedScale | 2u));
    require(sdk_pattern_notes_key_state(1, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey |
             opxy::pattern_notes::kLedCustomEdit | 2u));  // root D green
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey |
             opxy::pattern_notes::kLedCustomEdit));  // C included
    pad(71);  // C white key: turn off
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::custom_mask_value == 0x2adu);
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey |
             opxy::pattern_notes::kLedCustomEdit |
             opxy::pattern_notes::kLedCustomOff));
    pad(72);  // root D cannot be turned off
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::custom_mask_value == 0x2adu);
    release_pad(78);  // release custom pad ends edit
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey |
             opxy::pattern_notes::kLedOutOfScale));  // C off in custom scale: dimmed
    require(sdk_pattern_notes_key_state(1, 6) ==
            (1u | opxy::pattern_notes::kLedWhiteKey | 2u));
    // Keys mode uses the saved custom scale: the root is D and the grid skips
    // off notes.
    cc(pn::kUser, 0);
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require((sdk_pattern_notes_key_state(0, 0) & 2u) != 0 &&
            sdk_pattern_notes_key_state(1, 0) == 1u);
    // Selecting custom without Brain keeps the saved root and custom mask.
    sdk_pattern_notes_set_mode(pn::kModePatterns);
    cc(pn::kUser, 127);
    pattern_cc::brain_on = false;
    pattern_cc::scale_value = opxy::platform::pattern_cc::kScaleMajor;
    pattern_cc::root = 5;
    pad(78);
    sdk_pattern_notes_settings_poll(0);
    require(pattern_cc::scale_value == opxy::platform::pattern_cc::kScaleCustom &&
            pattern_cc::root == 5 && pattern_cc::custom_mask_value == 0x2adu);
    release_pad(78);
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

    // Loopview Keys mode on a track whose engine matches the loopview machine
    // record: faders set stored send/filter parameters, the filter block toggles
    // on/off and chooses among five filters (publishing to the audio side), and
    // the bottom row queues loop mute side commands sent from settings_poll.
    reset_memory();
    engine_id = 144;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_mode() == opxy::pattern_notes::kModeKeys);
    require(sdk_pattern_notes_keys_loopview() == 1);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleFilterOn << pn::kLoopviewRoleShift)));
    require(sdk_pattern_notes_key_state(0, 3) == 0);
    require(sdk_pattern_notes_key_state(3, 6) == 0);
    // Filter on/off toggles only the on flag and publishes type and on state.
    pad(81);  // top row, column 0: filter on/off
    require(last_on_velocity == 0);
    require(filter_on_sets == 1 && filter_ons[0] == 1);
    require(filter_publish_calls == 1 && last_filter_publish_track == 0 &&
            last_filter_publish_type == 10 && last_filter_publish_on == 1);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleFilterOn << pn::kLoopviewRoleShift) |
             pn::kLoopviewMark));
    pad(81);
    require(filter_on_sets == 2 && filter_ons[0] == 0);
    require(filter_publish_calls == 2 && last_filter_publish_on == 0);
    // Each choice sets its stock filter type and publishes the current on flag;
    // selecting a filter does not turn the filter on.
    pad(82);  // row 7, column 1: SVF
    require(filter_type_sets == 1 && filter_types[0] == 10);
    require(filter_publish_calls == 3 && last_filter_publish_type == 10 &&
            last_filter_publish_on == 0 && filter_ons[0] == 0);
    require(sdk_pattern_notes_key_state(1, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleFilterChoice << pn::kLoopviewRoleShift) |
             pn::kLoopviewMark));
    require(sdk_pattern_notes_key_state(2, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleFilterChoice << pn::kLoopviewRoleShift)));
    pad(83);
    require(filter_types[0] == 16 && filter_type_sets == 2);
    pad(84);
    require(filter_types[0] == 9 && filter_type_sets == 3);
    pad(71);  // row 6, column 0: z hipass
    require(filter_types[0] == 17 && filter_type_sets == 4);
    pad(72);  // row 6, column 1: dynamic
    require(filter_types[0] == 18 && filter_type_sets == 5);
    filter_ons[0] = 1;
    pad(82);  // selecting SVF with the filter on keeps it on
    require(filter_types[0] == 10 && filter_ons[0] == 1 &&
            last_filter_publish_type == 10 && last_filter_publish_on == 1);
    const u32 publishes_before = filter_publish_calls;
    pad(73);  // row 6, column 2: unused/dark
    require(filter_publish_calls == publishes_before && filter_type_sets == 6);

    // Faders: current level is marked, the range below it is lit, above is dark;
    // pressing a pad stores that row's Q31 level on the loopview track.
    live_word[0][pn::kLoopviewSend1Param] = pn::pattern_send_level_word(4);
    live_word[0][pn::kLoopviewSend2Param] = pn::pattern_send_level_word(7);
    live_word[0][pn::kLoopviewCutoffParam] = pn::pattern_send_level_word(2);
    live_word[0][pn::kLoopviewResonanceParam] = pn::pattern_send_level_word(6);
    require(sdk_pattern_notes_key_state(6, 4) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleSendFx1 << pn::kLoopviewRoleShift) | pn::kLoopviewMark));
    require(sdk_pattern_notes_key_state(6, 3) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleSendFx1 << pn::kLoopviewRoleShift)));
    require(sdk_pattern_notes_key_state(6, 5) == 0);
    require(sdk_pattern_notes_key_state(7, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleSendFx2 << pn::kLoopviewRoleShift) | pn::kLoopviewMark));
    require(sdk_pattern_notes_key_state(4, 2) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleCutoff << pn::kLoopviewRoleShift) | pn::kLoopviewMark));
    require(sdk_pattern_notes_key_state(4, 3) == 0);
    require(sdk_pattern_notes_key_state(5, 6) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleResonance << pn::kLoopviewRoleShift) | pn::kLoopviewMark));
    stored_sets = 0;
    pad(67);  // row 5, column 6: FX I
    require(stored_sets == 1 && last_stored_index == pn::kLoopviewSend1Param &&
            stored_word[0][pn::kLoopviewSend1Param] == pn::pattern_send_level_word(5));
    pad(18);  // row 0, column 7: FX II off
    require(stored_sets == 2 && last_stored_index == pn::kLoopviewSend2Param &&
            stored_word[0][pn::kLoopviewSend2Param] == pn::pattern_send_level_word(0));
    pad(85);  // row 7, column 4: cutoff full
    require(stored_sets == 3 && last_stored_index == pn::kLoopviewCutoffParam &&
            stored_word[0][pn::kLoopviewCutoffParam] == pn::pattern_send_level_word(7));
    pad(26);  // row 1, column 5: resonance
    require(stored_sets == 4 && last_stored_index == pn::kLoopviewResonanceParam &&
            stored_word[0][pn::kLoopviewResonanceParam] == pn::pattern_send_level_word(1));

    // Loop mute buttons show loops from the looper's GUI mirror: red when muted,
    // dim red when unmuted, dark when there is no loop. Pressing a loop queues
    // a kSlotMute side command that settings_poll retries until accepted.
    volatile u32* gui = opxy::looper_mirror::gui();
    gui[2] = opxy::looper_mirror::kLoop | 16u;  // loop 1: loop, will play
    gui[5] = opxy::looper_mirror::kLoop;        // loop 2: loop, muted
    gui[8] = opxy::looper_mirror::kEmpty;       // loop 3: empty
    gui[11] = opxy::looper_mirror::kArmed;      // loop 4: armed
    require(sdk_pattern_notes_key_state(0, 0) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleLoopMute << pn::kLoopviewRoleShift)));
    require(sdk_pattern_notes_key_state(1, 0) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleLoopMute << pn::kLoopviewRoleShift) |
             pn::kLoopviewMark));
    require(sdk_pattern_notes_key_state(2, 0) == 0);
    require(sdk_pattern_notes_key_state(3, 0) == 0);
    pad(11);  // bottom row, column 0: loop 1 mute
    require(live_side_calls == 0 && live_side_count == 0);
    sdk_pattern_notes_settings_poll(1000);
    require(live_side_calls == 1 && live_side_count == 1);
    require(live_side_payloads[0] == pn::loopview_mute_payload(0, 0));
    sdk_pattern_notes_settings_poll(2000);
    require(live_side_calls == 1);
    pad(13);  // loop 3 is empty: no command
    sdk_pattern_notes_settings_poll(3000);
    require(live_side_calls == 1);
    live_side_accept = false;
    pad(12);  // loop 2 mute; rejected until the side frame is free
    sdk_pattern_notes_settings_poll(4000);
    require(live_side_calls == 2 && live_side_count == 1);
    live_side_accept = true;
    sdk_pattern_notes_settings_poll(5000);
    require(live_side_calls == 3 && live_side_count == 2);
    require(live_side_payloads[1] == pn::loopview_mute_payload(1, 1));
    sdk_pattern_notes_settings_poll(6000);
    require(live_side_calls == 3);
    // Two queued commands send in order with advancing sequence bits.
    pad(11);
    pad(12);
    sdk_pattern_notes_settings_poll(7000);
    require(live_side_calls == 4 && live_side_count == 3 &&
            live_side_payloads[2] == pn::loopview_mute_payload(0, 2));
    sdk_pattern_notes_settings_poll(8000);
    require(live_side_calls == 5 && live_side_count == 4 &&
            live_side_payloads[3] == pn::loopview_mute_payload(1, 3));
    // Reset clears queued commands.
    live_side_accept = false;
    pad(11);
    sdk_pattern_notes_settings_poll(9000);
    require(live_side_calls == 6 && live_side_count == 4);
    sdk_pattern_notes_reset();
    live_side_accept = true;
    tap_cc(pn::kKeys);
    sdk_pattern_notes_settings_poll(10000);
    require(live_side_calls == 6 && live_side_count == 4);

    // Leaving loopview (another machine or another mode) returns the normal
    // Keys grid and its notes.
    reset_memory();
    engine_id = 144;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_loopview() == 1);
    engine_id = 0;
    require(sdk_pattern_notes_keys_loopview() == 0);
    require((sdk_pattern_notes_key_state(0, 7) & pn::kLedLoopview) == 0);
    require(pad(11) == 0 && last_on_velocity == 127);
    release_pad(11);
    engine_id = 144;
    require(sdk_pattern_notes_keys_loopview() == 1);
    tap_cc(pn::kScene);
    require(sdk_pattern_notes_keys_loopview() == 0);

    // Keys column 8 views in hybrid instrument Keys mode, in order: pattern
    // launch (default), velocity, volume, FX I and FX II, with patterns 9-16
    // after patterns 1-8 when that page has notes. Presses launch or create a
    // pattern, set the Keys velocity or stored parameters, or toggle mute.
    reset_memory();
    tap_cc(pn::kKeys);  // hybrid starts on pattern launch
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(sdk_pattern_notes_keys_column8_fader() == 0xffffffffu);
    pattern_cc::pattern_count_value = 10;
    pattern_cc::bars_value = 3;
    pattern_cc::playing_bar_value = 2;
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(sdk_pattern_notes_keys_column8_fader() == 0xffffffffu);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | pn::kLedArpToggle));
    require((sdk_pattern_notes_key_state(6, 3) & pn::kLedClear) != 0);
    require((sdk_pattern_notes_key_state(6, 2) & pn::kLedClear) != 0);
    require((sdk_pattern_notes_key_state(7, 7) & 1u) == 0);
    live_word[0][pn::kPatternVolumeParam] = pn::pattern_volume_level_word(5);
    live_word[0][pn::kPatternSend1Param] = pn::pattern_send_level_word(4);
    live_word[0][pn::kPatternSend2Param] = pn::pattern_send_level_word(7);
    // Velocity is next: eight rows from 16 (bottom) to 127 (top), default top.
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Velocity);
    require(sdk_pattern_notes_keys_column8_fader() == 7);
    pad(18);  // column 7, row_up 0: velocity 16
    require(sdk_pattern_notes_keys_column8_fader() == 0);
    require(pad(11) == 0 && last_on_velocity == 16);
    release_pad(11);
    pad(88);  // column 7, row_up 7: velocity 127
    require(sdk_pattern_notes_keys_column8_fader() == 7);
    require(pad(11) == 0 && last_on_velocity == 127);
    release_pad(11);
    // Volume fader and mute pad.
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Volume);
    require(sdk_pattern_notes_keys_column8_fader() == 5);
    stored_sets = 0;
    pad(48);  // column 7, row_up 3: volume level 3
    require(stored_sets == 1 && last_stored_index == pn::kPatternVolumeParam &&
            stored_word[0][pn::kPatternVolumeParam] == pn::pattern_volume_level_word(3));
    pad(18);  // column 7, row_up 0: mute
    require(mute_sets == 1);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send1);
    require(sdk_pattern_notes_keys_column8_fader() == 4);
    pad(58);  // column 7, row_up 4: FX I level 4
    require(stored_sets == 2 && last_stored_index == pn::kPatternSend1Param &&
            stored_word[0][pn::kPatternSend1Param] == pn::pattern_send_level_word(4));
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    require(sdk_pattern_notes_keys_column8_fader() == 7);
    pad(88);  // column 7, row_up 7: FX II maximum
    require(stored_sets == 3 && last_stored_index == pn::kPatternSend2Param &&
            stored_word[0][pn::kPatternSend2Param] == pn::pattern_send_level_word(7));
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(sdk_pattern_notes_keys_column8_fader() == 0xffffffffu);
    pattern_cc::launches = 0;
    pad(88);  // row_up 7: pattern 1
    require(pattern_cc::launches == 1 && pattern_cc::last_launch_number == 108 &&
            pattern_cc::last_launch_value == 1 &&
            sdk_pattern_notes_active_pattern() == 1);
    pad(18);  // row_up 0: pattern 8
    require(pattern_cc::launches == 2 && pattern_cc::last_launch_value == 8 &&
            sdk_pattern_notes_active_pattern() == 8);
    // With patterns 9-16 available the cycle is patterns 1-8, patterns 9-16,
    // velocity, volume, send 1, send 2.
    pattern_cc::pattern_filled[9] = true;  // pattern 10 has notes
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns2);
    pad(88);  // row_up 7: pattern 9
    require(pattern_cc::launches == 3 && pattern_cc::last_launch_value == 9 &&
            sdk_pattern_notes_active_pattern() == 9);
    pad(11);  // column 0, row_up 0 is not column 8
    require(pattern_cc::launches == 3);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Velocity);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Volume);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require((sdk_pattern_notes_key_state(0, 7) & pn::kLedArpToggle) != 0);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send1);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    tap_arrow_shifted(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    tap_arrow_shifted(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send1);
    tap_arrow_shifted(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Volume);
    tap_arrow_shifted(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Velocity);
    tap_arrow_shifted(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns2);
    tap_arrow_shifted(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    // Toggling to full Keys mode stops the column 8 views and resets them to
    // pattern launch.
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8None);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerNone);
    tap_cc(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8None);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerNone);
    // Expanded view has no column 8 fader view: Send 1 and Mixer do nothing.
    tap_cc(pn::kPatternSend1Cc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8None);
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8None);
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    // Changing the XY active track resets the column 8 view to pattern launch.
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns2);
    selected = 1;  // XY selects track 2
    sdk_pattern_notes_settings_poll(2000);
    require(sdk_pattern_notes_keys_track() == 1);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    // Patterns 9-16 is skipped when those slots are empty.
    reset_memory();
    pattern_cc::pattern_count_value = 10;
    pattern_cc::pattern_filled[0] = true;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    tap_arrow_shifted(pn::kArrowRight);  // patterns 9-16 skipped: velocity
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Velocity);
    tap_arrow_shifted(pn::kArrowRight);  // volume
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Volume);
    tap_arrow_shifted(pn::kArrowRight);  // send 1
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send1);
    tap_arrow_shifted(pn::kArrowRight);  // send 2
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    tap_arrow_shifted(pn::kArrowRight);  // wraps to patterns 1-8
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    tap_arrow_shifted(pn::kArrowLeft);  // send 2
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);

    // Top-corner pages: default arpeggiator page, Right switches to filter and
    // wraps; Left switches back. Shift+arrow changes column 8 and leaves the
    // corner page alone. Filter page: row 7 columns 0..6 select on/off, type
    // left/right, and the fader target; row 6 columns 0..6 is the seven-pad
    // horizontal fader for the selected target.
    reset_memory();
    engine_id = 0;
    filter_ons[0] = 0;
    filter_types[0] = 10;
    filter_type_sets = filter_on_sets = filter_publish_calls = 0;
    stored_sets = last_stored_index = 0;
    pattern_cc::bars_value = 3;
    tap_cc(pn::kKeys);  // hybrid keys page
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require((sdk_pattern_notes_key_state(0, 7) & pn::kLedArpToggle) != 0);
    require(sdk_pattern_notes_key_state(4, 7) == 0);
    require((sdk_pattern_notes_key_state(6, 3) & pn::kLedClear) != 0);
    require((sdk_pattern_notes_key_state(6, 2) & pn::kLedClear) != 0);
    tap_cc(pn::kArrowRight);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerFilter);
    require(sdk_pattern_notes_key_state(0, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleFilterOn << pn::kLoopviewRoleShift)));
    require(sdk_pattern_notes_key_state(1, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleFilterChoice << pn::kLoopviewRoleShift)));
    require(sdk_pattern_notes_key_state(3, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleCutoff << pn::kLoopviewRoleShift) |
             pn::kLoopviewMark));
    require(sdk_pattern_notes_key_state(4, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleResonance << pn::kLoopviewRoleShift)));
    require(sdk_pattern_notes_key_state(5, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleFilterEnvelope << pn::kLoopviewRoleShift)));
    require(sdk_pattern_notes_key_state(6, 7) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleFilterKey << pn::kLoopviewRoleShift)));
    // Filter on/off toggles the stock filter flag and publishes type and on.
    require(pad(81) == 0 && last_on_velocity == 0);
    require(filter_on_sets == 1 && filter_ons[0] == 1);
    require(filter_publish_calls == 1 && last_filter_publish_track == 0 &&
            last_filter_publish_type == 10 && last_filter_publish_on == 1);
    require((sdk_pattern_notes_key_state(0, 7) & pn::kLoopviewMark) != 0);
    require(pad(81) == 0 && last_on_velocity == 0);
    require(filter_on_sets == 2 && filter_ons[0] == 0);
    require(filter_publish_calls == 2 && last_filter_publish_on == 0);
    // Type left and right step through the five filters and wrap.
    require(pad(83) == 0 && last_on_velocity == 0);  // right: 10 -> 16
    require(filter_type_sets == 1 && last_filter_type == 16);
    require(filter_publish_calls == 3 && last_filter_publish_type == 16 &&
            last_filter_publish_on == 0);
    require(pad(83) == 0 && last_on_velocity == 0);  // right: 16 -> 9
    require(filter_type_sets == 2 && last_filter_type == 9);
    require(pad(82) == 0 && last_on_velocity == 0);  // left: 9 -> 16
    require(filter_type_sets == 3 && last_filter_type == 16);
    filter_types[0] = 10;
    require(pad(82) == 0 && last_on_velocity == 0);  // left wraps to 18
    require(filter_type_sets == 4 && last_filter_type == 18);
    filter_types[0] = 10;
    // Frequency fader writes cutoff (16), one linear Q31 step per pad.
    stored_sets = 0;
    require(pad(71) == 0 && last_on_velocity == 0);  // col 0 row 6: fader step 0
    require(stored_sets == 1 && last_stored_index == pn::kFilterCutoffParam &&
            stored_word[0][pn::kFilterCutoffParam] ==
                pn::filter_fader_level_word(0));
    require(pad(77) == 0 && last_on_velocity == 0);  // col 6 row 6: fader step 6
    require(stored_sets == 2 && last_stored_index == pn::kFilterCutoffParam &&
            stored_word[0][pn::kFilterCutoffParam] ==
                pn::filter_fader_level_word(6));
    require(sdk_pattern_notes_key_state(6, 6) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleCutoff << pn::kLoopviewRoleShift) |
             pn::kLoopviewMark));
    require(sdk_pattern_notes_key_state(0, 6) ==
            (1u | pn::kLedLoopview |
             (pn::kLoopviewRoleCutoff << pn::kLoopviewRoleShift)));
    require(sdk_pattern_notes_key_state(7, 6) == 0);  // column 8 fader side
    // Selecting Resonance, Envelope and Key redirects the same row 6 fader.
    const u32 targets[3] = {pn::kFilterResonanceParam,
                            pn::kFilterEnvelopeParam, pn::kFilterKeyParam};
    for (u32 t = 0; t < 3; ++t) {
        require(pad(85 + t) == 0 && last_on_velocity == 0);  // row 7 selectors
        const u32 target_col = 4 + t;
        require((sdk_pattern_notes_key_state(target_col, 7) & pn::kLoopviewMark) != 0);
        require((sdk_pattern_notes_key_state(3, 7) & pn::kLoopviewMark) == 0);
        stored_sets = 0;
        require(pad(74) == 0 && last_on_velocity == 0);  // row 6 col 3: step 3
        require(stored_sets == 1 && last_stored_index == targets[t] &&
                stored_word[0][targets[t]] == pn::filter_fader_level_word(3));
    }
    // Shift+Right changes column 8, not the top corner.
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Velocity);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerFilter);
    // Right wraps the corner to the arp page and Left wraps back to filter.
    tap_cc(pn::kArrowRight);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    tap_cc(pn::kArrowLeft);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerFilter);
    // A track change resets the corner page and filter target to defaults.
    selected = 1;
    sdk_pattern_notes_settings_poll(3000);
    require(sdk_pattern_notes_keys_track() == 1);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    tap_cc(pn::kArrowRight);
    stored_sets = 0;
    require(pad(74) == 1 && last_on_velocity == 0);
    require(stored_sets == 1 && last_stored_index == pn::kFilterCutoffParam);
    // Leaving and re-entering Keys resets the corner page and starts on the
    // keys page with the default arpeggiator page.
    tap_cc(pn::kScene);
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);

    // Keys view right column keeps its Session-view controls for the active XY
    // track. The top four buttons arm and then confirm the active track's
    // current pattern length (Shift at the first tap adds 4), and Send 1 /
    // Send 2 / Mix switch column 8 to that fader view for the active track. No
    // right-column button selects a track.
    reset_memory();
    project_bytes[0x98 + 2] = 1;  // track 3 current pattern 2 (index 1)
    selected = 2;                 // XY active track 3
    tap_cc(pn::kKeys);            // keys page, column 8 visible
    require(sdk_pattern_notes_keys_track() == 2);
    require(sdk_pattern_notes_selected_track() == 2);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    live_word[2][pn::kPatternVolumeParam] = pn::pattern_volume_level_word(5);
    live_word[2][pn::kPatternSend1Param] = pn::pattern_send_level_word(4);
    live_word[2][pn::kPatternSend2Param] = pn::pattern_send_level_word(7);
    pattern_cc::length_calls = 0;
    cc(pn::kTrackTopCc - 10, 127);  // right-column bar 2 first tap arms it
    require(sdk_pattern_notes_pattern_length_hold() == 2);
    require(pattern_cc::length_calls == 0);
    cc(pn::kTrackTopCc - 10, 0);
    cc(pn::kTrackTopCc - 10, 127);  // second tap confirms 2 bars
    require(pattern_cc::length_calls == 1 &&
            pattern_cc::last_length_track == 2 &&
            pattern_cc::last_length_pattern == 1 &&
            pattern_cc::last_length_bars == 2);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 10, 0);
    cc(pn::kPatternShiftPadCc, 127);
    cc(pn::kTrackTopCc - 20, 127);  // Shift + bar 3 arms 7 bars
    require(sdk_pattern_notes_pattern_length_hold() == (3u | 0x10u));
    cc(pn::kTrackTopCc - 20, 0);
    cc(pn::kPatternShiftPadCc, 0);
    require(pattern_cc::length_calls == 1);
    cc(pn::kTrackTopCc - 20, 127);  // second tap confirms 7 bars
    require(pattern_cc::length_calls == 2 && pattern_cc::last_length_bars == 7 &&
            pattern_cc::last_length_track == 2 &&
            pattern_cc::last_length_pattern == 1);
    require(sdk_pattern_notes_pattern_length_hold() == 0);
    cc(pn::kTrackTopCc - 20, 0);
    // Tap Send 1 opens FX I on column 8 for the active track; tap closes it.
    tap_cc(pn::kPatternSend1Cc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send1);
    require(sdk_pattern_notes_keys_column8_fader() == 4);
    stored_sets = 0;
    pad(68);  // column 7, row_up 5: FX I level 5
    require(stored_sets == 1 && last_stored_index == pn::kPatternSend1Param &&
            stored_word[2][pn::kPatternSend1Param] == pn::pattern_send_level_word(5));
    tap_cc(pn::kPatternSend1Cc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    // Another button switches the view; tapping the same button closes it.
    tap_cc(pn::kPatternSend2Cc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    require(sdk_pattern_notes_keys_column8_fader() == 7);
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Volume);
    require(sdk_pattern_notes_keys_column8_fader() == 5);
    stored_sets = 0;
    pad(48);  // column 7, row_up 3: volume level 3
    require(stored_sets == 1 && last_stored_index == pn::kPatternVolumeParam &&
            stored_word[2][pn::kPatternVolumeParam] == pn::pattern_volume_level_word(3));
    pad(18);  // column 7, row_up 0: mute active track
    require(mute_sets == 1);
    tap_cc(pn::kPatternMixerCc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(sdk_pattern_notes_keys_track() == 2);
    require(sdk_pattern_notes_selected_track() == 2);
    // Hold Send 1 from a latched Send 2 view: column 8 pads preview live only,
    // stored values stay unchanged, and release restores the live value and
    // returns to the previous view.
    tap_cc(pn::kPatternSend2Cc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    const i32 keys_saved_live = live_word[2][pn::kPatternSend1Param];
    const i32 keys_saved_stored = stored_word[2][pn::kPatternSend1Param];
    hold_button(pn::kPatternSend1Cc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send1);
    require(sdk_pattern_notes_keys_column8_fader() == 5);
    stored_sets = 0;
    pad(78);  // column 7, row_up 6: FX I level 6 live
    require(sdk_pattern_notes_keys_column8_fader() == 6);
    require(live_word[2][pn::kPatternSend1Param] == pn::pattern_send_level_word(6));
    require(stored_word[2][pn::kPatternSend1Param] == keys_saved_stored &&
            stored_sets == 0);
    live_word[2][pn::kPatternSend1Param] = keys_saved_live;  // stock bar reload
    sdk_pattern_notes_settings_poll(403000);
    require(live_word[2][pn::kPatternSend1Param] == pn::pattern_send_level_word(6));
    cc(pn::kPatternSend1Cc, 0);
    require(live_word[2][pn::kPatternSend1Param] == keys_saved_live);
    require(stored_word[2][pn::kPatternSend1Param] == keys_saved_stored);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    require(sdk_pattern_notes_keys_column8_fader() == 7);
    // Hold Mixer from Send 2: live volume preview and mute on the active track;
    // release restores volume and returns to Send 2.
    const i32 keys_saved_volume = live_word[2][pn::kPatternVolumeParam];
    hold_button(pn::kPatternMixerCc);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Volume);
    require(sdk_pattern_notes_keys_column8_fader() == 3);
    stored_sets = 0;
    mute_sets = 0;
    pad(68);  // column 7, row_up 5: volume level 5 live
    require(sdk_pattern_notes_keys_column8_fader() == 5);
    require(live_word[2][pn::kPatternVolumeParam] == pn::pattern_volume_level_word(5));
    require(stored_word[2][pn::kPatternVolumeParam] == keys_saved_volume &&
            stored_sets == 0);
    pad(18);  // mute pad: persistent
    require(mute_sets == 1 && stored_sets == 0);
    cc(pn::kPatternMixerCc, 0);
    require(live_word[2][pn::kPatternVolumeParam] == keys_saved_volume);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    require(sdk_pattern_notes_keys_column8_fader() == 7);
    // A project generation change cancels a held Keys fader without restoring
    // old words into the new project.
    reset_memory();
    tap_cc(pn::kKeys);
    const i32 keys_before_reload = live_word[0][pn::kPatternSend1Param];
    hold_button(pn::kPatternSend1Cc);
    pad(58);  // column 7, row_up 4: FX I level 4 live
    const u32 keys_live_before = live_sets;
    ++generation;
    sdk_pattern_notes_settings_poll(500000);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(live_sets == keys_live_before);
    require(live_word[0][pn::kPatternSend1Param] == pn::pattern_send_level_word(4) &&
            stored_word[0][pn::kPatternSend1Param] == keys_before_reload);
    cc(pn::kPatternSend1Cc, 0);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);

    // Keys pattern column 8 views need the Shift pad to create: without Shift
    // the next slot is dark and does nothing; with Shift held only the next
    // pattern pad is red and creates and launches the next pattern.
    reset_memory();
    pattern_cc::pattern_count_value = 2;
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(sdk_pattern_notes_pattern_create_shift() == 0);
    pattern_cc::launches = 0;
    pattern_cc::create_calls = 0;
    pad(88);  // pattern 1 exists: launch
    require(pattern_cc::launches == 1 && pattern_cc::last_launch_value == 1 &&
            pattern_cc::create_calls == 0);
    pad(78);  // pattern 2 exists: launch
    require(pattern_cc::launches == 2 && pattern_cc::last_launch_value == 2 &&
            pattern_cc::create_calls == 0);
    pad(18);  // pattern 8 is beyond the next slot: no action
    require(pattern_cc::create_calls == 0 && pattern_cc::launches == 2);
    pad(68);  // pattern 3 is the next slot: no action without Shift
    require(pattern_cc::create_calls == 0 && pattern_cc::launches == 2);
    cc(pn::kPatternShiftPadCc, 127);
    require(sdk_pattern_notes_pattern_create_shift() == 1);
    pad(68);  // pattern 3 is the next slot: creates and launches it
    require(pattern_cc::create_calls == 1 && pattern_cc::launches == 2);
    pattern_cc::pattern_count_value = 3;
    require(sdk_pattern_notes_active_pattern() == 3);
    pad(48);  // pattern 5 is beyond the next slot: no action
    require(pattern_cc::create_calls == 1);
    pad(58);  // pattern 4 is the next slot: creates it
    require(pattern_cc::create_calls == 2);
    pattern_cc::pattern_count_value = 4;
    require(sdk_pattern_notes_active_pattern() == 4);
    cc(pn::kPatternShiftPadCc, 0);
    require(sdk_pattern_notes_pattern_create_shift() == 0);

    // The same column 8 views work on the drum page, also defaulting to
    // pattern launch. A track change and re-entering Keys reset the view.
    reset_memory();
    engine_id = 3;
    pattern_cc::pattern_count_value = 10;
    pattern_cc::pattern_filled[9] = true;
    live_word[0][pn::kPatternVolumeParam] = pn::pattern_volume_level_word(2);
    live_word[0][pn::kPatternSend1Param] = pn::pattern_send_level_word(5);
    live_word[0][pn::kPatternSend2Param] = pn::pattern_send_level_word(1);
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(sdk_pattern_notes_keys_column8_fader() == 0xffffffffu);
    require(sdk_pattern_notes_pattern_create_shift() == 0);
    require(sdk_pattern_notes_keys_corner() == pn::kKeysCornerArp);
    require((sdk_pattern_notes_key_state(0, 7) & pn::kLedArpToggle) != 0);
    pattern_cc::launches = 0;
    pad(18);  // pattern 8
    require(pattern_cc::launches == 1 && pattern_cc::last_launch_number == 108 &&
            pattern_cc::last_launch_value == 8);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns2);
    pad(88);  // pattern 9
    require(pattern_cc::launches == 2 && pattern_cc::last_launch_value == 9);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Velocity);
    require(sdk_pattern_notes_keys_column8_fader() == 5);  // drum default row 5 = 96
    stored_sets = 0;
    pad(58);  // column 7, row_up 4: drum velocity level 4 = 80
    require(sdk_pattern_notes_keys_column8_fader() == 4 && stored_sets == 0);
    engine_id = 4;  // Drumline plays all 24 drum pads
    require(pad(11) == 0 && last_on_note == 53 && last_on_velocity == 80);
    release_pad(11);
    engine_id = 3;
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Volume);
    require(sdk_pattern_notes_keys_column8_fader() == 2);
    pad(68);  // column 7, row_up 5: volume level 5
    require(stored_sets == 1 && last_stored_index == pn::kPatternVolumeParam &&
            stored_word[0][pn::kPatternVolumeParam] == pn::pattern_volume_level_word(5));
    pad(18);  // bottom right: mute toggle
    require(mute_sets == 1);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send1);
    require(sdk_pattern_notes_keys_column8_fader() == 5);
    pad(68);
    require(stored_sets == 2 && last_stored_index == pn::kPatternSend1Param &&
            stored_word[0][pn::kPatternSend1Param] == pn::pattern_send_level_word(5));
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send2);
    require(sdk_pattern_notes_keys_column8_fader() == 1);
    pad(88);
    require(stored_sets == 3 && last_stored_index == pn::kPatternSend2Param &&
            stored_word[0][pn::kPatternSend2Param] == pn::pattern_send_level_word(7));
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(pattern_cc::launches == 2);
    // Changing the XY active track resets the view to pattern launch.
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns2);
    selected = 1;  // XY selects track 2
    sdk_pattern_notes_settings_poll(2000);
    require(sdk_pattern_notes_keys_track() == 1);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    const u32 launches_before_switch = pattern_cc::launches;
    pad(88);  // pattern launch view launches pattern 1 on track 2
    require(pattern_cc::launches == launches_before_switch + 1 &&
            stored_sets == 3);
    tap_arrow_shifted(pn::kArrowRight);
    tap_arrow_shifted(pn::kArrowRight);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Volume);
    stored_sets = 3;
    pad(88);  // volume view sets volume, not launch
    require(pattern_cc::launches == launches_before_switch + 1 &&
            stored_sets == 4 && last_stored_index == pn::kPatternVolumeParam);
    tap_arrow_shifted(pn::kArrowRight);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Send1);
    tap_cc(pn::kScene);
    tap_cc(pn::kKeys);
    require(sdk_pattern_notes_keys_column8() == pn::kKeysColumn8Patterns1);
    require(sdk_pattern_notes_pattern_create_shift() == 0);

    std::puts("ok");
    return 0;
}
