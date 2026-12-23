// Host test of the real pattern_cc delete path: the queue guards, record shift,
// count, freed record, scene remap, pending launch indices, and deleting the
// last pattern (cleared, or refused while a note is still held by stock).
#include "Stock.hpp"
#include "PatternCc.hpp"
#include "NoteContainer.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace opxy { namespace platform {
Address host_stock_address(Address address);
}}

namespace {
using namespace opxy;
using namespace opxy::platform;
namespace pc = opxy::platform::pattern_cc;
namespace notes = opxy::platform::notes;

const u32 kProjectBase = 0x20000000;
const u32 kProjectMem = 0x550000;
const u32 kAddressProject = 0x840a0524;
const u32 kAddressTicks = 0x86bd0080, kAddressPlaying = 0x860c9b39;
const u32 kAddressSelectedTrack = 0x840a0534;
const u32 kPatternsOffset = 0xd7c, kTrackBytes = 0x53f44, kPatternBytes = 0x53f4;
const u32 kSceneOffset = 0x98, kSceneBytes = 33, kSceneByte = 6;
const u32 kNotesOffset = 0x457c, kEditedFlag = 0x14;

u8 project_mem[kProjectMem];
u32 project_ptr = kProjectBase, project_loading = 0;
u32 ticks = 0, selected_track_value = 0;
u8 playing[2] = {0, 0};
u32 pasted, dirty_calls, refresh_calls, publish_calls, mute_calls,
    scene_select_calls, scene_refresh_calls, scene_tracks_calls, scene_dirty_calls;
u8 last_paste[kSceneBytes];

void require_at(bool ok, int line) {
    if (!ok) { std::fprintf(stderr, "line %d\n", line); std::abort(); }
}
#define require(ok) require_at(ok, __LINE__)

u32 base(u32 track) { return kProjectBase + kPatternsOffset + track * kTrackBytes; }
u32 count_addr(u32 track) { return base(track) + pc::kPatterns * kPatternBytes; }
u32 record_addr(u32 track, u32 pattern) { return base(track) + pattern * kPatternBytes; }
u8* record(u32 track, u32 pattern) {
    return project_mem + (record_addr(track, pattern) - kProjectBase);
}
u32 scene_addr(u32 scene, u32 track) {
    return kProjectBase + kSceneOffset + scene * kSceneBytes + track;
}
u8* scene_slot(u32 scene, u32 track) {
    return project_mem + (scene_addr(scene, track) - kProjectBase);
}
void set_count(u32 track, u32 stored) {
    u32* p = reinterpret_cast<u32*>(project_mem + (count_addr(track) - kProjectBase));
    *p = stored;
}
u32 get_count(u32 track) {
    return *reinterpret_cast<u32*>(project_mem + (count_addr(track) - kProjectBase));
}
u32 marker(u32 track, u32 pattern) {
    return *reinterpret_cast<u32*>(record(track, pattern) + 0x100);
}
void set_marker(u32 track, u32 pattern, u32 value) {
    *reinterpret_cast<u32*>(record(track, pattern) + 0x100) = value;
}
notes::Container& notes_of(u32 track, u32 pattern) {
    return *reinterpret_cast<notes::Container*>(record(track, pattern) + kNotesOffset);
}
void init_notes(u32 track, u32 pattern, bool held) {
    notes::Container& c = notes_of(track, pattern);
    std::memset(&c, 0, sizeof c);
    c.head = c.tail = -1;
    c.count = 0;
    c.free = 0;
    for (u32 i = 0; i < notes::capacity; ++i) {
        c.slots[i].previous = -1;
        c.slots[i].next = static_cast<i16>(i + 1u < notes::capacity ? i + 1u : -1);
    }
    c.free = 1;
    c.head = c.tail = 0;
    c.count = 1;
    c.slots[0].previous = -1;
    c.slots[0].next = -1;
    c.slots[0].note.position = 0;
    c.slots[0].note.length = 16;
    c.slots[0].note.pitch = 60;
    c.slots[0].note.velocity = 100;
    c.slots[0].note.flags = held ? notes::held_flag : 0;
}
void reset_all() {
    std::memset(project_mem, 0, sizeof project_mem);
    project_ptr = kProjectBase;
    project_loading = 0;
    ticks = 0;
    selected_track_value = 0;
    playing[0] = playing[1] = 0;
    pasted = dirty_calls = refresh_calls = publish_calls = mute_calls = 0;
    scene_select_calls = scene_refresh_calls = scene_tracks_calls = scene_dirty_calls = 0;
    std::memset(last_paste, 0, sizeof last_paste);
}
void update() { pc::controller_update(0); }

u8* cfg_read_file = nullptr;
u32 cfg_read_pos = 0;
u8 cfg_written[17];
u32 cfg_written_count = 0;
void* stock_open(const char* path, const char* mode) {
    if (!path || std::strcmp(path, "user/launchpad.cfg") != 0) return nullptr;
    if (mode && mode[0] == 'r') {
        if (!cfg_read_file) return nullptr;
        cfg_read_pos = 0;
        return cfg_read_file;
    }
    if (mode && mode[0] == 'w') {
        cfg_written_count = 0;
        return cfg_written;
    }
    return nullptr;
}
u32 stock_read(void* dst, u32 size, u32 count, void* file) {
    if (!cfg_read_file || file != cfg_read_file || !size) return 0;
    u32 total = size * count;
    if (cfg_read_pos + total > sizeof cfg_written) total = sizeof cfg_written - cfg_read_pos;
    std::memcpy(dst, cfg_read_file + cfg_read_pos, total);
    cfg_read_pos += total;
    return total / size;
}
u32 stock_write(const void* src, u32 size, u32 count, void* file) {
    if (file != cfg_written || !size) return 0;
    u32 total = size * count;
    if (total > sizeof cfg_written) total = sizeof cfg_written;
    std::memcpy(cfg_written, src, total);
    cfg_written_count = total;
    return total / size;
}
int stock_close(void*) { return 0; }
void stock_dirty() { ++dirty_calls; }
void stock_refresh(u32) { ++refresh_calls; }
void stock_publish(u32, u32) { ++publish_calls; }
void stock_mute(u32, u32, u32) { ++mute_calls; }
u32 stock_pattern_length(u32) { return 16; }
i32 stock_position(u32, u32) { return 0; }
void stock_scene_select(u32, u32) { ++scene_select_calls; }
void stock_scene_refresh(u32, u32) { ++scene_refresh_calls; }
void stock_scene_tracks() { ++scene_tracks_calls; }
void stock_scene_dirty() { ++scene_dirty_calls; }
void stock_paste(const void* value) {
    const u8* bytes = static_cast<const u8*>(value);
    std::memcpy(last_paste, bytes, kSceneBytes);
    ++pasted;
    const u32 scene = project_mem[kSceneByte];
    if (scene < 100) {
        u8* live = project_mem + kSceneOffset + scene * kSceneBytes;
        std::memcpy(live, bytes, kSceneBytes);
    }
}
}

opxy::platform::Address opxy::platform::host_stock_address(opxy::platform::Address address) {
    const u32 a = static_cast<u32>(address);
    if (a == kAddressProject) return reinterpret_cast<Address>(&project_ptr);
    if (a == kAddressProject + 4) return reinterpret_cast<Address>(&project_loading);
    if (a == kAddressTicks) return reinterpret_cast<Address>(&ticks);
    if (a == kAddressPlaying) return reinterpret_cast<Address>(&playing[0]);
    if (a == kAddressPlaying + 1) return reinterpret_cast<Address>(&playing[1]);
    if (a == kAddressSelectedTrack) return reinterpret_cast<Address>(&selected_track_value);
    if (a >= kProjectBase && a < kProjectBase + kProjectMem)
        return reinterpret_cast<Address>(project_mem + (a - kProjectBase));
    if (a == 0x8d585b90) return reinterpret_cast<Address>(&stock_paste);
    if (a == 0x8d585ee8) return reinterpret_cast<Address>(&stock_dirty);
    if (a == 0x8d587668) return reinterpret_cast<Address>(&stock_refresh);
    if (a == 0x8d597730) return reinterpret_cast<Address>(&stock_publish);
    if (a == 0x8d5934fc) return reinterpret_cast<Address>(&stock_mute);
    if (a == 0x8d586800) return reinterpret_cast<Address>(&stock_pattern_length);
    if (a == 0x8d592a94) return reinterpret_cast<Address>(&stock_position);
    if (a == 0x8d5857ac) return reinterpret_cast<Address>(&stock_scene_select);
    if (a == 0x8d597ad0) return reinterpret_cast<Address>(&stock_scene_refresh);
    if (a == 0x8d55adf0) return reinterpret_cast<Address>(&stock_scene_tracks);
    if (a == 0x8d584284) return reinterpret_cast<Address>(&stock_scene_dirty);
    if (a == 0x8fed0348) return reinterpret_cast<Address>(&stock_open);
    if (a == 0x8fed05bc) return reinterpret_cast<Address>(&stock_read);
    if (a == 0x8fed0780) return reinterpret_cast<Address>(&stock_write);
    if (a == 0x8fed00ae) return reinterpret_cast<Address>(&stock_close);
    std::fprintf(stderr, "unknown stock address %08x\n", a);
    std::abort();
}

int main() {
    // A version 9 config with the legacy expanded Keys layout byte loads on the
    // keys page, and the next save writes the keys page byte. The real
    // PatternCc loader runs here, before any other call loads settings.
    {
        u8 config[17] = {'O', 'X', 'L', 'P', 9, 1, pc::kQuant32, 0, pc::kScaleChromatic, 0,
                         pc::kSceneDescending, pc::kQuant32, 3, pc::kKeyModeExpanded,
                         0xff, 0x0f, 0};
        const u32 check = 1u ^ (static_cast<u32>(pc::kQuant32) * 17u) ^
                          (static_cast<u32>(pc::kQuant32) * 67u) ^ (3u * 71u) ^
                          (static_cast<u32>(pc::kKeyModeExpanded) * 73u) ^
                          (0xffu * 79u) ^ (0x0fu * 83u) ^ 0x5au;
        config[16] = static_cast<u8>(check);
        cfg_read_file = config;
        pc::ensure_settings();
        require(pc::new_pattern_length() == 3);
        require(pc::default_key_mode() == pc::kKeyModeKeysPage);
        pc::set_scene_order(pc::kSceneAscending);
        require(cfg_written_count == 17);
        require(cfg_written[0] == 'O' && cfg_written[1] == 'X' &&
                cfg_written[2] == 'L' && cfg_written[3] == 'P' && cfg_written[4] == 9);
        require(cfg_written[12] == 3);
        require(cfg_written[13] == static_cast<u8>(pc::kKeyModeKeysPage));
        const u32 saved_mask = cfg_written[14] | ((cfg_written[15] & 0x0fu) << 8);
        const u32 saved_check = cfg_written[5] ^ (cfg_written[6] * 17u) ^
                                (cfg_written[7] * 29u) ^ (cfg_written[8] * 43u) ^
                                (cfg_written[9] * 59u) ^ (cfg_written[10] * 61u) ^
                                (cfg_written[11] * 67u) ^ (cfg_written[12] * 71u) ^
                                (cfg_written[13] * 73u) ^ ((saved_mask & 0xffu) * 79u) ^
                                (((saved_mask >> 8) & 0x0fu) * 83u) ^ 0x5au;
        require(cfg_written[16] == static_cast<u8>(saved_check));
        cfg_read_file = nullptr;
        cfg_written_count = 0;
        pc::set_new_pattern_length(1);      // restore defaults for later cases
        pc::set_scene_order(pc::kSceneDescending);
    }

    // Deleting from the middle shifts later records down, clears the freed
    // record, drops the count, and remaps every scene slot for that track only.
    reset_all();
    set_count(0, 4);
    for (u32 i = 0; i < 4; ++i) set_marker(0, i, 0x100u + i);
    scene_slot(0, 0)[0] = 0;
    scene_slot(1, 0)[0] = 1;
    scene_slot(2, 0)[0] = 2;
    scene_slot(3, 0)[0] = 3;
    scene_slot(4, 0)[0] = 9;  // stale reference past the track's count
    scene_slot(0, 1)[0] = 2;  // another track is untouched
    pc::queue_delete(0, 1);
    pc::queue_delete(0, 1);  // duplicate before the controller update: ignored
    update();
    require(get_count(0) == 3);
    require(marker(0, 0) == 0x100 && marker(0, 1) == 0x102 && marker(0, 2) == 0x103);
    require(marker(0, 3) == 0);
    require(scene_slot(0, 0)[0] == 0);
    require(scene_slot(1, 0)[0] == 1);
    require(scene_slot(2, 0)[0] == 1);
    require(scene_slot(3, 0)[0] == 2);
    require(scene_slot(4, 0)[0] == 2);
    require(scene_slot(0, 1)[0] == 2);
    require(dirty_calls == 1 && refresh_calls == 1 && publish_calls == 1);

    // Deleting the last remaining pattern keeps one empty pattern and clears
    // its edited bit.
    reset_all();
    set_count(0, 1);
    init_notes(0, 0, false);
    record(0, 0)[kEditedFlag] = 0x08;
    pc::queue_delete(0, 0);
    update();
    require(get_count(0) == 1);
    require(notes_of(0, 0).count == 0);
    require((record(0, 0)[kEditedFlag] & 0x08) == 0);
    require(dirty_calls == 1);

    // A note still held by stock blocks clearing the last pattern; nothing
    // changes and no dirty mark is sent.
    reset_all();
    set_count(0, 1);
    init_notes(0, 0, true);
    record(0, 0)[kEditedFlag] = 0x08;
    pc::queue_delete(0, 0);
    update();
    require(get_count(0) == 1);
    require(notes_of(0, 0).count == 1);
    require((notes_of(0, 0).slots[0].note.flags & notes::held_flag) != 0);
    require((record(0, 0)[kEditedFlag] & 0x08) != 0);
    require(dirty_calls == 0);

    // A queued launch after the deleted pattern follows the shifted record.
    reset_all();
    set_count(0, 4);
    for (u32 i = 0; i < 4; ++i) set_marker(0, i, 0x200u + i);
    playing[0] = 1;
    pc::control_change(108, 3);  // track 1, pattern index 2
    update();
    require(pc::queued(0) == 3);
    pc::queue_delete(0, 0);
    update();
    require(get_count(0) == 3);
    require(pc::queued(0) == 2);  // index 2 became index 1
    require(pasted == 0);
    ticks = 12;
    update();
    require(pc::queued(0) == 0);
    require(pasted == 1 && last_paste[0] == 1);

    // Deleting the last pattern while it is queued clamps the launch to the
    // new last pattern.
    reset_all();
    set_count(0, 3);
    for (u32 i = 0; i < 3; ++i) set_marker(0, i, 0x300u + i);
    playing[0] = 1;
    pc::control_change(108, 3);  // pattern index 2 (last)
    update();
    require(pc::queued(0) == 3);
    pc::queue_delete(0, 2);
    update();
    require(get_count(0) == 2);
    require(pc::queued(0) == 2);  // clamped to index 1
    ticks = 12;
    update();
    require(pasted == 1 && last_paste[0] == 1);

    // Deleting the queued middle pattern keeps the same index, now pointing at
    // the next pattern.
    reset_all();
    set_count(0, 4);
    for (u32 i = 0; i < 4; ++i) set_marker(0, i, 0x400u + i);
    playing[0] = 1;
    pc::control_change(108, 3);  // index 2
    update();
    pc::queue_delete(0, 2);
    update();
    require(get_count(0) == 3);
    require(pc::queued(0) == 3);  // index stays 2, now old pattern 4
    ticks = 12;
    update();
    require(pasted == 1 && last_paste[0] == 2);

    std::puts("ok");
    return 0;
}
