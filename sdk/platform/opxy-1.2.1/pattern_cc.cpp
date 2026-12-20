// The pattern_cc capability (docs/extensions.md#patterns-on-midi-cc): a MIDI
// control change selects a pattern on a track, so any controller that can send a
// CC can call any existing pattern.
//
// The hook runs on the MIDI task, and stock's paste is a project edit, so the
// hook only leaves a request in a bounded ring and the paste runs from the
// controller update, where stock runs the same paste. The controller update also
// holds the Launch XY settings and waits for the selected launch quantization
// boundary (or for the track's current pattern to end for "pattern end").
//
// The paste is one 33-byte scene record: byte `track` is that track's pattern. On
// the device the record changes, stock's current pattern follows it, and the
// screen does not move. A new pattern keeps that track's mute in the scene;
// only the mute control changes it.
#include "pattern_cc.hpp"
#include "note_container.hpp"
#include "stock.hpp"

// The hooks the assembly stubs call (pattern_cc_hooks.s).
extern "C" {
void sdk_pattern_cc_control_change(opxy::u32 number, opxy::u32 value)
    __asm__("sdk_pattern_cc_control_change");
void sdk_pattern_cc_controller_update(opxy::u32 controller)
    __asm__("sdk_pattern_cc_controller_update");
opxy::u32 sdk_pattern_cc_queued(opxy::u32 track) __asm__("sdk_pattern_cc_queued");
void sdk_pattern_cc_project_reset() __asm__("sdk_pattern_cc_project_reset");
opxy::u32 sdk_pattern_cc_project_get(opxy::u32* out) __asm__("sdk_pattern_cc_project_get");
void sdk_pattern_cc_project_set(opxy::u32 root, opxy::u32 scale, opxy::u32 brain, opxy::u32 mask)
    __asm__("sdk_pattern_cc_project_set");
}

namespace opxy { namespace platform { namespace pattern_cc {
namespace {
const u32 kProject = 0x840a0524;
const u32 kPatternsOffset = 0xd7c, kTrackBytes = 0x53f44, kPatternBytes = 0x53f4;
const u32 kSceneOffset = 0x98, kSceneBytes = 33, kSceneByte = 6;
const u32 kScenes = (kPatternsOffset - kSceneOffset) / kSceneBytes;
const u32 kFlagsOffset = 16, kMuteFlag = 0x02;
const u32 kNotesOffset = 0x457c, kEditedFlag = 0x14, kEditedBit = 8;
const u32 kPaste = 0x8d585b90, kRefresh = 0x8d587668, kPublish = 0x8d597730;
const u32 kDirty = 0x8d585ee8;
const u32 kMute = 0x8d5934fc;
const u32 kController = 0x860c6adc;
const u32 kPatternLength = 0x8d586800, kPosition = 0x8d592a94;
const u32 kTicks96 = 0x86bd0080, kPlaying = 0x860c9b39;
const u32 kSceneSelect = 0x8d5857ac, kSceneRefresh = 0x8d597ad0;
const u32 kSceneRefreshTracks = 0x8d55adf0, kSceneDirty = 0x8d584284;

// Stock's own preference file API, as the input monitor uses it.
const u32 kOpen = 0x8fed0348, kRead = 0x8fed05bc, kWrite = 0x8fed0780, kClose = 0x8fed00ae;
const char kSettingsPath[] = "user/launchpad.cfg";

// The MIDI task is the only producer of the ring and the controller path the
// only consumer. Each slot is written fully before the head moves.
enum RequestOp { kOpLaunch = 0, kOpCreate, kOpLength, kOpScene, kOpCopy, kOpDelete };
const u32 kQueueSize = 32;
struct Queued {
    u8 track, index, playing, quantization;
    u32 tick;
    u8 op, value;
};
volatile Queued queue[kQueueSize];
volatile u8 queue_head, queue_tail;
volatile u8 delete_pending[kTracks];

// Controller-only scheduler state, one pending launch per track.
struct Pending {
    u8 active, index, mode, armed;
    u32 target;
    i32 last_position;
};
enum PendingMode { kImmediate = 0, kTimed = 1, kPatternEnd = 2 };
Pending pending[kTracks];
struct PendingScene {
    u8 active, scene, mode, armed;
    u32 target;
    i32 last_position;
};
PendingScene pending_scene;
u32 pending_project;

volatile bool settings_loaded;
volatile u8 launch_enabled = 1;       // default: Launch XY on
volatile u8 launch_quantization = kQuant32;  // default: 1/32 note
volatile u8 launch_root = 0;          // default: C
volatile u8 launch_scale = kScaleChromatic;
volatile u8 launch_brain = 0;         // default: off
volatile u8 launch_scene_order = kSceneDescending;  // default: scene 1 top-left
volatile u8 launch_scene_quantization = kQuant32;  // default: 1/32 note
volatile u8 launch_new_pattern_bars = 1;  // default: new patterns are one bar
volatile u8 launch_default_key_mode = kKeyModeKeysPage;  // default: keys page
volatile u32 launch_custom_mask = kScaleCustomAll;  // default custom: all 12 notes
// Saved config key/scale, used when a project has no open-xy.launchpad section.
volatile u8 config_root = 0, config_scale = kScaleChromatic, config_brain = 0;
volatile u32 config_custom_mask = kScaleCustomAll;

u32 block(u32 project, u32 track) { return project + kPatternsOffset + track * kTrackBytes; }
// How many patterns the track holds: the count word after its 16 records.
u32 count(u32 project, u32 track) { return word(block(project, track) + kPatterns * kPatternBytes); }
bool playing_now() { return byte(kPlaying) || byte(kPlaying + 1); }

u8 settings_check(u8 enabled, u8 quantization, u8 root, u8 scale, u8 brain,
                  u8 scene_order = 0, u8 scene_quantization = 0, u8 new_bars = 0,
                  u8 key_mode = 0, u16 custom_mask = 0) {
    return static_cast<u8>(enabled ^ (quantization * 17u) ^ (root * 29u) ^
                           (scale * 43u) ^ (brain * 59u) ^
                           (scene_order * 61u) ^ (scene_quantization * 67u) ^
                           (new_bars * 71u) ^ (key_mode * 73u) ^
                           ((custom_mask & 0xffu) * 79u) ^
                           (((custom_mask >> 8) & 0x0fu) * 83u) ^ 0x5au);
}

void set_key_values(u32 root, u32 scale, u32 brain, u32 mask) {
    launch_root = static_cast<u8>(root);
    launch_scale = static_cast<u8>(scale);
    launch_brain = static_cast<u8>(brain);
    launch_custom_mask = mask & kScaleCustomAll;
}
void remember_key_scale() {
    config_root = launch_root;
    config_scale = launch_scale;
    config_brain = launch_brain;
    config_custom_mask = launch_custom_mask;
}

void load_settings() {
    if (settings_loaded) return;
    settings_loaded = true;
    u8 bytes[17] = {};
    void* file = stock<void*(const char*, const char*)>(kOpen)(kSettingsPath, "rb");
    if (!file) return;
    const u32 got = stock<u32(void*, u32, u32, void*)>(kRead)(bytes, 1, sizeof(bytes), file);
    stock<int(void*)>(kClose)(file);
    if (got < 8 || bytes[0] != 'O' || bytes[1] != 'X' || bytes[2] != 'L' || bytes[3] != 'P') return;
    if (bytes[4] == 1 && bytes[5] <= 1 && bytes[6] < 7) {
        const u8 check = static_cast<u8>(bytes[5] ^ (bytes[6] * 17u) ^ 0x5au);
        if (bytes[7] != check) return;
        launch_enabled = bytes[5];
        launch_quantization = static_cast<u8>(bytes[6] + 1u);
        launch_scene_quantization = kQuant32;
        return;
    }
    if (bytes[4] == 2 && got >= 10 && bytes[5] <= 1 && valid_quantization(bytes[6]) &&
        bytes[7] <= 12 && bytes[8] < kScaleChoices) {
        if (bytes[9] != settings_check(bytes[5], bytes[6], bytes[7], bytes[8], 0)) return;
        launch_enabled = bytes[5];
        launch_quantization = bytes[6];
        const u32 brain = (bytes[7] == 12 || bytes[8] == kScaleBrain) ? 1 : 0;
        set_key_values(bytes[7] == 12 ? 0 : bytes[7],
                       bytes[8] == kScaleBrain ? kScaleChromatic : bytes[8], brain, kScaleCustomAll);
        launch_scene_quantization = kQuant32;
        remember_key_scale();
        return;
    }
    if (bytes[4] == 4 && got >= 12 && bytes[5] <= 1 && valid_quantization(bytes[6]) &&
        valid_root(bytes[7]) && valid_scale(bytes[8]) && bytes[9] <= 1 &&
        valid_scene_order(bytes[10])) {
        if (bytes[11] != settings_check(bytes[5], bytes[6], bytes[7], bytes[8], bytes[9], bytes[10])) return;
        launch_enabled = bytes[5];
        launch_quantization = bytes[6];
        set_key_values(bytes[7], bytes[8], bytes[9], kScaleCustomAll);
        launch_scene_order = bytes[10];
        launch_scene_quantization = kQuant32;
        remember_key_scale();
        return;
    }
    if ((bytes[4] == 8 || bytes[4] == 9) && got >= 17 && bytes[5] <= 1 &&
        valid_quantization(bytes[6]) && valid_root(bytes[7]) && valid_scale(bytes[8]) &&
        bytes[9] <= 1 && valid_scene_order(bytes[10]) &&
        valid_quantization(bytes[11]) && valid_pattern_bars(bytes[12]) &&
        valid_key_mode(bytes[13])) {
        const u16 mask = static_cast<u16>(bytes[14] | (static_cast<u16>(bytes[15] & 0x0fu) << 8));
        if (!(mask & 1u) || bytes[16] != settings_check(bytes[5], bytes[6], bytes[7], bytes[8],
                                                        bytes[9], bytes[10], bytes[11], bytes[12],
                                                        bytes[13], mask)) return;
        launch_enabled = bytes[5];
        launch_quantization = bytes[6];
        set_key_values(bytes[7], bytes[8], bytes[9], mask);
        launch_scene_order = bytes[10];
        launch_scene_quantization = bytes[11];
        launch_new_pattern_bars = bytes[12];
        launch_default_key_mode = saved_key_mode(bytes[4], bytes[13]);
        remember_key_scale();
        return;
    }
    if (bytes[4] == 7 && got >= 15 && bytes[5] <= 1 && valid_quantization(bytes[6]) &&
        valid_root(bytes[7]) && valid_scale(bytes[8]) && bytes[9] <= 1 &&
        valid_scene_order(bytes[10]) && valid_quantization(bytes[11]) &&
        valid_pattern_bars(bytes[12]) && valid_key_mode(bytes[13])) {
        if (bytes[14] != settings_check(bytes[5], bytes[6], bytes[7], bytes[8], bytes[9],
                                        bytes[10], bytes[11], bytes[12], bytes[13])) return;
        launch_enabled = bytes[5];
        launch_quantization = bytes[6];
        set_key_values(bytes[7], bytes[8], bytes[9], kScaleCustomAll);
        launch_scene_order = bytes[10];
        launch_scene_quantization = bytes[11];
        launch_new_pattern_bars = bytes[12];
        launch_default_key_mode = kKeyModeKeysPage;
        remember_key_scale();
        return;
    }
    if (bytes[4] == 6 && got >= 14 && bytes[5] <= 1 && valid_quantization(bytes[6]) &&
        valid_root(bytes[7]) && valid_scale(bytes[8]) && bytes[9] <= 1 &&
        valid_scene_order(bytes[10]) && valid_quantization(bytes[11]) &&
        valid_pattern_bars(bytes[12])) {
        if (bytes[13] != settings_check(bytes[5], bytes[6], bytes[7], bytes[8], bytes[9],
                                        bytes[10], bytes[11], bytes[12])) return;
        launch_enabled = bytes[5];
        launch_quantization = bytes[6];
        set_key_values(bytes[7], bytes[8], bytes[9], kScaleCustomAll);
        launch_scene_order = bytes[10];
        launch_scene_quantization = bytes[11];
        launch_new_pattern_bars = bytes[12];
        launch_default_key_mode = kKeyModeKeysPage;
        remember_key_scale();
        return;
    }
    if (bytes[4] == 5 && got >= 13 && bytes[5] <= 1 && valid_quantization(bytes[6]) &&
        valid_root(bytes[7]) && valid_scale(bytes[8]) && bytes[9] <= 1 &&
        valid_scene_order(bytes[10]) && valid_quantization(bytes[11])) {
        if (bytes[12] != settings_check(bytes[5], bytes[6], bytes[7], bytes[8], bytes[9], bytes[10], bytes[11])) return;
        launch_enabled = bytes[5];
        launch_quantization = bytes[6];
        set_key_values(bytes[7], bytes[8], bytes[9], kScaleCustomAll);
        launch_scene_order = bytes[10];
        launch_scene_quantization = bytes[11];
        launch_new_pattern_bars = 1;
        launch_default_key_mode = kKeyModeKeysPage;
        remember_key_scale();
        return;
    }
    launch_custom_mask = kScaleCustomAll;
    if (bytes[4] != 3 || got < 11 || bytes[5] > 1 || !valid_quantization(bytes[6]) ||
        !valid_root(bytes[7]) || !valid_scale(bytes[8]) || bytes[9] > 1) return;
    if (bytes[10] != settings_check(bytes[5], bytes[6], bytes[7], bytes[8], bytes[9])) return;
    launch_enabled = bytes[5];
    launch_quantization = bytes[6];
    set_key_values(bytes[7], bytes[8], bytes[9], kScaleCustomAll);
    launch_scene_quantization = kQuant32;
    launch_default_key_mode = kKeyModeKeysPage;
    remember_key_scale();
}

void save_settings() {
    remember_key_scale();
    const u16 mask = static_cast<u16>((launch_custom_mask & 0x0fffu) | 1u);
    u8 bytes[17] = {'O', 'X', 'L', 'P', 9, launch_enabled, launch_quantization,
                    launch_root, launch_scale, launch_brain, launch_scene_order,
                    launch_scene_quantization, launch_new_pattern_bars,
                    launch_default_key_mode, static_cast<u8>(mask & 0xffu),
                    static_cast<u8>((mask >> 8) & 0x0fu), 0};
    bytes[16] = settings_check(bytes[5], bytes[6], bytes[7], bytes[8], bytes[9],
                               bytes[10], bytes[11], bytes[12], bytes[13], mask);
    void* file = stock<void*(const char*, const char*)>(kOpen)(kSettingsPath, "wb");
    if (!file) return;
    stock<u32(const void*, u32, u32, void*)>(kWrite)(bytes, 1, sizeof(bytes), file);
    stock<int(void*)>(kClose)(file);
}

void clear_pending() {
    for (u32 i = 0; i < kTracks; ++i) {
        pending[i].active = 0;
        delete_pending[i] = 0;
    }
    pending_scene.active = 0;
    pending_project = 0;
}

void launch(u32 controller, u32 project, u32 track, u32 index) {
    const u32 live = project + kSceneOffset + byte(project + kSceneByte) * kSceneBytes;
    if (byte(live + track) == index) return;  // already playing: no paste, no re-trigger
    const bool muted = (byte(live + kFlagsOffset + track) & kMuteFlag) != 0;
    u8 record[kSceneBytes];
    for (u32 i = 0; i < kSceneBytes; ++i) record[i] = byte(live + i);
    record[track] = static_cast<u8>(index);
    stock<void(const void*)>(kPaste)(record);
    // A pattern change keeps the track's mute state. Stock's paste may turn the
    // mute off, so restore it with stock's mute setter for the audio side.
    if (muted) stock<void(u32, u32, u32)>(kMute)(controller, track, kMuteFlag);
    stock<void(u32)>(kRefresh)(track);
    // The same refresh stock runs after pasting a pattern: publish sound, sample
    // assignments and sequencer iterators at the current clock time.
    stock<void(u32, u32)>(kPublish)(controller, track);
}

// Copy the last pattern into the next slot, clear its notes, raise the count and
// mark the project changed. The source and target records are stock's own.
bool create_pattern(u32 project, u32 track, u32 stored) {
    if (stored < 1 || stored >= kPatterns) return false;
    const u32 base = block(project, track);
    const u32 source = base + (stored - 1) * kPatternBytes;
    const u32 target = base + stored * kPatternBytes;
    if (!notes::clearable(*at<const notes::Container>(source + kNotesOffset))) return false;
    auto* from = at<const u8>(source);
    auto* to = at<u8>(target);
    for (u32 i = 0; i < kPatternBytes; ++i) to[i] = from[i];
    auto& list = *at<notes::Container>(target + kNotesOffset);
    if (!notes::clear(list)) return false;
    *at<u8>(target) = static_cast<u8>(pattern_length_steps(launch_new_pattern_bars));
    *at<u8>(target + kEditedFlag) &= static_cast<u8>(~kEditedBit);
    *at<u32>(base + kPatterns * kPatternBytes) = stored + 1;
    stock<void()>(kDirty)();
    return true;
}

// Copy one existing pattern into an empty pattern slot in the same track, or
// into a new slot just past the count. The notes, length, instrument and
// player data are stock's own record bytes.
bool copy_pattern(u32 project, u32 track, u32 source, u32 target) {
    const u32 stored = count(project, track);
    if (stored < 1 || stored > kPatterns || source >= kPatterns || target >= kPatterns ||
        source >= stored || target == source || target > stored) return false;
    const u32 base = block(project, track);
    if (target < stored) {
        const notes::Container& existing =
            *at<const notes::Container>(base + target * kPatternBytes + kNotesOffset);
        if (existing.count != 0) return false;
    }
    const u8* from = at<const u8>(base + source * kPatternBytes);
    u8* to = at<u8>(base + target * kPatternBytes);
    for (u32 i = 0; i < kPatternBytes; ++i) to[i] = from[i];
    *at<u8>(base + target * kPatternBytes + kEditedFlag) &=
        static_cast<u8>(~kEditedBit);
    if (target == stored)
        *at<u32>(base + kPatterns * kPatternBytes) = stored + 1;
    stock<void()>(kDirty)();
    return true;
}

// Delete one pattern from a track. With one pattern left, only its notes are
// cleared. Otherwise later patterns shift down one record, the freed last
// record is cleared, the count drops, and every scene's pattern byte for the
// track follows the same shift.
bool delete_pattern(u32 project, u32 track, u32 pattern, u32 controller) {
    const u32 stored = count(project, track);
    if (stored < 1 || stored > kPatterns || pattern >= stored) return false;
    const u32 base = block(project, track);
    if (stored == 1) {
        const u32 record = base + pattern * kPatternBytes;
        auto& list = *at<notes::Container>(record + kNotesOffset);
        if (!notes::clear(list)) return false;
        *at<u8>(record + kEditedFlag) &= static_cast<u8>(~kEditedBit);
    } else {
        for (u32 i = pattern; i + 1 < stored; ++i) {
            const u8* from = at<const u8>(base + (i + 1) * kPatternBytes);
            u8* to = at<u8>(base + i * kPatternBytes);
            for (u32 j = 0; j < kPatternBytes; ++j) to[j] = from[j];
        }
        u8* freed = at<u8>(base + (stored - 1) * kPatternBytes);
        for (u32 j = 0; j < kPatternBytes; ++j) freed[j] = 0;
        *at<u32>(base + kPatterns * kPatternBytes) = stored - 1;
        for (u32 scene = 0; scene < kScenes; ++scene) {
            u8* slot = at<u8>(project + kSceneOffset + scene * kSceneBytes + track);
            *slot = static_cast<u8>(pattern_after_delete(*slot, pattern, stored));
        }
        Pending& p = pending[track];
        if (p.active) {
            if (p.index == pattern) {
                if (pattern + 1u >= stored)
                    p.index = static_cast<u8>(stored - 2u);
            } else if (p.index > pattern) {
                p.index = static_cast<u8>(p.index - 1u);
            }
        }
    }
    stock<void()>(kDirty)();
    stock<void(u32)>(kRefresh)(track);
    stock<void(u32, u32)>(kPublish)(controller, track);
    return true;
}

// Set a pattern's length in bars (16 steps each) and clear its edited bit.
bool set_pattern_length(u32 project, u32 track, u32 pattern, u32 bars, u32 controller) {
    if (!valid_pattern_bars(bars)) return false;
    const u32 stored = count(project, track);
    if (stored > kPatterns || pattern >= stored) return false;
    const u32 record = block(project, track) + pattern * kPatternBytes;
    *at<u8>(record) = static_cast<u8>(pattern_length_steps(bars));
    *at<u8>(record + kEditedFlag) &= static_cast<u8>(~kEditedBit);
    stock<void()>(kDirty)();
    stock<void(u32)>(kRefresh)(track);
    stock<void(u32, u32)>(kPublish)(controller, track);
    return true;
}

void schedule(const Queued& request) {
    Pending& p = pending[request.track];
    p.index = request.index;
    p.armed = 0;
    p.last_position = 0;
    p.target = 0;
    if (!request.playing || request.quantization == kQuantOff) {
        p.mode = kImmediate;
    } else if (request.quantization == kQuantPatternEnd) {
        p.mode = kPatternEnd;
    } else {
        p.mode = kTimed;
        p.target = next_tick(request.tick, quantum_ticks(request.quantization));
    }
    p.active = 1;
}

void schedule_scene(const Queued& request) {
    PendingScene& p = pending_scene;
    p.scene = request.index;
    p.armed = 0;
    p.last_position = 0;
    p.target = 0;
    if (!request.playing || request.quantization == kQuantOff) {
        p.mode = kImmediate;
    } else if (request.quantization == kQuantPatternEnd) {
        p.mode = kPatternEnd;
    } else {
        p.mode = kTimed;
        p.target = next_tick(request.tick, quantum_ticks(request.quantization));
    }
    p.active = 1;
}

void drain(u32 project, u32 controller) {
    while (queue_tail != queue_head) {
        const u8 tail = queue_tail;
        Queued request;
        request.track = queue[tail].track;
        request.index = queue[tail].index;
        request.playing = queue[tail].playing;
        request.quantization = queue[tail].quantization;
        request.tick = queue[tail].tick;
        request.op = queue[tail].op;
        request.value = queue[tail].value;
        queue_tail = static_cast<u8>((tail + 1u) % kQueueSize);
        if (request.op == kOpScene) {
            if (request.index < kScenes) schedule_scene(request);
            continue;
        }
        if (request.track >= kTracks) continue;
        if (request.op == kOpLength) {
            set_pattern_length(project, request.track, request.index, request.value, controller);
            continue;
        }
        if (request.op == kOpCopy) {
            copy_pattern(project, request.track, request.index, request.value);
            continue;
        }
        if (request.op == kOpDelete) {
            delete_pending[request.track] = 0;
            delete_pattern(project, request.track, request.index, controller);
            continue;
        }
        if (request.op == kOpCreate || request.index == kPatterns) {
            const u32 stored = count(project, request.track);
            if (!create_pattern(project, request.track, stored)) continue;
            request.index = static_cast<u8>(stored);
        }
        if (request.index >= kPatterns) continue;
        if (!holds(request.index, count(project, request.track))) continue;
        schedule(request);
    }
}

void process(u32 controller, u32 project) {
    const bool playing = playing_now();
    for (u32 track = 0; track < kTracks; ++track) {
        Pending& p = pending[track];
        if (!p.active) continue;
        if (!holds(p.index, count(project, track))) {
            p.active = 0;
            continue;
        }
        bool due = false;
        if (!playing || p.mode == kImmediate) {
            due = true;
        } else if (p.mode == kTimed) {
            due = static_cast<i32>(word(kTicks96) - p.target) >= 0;
        } else {
            const u32 length = stock<u32(u32)>(kPatternLength)(track);
            if (!length) {
                due = true;
            } else {
                const i32 position = stock<i32(u32, u32)>(kPosition)(controller, track);
                if (!p.armed) {
                    p.last_position = position;
                    p.armed = 1;
                } else if (position < p.last_position) {
                    due = true;
                } else {
                    p.last_position = position;
                }
            }
        }
        if (!due) continue;
        const u32 live = project + kSceneOffset + byte(project + kSceneByte) * kSceneBytes;
        if (byte(live + track) == p.index) {
            p.active = 0;
            continue;
        }
        launch(controller, project, track, p.index);
        p.active = 0;
    }
}

bool enqueue_request(u8 track, u8 index, u8 op, u8 value) {
    const u8 head = queue_head;
    const u8 next = static_cast<u8>((head + 1u) % kQueueSize);
    if (next == queue_tail) return false;  // full: drop this request
    queue[head].track = track;
    queue[head].index = index;
    queue[head].playing = playing_now() ? 1 : 0;
    queue[head].quantization = launch_quantization;
    queue[head].tick = word(kTicks96);
    queue[head].op = op;
    queue[head].value = value;
    queue_head = next;
    return true;
}

void enqueue(u8 track, u8 index) {
    enqueue_request(track, index, kOpLaunch, 0);
}

void enqueue_scene(u8 scene) {
    const u8 head = queue_head;
    const u8 next = static_cast<u8>((head + 1u) % kQueueSize);
    if (next == queue_tail) return;  // full: drop this request
    queue[head].track = 0;
    queue[head].index = scene;
    queue[head].playing = playing_now() ? 1 : 0;
    queue[head].quantization = launch_scene_quantization;
    queue[head].tick = word(kTicks96);
    queue[head].op = kOpScene;
    queue[head].value = 0;
    queue_head = next;
}

void process_scene(u32 controller, u32 project) {
    PendingScene& p = pending_scene;
    if (!p.active) return;
    bool due = false;
    if (!playing_now() || p.mode == kImmediate) {
        due = true;
    } else if (p.mode == kTimed) {
        due = static_cast<i32>(word(kTicks96) - p.target) >= 0;
    } else {
        const u32 track = byte(0x840a0534);
        const u32 length = track < kTracks ? stock<u32(u32)>(kPatternLength)(track) : 0;
        if (!length) {
            due = true;
        } else {
            const i32 position = stock<i32(u32, u32)>(kPosition)(controller, track);
            if (!p.armed) {
                p.last_position = position;
                p.armed = 1;
            } else if (position < p.last_position) {
                due = true;
            } else {
                p.last_position = position;
            }
        }
    }
    if (!due) return;
    p.active = 0;
    if (byte(project + kSceneByte) == p.scene) return;
    stock<void(u32, u32)>(kSceneSelect)(p.scene, 0);
    stock<void(u32, u32, u32)>(kSceneRefresh)(controller, p.scene, 0);
    stock<void()>(kSceneRefreshTracks)();
    stock<void()>(kSceneDirty)();
}
}

void ensure_settings() { load_settings(); }

bool enabled() { return launch_enabled != 0; }

void set_enabled(bool on) {
    load_settings();
    const u8 value = on ? 1 : 0;
    if (launch_enabled == value) return;
    launch_enabled = value;
    if (!value) {
        clear_pending();
        queue_head = queue_tail = 0;
    }
    save_settings();
}

u32 quantization() { return launch_quantization < kQuantizationChoices ? launch_quantization : kQuant32; }

void set_quantization(u32 value) {
    load_settings();
    if (!valid_quantization(value)) return;
    if (launch_quantization == value) return;
    launch_quantization = static_cast<u8>(value);
    save_settings();
}

u32 new_pattern_length() {
    return valid_pattern_bars(launch_new_pattern_bars) ? launch_new_pattern_bars : 1u;
}

void set_new_pattern_length(u32 bars) {
    load_settings();
    if (!valid_pattern_bars(bars)) return;
    if (launch_new_pattern_bars == bars) return;
    launch_new_pattern_bars = static_cast<u8>(bars);
    save_settings();
}
u32 default_key_mode() {
    load_settings();
    return valid_key_mode(launch_default_key_mode) ? launch_default_key_mode : kKeyModeKeysPage;
}
void set_default_key_mode(u32 value) {
    load_settings();
    if (!valid_key_mode(value)) return;
    if (launch_default_key_mode == value) return;
    launch_default_key_mode = static_cast<u8>(value);
    save_settings();
}

u32 scene_quantization() {
    return launch_scene_quantization < kQuantizationChoices ? launch_scene_quantization : kQuant32;
}

void set_scene_quantization(u32 value) {
    load_settings();
    if (!valid_quantization(value)) return;
    if (launch_scene_quantization == value) return;
    launch_scene_quantization = static_cast<u8>(value);
    save_settings();
}

u32 root_note() {
    return launch_root < kRootChoices ? launch_root : 0;
}

void set_root_note(u32 value) {
    load_settings();
    if (!valid_root(value)) return;
    if (launch_root == value && !launch_brain) return;
    launch_root = static_cast<u8>(value);
    launch_brain = 0;
    save_settings();
}

u32 scale() {
    return launch_scale < kScaleChoices && launch_scale != kScaleBrain ? launch_scale : kScaleChromatic;
}

void set_scale(u32 value) {
    load_settings();
    if (!valid_scale(value)) return;
    if (launch_scale == value && !launch_brain) return;
    launch_scale = static_cast<u8>(value);
    launch_brain = 0;
    save_settings();
}

// Custom scale mask: bit 0 is the root and is always on.
u32 custom_mask() {
    load_settings();
    return (launch_custom_mask & 0x0fffu) | 1u;
}

void set_custom_mask(u32 value) {
    load_settings();
    const u32 mask = (value & 0x0fffu) | 1u;
    if (launch_custom_mask == mask) return;
    launch_custom_mask = mask;
    save_settings();
}

void set_custom_key(u32 value_root, u32 value_mask) {
    load_settings();
    if (!valid_root(value_root)) return;
    const u32 mask = (value_mask & 0x0fffu) | 1u;
    if (launch_root == value_root && launch_scale == kScaleCustom &&
        launch_custom_mask == mask && !launch_brain) return;
    launch_root = static_cast<u8>(value_root);
    launch_custom_mask = mask;
    launch_scale = kScaleCustom;
    launch_brain = 0;
    save_settings();
}

bool brain() { return launch_brain != 0; }

void set_brain(bool on) {
    load_settings();
    const u8 value = on ? 1 : 0;
    if (launch_brain == value) return;
    launch_brain = value;
    save_settings();
}

u32 scene_order() {
    return launch_scene_order <= kSceneAscending ? launch_scene_order : kSceneDescending;
}

void set_scene_order(u32 value) {
    load_settings();
    if (!valid_scene_order(value)) return;
    if (launch_scene_order == value) return;
    launch_scene_order = static_cast<u8>(value);
    save_settings();
}

void project_defaults() {
    load_settings();
    set_key_values(config_root, config_scale, config_brain, config_custom_mask);
}

u32 project_state(u32* out) {
    if (!out) return 0;
    load_settings();
    out[0] = root_note();
    out[1] = scale();
    out[2] = brain() ? 1u : 0u;
    out[3] = custom_mask();
    return 1;
}

void project_set(u32 root, u32 scale, u32 brain, u32 mask) {
    load_settings();
    const u32 fixed = (mask & kScaleCustomAll) | 1u;
    if (!valid_project_key_scale(root, scale, brain, fixed)) return;
    set_key_values(root, scale, brain, fixed);
}

u32 pattern_count(u32 track) {
    const u32 project = word(kProject);
    if (!project || word(kProject + 4) || track >= kTracks) return 0;
    const u32 stored = count(project, track);
    return stored > kPatterns ? kPatterns : stored;
}

// One pattern's length is its record's first byte in 16th steps: 16 steps per
// bar. Bars are clamped to 1..8 for the LED display.
u32 pattern_bars(u32 track, u32 pattern) {
    const u32 project = word(kProject);
    if (!project || word(kProject + 4) || track >= kTracks || pattern >= kPatterns) return 0;
    const u32 stored = count(project, track);
    if (stored > kPatterns || pattern >= stored) return 0;
    const u32 steps = byte(block(project, track) + pattern * kPatternBytes);
    if (!steps) return 0;
    const u32 bars = (steps + kPatternStepsPerBar - 1u) / kPatternStepsPerBar;
    return bars >= 1u && bars <= kPatternBars ? bars : 0;
}

// The track's current pattern position in pattern ticks (480 per step at
// scale 1) gives the bar that plays now. A 4/4 bar is 16 steps.
u32 pattern_playing_bar(u32 track) {
    const u32 project = word(kProject);
    if (!project || word(kProject + 4) || track >= kTracks || !playing_now()) return 0;
    const u32 scene = byte(project + kSceneByte);
    if (scene >= kScenes) return 0;
    const u32 live = project + kSceneOffset + scene * kSceneBytes;
    const u32 bars = pattern_bars(track, byte(live + track));
    if (!bars) return 0;
    const i32 position = stock<i32(u32, u32)>(kPosition)(kController, track);
    if (position < 0) return 1u;
    const u32 bar = static_cast<u32>(position) / (480u * kPatternStepsPerBar);
    return bar % bars + 1u;
}

bool pattern_empty(u32 track, u32 pattern) {
    const u32 project = word(kProject);
    if (!project || word(kProject + 4) || track >= kTracks || pattern >= kPatterns) return false;
    const u32 stored = count(project, track);
    if (stored > kPatterns || pattern >= stored) return false;
    const notes::Container& container =
        *at<const notes::Container>(block(project, track) + pattern * kPatternBytes + kNotesOffset);
    return container.count == 0;
}

u32 queued(u32 track) {
    if (!launch_enabled || track >= kTracks || !pending[track].active) return 0;
    return static_cast<u32>(pending[track].index) + 1u;
}

u32 queued_scene() {
    if (!launch_enabled || !pending_scene.active) return 0;
    return static_cast<u32>(pending_scene.scene) + 1u;
}

void queue_create(u32 track) {
    if (!launch_enabled || track >= kTracks) return;
    enqueue_request(static_cast<u8>(track), static_cast<u8>(kPatterns), kOpCreate, 0);
}

void queue_length(u32 track, u32 pattern, u32 bars) {
    if (!launch_enabled || track >= kTracks || pattern >= kPatterns ||
        !valid_pattern_bars(bars)) return;
    enqueue_request(static_cast<u8>(track), static_cast<u8>(pattern), kOpLength,
                    static_cast<u8>(bars));
}

void queue_copy(u32 track, u32 source, u32 target) {
    if (!launch_enabled || track >= kTracks || source >= kPatterns ||
        target >= kPatterns || source == target) return;
    enqueue_request(static_cast<u8>(track), static_cast<u8>(source), kOpCopy,
                    static_cast<u8>(target));
}

void queue_delete(u32 track, u32 pattern) {
    if (!launch_enabled || track >= kTracks || pattern >= kPatterns || delete_pending[track]) return;
    if (enqueue_request(static_cast<u8>(track), static_cast<u8>(pattern), kOpDelete, 0))
        delete_pending[track] = 1;
}

void control_change(u32 number, u32 value) {
    if (!launch_enabled) return;
    Request request;
    if (!request_for(number, value, request)) return;
    enqueue(static_cast<u8>(request.track), static_cast<u8>(request.index));
}

void queue_scene(u32 scene) {
    if (!launch_enabled || scene >= kScenes) return;
    enqueue_scene(static_cast<u8>(scene));
}

void controller_update(u32 controller) {
    load_settings();
    const u32 project = word(kProject);
    if (!launch_enabled) {
        clear_pending();
        queue_head = queue_tail = 0;
        return;
    }
    if (!project || word(kProject + 4)) {
        clear_pending();
        queue_head = queue_tail = 0;
        return;
    }
    if (project != pending_project) {
        clear_pending();
        pending_project = project;
    }
    drain(project, controller);
    process(controller, project);
    process_scene(controller, project);
}

}}}

// 8d58e712, stock's control-change handler: the CC number and its value.
void sdk_pattern_cc_control_change(opxy::u32 number, opxy::u32 value) {
    opxy::platform::pattern_cc::control_change(number, value);
}

// 8d5986c0, stock's controller update: paste the launches whose time came.
void sdk_pattern_cc_controller_update(opxy::u32 controller) {
    opxy::platform::pattern_cc::controller_update(controller);
}

// The extension grid reads the queued pattern of a track for its LEDs.
opxy::u32 sdk_pattern_cc_queued(opxy::u32 track) {
    return opxy::platform::pattern_cc::queued(track);
}

// Per-project key and scale (project_companion.cpp, open-xy.launchpad).
void sdk_pattern_cc_project_reset() {
    opxy::platform::pattern_cc::project_defaults();
}

opxy::u32 sdk_pattern_cc_project_get(opxy::u32* out) {
    return opxy::platform::pattern_cc::project_state(out);
}

void sdk_pattern_cc_project_set(opxy::u32 root, opxy::u32 scale, opxy::u32 brain, opxy::u32 mask) {
    opxy::platform::pattern_cc::project_set(root, scale, brain, mask);
}
