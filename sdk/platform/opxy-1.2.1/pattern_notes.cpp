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
// On the COM screen (kScreen 13), encoder 4 click opens an inline Launch XY
// menu on COM's four rows: Launch XY on/off, quantize, root note and scale.
// The dark grey encoder (encoder 0) scrolls rows and submenu choices; the
// light grey encoder (encoder 2) opens a submenu, confirms a choice, or goes
// back one level. M1 also goes back one level and is the only M key the menu
// uses; when closed the stock COM screen and System menus keep working.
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
void sdk_pattern_notes_com_frame(void* screen, opxy::u32 selected)
    __asm__("sdk_pattern_notes_com_frame");
opxy::u32 sdk_pattern_notes_encoder_turn(opxy::u32 encoder, const opxy::u32* event)
    __asm__("sdk_pattern_notes_encoder_turn");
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

// The inline menu uses stock's COM four-row renderer and row selector.
const u32 kComScreen = 13, kSettingsKey = 13, kM1 = 6;
const u32 kRowRenderer = 0x8d52a808, kRowSelector = 0x8d52a8d4;
enum MenuMode { kMenuClosed = 0, kMenuMain, kMenuQuant, kMenuRoot, kMenuScale };
volatile u8 menu_mode, menu_row, menu_choice;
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

u32 choice_count(u8 mode) {
    if (mode == kMenuQuant) return pattern_cc::kQuantizationChoices;
    if (mode == kMenuRoot) return pattern_cc::kRootChoices;
    if (mode == kMenuScale) return pattern_cc::kScaleChoices;
    return 0;
}

u32 choice_value(u8 mode) {
    if (mode == kMenuQuant) return pattern_cc::quantization();
    if (mode == kMenuRoot) return pattern_cc::root_note();
    if (mode == kMenuScale) return pattern_cc::scale();
    return 0;
}

const char* choice_label(u8 mode, u32 index) {
    if (mode == kMenuQuant && index < pattern_cc::kQuantizationChoices) return kQuantLabels[index];
    if (mode == kMenuRoot && index < pattern_cc::kRootChoices) return kRootLabels[index];
    if (mode == kMenuScale && index < pattern_cc::kScaleChoices) return kScaleLabels[index];
    return "";
}

void open_submenu() {
    if (menu_row == 1) menu_mode = kMenuQuant;
    else if (menu_row == 2) menu_mode = kMenuRoot;
    else if (menu_row == 3) menu_mode = kMenuScale;
    else return;
    menu_choice = static_cast<u8>(choice_value(menu_mode));
}

void confirm_choice() {
    if (menu_mode == kMenuQuant) pattern_cc::set_quantization(menu_choice);
    else if (menu_mode == kMenuRoot) pattern_cc::set_root_note(menu_choice);
    else if (menu_mode == kMenuScale) pattern_cc::set_scale(menu_choice);
    menu_mode = kMenuMain;
}

void draw_menu(void* screen) {
    using RowRenderer = void(void*, const char*, const char*, const char*, const char*,
                             const char*, const char*, const char*, const char*);
    pattern_cc::ensure_settings();
    if (menu_mode == kMenuMain) {
        char quant[16], root[24], scale[24];
        copy_text(quant, kQuantLabels[pattern_cc::quantization()], sizeof(quant));
        root_value(root, sizeof(root));
        scale_value(scale, sizeof(scale));
        const char* labels[4] = {"launch", "quantize", "root note", "scale"};
        const char* vals[4] = {
            pattern_cc::enabled() ? "on" : "off", quant, root, scale
        };
        stock<RowRenderer>(kRowRenderer)(screen, labels[0], vals[0], labels[1], vals[1],
                                         labels[2], vals[2], labels[3], vals[3]);
        stock<void(void*, u32)>(kRowSelector)(screen, menu_row);
        return;
    }
    const u32 count = choice_count(menu_mode);
    u32 start = menu_choice > 1 ? menu_choice - 1 : 0;
    if (start + 4 > count) start = count > 4 ? count - 4 : 0;
    const u32 selected = choice_value(menu_mode);
    const char* labels[4] = {"", "", "", ""};
    const char* vals[4] = {"", "", "", ""};
    for (u32 i = 0; i < 4 && start + i < count; ++i) {
        labels[i] = choice_label(menu_mode, start + i);
        if (start + i == selected) vals[i] = "*";
    }
    stock<RowRenderer>(kRowRenderer)(screen, labels[0], vals[0], labels[1], vals[1],
                                     labels[2], vals[2], labels[3], vals[3]);
    stock<void(void*, u32)>(kRowSelector)(screen, menu_choice - start);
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

void settings_key(u32 key, bool pressed) {
    if (!pressed || word(kScreen) != kComScreen) return;
    pattern_cc::ensure_settings();
    // M1 only backs out to the COM screen; no other M key changes the options.
    if (key == kM1) {
        if (menu_mode == kMenuMain) menu_mode = kMenuClosed;
        else if (menu_mode != kMenuClosed) menu_mode = kMenuMain;
        return;
    }
    if (key != kSettingsKey) return;
    if (menu_mode == kMenuClosed) {
        menu_mode = kMenuMain;
        menu_row = 0;
        return;
    }
    if (menu_mode == kMenuMain) {
        if (menu_row == 0) {
            pattern_cc::set_enabled(!pattern_cc::enabled());
        } else {
            open_submenu();
        }
        return;
    }
    confirm_choice();
}

void settings_poll() {
    if (word(kScreen) != kComScreen && menu_mode != kMenuClosed) menu_mode = kMenuClosed;
}

void com_frame(void* screen, u32 selected) {
    if (!screen || word(kScreen) != kComScreen || menu_mode == kMenuClosed) {
        if (word(kScreen) != kComScreen) menu_mode = kMenuClosed;
        stock<void(void*, u32)>(kRowSelector)(screen, selected);
        return;
    }
    draw_menu(screen);
}

u32 encoder_turn(u32 encoder, const u32* event) {
    if (word(kScreen) != kComScreen) {
        menu_mode = kMenuClosed;
        return 0;
    }
    if (menu_mode == kMenuClosed) return 0;
    // Raw encoder indices: 0 dark grey, 1 mid grey, 2 light grey, 3 white.
    // event[1] is the signed detent count (event[0] is continuous motion).
    const i32 detents = event ? static_cast<i32>(event[1]) : 0;
    if (encoder == 0 && detents) {
        const i32 step = detents > 0 ? 1 : -1;
        if (menu_mode == kMenuMain) {
            i32 row = static_cast<i32>(menu_row) + step;
            if (row < 0) row = 3;
            if (row > 3) row = 0;
            menu_row = static_cast<u8>(row);
        } else {
            const u32 count = choice_count(menu_mode);
            i32 choice = static_cast<i32>(menu_choice) + step;
            if (choice < 0) choice = static_cast<i32>(count) - 1;
            if (choice >= static_cast<i32>(count)) choice = 0;
            menu_choice = static_cast<u8>(choice);
        }
        return 1;
    }
    if (encoder == 2 && detents) {
        if (detents > 0) {
            if (menu_mode == kMenuMain) {
                if (menu_row == 0) pattern_cc::set_enabled(!pattern_cc::enabled());
                else open_submenu();
            } else {
                confirm_choice();
            }
        } else {
            if (menu_mode == kMenuMain) menu_mode = kMenuClosed;
            else menu_mode = kMenuMain;
        }
        return 1;
    }
    // Consume every other encoder turn while the menu is open so the stock COM
    // rows underneath do not move.
    return 1;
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

// 8d52ac86, stock COM frame's row-selector call: draws the inline menu while
// open, otherwise runs stock's row selector on the same screen and row.
void sdk_pattern_notes_com_frame(void* screen, opxy::u32 selected) {
    opxy::platform::pattern_notes::com_frame(screen, selected);
}

// 8c0b5c14, stock GUI encoder-turn handler after its prologue: returns 1 when
// the inline menu consumed the turn, 0 to redo stock's P1 load and continue.
opxy::u32 sdk_pattern_notes_encoder_turn(opxy::u32 encoder, const opxy::u32* event) {
    return opxy::platform::pattern_notes::encoder_turn(encoder, event);
}
