// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes): a
// Launchpad pad note launches the pattern its grid cell names, through the
// pattern_cc queue and paste, and the note does not reach the instrument. A pad
// for the pattern already current on its track toggles that track's mute in the
// current scene instead. A pad just below the track's last pattern creates and
// launches the next pattern. The top arrows select one of two pages of eight
// patterns (up: 1 to 8, down: 9 to 16) in Pattern view, and transpose Keys mode
// notes by octaves. The right column (CC 19..89) selects track 1 to 8, the top
// button (89) being track 1. Session selects Pattern view and Keys selects Keys
// mode, an isomorphic 8x8 note grid; on a drum track the bottom-left 6x4 box
// plays the 24 drum sample notes and the top-left 4x3 group triggers the first
// 12 percussion punch-in FX on the punch-in FX track (track 9).
//
// The note hooks run on the MIDI task. A launch only queues: stock's paste and
// publish run from the pattern_cc controller update, as they do for a CC, and
// follow the Launch XY settings in user/launchpad.cfg. A mute toggle calls
// stock's mute setter directly, as stock's CC 9 handler does on the same task.
// Keys mode rewrites the channel 1 pad note to its mapped MIDI note and lets
// stock's ordinary live note path play and record it on the selected track; the
// release hook maps the release back to the same note.
//
// On the COM screen (kScreen 13), encoder 4 click opens a three-column Launch
// XY menu in the stock system-menu style: section, setting and value. The dark
// grey encoder scrolls the sections, the mid grey encoder scrolls the settings,
// and the light grey or white encoder changes the selected setting's value.
// M1 closes the menu and is the only M key used. While the menu is open a fake
// top controller receives every key and encoder turn, so stock COM actions and
// values are never changed; when closed the stock COM and System menus work as
// stock.
#include "pattern_notes.hpp"
#include "pattern_cc.hpp"
#include "stock.hpp"

// The hooks and helpers the assembly stubs and the Launchpad extension call
// (pattern_notes_hooks.s, pattern_notes.cpp).
extern "C" {
opxy::u32 sdk_pattern_notes_note_on(opxy::u8* record) __asm__("sdk_pattern_notes_note_on");
opxy::u32 sdk_pattern_notes_note_off(opxy::u8* record) __asm__("sdk_pattern_notes_note_off");
void sdk_pattern_notes_control_change_hook(opxy::u8* record)
    __asm__("sdk_pattern_notes_control_change_hook");
opxy::u32 sdk_pattern_notes_page() __asm__("sdk_pattern_notes_page");
void sdk_pattern_notes_set_page(opxy::u32 value) __asm__("sdk_pattern_notes_set_page");
opxy::u32 sdk_pattern_notes_mode() __asm__("sdk_pattern_notes_mode");
void sdk_pattern_notes_set_mode(opxy::u32 value) __asm__("sdk_pattern_notes_set_mode");
opxy::u32 sdk_pattern_notes_selected_track() __asm__("sdk_pattern_notes_selected_track");
opxy::u32 sdk_pattern_notes_key_state(opxy::u32 column, opxy::u32 row_up)
    __asm__("sdk_pattern_notes_key_state");
void sdk_pattern_notes_settings_key(opxy::u32 key, opxy::u32 pressed)
    __asm__("sdk_pattern_notes_settings_key");
void sdk_pattern_notes_settings_poll() __asm__("sdk_pattern_notes_settings_poll");
void sdk_pattern_notes_com_screen(void* screen) __asm__("sdk_pattern_notes_com_screen");
void sdk_pattern_notes_com_rows(void* screen) __asm__("sdk_pattern_notes_com_rows");
void* sdk_pattern_notes_press_controller(const opxy::u32* event)
    __asm__("sdk_pattern_notes_press_controller");
void* sdk_pattern_notes_shift_controller(const opxy::u32* event)
    __asm__("sdk_pattern_notes_shift_controller");
void* sdk_pattern_notes_release_controller(opxy::u32 key)
    __asm__("sdk_pattern_notes_release_controller");
void* sdk_pattern_notes_encoder_controller(opxy::u32 encoder, const opxy::u32* event)
    __asm__("sdk_pattern_notes_encoder_controller");
}

namespace opxy { namespace platform { namespace pattern_notes {
namespace {
// Written by the MIDI task on a button press and by the extension at connect;
// one byte each, so a read never sees a half-written value.
volatile u8 current_page;
volatile u8 current_mode;
volatile u8 current_track;
volatile i8 key_octave_value;
// Mapped MIDI note held by each pad (index row_up * 8 + column), 0 when none,
// and whether it is a punch-in FX note on the punch-in FX track.
volatile u8 held[kPads];
volatile u8 held_punch[kPads];
const u32 kProject = 0x840a0524;
const u32 kSceneOffset = 0x98, kSceneBytes = 33, kSceneByte = 6, kFlagsOffset = 16;
const u32 kScenes = (0xd7c - kSceneOffset) / kSceneBytes;
// Stock's mute setter (8d5934fc), called from stock's CC 9 handler at 8d58e7d2:
// writes the scene flag (8d585394) and publishes it to the audio side (8d4dc8d2).
// It ignores R0; pass stock's controller object as the handler does.
const u32 kController = 0x860c6adc, kMute = 0x8d5934fc;
// Stock's resolved Brain triple at 860bf520. Stock's getter 8d58b324 reads
// flags at +0 and +8 and copies a four-word triple's first three words from
// +0x0c, +0x40 or +0x74; the first word is the root pitch class (-1 when
// unavailable) and the third is the scale family (0 major, 1 minor).
const u32 kBrainResolved = 0x860bf520;

// Stock's note-off handler (8d58e44a), called to release held Keys notes on
// the old track before a track change, while the old track is still selected.
const u32 kNoteOffHandler = 0x8d58e44a;
volatile bool releasing_held;
volatile u8 releasing_track;

// The menu draws a three-column overlay in the stock System settings style,
// using stock's prefs_generic.svg artwork on a private page-zero screen object.
// Input is routed to a fake top controller while open.
const u32 kComScreen = 13, kSettingsKey = 13, kM1 = 6;
const u32 kRowRenderer = 0x8d52a808;
const u32 kTopController = 0x8c0944b0;
const u32 kBaseCtor = 0x8d520844, kBaseLoad = 0x8d520ce0, kBaseDraw = 0x8d51fe1c;
const u32 kRowsDraw = 0x8d56abcc;
const u32 kFindNode = 0x8d520308, kSetMatrix = 0x8d5f06a6, kSetText = 0x8d6011f0;
struct OverlayBase {
    const void* vtable;
    const char* asset;
    void* svg;
    u32 page;
    const void* loader;
    u32 stock20;
    void* values[4];
    void* titles[4];
    u32 stock56[5];
};
OverlayBase overlay;
enum OverlayNode { kCol1Row0, kCol1Row1, kCol2Row0, kCol2Row1, kCol3Row0, kCol3Row1, kOverlayNodes };
void* overlay_nodes[kOverlayNodes];
bool overlay_loaded, overlay_failed;
enum MenuMode { kMenuClosed = 0, kMenuOpen };
volatile u8 menu_mode, menu_section, menu_row;
volatile bool menu_swallow_release;
enum MenuSection { kSectionLaunch = 0, kSectionKeys, kSectionCount };
enum MenuSetting { kSettingLaunch = 0, kSettingQuant, kSettingRoot, kSettingScale };
const char* const kQuantLabels[pattern_cc::kQuantizationChoices] = {
    "off", "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "pat end"
};
const char* const kRootLabels[pattern_cc::kRootChoices] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "brain"
};
const char* const kScaleLabels[pattern_cc::kScaleChoices] = {
    "chromatic", "major", "minor", "brain"
};

void copy_text(char* out, const char* text, u32 size) {
    u32 i = 0;
    if (text) for (; i + 1 < size && text[i]; ++i) out[i] = text[i];
    out[i] = 0;
}

// The Brain's resolved root pitch class and scale family (0 major, 1 minor).
bool brain_state(u32& root, u32& family) {
    if (!word(kProject) || word(kProject + 4)) return false;
    const u32 source = kBrainResolved +
        (byte(kBrainResolved) ? 0x0c : byte(kBrainResolved + 8) ? 0x40 : 0x74);
    const u32 base = word(source), fam = word(source + 8);
    if (base >= 12 || fam >= 2) return false;
    root = base;
    family = fam;
    return true;
}

u32 resolved_root() {
    const u32 setting = pattern_cc::root_note();
    if (setting < 12) return setting;
    u32 root = 0, family = 0;
    return brain_state(root, family) ? root : 0;
}

u32 resolved_scale() {
    const u32 setting = pattern_cc::scale();
    if (setting == pattern_cc::kScaleChromatic || setting == pattern_cc::kScaleMajor ||
        setting == pattern_cc::kScaleMinor) return setting;
    u32 root = 0, family = 0;
    if (!brain_state(root, family)) return kChromatic;
    return family ? kMinor : kMajor;
}

void root_value(char* out, u32 size) {
    const u32 setting = pattern_cc::root_note();
    if (setting < 12) {
        copy_text(out, kRootLabels[setting], size);
        return;
    }
    u32 root = 0, family = 0;
    if (brain_state(root, family)) {
        copy_text(out, "brain ", size);
        u32 n = 0;
        while (out[n]) ++n;
        copy_text(out + n, kRootLabels[root], size - n);
    } else {
        copy_text(out, "brain", size);
    }
}

void scale_value(char* out, u32 size) {
    const u32 setting = pattern_cc::scale();
    if (setting < 3) {
        copy_text(out, kScaleLabels[setting], size);
        return;
    }
    u32 root = 0, family = 0;
    if (brain_state(root, family)) {
        copy_text(out, "brain ", size);
        u32 n = 0;
        while (out[n]) ++n;
        copy_text(out + n, kScaleLabels[family ? 2 : 1], size - n);
    } else {
        copy_text(out, "brain", size);
    }
}

u32 section_count() { return kSectionCount; }
const char* section_label(u32 section) {
    return section == kSectionKeys ? "keys" : "launch";
}
u32 section_setting_count(u32 section) {
    if (section == kSectionLaunch || section == kSectionKeys) return 2;
    return 0;
}
u32 section_setting(u32 section, u32 row) {
    if (section == kSectionLaunch) return row == 0 ? kSettingLaunch : kSettingQuant;
    if (section == kSectionKeys) return row == 0 ? kSettingRoot : kSettingScale;
    return kSettingLaunch;
}
const char* setting_label(u32 setting) {
    if (setting == kSettingLaunch) return "xy on/off";
    if (setting == kSettingQuant) return "quantize";
    if (setting == kSettingRoot) return "root note";
    return "scale";
}
void setting_value(u32 setting, char* out, u32 size) {
    if (setting == kSettingLaunch) {
        copy_text(out, pattern_cc::enabled() ? "on" : "off", size);
        return;
    }
    if (setting == kSettingQuant) {
        copy_text(out, kQuantLabels[pattern_cc::quantization()], size);
        return;
    }
    if (setting == kSettingRoot) {
        root_value(out, size);
        return;
    }
    scale_value(out, size);
}
void change_setting(u32 setting, i32 direction) {
    if (setting == kSettingLaunch) {
        const i32 value = pattern_cc::enabled() ? 1 : 0;
        i32 next = value + direction;
        if (next < 0) next = 1;
        if (next > 1) next = 0;
        pattern_cc::set_enabled(next != 0);
        return;
    }
    u32 count = pattern_cc::kQuantizationChoices;
    u32 value = pattern_cc::quantization();
    if (setting == kSettingRoot) {
        count = pattern_cc::kRootChoices;
        value = pattern_cc::root_note();
    } else if (setting == kSettingScale) {
        count = pattern_cc::kScaleChoices;
        value = pattern_cc::scale();
    }
    i32 next = static_cast<i32>(value) + direction;
    if (next < 0) next = static_cast<i32>(count) - 1;
    if (next >= static_cast<i32>(count)) next = 0;
    if (setting == kSettingQuant) pattern_cc::set_quantization(static_cast<u32>(next));
    else if (setting == kSettingRoot) pattern_cc::set_root_note(static_cast<u32>(next));
    else pattern_cc::set_scale(static_cast<u32>(next));
}
void node_visible(void* node, bool visible) {
    if (node) *reinterpret_cast<volatile unsigned char*>(static_cast<unsigned char*>(node) + 0x5c) =
        visible ? 1u : 0u;
}
void append_text(char* out, u32 size, const char* text) {
    u32 n = 0;
    while (n < size && out[n]) ++n;
    if (text) copy_text(out + n, text, n < size ? size - n : 0);
}
void append_spaces(char* out, u32 size, u32 count) {
    u32 n = 0;
    while (n < size && out[n]) ++n;
    while (count-- && n + 1 < size) out[n++] = ' ';
    if (n < size) out[n] = 0;
}
void node_place(void* node, i32 x, i32 y) {
    if (!node) return;
    const i32 matrix[9] = {1024, 0, 0, 0, 1024, 0, x, y, 1024};
    stock<void(void*, const i32*)>(kSetMatrix)(node, matrix);
}
void node_text(void* node, const char* text) {
    if (!node) return;
    stock<void(void*, const char*)>(kSetText)(node, text);
}

bool overlay_init() {
    if (overlay_loaded) return true;
    if (overlay_failed) return false;
    stock<void(OverlayBase*, u32, const char*)>(kBaseCtor)(&overlay, 0, "prefs_generic.svg");
    stock<void(OverlayBase*)>(kBaseLoad)(&overlay);
    if (!overlay.svg) {
        overlay_failed = true;
        return false;
    }
    const char* const used_ids[kOverlayNodes] = {
        "key3", "key4", "key5", "key6", "value3", "value4"
    };
    const char* const key_ids[9] = {"key1", "key2", "key3", "key4", "key5", "key6", "key7", "key8", "key9"};
    const char* const value_ids[9] = {"value1", "value2", "value3", "value4", "value5", "value6", "value7", "value8", "value9"};
    for (u32 i = 0; i < kOverlayNodes; ++i) {
        overlay_nodes[i] = stock<void*(void*, const char*, u32)>(kFindNode)(&overlay, used_ids[i], 1);
        if (!overlay_nodes[i]) {
            overlay_failed = true;
            return false;
        }
    }
    for (u32 i = 0; i < 9; ++i) {
        void* key = stock<void*(void*, const char*, u32)>(kFindNode)(&overlay, key_ids[i], 1);
        void* val = stock<void*(void*, const char*, u32)>(kFindNode)(&overlay, value_ids[i], 1);
        bool used = false;
        for (u32 j = 0; j < kOverlayNodes; ++j)
            if (key == overlay_nodes[j] || val == overlay_nodes[j]) used = true;
        if (!used) {
            node_visible(key, false);
            node_visible(val, false);
        }
    }
    const char* const hidden_paths[6] = {
        "value_cursor", "value_cursor_bar", "key_cursor",
        "key_cursor_00000170989276404183871120000016449820475330534029_",
        "bar_groove", "bar"
    };
    for (u32 i = 0; i < 6; ++i) {
        void* path = stock<void*(void*, const char*, u32)>(kFindNode)(&overlay, hidden_paths[i], 1);
        node_visible(path, false);
    }
    node_visible(overlay_nodes[kCol1Row0], true);
    node_visible(overlay_nodes[kCol1Row1], true);
    node_visible(overlay_nodes[kCol2Row0], true);
    node_visible(overlay_nodes[kCol2Row1], true);
    node_visible(overlay_nodes[kCol3Row0], true);
    node_visible(overlay_nodes[kCol3Row1], true);
    node_place(overlay_nodes[kCol1Row0], 5 * 1024, 25 * 1024);
    node_place(overlay_nodes[kCol1Row1], 5 * 1024, 45 * 1024);
    node_place(overlay_nodes[kCol2Row0], 120 * 1024, 25 * 1024);
    node_place(overlay_nodes[kCol2Row1], 120 * 1024, 45 * 1024);
    node_place(overlay_nodes[kCol3Row0], 298 * 1024 + 512, 25 * 1024);
    node_place(overlay_nodes[kCol3Row1], 298 * 1024 + 512, 45 * 1024);
    overlay_loaded = true;
    return true;
}

void draw_menu(void* screen) {
    pattern_cc::ensure_settings();
    if (!overlay_init()) {
        // Fallback if the stock prefs artwork is not available: packed COM rows.
        using RowRenderer = void(void*, const char*, const char*, const char*, const char*,
                                 const char*, const char*, const char*, const char*);
        char labels[4][32] = {};
        char values[4][24] = {};
        for (u32 row = 0; row < 4; ++row) {
            if (row < section_count()) {
                append_text(labels[row], sizeof(labels[row]), row == menu_section ? "*" : " ");
                append_text(labels[row], sizeof(labels[row]), section_label(row));
            }
            append_spaces(labels[row], sizeof(labels[row]), 8);
            if (row < section_setting_count(menu_section)) {
                const u32 setting = section_setting(menu_section, row);
                append_text(labels[row], sizeof(labels[row]), row == menu_row ? "*" : " ");
                append_text(labels[row], sizeof(labels[row]), setting_label(setting));
                setting_value(setting, values[row], sizeof(values[row]));
            }
        }
        stock<RowRenderer>(kRowRenderer)(screen, labels[0], values[0], labels[1], values[1],
                                         labels[2], values[2], labels[3], values[3]);
        return;
    }
    char texts[kOverlayNodes][24] = {};
    for (u32 section = 0; section < section_count(); ++section) {
        const u32 slot = section == kSectionLaunch ? kCol1Row0 : kCol1Row1;
        copy_text(texts[slot], section == menu_section ? "*" : " ", sizeof(texts[slot]));
        u32 n = 0;
        while (texts[slot][n]) ++n;
        copy_text(texts[slot] + n, section_label(section), sizeof(texts[slot]) - n);
    }
    const u32 rows = section_setting_count(menu_section);
    for (u32 row = 0; row < rows && row < 2; ++row) {
        const u32 setting = section_setting(menu_section, row);
        const u32 slot = row == 0 ? kCol2Row0 : kCol2Row1;
        copy_text(texts[slot], row == menu_row ? "*" : " ", sizeof(texts[slot]));
        u32 n = 0;
        while (texts[slot][n]) ++n;
        copy_text(texts[slot] + n, setting_label(setting), sizeof(texts[slot]) - n);
        setting_value(setting, texts[slot + 2], sizeof(texts[slot + 2]));
    }
    for (u32 i = 0; i < kOverlayNodes; ++i)
        node_text(overlay_nodes[i], texts[i]);
    stock<void(OverlayBase*, u32)>(kBaseDraw)(&overlay, 0);
}

// Slot a four-byte record's stock channel: flag bit 0 selects the selected
// track, otherwise the status low nibble.
u32 stock_channel(const u8* record) {
    if (!record) return 0;
    if (record[0x11] & 1) return byte(0x840a0534);
    return record[0] & 0x0fu;
}

u32 pad_index(u32 column, u32 row_up) { return row_up * 8u + column; }
}

bool drum_track() {
    // Stock's drum predicate (8d5b79f0) is true for its drum sampler (3) and
    // Drumline/drum synth (4) engine IDs.
    const u32 engine = track_engine(current_track);
    return stock<u32(u32)>(0x8d5b79f0)(engine) != 0;
}

u32 note_on(u8* record) {
    // Launch XY off: MIDI behaves as stock, including notes 11 to 88 on channel 1.
    if (!pattern_cc::enabled() || !record) return stock_channel(record);
    // The message record: status at +0, note at +1, velocity at +2, and the
    // note handler's flags at +0x11 (bit 0 uses velocity 0x7f whatever the
    // record holds). Only a channel 1 note on (0x90) can be a pad.
    if (record[0] != 0x90) return stock_channel(record);
    u32 column, row_up;
    if (!grid_cell(record[1], column, row_up)) return stock_channel(record);
    const u32 pad = pad_index(column, row_up);
    const u8 velocity = record[2];
    if (!velocity) {
        // A Launchpad release (note on, velocity 0): stock takes its release
        // path and calls the note-off handler, which maps the held note back.
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        return current_track;
    }
    if (current_mode == kModeKeys) {
        u32 mapped, track = current_track;
        bool punch = false;
        if (drum_track()) {
            if (punch_cell(column, row_up, mapped)) {
                punch = true;
                track = kPunchInTrack;
            } else if (!drum_cell(column, row_up, mapped)) {
                record[2] = 0;
                record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
                return current_track;
            }
        } else {
            mapped = key_note(column, row_up, resolved_root(), resolved_scale(), key_octave_value);
            if (mapped > 127u) {
                record[2] = 0;
                record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
                return current_track;
            }
        }
        record[1] = static_cast<u8>(mapped);
        held[pad] = static_cast<u8>(mapped);
        held_punch[pad] = punch ? 1u : 0u;
        return track;
    }
    // Pattern view: silence the pad note.
    record[2] = 0;
    record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
    const u32 project = word(kProject);
    if (!project || word(kProject + 4)) return current_track;
    const u32 track = column;
    const u32 pattern = current_page * kRowsPerPage + (7u - row_up);
    const u32 count = pattern_cc::pattern_count(track);
    if (pattern > count) return current_track;  // a pattern the track does not hold: ignore
    if (pattern == count) {       // the dim red create pad below the last pattern
        pattern_cc::queue_create(track);
        return current_track;
    }
    const u32 scene = byte(project + kSceneByte);
    if (scene < kScenes) {
        const u32 live = project + kSceneOffset + scene * kSceneBytes;
        if (byte(live + track) == pattern) {
            const u32 flags = byte(live + kFlagsOffset + track);
            stock<void(u32, u32, u32)>(kMute)(kController, track, mute_after(flags));
            return current_track;
        }
    }
    pattern_cc::control_change(pattern_cc::kFirstCc + track, pattern + 1);
    return current_track;
}

u32 note_off(u8* record) {
    if (!pattern_cc::enabled() || !record) return stock_channel(record);
    // Launchpad sends releases as note-on status 0x90 with velocity 0, and
    // stock's note-on handler passes that same record to the release handler.
    const bool release = record[0] == 0x80 || (record[0] == 0x90 && record[2] == 0);
    if (!release) return stock_channel(record);
    if (releasing_held) return releasing_track;
    u32 column, row_up;
    if (!grid_cell(record[1], column, row_up)) return stock_channel(record);
    const u32 pad = pad_index(column, row_up);
    const u8 mapped = held[pad];
    bool punch = false;
    if (mapped) {
        record[1] = mapped;
        punch = held_punch[pad] != 0;
        held[pad] = 0;
        held_punch[pad] = 0;
    }
    if (punch) {
        // Release a punch-in FX note on the punch-in FX track (track 9).
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        return kPunchInTrack;
    }
    // Keep the selected-track path so the stub sets P1 to 840a0534, as
    // stock's 8d58e2fa does for a track-routed record.
    record[0x11] = static_cast<u8>(record[0x11] | 1u);
    return current_track;
}

u32 page() { return current_page; }

void set_page(u32 value) {
    if (value < kPages) current_page = static_cast<u8>(value);
}

u32 mode() { return current_mode; }

void set_mode(u32 value) {
    if (value < kModes) current_mode = static_cast<u8>(value);
}

u32 selected_track() { return current_track; }

void release_held_notes() {
    u8 record[0x14] = {};
    record[0] = 0x80;
    releasing_held = true;
    for (u32 i = 0; i < kPads; ++i) {
        const u8 mapped = held[i];
        if (!mapped) continue;
        const bool punch = held_punch[i] != 0;
        held[i] = 0;
        held_punch[i] = 0;
        record[1] = mapped;
        record[0x11] = punch ? 0 : 1;
        releasing_track = punch ? kPunchInTrack : current_track;
        stock<void(u8*)>(kNoteOffHandler)(record);
    }
    releasing_held = false;
}

void set_selected_track(u32 value) {
    if (value >= kTracksSelectable) return;
    if (value != current_track) release_held_notes();
    current_track = static_cast<u8>(value);
    *at<volatile u8>(0x840a0534) = static_cast<u8>(value);
}

u32 key_octave() { return static_cast<u32>(static_cast<i32>(key_octave_value)); }

u32 key_state(u32 column, u32 row_up) {
    if (column >= 8 || row_up >= 8) return 0;
    const u32 pad = pad_index(column, row_up);
    if (drum_track()) {
        u32 note;
        if (punch_cell(column, row_up, note)) {
            u32 state = 1u | 16u;
            if (held[pad]) state |= 4u;
            return state;
        }
        if (!drum_cell(column, row_up, note)) return 0;
        u32 state = 1u | 8u;
        if (held[pad]) state |= 4u;
        return state;
    }
    const u32 root = resolved_root();
    const u32 note = key_note(column, row_up, root, resolved_scale(), key_octave_value);
    if (note > 127u) return 0;
    u32 state = 1u;
    if (note % 12u == root) state |= 2u;
    if (held[pad]) state |= 4u;
    return state;
}

void close_if_not_com() {
    if (word(kScreen) != kComScreen) {
        menu_mode = kMenuClosed;
        menu_swallow_release = false;
    }
}

bool menu_intercepts_key(u32 key) {
    close_if_not_com();
    if (word(kScreen) != kComScreen) return false;
    if (menu_mode != kMenuClosed) return true;
    if (key == kSettingsKey) return true;
    if (menu_swallow_release && key == kM1) return true;
    return false;
}

bool menu_intercepts_encoder() {
    close_if_not_com();
    return word(kScreen) == kComScreen && menu_mode != kMenuClosed;
}

u32 event_key(const u32* event) { return event ? event[0] : 0xffffffffu; }

// Fake top controller while the menu is open. Stock key and encoder dispatch
// still runs its own bookkeeping and held-key lists, but its callbacks land
// here instead of on the stock COM controller. The key press and shift
// callbacks receive the key event record (key at word 0); release receives
// the key number.
u32 fake_key(void*, const u32* event) {
    const u32 key = event_key(event);
    if (word(kScreen) != kComScreen) {
        menu_mode = kMenuClosed;
        menu_swallow_release = false;
        return 1;
    }
    if (menu_mode == kMenuClosed) {
        if (key == kSettingsKey) {
            pattern_cc::ensure_settings();
            menu_mode = kMenuOpen;
            menu_section = kSectionLaunch;
            menu_row = 0;
            menu_swallow_release = false;
        }
        return 1;
    }
    // M1 closes the menu. M2 to M4 and every other key are ignored.
    if (key == kM1) {
        menu_mode = kMenuClosed;
        menu_swallow_release = true;
    }
    return 1;
}
u32 fake_shift_key(void* self, const u32* event) { return fake_key(self, event); }
u32 fake_release(void*, u32 key) {
    if (word(kScreen) != kComScreen) {
        menu_mode = kMenuClosed;
        menu_swallow_release = false;
        return 1;
    }
    if (key == kM1) menu_swallow_release = false;
    return 1;
}
u32 fake_turn(void*, u32 encoder, const u32* event) {
    if (word(kScreen) != kComScreen) {
        menu_mode = kMenuClosed;
        menu_swallow_release = false;
        return 1;
    }
    if (menu_mode == kMenuClosed) return 1;
    pattern_cc::ensure_settings();
    // Raw encoders: 0 dark grey, 1 mid grey, 2 light grey, 3 white. Shifted
    // indices 4 to 7 map to the same four encoders.
    const u32 raw = encoder & 3u;
    const i32 detents = event ? static_cast<i32>(event[1]) : 0;
    if (!detents) return 1;
    const i32 direction = detents > 0 ? 1 : -1;
    if (raw == 0) {
        i32 section = static_cast<i32>(menu_section) + direction;
        if (section < 0) section = static_cast<i32>(section_count()) - 1;
        if (section >= static_cast<i32>(section_count())) section = 0;
        menu_section = static_cast<u8>(section);
        menu_row = 0;
    } else if (raw == 1) {
        const u32 count = section_setting_count(menu_section);
        if (count) {
            i32 row = static_cast<i32>(menu_row) + direction;
            if (row < 0) row = static_cast<i32>(count) - 1;
            if (row >= static_cast<i32>(count)) row = 0;
            menu_row = static_cast<u8>(row);
        }
    } else {
        const u32 count = section_setting_count(menu_section);
        if (menu_row < count) change_setting(section_setting(menu_section, menu_row), direction);
    }
    return 1;
}
const struct FakeVtable {
    void* slots[3];
    u32 (*key)(void*, const u32*);
    u32 (*shift_key)(void*, const u32*);
    u32 (*release)(void*, u32);
    u32 (*turn)(void*, u32, const u32*);
} fake_methods = {{nullptr, nullptr, nullptr}, fake_key, fake_shift_key, fake_release, fake_turn};
struct FakeController { const FakeVtable* methods; };
FakeController fake_controller = {&fake_methods};

void settings_key(u32, bool) {
    // Kept for the extension API. The controller hooks handle all keys.
}

void settings_poll() {
    close_if_not_com();
}

void com_screen(void* screen) {
    if (!screen) return;
    if (word(kScreen) == kComScreen && menu_mode != kMenuClosed) return;
    stock<void(void*, u32)>(kBaseDraw)(screen, 0);
}

void com_rows(void* screen) {
    if (word(kScreen) == kComScreen && menu_mode != kMenuClosed) {
        draw_menu(screen);
        return;
    }
    void* widget = reinterpret_cast<void*>(static_cast<Address>(word(0x84eb3b60)));
    if (widget) stock<void(void*)>(kRowsDraw)(widget);
}

void* press_controller(const u32* event) {
    void* real = stock<void*()>(kTopController)();
    return menu_intercepts_key(event_key(event)) ? &fake_controller : real;
}
void* shift_controller(const u32* event) {
    void* real = stock<void*()>(kTopController)();
    return menu_intercepts_key(event_key(event)) ? &fake_controller : real;
}
void* release_controller(u32 key) {
    void* real = stock<void*()>(kTopController)();
    return menu_intercepts_key(key) ? &fake_controller : real;
}
void* encoder_controller(u32, const u32*) {
    void* real = stock<void*()>(kTopController)();
    return menu_intercepts_encoder() ? &fake_controller : real;
}

}}}

// 8d58e452, stock's note release handler: our hook replaces its call to the
// channel helper and returns the track/channel after mapping the pad note back.
opxy::u32 sdk_pattern_notes_note_off(opxy::u8* record) {
    return opxy::platform::pattern_notes::note_off(record);
}

// 8d58e4b6, stock's note-on hook: returns the channel/track to use.
opxy::u32 sdk_pattern_notes_note_on(opxy::u8* record) {
    return opxy::platform::pattern_notes::note_on(record);
}

// 8d58ec90, stock's dispatcher call of its control-change handler (8d58e708):
// the record pointer is in R0. Session/Keys select the view, the right column
// selects track 1 to 8, and the arrows select a page in Pattern view or shift
// Keys mode by octaves when Launch XY is on; every CC still reaches stock's
// handler, including the pattern_cc hook inside it.
void sdk_pattern_notes_control_change_hook(opxy::u8* record) {
    using namespace opxy::platform::pattern_notes;
    if (opxy::platform::pattern_cc::enabled() && record && record[0] == 0xb0) {
        const opxy::u32 number = record[1], value = record[2];
        if (value) {
            const opxy::u32 selected = mode_after(number, value, current_mode);
            if (selected != current_mode) {
                set_mode(selected);
            } else {
                opxy::u32 track = 0;
                if (track_for_cc(number, value, track)) {
                    set_selected_track(track);
                } else if (current_mode == kModeKeys) {
                    key_octave_value = static_cast<opxy::i8>(
                        octave_after(number, value, key_octave_value));
                } else {
                    set_page(page_after(number, value, current_page));
                }
            }
        }
    }
    opxy::platform::stock<void(const void*)>(0x8d58e708)(record);
}

opxy::u32 sdk_pattern_notes_page() {
    return opxy::platform::pattern_notes::page();
}

void sdk_pattern_notes_set_page(opxy::u32 value) {
    opxy::platform::pattern_notes::set_page(value);
}

opxy::u32 sdk_pattern_notes_mode() {
    return opxy::platform::pattern_notes::mode();
}

void sdk_pattern_notes_set_mode(opxy::u32 value) {
    opxy::platform::pattern_notes::set_mode(value);
}

opxy::u32 sdk_pattern_notes_selected_track() {
    return opxy::platform::pattern_notes::selected_track();
}

opxy::u32 sdk_pattern_notes_key_state(opxy::u32 column, opxy::u32 row_up) {
    return opxy::platform::pattern_notes::key_state(column, row_up);
}

void sdk_pattern_notes_settings_key(opxy::u32 key, opxy::u32 pressed) {
    opxy::platform::pattern_notes::settings_key(key, pressed != 0);
}

void sdk_pattern_notes_settings_poll() {
    opxy::platform::pattern_notes::settings_poll();
}

void sdk_pattern_notes_com_screen(void* screen) {
    opxy::platform::pattern_notes::com_screen(screen);
}

void sdk_pattern_notes_com_rows(void* screen) {
    opxy::platform::pattern_notes::com_rows(screen);
}

void* sdk_pattern_notes_press_controller(const opxy::u32* event) {
    return opxy::platform::pattern_notes::press_controller(event);
}
void* sdk_pattern_notes_shift_controller(const opxy::u32* event) {
    return opxy::platform::pattern_notes::shift_controller(event);
}
void* sdk_pattern_notes_release_controller(opxy::u32 key) {
    return opxy::platform::pattern_notes::release_controller(key);
}
void* sdk_pattern_notes_encoder_controller(opxy::u32 encoder, const opxy::u32* event) {
    return opxy::platform::pattern_notes::encoder_controller(encoder, event);
}
