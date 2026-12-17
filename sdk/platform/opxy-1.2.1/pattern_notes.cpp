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
// plays the 24 drum sample notes.
//
// The note hooks run on the MIDI task. A launch only queues: stock's paste and
// publish run from the pattern_cc controller update, as they do for a CC, and
// follow the Launch XY settings in user/launchpad.cfg. A mute toggle calls
// stock's mute setter directly, as stock's CC 9 handler does on the same task.
// Keys mode rewrites the channel 1 pad note to its mapped MIDI note and lets
// stock's ordinary live note path play and record it on the selected track; the
// release hook maps the release back to the same note.
//
// On the COM screen (kScreen 13), encoder 4 click opens the Launch XY options
// inline on the stock COM screen's four-row settings renderer. Key 1 / M1 goes
// back or closes. The dark grey encoder scrolls rows and choices; the black
// encoder click selects the row in the white outline box or confirms a choice.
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
void sdk_pattern_notes_encoder_turn(opxy::u32 encoder, const opxy::u32* event)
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
// Mapped MIDI note held by each pad (index row_up * 8 + column), 0 when none.
volatile u8 held[kPads];
const u32 kProject = 0x840a0524;
const u32 kSceneOffset = 0x98, kSceneBytes = 33, kSceneByte = 6, kFlagsOffset = 16;
const u32 kScenes = (0xd7c - kSceneOffset) / kSceneBytes;
// Stock's mute setter (8d5934fc), called from stock's CC 9 handler at 8d58e7d2:
// writes the scene flag (8d585394) and publishes it to the audio side (8d4dc8d2).
// It ignores R0; pass stock's controller object as the handler does.
const u32 kController = 0x860c6adc, kMute = 0x8d5934fc;
// The Brain's manual and resolved scale triples, as live_input_menu reads them.
const u32 kBrainManual = 0x84eb5584, kBrainResolved = 0x860bf520;

// The COM screen's own four-row settings renderer and row selector (8d52a808,
// 8d52a8d4). They draw labels/values into the COM screen's row nodes and move
// its white outline box; stock's frame then draws the screen.
const u32 kComScreen = 13, kSettingsKey = 13, kBackKey = 1, kM1Alt = 6;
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
    const bool follows_brain = byte(kBrainManual) || byte(kBrainManual + 8);
    const u32 source = follows_brain
        ? kBrainResolved + (byte(kBrainResolved) ? 0x0c : byte(kBrainResolved + 8) ? 0x40 : 0x74)
        : kBrainManual + 0x74;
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

void append_text(char* out, u32 size, u32& length, const char* text) {
    if (!text) return;
    for (u32 i = 0; text[i] && length + 1 < size; ++i) out[length++] = text[i];
    out[length] = 0;
}

// A window of up to four choices for the selected row, with the current choice
// in brackets, for example "off 1/32 [1/16] 1/8".
u32 choice_string(u8 mode, char* out, u32 size) {
    if (!size) return 0;
    out[0] = 0;
    const u32 count = choice_count(mode);
    if (!count) return 0;
    u32 start = menu_choice > 1 ? menu_choice - 1 : 0;
    if (start + 4 > count) start = count > 4 ? count - 4 : 0;
    u32 length = 0;
    for (u32 index = start; index < count && index < start + 4; ++index) {
        if (index > start) append_text(out, size, length, " ");
        if (index == menu_choice) append_text(out, size, length, "[");
        append_text(out, size, length, choice_label(mode, index));
        if (index == menu_choice) append_text(out, size, length, "]");
    }
    return length;
}

void draw_menu(void* screen) {
    char values[4][48];
    char choices[64];
    const char* labels[4] = {"launch", "quantize", "root note", "scale"};
    const char* vals[4] = {"", "", "", ""};
    vals[0] = pattern_cc::enabled() ? "on" : "off";
    copy_text(values[1], kQuantLabels[pattern_cc::quantization()], sizeof(values[1]));
    root_value(values[2], sizeof(values[2]));
    scale_value(values[3], sizeof(values[3]));
    vals[1] = values[1];
    vals[2] = values[2];
    vals[3] = values[3];
    if (menu_mode != kMenuMain && menu_mode != kMenuClosed) {
        choice_string(menu_mode, choices, sizeof(choices));
        vals[menu_row] = choices;
    }
    using RowRenderer = void(void*, const char*, const char*, const char*, const char*,
                             const char*, const char*, const char*, const char*);
    stock<RowRenderer>(kRowRenderer)(screen, labels[0], vals[0], labels[1], vals[1],
                                     labels[2], vals[2], labels[3], vals[3]);
    stock<void(void*, u32)>(kRowSelector)(screen, menu_row);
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
    if (current_mode == kModeKeys) {
        if (!velocity) {
            record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
            const u8 mapped = held[pad];
            if (mapped) {
                record[1] = mapped;
                held[pad] = 0;
            }
            return current_track;
        }
        u32 mapped;
        if (drum_track()) {
            if (!drum_cell(column, row_up, mapped)) {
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
        return current_track;
    }
    // Pattern view: silence the pad note.
    record[2] = 0;
    record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
    if (!velocity) {
        // A Keys pad released after switching to Pattern view: restore its
        // mapped note so stock releases the right held note.
        const u8 mapped = held[pad];
        if (mapped) {
            record[1] = mapped;
            held[pad] = 0;
        }
        return current_track;
    }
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
    if (record[0] != 0x80) return stock_channel(record);
    u32 column, row_up;
    if (!grid_cell(record[1], column, row_up)) return stock_channel(record);
    const u32 pad = pad_index(column, row_up);
    const u8 mapped = held[pad];
    if (mapped) {
        record[1] = mapped;
        held[pad] = 0;
    }
    return current_mode == kModeKeys || mapped ? current_track : stock_channel(record);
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

void set_selected_track(u32 value) {
    if (value >= kTracksSelectable) return;
    current_track = static_cast<u8>(value);
    *at<volatile u8>(0x840a0534) = static_cast<u8>(value);
}

u32 key_octave() { return static_cast<u32>(static_cast<i32>(key_octave_value)); }

u32 key_state(u32 column, u32 row_up) {
    if (column >= 8 || row_up >= 8) return 0;
    const u32 pad = pad_index(column, row_up);
    if (drum_track()) {
        u32 note;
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
    if (key == kSettingsKey) {
        if (menu_mode == kMenuClosed) {
            menu_mode = kMenuMain;
            menu_row = 0;
            return;
        }
        if (menu_mode == kMenuMain) {
            if (menu_row == 0) {
                pattern_cc::set_enabled(!pattern_cc::enabled());
            } else {
                menu_mode = menu_row == 1 ? kMenuQuant : menu_row == 2 ? kMenuRoot : kMenuScale;
                menu_choice = static_cast<u8>(choice_value(menu_mode));
            }
        } else {
            if (menu_mode == kMenuQuant) pattern_cc::set_quantization(menu_choice);
            else if (menu_mode == kMenuRoot) pattern_cc::set_root_note(menu_choice);
            else if (menu_mode == kMenuScale) pattern_cc::set_scale(menu_choice);
            menu_mode = kMenuMain;
        }
    } else if (key == kBackKey || key == kM1Alt) {
        if (menu_mode == kMenuMain) menu_mode = kMenuClosed;
        else if (menu_mode != kMenuClosed) menu_mode = kMenuMain;
    }
}

void settings_poll() {}

void encoder_turn(u32 encoder, const u32* event) {
    if (menu_mode == kMenuClosed || word(kScreen) != kComScreen || encoder != 0) return;
    const i32 detents = event ? static_cast<i32>(event[1]) : 0;
    if (!detents) return;
    const i32 direction = detents > 0 ? 1 : -1;
    if (menu_mode == kMenuMain) {
        i32 row = static_cast<i32>(menu_row) + direction;
        if (row < 0) row = 3;
        if (row > 3) row = 0;
        menu_row = static_cast<u8>(row);
        return;
    }
    const u32 count = choice_count(menu_mode);
    i32 choice = static_cast<i32>(menu_choice) + direction;
    if (choice < 0) choice = static_cast<i32>(count) - 1;
    if (choice >= static_cast<i32>(count)) choice = 0;
    menu_choice = static_cast<u8>(choice);
}

void com_frame(void* screen, u32 selected) {
    if (menu_mode != kMenuClosed && word(kScreen) == kComScreen && screen) draw_menu(screen);
    else stock<void(void*, u32)>(kRowSelector)(screen, selected);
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

void sdk_pattern_notes_com_frame(void* screen, opxy::u32 selected) {
    opxy::platform::pattern_notes::com_frame(screen, selected);
}

void sdk_pattern_notes_encoder_turn(opxy::u32 encoder, const opxy::u32* event) {
    opxy::platform::pattern_notes::encoder_turn(encoder, event);
}
