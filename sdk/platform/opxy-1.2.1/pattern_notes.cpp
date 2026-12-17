// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes): a
// Launchpad pad note launches the pattern its grid cell names, through the
// pattern_cc queue and paste, and the note does not reach the instrument. A pad
// for the pattern already current on its track toggles that track's mute in the
// current scene instead. A pad just below the track's last pattern creates and
// launches the next pattern. The top arrows select one of two pages of eight
// patterns (up: 1 to 8, down: 9 to 16) and two banks of eight tracks (left:
// 1 to 8, right: 9 to 16) in Pattern view, and Up/Down transpose Keys mode
// notes by octaves. The right column (CC 19..89) selects track 1 to 8, the top
// button (89) being track 1. Session selects Pattern view and Keys selects Keys
// mode, an isomorphic 8x8 note grid; on a drum track the bottom-left 6x4 box
// plays the 24 drum sample notes, the top-left 4x3 group triggers the first
// 12 percussion punch-in FX on the punch-in FX track (track 9), and the
// rightmost column is an 8-step volume slider for held drum pads (top +6 dB,
// fourth pad down 0 dB default, bottom off/muted red pad; stock's per-key pad
// level byte at +0x1d is written and published, and a muted live hit is
// silenced). Keys pads report the stock note gate map for the selected track,
// so the extension can light active notes red and active drum pads white.
//
// The note hooks run on the MIDI task. A launch only queues: stock's paste and
// publish run from the pattern_cc controller update, as they do for a CC, and
// follow the Launch XY settings in user/launchpad.cfg. A mute toggle calls
// stock's mute setter directly, as stock's CC 9 handler does on the same task.
// Keys mode rewrites the channel 1 pad note to its mapped MIDI note and lets
// stock's ordinary live note path play and record it on the selected track; the
// release hook maps the release back to the same note. Pads that map to one
// pitch share a single stock note: it starts on the first pad and releases when
// the last pad of that pitch releases. Duplicate press/release messages for a
// pad are ignored, and a release that starts no note releases nothing on stock.
//
// On the COM screen (kScreen 13), encoder 4 click opens the stock-style Launch
// XY menu: the stock prefs_left_menu.svg outline selects the section and the
// stock prefs_generic.svg key and value boxes select the setting and value.
// The dark grey encoder scrolls the sections (enable, quantize, keys mode).
// Enable and quantize change their value directly with the light grey or white
// encoder; their value stays in the right-hand light value box. Keys mode uses
// the mid grey encoder to select root note or scale and the light grey or
// white encoder to change that value. The menu layout needs to be updated in
// future updates (the compact layout is not in use). Turning enable off
// releases held notes, resets page, mode and octave, and the extension blanks
// the Launchpad LEDs. M1 or encoder 4 click closes the menu; any other key
// closes it and reaches stock, so a track or mode key works and the menu
// disappears. While open, encoder turns and menu clicks go to a fake top
// controller so stock COM actions and values are never changed.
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
opxy::u32 sdk_pattern_notes_track_bank() __asm__("sdk_pattern_notes_track_bank");
void sdk_pattern_notes_set_track_bank(opxy::u32 value)
    __asm__("sdk_pattern_notes_set_track_bank");
opxy::u32 sdk_pattern_notes_mode() __asm__("sdk_pattern_notes_mode");
void sdk_pattern_notes_set_mode(opxy::u32 value) __asm__("sdk_pattern_notes_set_mode");
opxy::u32 sdk_pattern_notes_selected_track() __asm__("sdk_pattern_notes_selected_track");
opxy::u32 sdk_pattern_notes_key_state(opxy::u32 column, opxy::u32 row_up)
    __asm__("sdk_pattern_notes_key_state");
void sdk_pattern_notes_key_states(opxy::u32* states) __asm__("sdk_pattern_notes_key_states");
void sdk_pattern_notes_settings_poll() __asm__("sdk_pattern_notes_settings_poll");
void sdk_pattern_notes_com_screen(void* screen) __asm__("sdk_pattern_notes_com_screen");
void sdk_pattern_notes_com_rows(void* screen) __asm__("sdk_pattern_notes_com_rows");
opxy::u32 sdk_pattern_notes_enabled() __asm__("sdk_pattern_notes_enabled");
opxy::u32 sdk_pattern_notes_brain_start(opxy::u32 track, opxy::u32 note,
                                         const void* flags)
    __asm__("sdk_pattern_notes_brain_start");
opxy::u32 sdk_pattern_notes_brain_remap(opxy::u32 track, opxy::u32 note,
                                         const void* flags)
    __asm__("sdk_pattern_notes_brain_remap");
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
void release_held_notes();
namespace {
// Written by the MIDI task on a button press and by the extension at connect;
// one byte each, so a read never sees a half-written value.
volatile u8 current_page;
volatile u8 current_bank;
volatile u8 current_mode;
volatile u8 current_track;
volatile i8 key_octave_value;
// Mapped MIDI note held by each pad (index row_up * 8 + column), stored as
// note + 1 so 0 means none and MIDI note 0 is representable, and whether it is
// a punch-in FX note on the punch-in FX track.
volatile u8 held[kPads];
volatile u8 held_punch[kPads];
// A muted drum pad is suppressed rather than sent to stock, but its physical
// press is kept here so the volume slider can still act on it while held.
volatile u8 muted_hold[kPads];
const u8 kNoPad = 0xff;
// Stock's per-track 128-pitch note gate map (note_activity.cpp): set at
// 8d5b7d54 on every note start, sequenced or live, and cleared at 8d5b7d2c on
// note-off. It is a GUI-side snapshot, not an audio envelope.
const u32 kNoteMap = 0x86bda258u;
bool note_active(u32 track, u32 note) {
    return track < kTracksSelectable && note < 128u &&
           byte(kNoteMap + track * 128u + note) != 0;
}
volatile u8 volume_pad = kNoPad;   // last drum pad pressed, for the slider marker
volatile u8 suppress_pad = kNoPad; // muted press whose synthetic release stock calls
const u32 kPadLevel = 0x1d;         // stock's signed per-key level byte, whole dB
const u32 kProjectDirty = 0x8d585ee8;
const u32 kPublishPad = 0x8d4d5f18;
const u32 kProject = 0x840a0524;
const u32 kSceneOffset = 0x98, kSceneBytes = 33, kSceneByte = 6, kFlagsOffset = 16;
const u32 kScenes = (0xd7c - kSceneOffset) / kSceneBytes;
// Stock's mute setter (8d5934fc), called from stock's CC 9 handler at 8d58e7d2:
// writes the scene flag (8d585394) and publishes it to the audio side (8d4dc8d2).
// It ignores R0; pass stock's controller object as the handler does.
const u32 kController = 0x860c6adc, kMute = 0x8d5934fc;
// Stock's resolved Brain triple at 860bf520. Stock's getter 8d58b324 reads
// flags at +0 and +8 and copies a four-word triple's first three words from
// +0x0c, +0x40 or +0x74. The words are the parent scale root, the song key
// (the note stock's Brain display shows) and the parent family (0/1). The
// parent root and family select the seven pitch classes stock's Brain uses
// (8d5ab190); the key chooses the mode name (8d5aafcc, 8d5aaeb8).
const u32 kBrainResolved = 0x860bf520;

// Stock's note-off handler (8d58e44a), called to release held Keys notes on
// the old track before a track change, while the old track is still selected.
const u32 kNoteOffHandler = 0x8d58e44a;
volatile bool releasing_held;
volatile u8 releasing_track;

// The menu draws the stock System/Devices two-object layout: the left
// prefs_left_menu.svg outline cursor and group list, and the right
// prefs_generic.svg key/value rows with the dark key box and light value box.
// Input is routed to a fake top controller while open.
const u32 kComScreen = 13, kSettingsKey = 13, kM1 = 6;
const u32 kRowRenderer = 0x8d52a808;
const u32 kTopController = 0x8c0944b0;
const u32 kBaseCtor = 0x8d520844, kBaseLoad = 0x8d520ce0, kBaseDraw = 0x8d51fe1c;
const u32 kRowsDraw = 0x8d56abcc;
const u32 kFindNode = 0x8d520308, kSetMatrix = 0x8d5f06a6, kSetText = 0x8d6011f0;
const u32 kTextLeaf = 0x840c5158, kBlack = 0xff000000u;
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
OverlayBase overlay_left, overlay_right;
void* left_groups[3];
void* left_cursor;
void* right_keys[2];
void* right_values[2];
void* right_key_cursor;
void* right_value_cursor;
bool overlay_loaded, overlay_failed;
enum MenuMode { kMenuClosed = 0, kMenuOpen };
volatile u8 menu_mode, menu_section, menu_row;
volatile bool menu_swallow_release;
enum MenuSection { kSectionEnable = 0, kSectionQuantize, kSectionKeys, kSectionCount };
enum MenuSetting { kSettingEnable = 0, kSettingQuant, kSettingRoot, kSettingScale };
const char* const kSectionLabels[kSectionCount] = {"enable", "quantize", "keys mode"};
const char* const kQuantLabels[pattern_cc::kQuantizationChoices] = {
    "off", "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "pat end"
};
const char* const kRootLabels[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};
const char* const kScaleLabels[3] = {"chromatic", "major", "minor"};
const char* const kModeLabels[7] = {
    "major", "dorian", "phrygian", "lydian", "mixo", "minor", "locrian"
};

void copy_text(char* out, const char* text, u32 size) {
    u32 i = 0;
    if (text) for (; i + 1 < size && text[i]; ++i) out[i] = text[i];
    out[i] = 0;
}

// The Brain's stored key, seven-note pitch-class mask relative to that key,
// and stock mode index (0 major .. 6 locrian).
bool brain_state(u32& root, u32& mask, u32& mode) {
    if (!word(kProject) || word(kProject + 4)) return false;
    const u32 source = kBrainResolved +
        (byte(kBrainResolved) ? 0x0c : byte(kBrainResolved + 8) ? 0x40 : 0x74);
    const u32 parent_root = word(source), key = word(source + 4), family = word(source + 8);
    return brain_mode(parent_root, key, family, root, mask, mode);
}

// The resolved root and scale mask used by Keys mode. Mask 0 is chromatic.
u32 resolved_root(u32& mask) {
    const u32 root_setting = pattern_cc::root_note();
    const u32 scale_setting = pattern_cc::scale();
    u32 brain_root = 0, brain_mask = 0, brain_scale = 0;
    const bool brain = brain_state(brain_root, brain_mask, brain_scale);
    const u32 root = root_setting < 12 ? root_setting : brain ? brain_root : 0;
    if (scale_setting == pattern_cc::kScaleChromatic) {
        mask = 0;
    } else if (scale_setting == pattern_cc::kScaleMajor) {
        mask = kMajorMask;
    } else if (scale_setting == pattern_cc::kScaleMinor) {
        mask = kMinorMask;
    } else if (brain) {
        mask = rotate_mask(brain_mask, (root + 12u - brain_root) % 12u);
    } else {
        mask = 0;
    }
    return root;
}

void root_value(char* out, u32 size) {
    const u32 setting = pattern_cc::root_note();
    if (setting < 12) {
        copy_text(out, kRootLabels[setting], size);
        return;
    }
    u32 root = 0, mask = 0, mode = 0;
    if (brain_state(root, mask, mode)) {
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
    u32 root = 0, mask = 0, mode = 0;
    if (brain_state(root, mask, mode)) {
        copy_text(out, "brain ", size);
        u32 n = 0;
        while (out[n]) ++n;
        copy_text(out + n, kModeLabels[mode], size - n);
    } else {
        copy_text(out, "brain", size);
    }
}

u32 section_count() { return kSectionCount; }
const char* section_label(u32 section) {
    return section < kSectionCount ? kSectionLabels[section] : kSectionLabels[0];
}
bool direct_section(u32 section) {
    return section == kSectionEnable || section == kSectionQuantize;
}
u32 direct_setting(u32 section) {
    return section == kSectionEnable ? kSettingEnable : kSettingQuant;
}
u32 section_setting_count(u32 section) {
    if (section == kSectionKeys) return 2;
    return 0;
}
u32 section_setting(u32 section, u32 row) {
    if (section == kSectionKeys) return row == 0 ? kSettingRoot : kSettingScale;
    return direct_setting(section);
}
const char* setting_label(u32 setting) {
    if (setting == kSettingEnable) return "enable";
    if (setting == kSettingQuant) return "quantize";
    if (setting == kSettingRoot) return "root note";
    return "scale";
}
void setting_value(u32 setting, char* out, u32 size) {
    if (setting == kSettingEnable) {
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
void reset_launchpad() {
    release_held_notes();
    for (u32 i = 0; i < kPads; ++i) muted_hold[i] = 0;
    volume_pad = kNoPad;
    suppress_pad = kNoPad;
    current_page = 0;
    current_bank = 0;
    current_mode = 0;
    key_octave_value = 0;
    const u32 track = byte(0x840a0534);
    if (track < kTracksSelectable) current_track = static_cast<u8>(track);
}
void change_setting(u32 setting, i32 direction) {
    if (setting == kSettingEnable) {
        const bool was = pattern_cc::enabled();
        const i32 value = was ? 1 : 0;
        i32 next = value + direction;
        if (next < 0) next = 1;
        if (next > 1) next = 0;
        pattern_cc::set_enabled(next != 0);
        if (was && !pattern_cc::enabled()) reset_launchpad();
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
void node_translate(void* node, i32 x, i32 y) {
    if (!node) return;
    const i32 matrix[9] = {1024, 0, 0, 0, 1024, 0, x * 1024, y * 1024, 1024};
    stock<void(void*, const i32*)>(kSetMatrix)(node, matrix);
}
void node_text(void* node, const char* text) {
    if (!node) return;
    stock<void(void*, const char*)>(kSetText)(node, text);
}
void node_text_color(void* node, u32 argb) {
    if (!node || *reinterpret_cast<volatile u32*>(node) != kTextLeaf) return;
    *reinterpret_cast<volatile u32*>(static_cast<unsigned char*>(node) + 0x68) = argb;
}
void* find_node(OverlayBase& base, const char* id) {
    return stock<void*(void*, const char*, u32)>(kFindNode)(&base, id, 1);
}

bool overlay_init() {
    if (overlay_loaded) return true;
    if (overlay_failed) return false;
    stock<void(OverlayBase*, u32, const char*)>(kBaseCtor)(&overlay_left, 0, "prefs_left_menu.svg");
    stock<void(OverlayBase*)>(kBaseLoad)(&overlay_left);
    stock<void(OverlayBase*, u32, const char*)>(kBaseCtor)(&overlay_right, 0, "prefs_generic.svg");
    stock<void(OverlayBase*)>(kBaseLoad)(&overlay_right);
    if (!overlay_left.svg || !overlay_right.svg) {
        overlay_failed = true;
        return false;
    }
    for (u32 i = 0; i < 6; ++i) {
        char id[8] = "group0";
        id[5] = static_cast<char>('1' + i);
        void* group = find_node(overlay_left, id);
        if (i < 3) {
            left_groups[i] = group;
        } else {
            node_visible(group, false);
            node_text(group, "");
        }
    }
    left_cursor = find_node(overlay_left, "cursor");
    // The left artwork's full-screen background clears the COM screen; the
    // right artwork's outline overlay is hidden so it cannot cover it.
    node_visible(find_node(overlay_right, "bg"), false);
    for (u32 i = 0; i < 9; ++i) {
        char key_id[8] = "key0";
        char value_id[10] = "value0";
        key_id[3] = static_cast<char>('1' + i);
        value_id[5] = static_cast<char>('1' + i);
        void* key = find_node(overlay_right, key_id);
        void* value = find_node(overlay_right, value_id);
        if (i < 2) {
            right_keys[i] = key;
            right_values[i] = value;
        } else {
            node_visible(key, false);
            node_visible(value, false);
            node_text(key, "");
            node_text(value, "");
        }
    }
    if (!left_cursor || !left_groups[0] || !left_groups[1] || !left_groups[2] ||
        !right_keys[0] || !right_keys[1] || !right_values[0] || !right_values[1]) {
        overlay_failed = true;
        return false;
    }
    node_text_color(right_values[0], kBlack);
    node_text_color(right_values[1], kBlack);
    right_key_cursor = find_node(overlay_right, "key_cursor");
    right_value_cursor = find_node(overlay_right, "value_cursor");
    node_visible(right_key_cursor, true);
    node_visible(right_value_cursor, true);
    node_visible(find_node(overlay_right, "value_cursor_bar"), false);
    node_visible(find_node(overlay_right, "bar_groove"), false);
    node_visible(find_node(overlay_right, "bar"), false);
    overlay_loaded = true;
    return true;
}

// NOTE: The menu layout needs to be updated in future updates. This restores
// the earlier uncollapsed menu; the compact layout must not be re-enabled
// without updating the overlay drawing and docs.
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
                copy_text(labels[row], section_label(row), sizeof(labels[row]));
            }
            append_spaces(labels[row], sizeof(labels[row]), 8);
            if (direct_section(menu_section) && row == menu_section) {
                setting_value(direct_setting(menu_section), values[row], sizeof(values[row]));
            } else if (!direct_section(menu_section) && row < section_setting_count(menu_section)) {
                const u32 setting = section_setting(menu_section, row);
                append_text(labels[row], sizeof(labels[row]), setting_label(setting));
                setting_value(setting, values[row], sizeof(values[row]));
            }
        }
        stock<RowRenderer>(kRowRenderer)(screen, labels[0], values[0], labels[1], values[1],
                                         labels[2], values[2], labels[3], values[3]);
        return;
    }
    for (u32 section = 0; section < kSectionCount; ++section) {
        node_visible(left_groups[section], true);
        node_text(left_groups[section], section_label(section));
    }
    const u32 rows = section_setting_count(menu_section);
    if (direct_section(menu_section)) {
        char value[24] = {};
        setting_value(direct_setting(menu_section), value, sizeof(value));
        for (u32 row = 0; row < 2; ++row) {
            node_visible(right_keys[row], false);
            node_text(right_keys[row], "");
            node_visible(right_values[row], row == 0);
            node_text(right_values[row], row == 0 ? value : "");
        }
        node_visible(left_cursor, true);
        node_visible(right_key_cursor, false);
        node_visible(right_value_cursor, true);
        node_translate(left_cursor, 0, static_cast<i32>(menu_section) * 20);
        node_translate(right_value_cursor, 0, 0);
    } else {
        for (u32 row = 0; row < 2; ++row) {
            if (row < rows) {
                const u32 setting = section_setting(menu_section, row);
                char value[24] = {};
                setting_value(setting, value, sizeof(value));
                node_visible(right_keys[row], true);
                node_visible(right_values[row], true);
                node_text(right_keys[row], setting_label(setting));
                node_text(right_values[row], value);
            } else {
                node_visible(right_keys[row], false);
                node_visible(right_values[row], false);
                node_text(right_keys[row], "");
                node_text(right_values[row], "");
            }
        }
        node_visible(left_cursor, true);
        node_visible(right_key_cursor, true);
        node_visible(right_value_cursor, true);
        node_translate(left_cursor, 0, static_cast<i32>(menu_section) * 20);
        node_translate(right_key_cursor, 0, static_cast<i32>(menu_row) * 20);
        node_translate(right_value_cursor, 0, static_cast<i32>(menu_row) * 20);
    }
    stock<void(OverlayBase*, u32)>(kBaseDraw)(&overlay_left, 0);
    stock<void(OverlayBase*, u32)>(kBaseDraw)(&overlay_right, 0);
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

namespace {
// Stock's signed per-key level byte for one drum note, or 0 dB when the key
// has no pad record.
i32 drum_note_level(u32 track, u32 note) {
    const unsigned char* record = static_cast<const unsigned char*>(pad_region(track, note));
    return record ? static_cast<signed char>(record[kPadLevel]) : 0;
}
bool drum_pad_held(u32 pad) {
    return pad < kPads && (held[pad] != 0 || muted_hold[pad] != 0);
}
u32 marker_volume_pad() {
    if (drum_pad_held(volume_pad)) {
        u32 note;
        if (drum_cell(volume_pad % 8u, volume_pad / 8u, note)) return volume_pad;
    }
    for (u32 i = 0; i < kPads; ++i) {
        u32 note;
        if (drum_pad_held(i) && drum_cell(i % 8u, i / 8u, note)) return i;
    }
    u32 note;
    if (volume_pad < kPads && drum_cell(volume_pad % 8u, volume_pad / 8u, note))
        return volume_pad;
    return kNoPad;
}
// The slider row applies to every held drum pad. A normal step sets that
// absolute level; the bottom pad unmutes all held pads when all are muted,
// otherwise it mutes them. Writing the level byte and publishing each pad
// mirrors stock's own per-key editor (8d4d5f18) and dirty marker (8d585ee8);
// a muted pad is silenced in note_on as well.
void apply_volume_slider(u32 row) {
    bool any = false, all_muted = true;
    for (u32 i = 0; i < kPads; ++i) {
        u32 note;
        if (!drum_pad_held(i) || !drum_cell(i % 8u, i / 8u, note)) continue;
        const unsigned char* record = static_cast<const unsigned char*>(pad_region(current_track, note));
        if (!record) continue;
        any = true;
        if (!volume_muted(static_cast<signed char>(record[kPadLevel]))) all_muted = false;
    }
    if (!any) return;
    const i32 next = volume_after(row, all_muted ? kVolumeMutedDb : 0);
    u8 changed_notes[kDrumNotes] = {};
    u32 changed = 0;
    for (u32 i = 0; i < kPads; ++i) {
        u32 note;
        if (!drum_pad_held(i) || !drum_cell(i % 8u, i / 8u, note)) continue;
        unsigned char* record = static_cast<unsigned char*>(pad_region(current_track, note));
        if (!record) continue;
        const i32 current = static_cast<signed char>(record[kPadLevel]);
        if (next == current) continue;
        record[kPadLevel] = static_cast<unsigned char>(static_cast<signed char>(next));
        if (changed < kDrumNotes) changed_notes[changed++] = static_cast<u8>(note);
    }
    if (!changed) return;
    stock<void()>(kProjectDirty)();
    for (u32 i = 0; i < changed; ++i) stock<void(u32)>(kPublishPad)(changed_notes[i]);
}
bool selected_volume_level(i32& db) {
    const u32 pad = marker_volume_pad();
    if (pad >= kPads) return false;
    u32 note;
    if (!drum_cell(pad % 8u, pad / 8u, note)) return false;
    db = drum_note_level(current_track, note);
    return true;
}
}


bool enabled() { return pattern_cc::enabled(); }

namespace {
u8 held_code(u32 note) { return static_cast<u8>(note + 1u); }
u32 held_mapped(u8 code) { return code ? static_cast<u32>(code) - 1u : 0xffffffffu; }
// True when another held pad maps to the same pitch on the same track. Pads
// that share a pitch share one stock note so overlapping starts and releases
// never leave a note held.
bool held_pitch_elsewhere(u32 pad, u32 track, u32 note) {
    for (u32 i = 0; i < kPads; ++i) {
        if (i == pad) continue;
        const u8 code = held[i];
        if (!code || held_mapped(code) != note) continue;
        const u32 other_track = held_punch[i] ? kPunchInTrack : current_track;
        if (other_track == track) return true;
    }
    return false;
}
// A release that should do nothing still reaches stock's release handler. Use
// a pitch that is neither active nor held on the selected track so the stock
// note-off is a no-op; if every pitch is active, 0xff is never a stock note.
u32 safe_release_pitch() {
    for (u32 note = 128; note-- > 0;) {
        if (note_active(current_track, note)) continue;
        if (held_pitch_elsewhere(kPads, current_track, note)) continue;
        return note;
    }
    return 0xffu;
}
void suppress_release(u8* record) {
    record[1] = static_cast<u8>(safe_release_pitch());
    record[0x11] = static_cast<u8>(record[0x11] | 1u);
}
u32 suppress_note_on(u8* record, u32 pad) {
    // Velocity 0 sends stock down its release path; note_off recognises the
    // suppress_pad marker and turns that synthetic release into a no-op.
    suppress_pad = static_cast<u8>(pad);
    record[2] = 0;
    record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
    return current_track;
}
}

u32 brain_note(u32 track, u32 note, const void* flags) {
    // Stock's Brain map (8d58c250) snaps live notes to the Brain scale. Drum
    // tracks play non-tonal sample notes, so with Launch XY on the drum sample
    // notes stay chromatic; every other note takes stock's map unchanged.
    if (pattern_cc::enabled() && track < pattern_cc::kTracks) {
        const u32 engine = stock<u32(u32)>(0x8d58781c)(track);
        if (stock<u32(u32)>(0x8d5b79f0)(engine) != 0) return note & 0xffu;
    }
    return stock<u32(u32, u32, const void*)>(0x8d58c250)(track, note, flags);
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
        if (muted_hold[pad]) muted_hold[pad] = 0;
        if (suppress_pad == pad) suppress_pad = kNoPad;
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        return current_track;
    }
    if (current_mode == kModeKeys) {
        u32 mapped, track = current_track;
        bool punch = false, muted_press = false;
        if (drum_track()) {
            u32 slider_row;
            if (volume_cell(column, row_up, slider_row)) {
                apply_volume_slider(slider_row);
                return suppress_note_on(record, pad);
            }
            if (punch_cell(column, row_up, mapped)) {
                punch = true;
                track = kPunchInTrack;
            } else if (!drum_cell(column, row_up, mapped)) {
                return suppress_note_on(record, pad);
            } else {
                volume_pad = static_cast<u8>(pad);
                if (volume_muted(drum_note_level(track, mapped))) {
                    muted_hold[pad] = static_cast<u8>(mapped);
                    muted_press = true;
                }
            }
        } else {
            u32 mask = 0;
            const u32 root = resolved_root(mask);
            mapped = key_note_mask(column, row_up, root, mask, key_octave_value);
            if (mapped > 127u) return suppress_note_on(record, pad);
        }
        if (muted_press) {
            // Keep the physical hold for the slider, but start no stock note.
            return suppress_note_on(record, pad);
        }
        // A repeated press for a pad already held is a duplicate message.
        if (held[pad]) return suppress_note_on(record, pad);
        held[pad] = held_code(mapped);
        held_punch[pad] = punch ? 1u : 0u;
        // Another pad already sounds this pitch on the same track. The note
        // stays with this pad in the held table for its release.
        if (!punch && held_pitch_elsewhere(pad, track, mapped))
            return suppress_note_on(record, pad);
        record[1] = static_cast<u8>(mapped);
        return track;
    }
    // Pattern view: silence the pad note.
    record[2] = 0;
    record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
    const u32 project = word(kProject);
    if (!project || word(kProject + 4)) return current_track;
    u32 track = 0, pattern = 0;
    if (!request_for_bank(record[1], current_page, current_bank, track, pattern))
        return current_track;
    const u32 count = pattern_cc::pattern_count(track);
    if (pattern > count) return current_track;  // a pattern the track does not hold: ignore
    if (pattern == count) {       // the dim amber create pad below the last pattern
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
    if (suppress_pad == pad) {
        // Synthetic release of a press that started no stock note.
        suppress_pad = kNoPad;
        suppress_release(record);
        return current_track;
    }
    const u8 code = held[pad];
    if (!code) {
        // Not a held Keys pad in this table: a duplicate release copy or a pad
        // that started no note. Release nothing on stock.
        suppress_release(record);
        return current_track;
    }
    const u32 mapped = held_mapped(code);
    const bool punch = held_punch[pad] != 0;
    held[pad] = 0;
    held_punch[pad] = 0;
    record[1] = static_cast<u8>(mapped);
    if (punch) {
        // Release a punch-in FX note on the punch-in FX track (track 9).
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        return kPunchInTrack;
    }
    // Another pad still holds this pitch: keep the shared stock note sounding.
    if (held_pitch_elsewhere(pad, current_track, mapped)) {
        suppress_release(record);
        return current_track;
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

u32 track_bank() { return current_bank; }

void set_track_bank(u32 value) {
    if (value < kTrackBanks) current_bank = static_cast<u8>(value);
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
        const u8 code = held[i];
        if (!code) continue;
        const u8 mapped = static_cast<u8>(held_mapped(code));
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
    if (value != current_track) {
        release_held_notes();
        for (u32 i = 0; i < kPads; ++i) muted_hold[i] = 0;
        volume_pad = kNoPad;
        suppress_pad = kNoPad;
    }
    current_track = static_cast<u8>(value);
    *at<volatile u8>(0x840a0534) = static_cast<u8>(value);
}

u32 key_octave() { return static_cast<u32>(static_cast<i32>(key_octave_value)); }

namespace {
struct KeyFrame {
    bool drum;
    u32 track;
    i32 octave;
    u32 root, mask, muted_mask;
    bool has_volume;
    i32 volume_db;
};
void prepare_key_frame(KeyFrame& frame) {
    frame.track = current_track;
    frame.drum = drum_track();
    frame.octave = static_cast<i32>(key_octave_value);
    frame.root = frame.mask = frame.muted_mask = 0;
    frame.has_volume = false;
    frame.volume_db = 0;
    if (!frame.drum) {
        frame.root = resolved_root(frame.mask);
        return;
    }
    frame.has_volume = selected_volume_level(frame.volume_db);
    for (u32 i = 0; i < kDrumNotes; ++i)
        if (volume_muted(drum_note_level(frame.track, kDrumFirstNote + i)))
            frame.muted_mask |= 1u << i;
}
u32 key_state_for(const KeyFrame& frame, u32 column, u32 row_up) {
    if (column >= 8 || row_up >= 8) return 0;
    const u32 pad = pad_index(column, row_up);
    if (frame.drum) {
        u32 note, row;
        if (volume_cell(column, row_up, row)) {
            u32 state = 1u | 64u;
            if (frame.has_volume && volume_row(frame.volume_db) == row) state |= 128u;
            return state;
        }
        if (punch_cell(column, row_up, note)) {
            u32 state = 1u | 16u;
            if (held[pad]) state |= 4u;
            return state;
        }
        if (!drum_cell(column, row_up, note)) return 0;
        u32 state = 1u | 8u;
        if (held[pad] || muted_hold[pad]) state |= 4u;
        if (frame.muted_mask & (1u << (note - kDrumFirstNote))) state |= 32u;
        if (note_active(frame.track, note)) state |= 256u;
        return state;
    }
    const u32 note = key_note_mask(column, row_up, frame.root, frame.mask, frame.octave);
    if (note > 127u) return 0;
    u32 state = 1u;
    if (note % 12u == frame.root) state |= 2u;
    if (held[pad]) state |= 4u;
    if (note_active(frame.track, note)) state |= 256u;
    return state;
}
}

u32 key_state(u32 column, u32 row_up) {
    KeyFrame frame;
    prepare_key_frame(frame);
    return key_state_for(frame, column, row_up);
}

void key_states(u32* states) {
    if (!states) return;
    KeyFrame frame;
    prepare_key_frame(frame);
    for (u32 row_up = 0; row_up < 8; ++row_up)
        for (u32 column = 0; column < 8; ++column)
            states[row_up * 8u + column] = key_state_for(frame, column, row_up);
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
    if (menu_mode != kMenuClosed) {
        // M1 and encoder clicks belong to the menu. Any other key closes it and
        // goes to stock, so a mode or track key selects that screen and works.
        if (key == kM1 || (key >= 10u && key <= 13u)) return true;
        menu_mode = kMenuClosed;
        menu_swallow_release = false;
        return false;
    }
    if (key == kSettingsKey) return true;
    if (menu_swallow_release && (key == kM1 || key == kSettingsKey)) return true;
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
            menu_section = kSectionEnable;
            menu_row = 0;
            menu_swallow_release = false;
        }
        return 1;
    }
    // M1 or a second encoder 4 click closes the menu.
    if (key == kM1 || key == kSettingsKey) {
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
    if (key == kM1 || key == kSettingsKey) menu_swallow_release = false;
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
    } else if (direct_section(menu_section)) {
        change_setting(direct_setting(menu_section), direction);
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
                    current_bank = static_cast<opxy::u8>(bank_after(number, value, current_bank));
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

opxy::u32 sdk_pattern_notes_track_bank() {
    return opxy::platform::pattern_notes::track_bank();
}

void sdk_pattern_notes_set_track_bank(opxy::u32 value) {
    opxy::platform::pattern_notes::set_track_bank(value);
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

void sdk_pattern_notes_key_states(opxy::u32* states) {
    opxy::platform::pattern_notes::key_states(states);
}

opxy::u32 sdk_pattern_notes_enabled() {
    return opxy::platform::pattern_notes::enabled() ? 1u : 0u;
}

opxy::u32 sdk_pattern_notes_brain_start(opxy::u32 track, opxy::u32 note, const void* flags) {
    return opxy::platform::pattern_notes::brain_note(track, note, flags);
}

opxy::u32 sdk_pattern_notes_brain_remap(opxy::u32 track, opxy::u32 note, const void* flags) {
    return opxy::platform::pattern_notes::brain_note(track, note, flags);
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
