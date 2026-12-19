// The runtime and the 1.2.1 adapter end to end, with stock doubles at their mapped
// addresses and the SDK's probe extension (tests/fixtures/extension_probe) subscribed.
#include <extension_runtime.cpp>
#include <extension_probe.cpp>
#include <extension_collection.cpp>
#include <extension_stock.cpp>
#include <input_monitor_stock.cpp>
opxy::u32 sdk_live_input_option_bits() { return 0; }
extern "C" opxy::u32 sdk_pattern_cc_queued(opxy::u32) { return 0; }
// A selection without the bend_keys capability resolves the router's two bend calls to
// kit_absent (tooling/native.py service_fallbacks): 0 is "not taken" and "no tick".
extern "C" int sdk_bend_latch_take(const opxy::u32*) { return 0; }
extern "C" int sdk_bend_latch_tick() { return 0; }

void (*sdk_control_activity)(opxy::u32, opxy::u32, opxy::u32, bool) = nullptr;

#define CHECK(value) do { if (!(value)) return __LINE__; } while (false)
opxy::u32 stock_gui_role() { return 1; }
using namespace opxy;
using namespace opxy::platform;
namespace {
const u32 kFakeProject = 0x90000000;
u32 project_id = kFakeProject, selected = 0, input_enabled = 1, screen = 0;
u32 project_loading, input_source, monitor_active, monitor_writes, monitoring_disabled;
u32 project_generation = 1, project_change = 1, ticks96 = 0;
u16 project_bpm = 1200;
u32 launch_publishes, launch_track;
u8 pasted_record[33];
alignas(4) unsigned char project_image[0xd7c + 16 * 0x53f44 + 16];
u32 live_monitor_word;
i16 motion_axes[3] = {100, -200, 300};
u32 pattern_id = 2, track_length = 16, scale = 3, quantization = 0;
i32 position = 0;
u32 playing = 0, counting = 0, held_record = 0, recorder_mode = 0, recorder_alt = 0;
u32 other_held = 0, shift = 0;
extensions::Time clock_time;
alignas(4) unsigned char pattern_notes[0x788];
u32 on_calls, off_calls, tick_calls, loop_calls, stop_calls, event_calls, writes, publishes, popups, resets, undos;
u32 machine_activity_calls, machine_track, machine_pitch, machine_velocity;
bool machine_pressed;
void machine_activity(u32 track, u32 pitch, u32 velocity, bool pressed) {
    ++machine_activity_calls; machine_track=track; machine_pitch=pitch; machine_velocity=velocity; machine_pressed=pressed;
}
u32 args[11]; const void* last_event;
RecordedNote inserted[120];
i32 last_radius;
bool failed, consume_record, reject_note, step_entry;

// Any instrument track has a pattern; writes may target another than the selected one.
u32 last_track, last_delta;
u32 get_pattern(u32 t) { failed |= t >= 8; last_track = t; return pattern_id; }
u32 get_length(u32 t) { failed |= t >= 8; return track_length; }
u32 get_scale(u32 t) { failed |= t >= 8; return scale; }
u32 get_quantization(u32 t) { failed |= t != selected; return quantization; }
i32 get_position(u32 controller, u32 t) {
    failed |= controller != 0x860c6adc || t != selected;
    return position;
}
u32 scaled_delta(u32 t, u32 delta) { failed |= t != selected; return scale == 5 ? delta / 2 : delta; }
u32 shift_down() { return shift; }
u32 key_down(u32 key) { return other_held && key == other_held; }
void get_clock(extensions::Time* out) { *out = clock_time; }
u32 get_input(u32 project,u32 track,u32 index) {
    failed |= project != 0x86bd027c || track != 12 || index != 0;
    return input_source;
}
u32 get_monitor() { return monitor_active; }
void set_monitor(u32 value) { monitor_active = value; ++monitor_writes; }
u32 monitor_disabled(u32 source) { failed |= source != 0; return monitoring_disabled; }
void live_monitor_set(u32 base,u32 track,u32 index,i32 value) {
    failed |= base != 0x86bd027c || track != 12 || index != 57; live_monitor_word = static_cast<u32>(value);
}
void forward_loop(u32 controller, u32 elapsed) {
    failed |= controller != 0x860c6adc || elapsed != 17; ++loop_calls;
}
void forward_tick(u32 state, u32 delta) {
    failed |= state != 0x860c072c; last_delta = delta; ++tick_calls;
}
void forward_stop(u32 controller) { failed |= controller != 0x860c6adc; ++stop_calls; }
void forward_event(const u32* e) {
    ++event_calls;
    if (!input_enabled) return;
    if (e[0] == 50 && !consume_record && !shift) held_record = e[1] != 0;
    if (e[0] == 51 && e[1]) playing = 1;
    if (e[0] == 52 && e[1]) playing = counting = 0;
}
void forward_on(u32 a0,u32 a1,u32 a2,u32 a3,u32 a4,u32 a5,u32 a6,u32 a7,u32 a8,u32 a9,u32 a10,const void* e) {
    const u32 a[] = {a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10};
    for (u32 i=0;i<11;++i) args[i]=a[i];
    last_event=e; ++on_calls;
    if (!reject_note) sdk_extensions_note_accepted(a1,a2);
}
void accepted_note(u32, u32) {}
u32 steps_held() { return step_entry; }
void forward_off(u32 a0,u32 a1,u32 a2,u32 a3,u32 a4,const void* e) {
    args[0]=a0; args[1]=a1; args[2]=a2; args[3]=a3; args[4]=a4;
    last_event=e; ++off_calls;
}
unsigned char* container(u32 t, u32 mode) { failed |= t >= 8 || mode != 0; last_track = t; return pattern_notes; }
void undo_reset(u32 controller) { failed |= controller != 0x860c6adc; ++resets; }
void undo_snapshot(u32 controller,u32 t) {
    failed |= controller != 0x860c6adc || t != last_track || resets != undos + 1; ++undos;
}
notes::Container& pattern() { return *reinterpret_cast<notes::Container*>(pattern_notes); }
// A valid stock list holding `filled` notes, the first `held` of them still recording.
void fill_pattern(u32 filled, u32 held = 0) {
    notes::Container& list = pattern();
    for (u32 i = 0; i < notes::capacity; ++i) {
        list.slots[i].previous = i < filled ? static_cast<i16>(i) - 1 : -1;
        list.slots[i].next = i + 1 < notes::capacity && i + 1 != filled ? static_cast<i16>(i + 1) : -1;
        list.slots[i].note = {static_cast<i32>(i) * 10, 10, 40, 50, static_cast<u8>(i < held ? notes::held_flag : 0), 0};
    }
    list.head = filled ? 0 : -1; list.tail = filled ? static_cast<i16>(filled - 1) : -1;
    list.free = filled < notes::capacity ? static_cast<i16>(filled) : -1;
    list.count = static_cast<i16>(filled);
}
// Stock insertion itself is qualified separately against authenticated firmware.
// Here the boundary double appends to the list, rejects at capacity and checks
// transaction/payloads.
__UINT64_TYPE__ insert(void* c, const PatternNote* note, i32 radius) {
    failed |= c != pattern_notes || resets != undos || undos == 0 || note->flags != 0;
    notes::Container& list = pattern();
    if (list.count == 120 || list.free < 0) return 0xffffull << 32;
    const i16 slot = list.free;
    list.free = list.slots[slot].next;
    list.slots[slot] = {list.tail, -1, *note};
    if (list.tail >= 0) list.slots[list.tail].next = slot; else list.head = slot;
    list.tail = slot; ++list.count;
    inserted[writes++ % 120] = {note->position,note->length,note->pitch,note->velocity};
    last_radius=radius;
    return static_cast<__UINT64_TYPE__>(slot) << 32;
}
void publish(u32 t) { failed |= t != last_track; ++publishes; }
void popup(const char* text,u32 a,u32 b,u32 duration) {
    const char expected[]="probed";
    for (u32 i=0;i<sizeof(expected);++i) failed |= text[i]!=expected[i];
    failed |= a!=1 || b || duration!=0x3f000000u; ++popups;
}
void paste_scene(const void* record) {
    for (u32 i = 0; i < 33; ++i) pasted_record[i] = static_cast<const u8*>(record)[i];
}
void publish_track(u32 controller, u32 track) {
    failed |= controller != 0x860c6adc; launch_track = track; ++launch_publishes;
}
const volatile u16* get_bpm() { return &project_bpm; }
void key(u32 key, bool pressed, u32 elapsed=50000) {
    clock_time += elapsed;
    const u32 event[4]={key, pressed ? 100u : 0u, 123, 456};
    failed |= sdk_extensions_key_queue(event) != 0x08023c78;
}
void record() { key(50,true); key(50,false); }
void play() { key(51,true); key(51,false); }
void note(u32 pitch=60,u32 velocity=87) {
    sdk_extensions_live_note_on(0x860c6adc,selected,pitch,0xffffffffu,0xffffffffu,velocity,0,1,123,456,33,nullptr);
}
void advance(u32 delta) { sdk_extensions_recorder_tick(0x860c072c,delta); }
void release(u32 pitch=60) { sdk_extensions_live_note_off(0x860c6adc,selected,pitch,1,2,nullptr); }
}

namespace opxy { namespace platform {
Address host_stock_address(Address address) {
    switch (address) {
        case 0x840a0524: return reinterpret_cast<Address>(&project_id);
        case 0x840a0528: return reinterpret_cast<Address>(&project_loading);
        case 0x840a0538: return reinterpret_cast<Address>(&project_generation);
        case 0x840a0530: return reinterpret_cast<Address>(&project_change);
        case 0x86bd0080: return reinterpret_cast<Address>(&ticks96);
        case 0x8d584210: return reinterpret_cast<Address>(&get_bpm);
        case 0x8d585b90: return reinterpret_cast<Address>(&paste_scene);
        case 0x8d597730: return reinterpret_cast<Address>(&publish_track);
        case 0x86bd4ec0: return reinterpret_cast<Address>(&live_monitor_word);
        case 0x8d5acea8: return reinterpret_cast<Address>(&live_monitor_set);
        case 0x08037ba0: return reinterpret_cast<Address>(motion_axes);
        case 0x8d4db490: return reinterpret_cast<Address>(&get_monitor);
        case 0x8d4db4a4: return reinterpret_cast<Address>(&set_monitor);
        case 0x8d4dc450: return reinterpret_cast<Address>(&monitor_disabled);
        case 0x8d5ac910: return reinterpret_cast<Address>(&get_input);
        case 0x840a0534: return reinterpret_cast<Address>(&selected);
        case 0x08023c48: return reinterpret_cast<Address>(&input_enabled);
        case 0x8400b9d0: return reinterpret_cast<Address>(&screen);
        case 0x860c9b39: return reinterpret_cast<Address>(&playing);
        case 0x860c9b3a: return reinterpret_cast<Address>(&counting);
        case 0x860c9b3c: return reinterpret_cast<Address>(&held_record);
        case 0x860c072c: return reinterpret_cast<Address>(&recorder_mode);
        case 0x860c072d: return reinterpret_cast<Address>(&recorder_alt);
        case 0x8d586014: return reinterpret_cast<Address>(&get_pattern);
        case 0x8d586800: return reinterpret_cast<Address>(&get_length);
        case 0x8d586b50: return reinterpret_cast<Address>(&get_scale);
        case 0x8d586c8c: return reinterpret_cast<Address>(&get_quantization);
        case 0x8d592a94: return reinterpret_cast<Address>(&get_position);
        case 0x8d5950e0: return reinterpret_cast<Address>(&scaled_delta);
        case 0x8d51f184: return reinterpret_cast<Address>(&shift_down);
        case 0x8d5b7d7c: return reinterpret_cast<Address>(&key_down);
        case 0x8d5be3a0: return reinterpret_cast<Address>(&get_clock);
        case 0x8d5986b8: return reinterpret_cast<Address>(&forward_loop);
        case 0x8d590b0a: return reinterpret_cast<Address>(&forward_tick);
        case 0x8d591964: return reinterpret_cast<Address>(&forward_stop);
        case 0x8c0b5d58: return reinterpret_cast<Address>(&forward_event);
        case 0x8d595738: return reinterpret_cast<Address>(&forward_on);
        case 0x8d5b7d54: return reinterpret_cast<Address>(&accepted_note);
        case 0x8d5b7e34: return reinterpret_cast<Address>(&steps_held);
        case 0x8d595420: return reinterpret_cast<Address>(&forward_off);
        case 0x8d5875c8: return reinterpret_cast<Address>(&container);
        case 0x8d591930: return reinterpret_cast<Address>(&undo_reset);
        case 0x8d593c18: return reinterpret_cast<Address>(&undo_snapshot);
        case 0x8d58f24c: return reinterpret_cast<Address>(&insert);
        case 0x8d587668: return reinterpret_cast<Address>(&publish);
        case 0x8d549168: return reinterpret_cast<Address>(&popup);
    }
    static const u32 ratios[32]={3,1,2,1,4,3,1,1,3,4,1,2,1,3,1,4,1,5,1,6,1,7,1,8,1,9,1,12,1,16,1,32};
    if (address>=0x840a36e0 && address<0x840a3760) return reinterpret_cast<Address>(ratios)+(address-0x840a36e0);
    const Address project_base = kFakeProject;
    if (address >= project_base && address < project_base + sizeof project_image)
        return reinterpret_cast<Address>(project_image) + (address - project_base);
    __builtin_trap();
}
}}

namespace opxy { namespace platform { namespace stock_browser { namespace detail {
bool open(Session&, Row*, u32, const char*, const char* const*, u32, Callbacks, i32) { return false; }
}}}}

using extensions::probe::seen;
using extensions::probe::command;
using extensions::probe::written;

int main() {
    input_monitor::automatic = 1;
    fill_pattern(0);
    sdk_control_activity = machine_activity;
    // The controller update forwards and refreshes the context.
    sdk_extensions_controller_update(0x860c6adc,17); CHECK(loop_calls==1 && seen.contexts>=1);
    const extensions::RecordingContext& c = seen.context.recording;
    CHECK(c.project==kFakeProject && c.pattern==2 && c.track==0 && c.length==16*480 && c.scale==3);
    CHECK(c.editable && c.recordable && !seen.context.playing);
    CHECK(seen.motions == 1 && seen.motion.x == 100 && seen.motion.y == -200 && seen.motion.z == 300);
    CHECK(seen.motion.valid && seen.motion.time == clock_time && seen.monitor.available && !monitor_writes);

    // Live input is forwarded unchanged; while stopped it is only activity.
    note(64,91);
    const u32 expected[]={0x860c6adc,0,64,0xffffffffu,0xffffffffu,91,0,1,123,456,33};
    for (u32 i=0;i<11;++i) CHECK(args[i]==expected[i]);
    CHECK(on_calls==1 && seen.activity==1 && seen.notes_on==0);
    CHECK(seen.activity_details==1 && seen.input.track==0 && seen.input.pitch==64 && seen.input.velocity==91 && seen.input.pressed);
    CHECK(machine_activity_calls==1 && machine_track==0 && machine_pitch==64 && machine_velocity==91 && machine_pressed);
    release(64); CHECK(off_calls==1 && seen.notes_off==1 && seen.off.pitch==64);
    CHECK(seen.activity_details==2 && seen.input.track==0 && seen.input.pitch==64 && seen.input.velocity==0 && !seen.input.pressed);
    CHECK(machine_activity_calls==2 && machine_pitch==64 && machine_velocity==0 && !machine_pressed);

    // Playing: an accepted live onset on the selected track is recordable, with
    // stock's position and its scale's collision radius.
    play(); CHECK(seen.context.playing);
    position=123; note(60,87);
    CHECK(seen.notes_on==1 && seen.note.pitch==60 && seen.note.velocity==87);
    CHECK(seen.note.position==123 && seen.note.collision_radius==180);
    // Rejected notes, step entry, sequencer calls and other tracks are not.
    reject_note=true; note(); reject_note=false;
    step_entry=true; note(); step_entry=false;
    sdk_extensions_note_accepted(selected,60);
    sdk_extensions_live_note_on(0x860c6adc,7,72,1,2,80,3,4,5,6,7,nullptr);
    CHECK(seen.notes_on==1);
    CHECK(seen.input.track==7 && seen.input.pitch==72 && seen.input.velocity==80 && seen.input.pressed);
    // A step or sample recorder workflow leaves the pattern editable, not recordable.
    recorder_mode=1; sdk_extensions_controller_update(0x860c6adc,17);
    CHECK(c.editable && !c.recordable); note(); CHECK(seen.notes_on==1);
    recorder_mode=0; sdk_extensions_controller_update(0x860c6adc,17);

    // Recorder ticks forward unchanged and reach the probe scaled to Q8.
    advance(60); CHECK(tick_calls==1 && last_delta==60 && seen.ticks==1 && seen.tick.delta_q8==(60u<<8) && !seen.tick.discontinuity);
    advance(0x00800000u); CHECK(seen.tick.discontinuity && seen.tick.delta_q8==0);

    // Stop forwards, and the context sees it within the same update.
    playing=counting=0; sdk_extensions_stop(0x860c6adc); CHECK(stop_calls==1 && !seen.context.playing);

    // Queued keys: stock's own handling first, then the event with the clock's time.
    record(); CHECK(seen.control.key==50 && !seen.control.pressed && seen.control.accepted);
    CHECK(seen.control.unmodified && seen.control.time==clock_time && event_calls==4);
    key(10,true); CHECK(seen.control.key==10 && seen.control.accepted);
    other_held=55; key(50,true); CHECK(!seen.control.unmodified); key(50,false); other_held=0;
    shift=1; key(50,true); CHECK(!seen.control.unmodified && !seen.control.accepted); key(50,false); shift=0;
    consume_record=true; key(50,true); CHECK(!seen.control.accepted); key(50,false); consume_record=false;
    input_enabled=0; key(10,true); CHECK(!seen.control.accepted); input_enabled=1;
    CHECK(!writes && !undos && !popups);

    // A write replaces the sequence in one undo transaction and publishes once.
    fill_pattern(120);
    command=1; record();
    CHECK(written==2 && writes==2 && resets==1 && undos==1 && publishes==1 && popups==1);
    CHECK(pattern().count==2 && inserted[0].position==-12 && inserted[0].length==40 && inserted[0].pitch==60);
    CHECK(inserted[1].position==480 && inserted[1].velocity==100 && last_radius==180);
    bool used[notes::capacity]; CHECK(notes::valid(pattern(), used));
    // A note stock is still recording refuses the replacement before any undo.
    fill_pattern(5, 1); record();
    CHECK(written==0 && writes==2 && undos==1 && publishes==1 && popups==1 && pattern().count==5);
    // Inserting keeps the existing notes.
    fill_pattern(3); command=2; record();
    CHECK(written==2 && writes==4 && undos==2 && pattern().count==5);
    // Writes reach another instrument track.
    fill_pattern(0); command=3; record();
    CHECK(written==2 && writes==6 && last_track==3 && undos==3 && publishes==3);
    // Not accepted, nothing is granted.
    command=1; consume_record=true; key(50,true); key(50,false); consume_record=false;
    CHECK(writes==6 && undos==3);

    // The adapter leases only monitoring it enabled, and never edits routing.
    CHECK(extension_monitor_input(true) && monitor_active && monitor_writes == 1);
    CHECK(extension_input_monitor().owned && extension_monitor_input(true) && monitor_writes == 1);
    CHECK(extension_monitor_input(false) && monitor_active);
    clock_time += input_monitor::release_us;
    CHECK(extension_monitor_input(false) && !monitor_active && monitor_writes == 2);
    monitor_active = 1;
    CHECK(!extension_monitor_input(true) && !extension_input_monitor().owned);
    CHECK(extension_monitor_input(false) && monitor_active && monitor_writes == 2);
    monitor_active = 0;
    CHECK(extension_monitor_input(true));
    monitor_active = 0;  // A manual stop wins until the request is released.
    CHECK(!extension_monitor_input(true) && !extension_monitor_input(true) && !monitor_active);
    CHECK(extension_monitor_input(false) && extension_monitor_input(true));
    ++project_id;
    CHECK(!extension_monitor_input(true) && !monitor_active);
    CHECK(extension_monitor_input(false));
    input_source = 0x40000000u;
    CHECK(!extension_input_monitor().available && !extension_monitor_input(true));
    input_source = 0;
    u32* blockers[] = {&project_loading, &recorder_mode, &recorder_alt, &monitoring_disabled};
    for (u32* blocker : blockers) {
        *blocker = 1;
        CHECK(!extension_input_monitor().available && !extension_monitor_input(true));
        *blocker = 0;
    }
    CHECK(extension_monitor_input(true));
    recorder_mode = 1;
    CHECK(!extension_monitor_input(true) && !monitor_active);
    recorder_mode = 0;
    CHECK(extension_monitor_input(false));

    // The grid and transport in Context, cached by the project's edit counter.
    project_id = kFakeProject;
    const u32 track0 = 0xd7c;
    *reinterpret_cast<u32*>(project_image + track0 + 0x53f40) = 2;
    *reinterpret_cast<i16*>(project_image + track0 + 0x53f4 + 0x457c + 0x786) = 5;
    project_image[6] = 0;
    project_image[0x98] = 1;
    project_image[0x98 + 16] = 2;
    ++project_change;
    ticks96 = 384; playing = 1;
    sdk_extensions_controller_update(0x860c6adc, 17);
    CHECK(seen.context.grid.current[0] == 1 && seen.context.grid.counts[0] == 2);
    CHECK(seen.context.grid.notes[0][1] == 1 && seen.context.grid.notes[0][0] == 0);
    CHECK(seen.context.grid.muted[0] == 1 && seen.context.grid.muted[1] == 0);
    CHECK(seen.context.transport.bpm_x10 == 1200 && seen.context.transport.ticks96 == 384 &&
          seen.context.transport.playing);
    playing = 0; ticks96 = 0;
    // A count change moves with the edit counter; the current byte is read every update.
    *reinterpret_cast<u32*>(project_image + track0 + 0x53f40) = 3;
    ++project_change;
    project_image[0x98] = 2;
    project_image[0x98 + 16] = 0;
    sdk_extensions_controller_update(0x860c6adc, 17);
    CHECK(seen.context.grid.counts[0] == 3 && seen.context.grid.current[0] == 2);
    CHECK(seen.context.grid.muted[0] == 0);
    // A launch pastes the live scene record, refreshes and publishes one track.
    last_track = 0;
    CHECK(extension_launch_pattern(0, 0) && pasted_record[0] == 0 && launch_track == 0 && launch_publishes == 1);
    CHECK(pasted_record[8] == 0);
    pasted_record[0] = 9;
    CHECK(extension_launch_pattern(0, 2) && pasted_record[0] == 9);  // still plays it: no paste
    pasted_record[0] = 9;
    CHECK(extension_launch_pattern(0, 1));  // the track now holds 3 patterns: 0 to 2
    CHECK(pasted_record[0] == 1 && launch_publishes == 2);
    CHECK(!extension_launch_pattern(0, 3) && !extension_launch_pattern(16, 0));
    project_loading = 1;
    CHECK(!extension_launch_pattern(0, 0));
    sdk_extensions_controller_update(0x860c6adc, 17);
    CHECK(seen.context.grid.counts[0] == 0 && seen.context.grid.current[0] == 0);
    CHECK(seen.context.grid.muted[0] == 0);
    project_loading = 0;

    CHECK(!failed);
    return 0;
}
