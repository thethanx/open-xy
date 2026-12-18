// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes): a
// Launchpad pad note launches the pattern its grid cell names, through the
// pattern_cc queue and paste, and the note does not reach the instrument. A pad
// just below the track's last pattern creates and launches the next pattern.
// The top arrows select one of two pages of eight patterns (up: 1 to 8, down:
// 9 to 16) and two banks of eight tracks (left: 1 to 8, right: 9 to 16) in
// Pattern view, and Up/Down transpose the selected track's own Keys octave
// (track 3 starts one octave down). The right column (CC 19..89) selects track
// 1 to 8 in Keys mode, the top button (89) being track 1. In Pattern view the
// right column is the track column: the top four buttons show and set the
// active pattern's length to 1 to 4 bars (pulsing the active bar), the fifth
// and sixth are FX I and FX II send buttons that turn every track column into
// a temporary 8-step send fader while held, the seventh is red (tap to mute
// the active pattern's track; hold to turn the grid columns into per-track
// volume faders with a red mute pad on the bottom row), and
// the bottom is purple and saves the current scene. A mute affects the whole
// track, survives pattern changes and shows the whole grid column red. The
// active pattern is the last pattern triggered on the pad, or the current
// pattern of the XY's selected track. Session selects Pattern view, the purple
// Drums button (CC 96) selects Scene mode (64 pads as scenes 1 to 64), Keys
// selects Keys mode (an isomorphic 8x8 note grid), and User selects the pad
// settings mode: the top
// two rows are root-note piano keys (white keys on the second row, black keys
// in one group of five on the top row, Brain at top-right), row 3 selects
// chromatic and the seven scale modes, row 6 selects launch quantization,
// bottom-left toggles Launch XY enable and the bottom pad next to it toggles
// scene order (descending/ascending). A selected setting queues a stock popup.
// On a drum track in Keys mode the bottom-left 6x4 box plays the 24 drum
// sample notes, the top-left 6x2 group triggers the first 12 percussion
// punch-in FX on the punch-in FX track (track 9), and the rightmost column is
// an 8-step volume slider for held drum pads (top +6 dB, fourth pad down 0 dB
// default, bottom off/muted red pad; stock's per-key pad level byte at +0x1d is
// written and published, and a muted live hit is silenced). In chromatic scale
// the keys state marks non-root notes outside stock's brain scale so the
// extension can turn them off. Keys pads report the stock note gate map
// for the selected track, so the extension can light active notes red and
// active drum pads white. User settings pads report new LED state bits for
// piano keys, scales, quantization, Brain and enable.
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
// User settings pad presses only queue a setting action on the MIDI task. The
// extension's update callback calls settings_poll() on the controller path,
// which saves the setting, updates state and shows a stock popup. Turning
// Launch XY off releases held notes, resets page, bank and the per-track Keys
// octaves, and keeps the settings mode visible so the enable pad can turn it on
// again. The stock COM and System menus are not touched.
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
opxy::u32 sdk_pattern_notes_active_pattern() __asm__("sdk_pattern_notes_active_pattern");
opxy::u32 sdk_pattern_notes_held_pattern() __asm__("sdk_pattern_notes_held_pattern");
opxy::u32 sdk_pattern_notes_send_mode() __asm__("sdk_pattern_notes_send_mode");
opxy::u32 sdk_pattern_notes_send_fader(opxy::u32 track)
    __asm__("sdk_pattern_notes_send_fader");
opxy::u32 sdk_pattern_notes_scene_overlay() __asm__("sdk_pattern_notes_scene_overlay");
opxy::u32 sdk_pattern_notes_pattern_bars(opxy::u32 track, opxy::u32 pattern)
    __asm__("sdk_pattern_notes_pattern_bars");
opxy::u32 sdk_pattern_notes_pattern_playing_bar(opxy::u32 track)
    __asm__("sdk_pattern_notes_pattern_playing_bar");
opxy::u32 sdk_pattern_notes_key_state(opxy::u32 column, opxy::u32 row_up)
    __asm__("sdk_pattern_notes_key_state");
void sdk_pattern_notes_key_states(opxy::u32* states) __asm__("sdk_pattern_notes_key_states");
void sdk_pattern_notes_settings_poll(opxy::u32 now_us) __asm__("sdk_pattern_notes_settings_poll");
opxy::u32 sdk_pattern_notes_enabled() __asm__("sdk_pattern_notes_enabled");
opxy::u32 sdk_pattern_notes_brain_start(opxy::u32 track, opxy::u32 note,
                                         const void* flags)
    __asm__("sdk_pattern_notes_brain_start");
opxy::u32 sdk_pattern_notes_brain_remap(opxy::u32 track, opxy::u32 note,
                                         const void* flags)
    __asm__("sdk_pattern_notes_brain_remap");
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
// Per-track Keys octaves; track 3 (index 2) starts one octave down.
volatile i8 key_octaves[kTracksSelectable] = {0, 0, -1, 0, 0, 0, 0, 0};
// Mapped MIDI note held by each pad (index row_up * 8 + column), stored as
// note + 1 so 0 means none and MIDI note 0 is representable, and whether it is
// a punch-in FX note on the punch-in FX track.
volatile u8 held[kPads];
volatile u8 held_punch[kPads];
// A muted drum pad is suppressed rather than sent to stock, but its physical
// press is kept here so the volume slider can still act on it while held.
volatile u8 muted_hold[kPads];
const u8 kNoPad = 0xff;
// Pattern view right-column holds: mute modifier bit, the bar count button
// held now, and whether a pad was used while mute was held (so releasing mute
// does not also tap-toggle the active track).
volatile u8 pattern_modifier;
volatile u8 held_length_bars;
volatile u8 mute_select_used;
// Purple scene save button state: a tap opens the confirm/cancel overlay, and
// holding it opens the 64-scene picker. scene_clock_us is the low 32 bits of
// motion time (microseconds).
volatile u8 scene_save_down, scene_save_hold_started;
volatile u8 scene_confirm_pending, scene_pick_active;
volatile u32 scene_press_us, scene_clock_us, scene_save_project;
const u32 kSceneHoldUs = 500000u;  // 0.5 s hold opens the scene picker
// The last pattern triggered from a pad; active_pattern() falls back to the
// current pattern of stock's selected track when this is unset or stale.
volatile u8 active_pattern_valid, active_pattern_track, active_pattern_index;
volatile u32 active_pattern_project;
// Temporary track-column send fader: mode, project, and the saved live
// parameter words of every track restored when the send button releases.
volatile u8 send_mode_value;
volatile u32 send_project;
volatile i32 send_saved[pattern_cc::kTracks];
// Stock's per-track 128-pitch note gate map (note_activity.cpp): set at
// 8d5b7d54 on every note start, sequenced or live, and cleared at 8d5b7d2c on
// note-off. It is a GUI-side snapshot, not an audio envelope.
const u32 kNoteMap = 0x86bda258u;
// Stock's sounding-note table: 50 32-byte entries at controller + 0x2a08, count
// at + 0x3048, track at entry + 0xc and pitch at + 0xd. Synthetic no-op
// releases must avoid pitches in this table too: an entry can exist while the
// GUI note gate map is clear, and releasing it would cut another live note.
const u32 kNoteController = 0x860c6adcu;
const u32 kNoteTable = kNoteController + 0x2a08, kNoteTableCount = kNoteController + 0x3048;
const u32 kNoteTableEntries = 50, kNoteTableBytes = 32;
bool note_active(u32 track, u32 note) {
    return track < kTracksSelectable && note < 128u &&
           byte(kNoteMap + track * 128u + note) != 0;
}
bool note_in_table(u32 track, u32 note) {
    if (track >= kTracksSelectable || note >= 128u) return false;
    u32 count = word(kNoteTableCount);
    if (count > kNoteTableEntries) count = kNoteTableEntries;
    for (u32 i = 0; i < count; ++i) {
        const u32 entry = kNoteTable + i * kNoteTableBytes;
        if (byte(entry + 0xc) == track && byte(entry + 0xd) == note) return true;
    }
    return false;
}
volatile u8 volume_pad = kNoPad;   // last drum pad pressed, for the slider marker
// Per-pad marker for a press that started no stock note and whose synthetic
// release stock calls straight away. A mask per pad, not one shared marker, so
// overlapping messages cannot clear or consume another pad's suppression.
volatile u8 suppress_pending[kPads];
const u32 kPadLevel = 0x1d;         // stock's signed per-key level byte, whole dB
const u32 kProjectDirty = 0x8d585ee8;
const u32 kPublishPad = 0x8d4d5f18;
// kProject points to the current project data (scenes, patterns). Stock's GUI
// parameter object is separate and fixed at kProjectBase; its live track words
// start at kProjectBase + 0x4080, and 8d5acea8/8d5acf28 take kProjectBase.
const u32 kProject = 0x840a0524, kProjectBase = 0x86bd027c;
const u32 kSceneOffset = 0x98, kSceneBytes = 33, kSceneByte = 6, kFlagsOffset = 16;
const u32 kSceneUsedOffset = 32;
const u32 kScenes = (0xd7c - kSceneOffset) / kSceneBytes;
// Stock's scene select path from its CC 85 handler (8d58e930): change the
// current scene, refresh the scene view/controls, and mark the project dirty.
const u32 kSceneSelect = 0x8d5857ac, kSceneRefresh = 0x8d597ad0;
const u32 kSceneRefreshTracks = 0x8d55adf0, kSceneDirty = 0x8d584284;
// Stock's 58-word track parameter block at project + 0x4080; FX I and FX II
// live sends are words 22 and 23. 8d5acea8 writes only the live word and
// publishes it, while 8d5acf28 would also persist the base value.
const u32 kProjectParameters = kProjectBase + 0x4080, kTrackParameterWords = 58;
const u32 kSetParameterLive = 0x8d5acea8, kSetParameter = 0x8d5acf28;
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

// Stock's popup call (8d549168(text, line, 0, seconds_bits)); line 0 centers
// the text and line 1 puts it at the top. 0x3f000000 is 2.0 seconds in
// binary32 bits.
const u32 kPopup = 0x8d549168, kPopupLine = 0, kPopupSeconds = 0x3f000000u;
const char* const kQuantLabels[pattern_cc::kQuantizationChoices] = {
    "off", "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "pattern"
};
const char* const kRootLabels[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};
const char* const kScaleLabels[pattern_cc::kScaleChoices] = {
    "chromatic", "major", "minor", "brain", "dorian", "phrygian",
    "lydian", "mixolydian", "locrian"
};
// The MIDI task queues settings actions; the controller path applies them and
// shows the popup in settings_poll().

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
    if (pattern_cc::brain()) {
        u32 brain_root = 0, brain_mask = 0, brain_scale = 0;
        if (brain_state(brain_root, brain_mask, brain_scale)) {
            mask = brain_mask;
            return brain_root;
        }
        mask = 0;
        return 0;
    }
    mask = pattern_cc::scale_mask(pattern_cc::scale());
    return pattern_cc::root_note();
}

void append_text(char* out, u32 size, const char* text) {
    u32 n = 0;
    while (n < size && out[n]) ++n;
    if (text) copy_text(out + n, text, n < size ? size - n : 0);
}

void popup_text(char* out, u32 size, const char* prefix, const char* label) {
    copy_text(out, prefix, size);
    if (label) append_text(out, size, label);
}

// The MIDI task queues settings actions and the controller path drains them.
// Each slot packs the action in the high nibble and its value in the low nibble.
enum SettingsAction {
    kActionRoot = 1, kActionScale, kActionBrain, kActionQuant, kActionEnable,
    kActionSceneOrder
};
const u32 kSettingsQueue = 16;
volatile u8 settings_queue[kSettingsQueue];
volatile u8 settings_head, settings_tail;
void queue_action(u8 action, u8 value) {
    const u8 head = settings_head;
    const u8 next = static_cast<u8>((head + 1u) % kSettingsQueue);
    if (next == settings_tail) return;  // full: drop this action
    settings_queue[head] = static_cast<u8>((action << 4) | (value & 0x0fu));
    settings_head = next;
}
void clear_settings_queue() {
    settings_head = settings_tail = 0;
}

void end_send_mode();

void close_scene_save() {
    scene_save_down = 0;
    scene_save_hold_started = 0;
    scene_confirm_pending = 0;
    scene_pick_active = 0;
    scene_save_project = 0;
}
void clear_pattern_controls() {
    pattern_modifier = 0;
    held_length_bars = 0;
    mute_select_used = 0;
    close_scene_save();
    scene_press_us = 0;
}

void reset_launchpad_state() {
    end_send_mode();
    release_held_notes();
    for (u32 i = 0; i < kPads; ++i) {
        muted_hold[i] = 0;
        suppress_pending[i] = 0;
    }
    volume_pad = kNoPad;
    clear_pattern_controls();
    active_pattern_valid = 0;
    active_pattern_track = 0;
    active_pattern_index = 0;
    active_pattern_project = 0;
    current_page = 0;
    current_bank = 0;
    for (u32 i = 0; i < kTracksSelectable; ++i)
        key_octaves[i] = static_cast<i8>(default_key_octave(i));
    const u32 track = byte(0x840a0534);
    if (track < kTracksSelectable) current_track = static_cast<u8>(track);
}

// A User settings pad press (MIDI task): queue the change for settings_poll().
void settings_pad(u32 column, u32 row_up) {
    u32 value = 0;
    if (settings_root_cell(column, row_up, value)) {
        queue_action(kActionRoot, static_cast<u8>(value));
    } else if (settings_brain_cell(column, row_up)) {
        queue_action(kActionBrain, 0);
    } else if (settings_scale_cell(column, row_up, value)) {
        queue_action(kActionScale, static_cast<u8>(value));
    } else if (settings_quant_cell(column, row_up, value)) {
        queue_action(kActionQuant, static_cast<u8>(value));
    } else if (settings_enable_cell(column, row_up)) {
        queue_action(kActionEnable, 0);
    } else if (settings_scene_order_cell(column, row_up)) {
        queue_action(kActionSceneOrder, 0);
    }
}

// User settings pad LEDs: bit 1 marks the selected pad, role bits tell the
// extension how to colour the other pads.
u32 settings_state(u32 role, bool selected) {
    return 1u | role | (selected ? 2u : 0u);
}

u32 settings_key_state(u32 column, u32 row_up) {
    const bool brain = pattern_cc::brain();
    u32 value = 0;
    if (settings_root_cell(column, row_up, value))
        return settings_state(row_up == 6 ? kLedWhiteKey : kLedBlackKey,
                              !brain && pattern_cc::root_note() == value);
    if (settings_brain_cell(column, row_up))
        return settings_state(kLedBrain, brain);
    if (settings_scale_cell(column, row_up, value))
        return settings_state(kLedScale, !brain && pattern_cc::scale() == value);
    if (settings_quant_cell(column, row_up, value))
        return settings_state(kLedQuant, pattern_cc::quantization() == value);
    if (settings_enable_cell(column, row_up))
        return settings_state(kLedEnable, pattern_cc::enabled());
    if (settings_scene_order_cell(column, row_up))
        return settings_state(kLedSceneOrder, pattern_cc::scene_order() != 0);
    return 0;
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
bool loaded_project(u32& project) {
    project = word(kProject);
    return project && !word(kProject + 4);
}
bool scene_live(u32 project, u32& live) {
    const u32 scene = byte(project + kSceneByte);
    if (scene >= kScenes) return false;
    live = project + kSceneOffset + scene * kSceneBytes;
    return true;
}
void set_active_pattern(u32 track, u32 pattern) {
    if (track >= pattern_cc::kTracks || pattern >= pattern_cc::kPatterns) return;
    active_pattern_track = static_cast<u8>(track);
    active_pattern_index = static_cast<u8>(pattern);
    active_pattern_project = word(kProject);
    active_pattern_valid = 1;
}
u32 active_pattern_value() {
    u32 project;
    if (!loaded_project(project)) return 0;
    if (active_pattern_valid && active_pattern_project == project &&
        active_pattern_track < pattern_cc::kTracks) {
        const u32 track = active_pattern_track;
        if (active_pattern_index < pattern_cc::pattern_count(track))
            return track * 16u + active_pattern_index + 1u;
    }
    u32 live;
    if (!scene_live(project, live)) return 0;
    const u32 track = byte(0x840a0534);
    if (track >= pattern_cc::kTracks) return 0;
    const u32 pattern = byte(live + track);
    if (pattern >= pattern_cc::kPatterns || pattern >= pattern_cc::pattern_count(track))
        return 0;
    return track * 16u + pattern + 1u;
}
void toggle_track_mute(u32 track) {
    u32 project;
    if (!loaded_project(project) || track >= pattern_cc::kTracks) return;
    u32 live;
    if (!scene_live(project, live)) return;
    const u32 flags = byte(live + kFlagsOffset + track);
    stock<void(u32, u32, u32)>(kMute)(kController, track, mute_after(flags));
}
// A scene slot is used once stock's scene-used byte (+0x20) is set.
bool scene_used(u32 project, u32 scene) {
    return scene < kScenes &&
           byte(project + kSceneOffset + scene * kSceneBytes + kSceneUsedOffset) != 0;
}
// Save the current live scene record (patterns and mutes) into one scene slot.
bool save_scene_slot(u32 project, u32 target) {
    const u32 current = byte(project + kSceneByte);
    if (current >= kScenes || target >= kSceneUiScenes) return false;
    const u32 source = project + kSceneOffset + current * kSceneBytes;
    const u32 dest = project + kSceneOffset + target * kSceneBytes;
    for (u32 i = 0; i < kSceneBytes; ++i) *at<u8>(dest + i) = byte(source + i);
    *at<u8>(dest + kSceneUsedOffset) = 1;
    stock<void()>(kProjectDirty)();
    return true;
}
// Save to the lowest scene slot in 1..64 that is not used and not current.
bool save_scene_lowest(u32 project) {
    const u32 current = byte(project + kSceneByte);
    for (u32 scene = 0; scene < kSceneUiScenes; ++scene) {
        if (scene == current || scene_used(project, scene)) continue;
        return save_scene_slot(project, scene);
    }
    return false;
}
void select_scene(u32 scene) {
    u32 project;
    if (!loaded_project(project) || scene >= kSceneUiScenes) return;
    stock<void(u32, u32)>(kSceneSelect)(scene, 0);
    stock<void(u32, u32, u32)>(kSceneRefresh)(kController, scene, 0);
    stock<void()>(kSceneRefreshTracks)();
    stock<void()>(kSceneDirty)();
}
u32 scene_for_pad_current(u32 column, u32 row_up) {
    u32 scene = 0xffffffffu;
    if (!scene_for_pad(column, row_up, pattern_cc::scene_order(), scene)) return 0xffffffffu;
    return scene;
}
u32 scene_pad_state_for(u32 project, u32 order, u32 current, u32 column, u32 row_up) {
    u32 scene = 0;
    if (column >= 8 || row_up >= 8 || !scene_for_pad(column, row_up, order, scene) ||
        scene >= kSceneUiScenes) return 0;
    u32 state = 1u;
    if (scene == current) state |= kLedSceneCurrent;
    if (scene_used(project, scene)) state |= kLedSceneUsed;
    return state;
}
u32 scene_pad_state(u32 column, u32 row_up) {
    u32 project;
    if (!loaded_project(project) || column >= 8 || row_up >= 8) return 0;
    return scene_pad_state_for(project, pattern_cc::scene_order(),
                               byte(project + kSceneByte), column, row_up);
}
u32 scene_overlay_value() {
    if (!pattern_cc::enabled() || current_mode != kModePatterns) return kSceneOverlayNone;
    if (scene_pick_active) return kSceneOverlayPicker;
    if (scene_confirm_pending) return kSceneOverlayConfirm;
    return kSceneOverlayNone;
}
void scene_save_press() {
    if (scene_save_down) return;
    u32 project;
    if (!loaded_project(project)) return;
    scene_save_down = 1;
    scene_save_hold_started = 0;
    scene_confirm_pending = 1;
    scene_pick_active = 0;
    scene_press_us = scene_clock_us;
    scene_save_project = project;
}
void confirm_or_cancel_scene_save(u32 project, u32 column, u32 row_up) {
    if (scene_confirm_pad(column, row_up)) save_scene_lowest(project);
    else if (!scene_cancel_pad(column, row_up)) return;
    close_scene_save();
}
void scene_save_release() {
    if (!scene_save_down) return;
    scene_save_down = 0;
    if (scene_save_hold_started) {
        scene_save_hold_started = 0;
        scene_pick_active = 0;
        scene_save_project = 0;
    }
}
void scene_save_button(u32 value) {
    if (value) scene_save_press();
    else scene_save_release();
}
u32 send_parameter_index() {
    return send_mode_value == kPatternSendModeFx1 ? kPatternSend1Param : kPatternSend2Param;
}
void set_send_live(u32 track, u32 index, i32 value) {
    stock<u32(u32, u32, u32, i32)>(kSetParameterLive)(
        kProjectBase, track, index, value);
}
void end_send_mode() {
    if (!send_mode_value) return;
    const u32 mode = send_mode_value;
    const u32 project = send_project;
    u32 current;
    if (loaded_project(current) && current == project) {
        const u32 index = mode == kPatternSendModeFx1 ? kPatternSend1Param : kPatternSend2Param;
        for (u32 track = 0; track < pattern_cc::kTracks; ++track)
            set_send_live(track, index, send_saved[track]);
    }
    send_mode_value = kPatternSendModeOff;
    send_project = 0;
}
void begin_send_mode(u32 mode) {
    u32 project;
    if (!loaded_project(project)) return;
    if (send_mode_value == mode) return;
    end_send_mode();
    const u32 index = mode == kPatternSendModeFx1 ? kPatternSend1Param : kPatternSend2Param;
    for (u32 track = 0; track < pattern_cc::kTracks; ++track)
        send_saved[track] = *at<const volatile i32>(
            kProjectParameters + (track * kTrackParameterWords + index) * 4u);
    send_project = project;
    send_mode_value = static_cast<u8>(mode);
}
void handle_send_button(u32 number, u32 value) {
    u32 mode = 0;
    if (!pattern_send_button_cc(number, mode)) return;
    if (value) {
        if (send_mode_value != mode) begin_send_mode(mode);
    } else if (send_mode_value == mode) {
        end_send_mode();
    }
}
void apply_send_fader(u32 track, u32 row) {
    if (!send_mode_value) return;
    u32 project;
    if (!loaded_project(project) || project != send_project) {
        send_mode_value = kPatternSendModeOff;
        send_project = 0;
        return;
    }
    if (track >= pattern_cc::kTracks) return;
    set_send_live(track, send_parameter_index(), pattern_send_level_word(row));
}
u32 send_fader_value(u32 track) {
    if (!send_mode_value || track >= pattern_cc::kTracks) return 0xffffffffu;
    u32 project;
    if (!loaded_project(project) || project != send_project) return 0xffffffffu;
    const u32 index = send_parameter_index();
    const i32 value = *at<const volatile i32>(
        kProjectParameters + (track * kTrackParameterWords + index) * 4u);
    return pattern_send_fader_row(value < 0 ? 0u : static_cast<u32>(value));
}
// While mute is held, the same track columns set and show track volume through
// stock's persistent track parameter setter on index 41 (Q31 gain, as stock's
// CC 7 handler does). The bottom row (row_up 0) is handled as mute, not volume.
void apply_volume_fader(u32 track, u32 row_up) {
    if (row_up <= kPatternVolumeRowMute || row_up >= kPatternVolumeLevels ||
        track >= pattern_cc::kTracks) return;
    u32 project;
    if (!loaded_project(project)) return;
    const i32 value = pattern_volume_level_word(row_up);
    stock<void(u32, u32, u32, i32)>(kSetParameter)(
        kProjectBase, track, kPatternVolumeParam, value);
}
u32 volume_fader_value(u32 track) {
    if (track >= pattern_cc::kTracks) return 0xffffffffu;
    u32 project;
    if (!loaded_project(project)) return 0xffffffffu;
    const i32 value = *at<const volatile i32>(
        kProjectParameters +
        (track * kTrackParameterWords + kPatternVolumeParam) * 4u);
    return pattern_volume_fader_row(value < 0 ? 0u : static_cast<u32>(value));
}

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
        if (note_in_table(current_track, note)) continue;
        if (held_pitch_elsewhere(kPads, current_track, note)) continue;
        return note;
    }
    // Every pitch is active or held. Stay inside 0..127: 0xff would make
    // stock's gate-map clear touch the next track's byte.
    return 127u;
}
void suppress_release(u8* record) {
    record[1] = static_cast<u8>(safe_release_pitch());
    record[0x11] = static_cast<u8>(record[0x11] | 1u);
}
u32 suppress_note_on(u8* record, u32 pad) {
    // Velocity 0 sends stock down its release path; note_off recognises the
    // pad's pending marker and turns that synthetic release into a no-op.
    suppress_pending[pad] = 1;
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
    // Launch XY off: MIDI behaves as stock, except User settings mode stays
    // reachable so Launch XY can be turned on again.
    if (!record) return stock_channel(record);
    if (!pattern_cc::enabled() && current_mode != kModeSettings) return stock_channel(record);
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
        if (suppress_pending[pad]) suppress_pending[pad] = 0;
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        return current_track;
    }
    if (current_mode == kModeSettings) {
        settings_pad(column, row_up);
        return suppress_note_on(record, pad);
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
            mapped = key_note_mask(column, row_up, root, mask,
                                   static_cast<i32>(key_octaves[current_track]));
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
    if (current_mode == kModeScenes) {
        record[2] = 0;
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        u32 project;
        if (!loaded_project(project)) return current_track;
        const u32 scene = scene_for_pad_current(column, row_up);
        if (scene < kSceneUiScenes) select_scene(scene);
        return current_track;
    }
    // Pattern view: silence the pad note.
    record[2] = 0;
    record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
    u32 project;
    if (!loaded_project(project)) return current_track;
    if (scene_pick_active) {
        const u32 scene = scene_for_pad_current(column, row_up);
        if (scene < kSceneUiScenes) save_scene_slot(project, scene);
        return current_track;
    }
    if (scene_confirm_pending) {
        confirm_or_cancel_scene_save(project, column, row_up);
        return current_track;
    }
    if (pattern_modifier & kPatternModifierMute) {
        mute_select_used = 1;
        if (current_bank < kTrackBanks) {
            const u32 track = current_bank * 8u + column;
            if (row_up == kPatternVolumeRowMute) toggle_track_mute(track);
            else apply_volume_fader(track, row_up);
        }
        return current_track;
    }
    if (send_mode_value) {
        if (current_bank < kTrackBanks) apply_send_fader(current_bank * 8u + column, row_up);
        return current_track;
    }
    u32 track = 0, pattern = 0;
    if (!request_for_bank(record[1], current_page, current_bank, track, pattern))
        return current_track;
    const u32 count = pattern_cc::pattern_count(track);
    if (pattern > count) return current_track;  // a pattern the track does not hold: ignore
    if (pattern == count) {       // the dim white create pad below the last pattern
        pattern_cc::queue_create(track);
        set_active_pattern(track, pattern);
        return current_track;
    }
    set_active_pattern(track, pattern);
    if (held_length_bars) {
        pattern_cc::queue_length(track, pattern, held_length_bars);
        return current_track;
    }
    pattern_cc::control_change(pattern_cc::kFirstCc + track, pattern + 1);
    return current_track;
}

u32 note_off(u8* record) {
    if (!record) return stock_channel(record);
    if (!pattern_cc::enabled() && current_mode != kModeSettings) return stock_channel(record);
    // Launchpad sends releases as note-on status 0x90 with velocity 0, and
    // stock's note-on handler passes that same record to the release handler.
    const bool release = record[0] == 0x80 || (record[0] == 0x90 && record[2] == 0);
    if (!release) return stock_channel(record);
    if (releasing_held) return releasing_track;
    u32 column, row_up;
    if (!grid_cell(record[1], column, row_up)) return stock_channel(record);
    const u32 pad = pad_index(column, row_up);
    if (suppress_pending[pad]) {
        // Synthetic release of a press that started no stock note.
        suppress_pending[pad] = 0;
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
    if (value >= kModes || value == current_mode) return;
    end_send_mode();
    release_held_notes();
    clear_pattern_controls();
    current_mode = static_cast<u8>(value);
    clear_settings_queue();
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
        for (u32 i = 0; i < kPads; ++i) {
            muted_hold[i] = 0;
            suppress_pending[i] = 0;
        }
        volume_pad = kNoPad;
    }
    current_track = static_cast<u8>(value);
    *at<volatile u8>(0x840a0534) = static_cast<u8>(value);
}

u32 active_pattern() { return active_pattern_value(); }

// Compatibility alias: early extensions asked for the held pattern. The
// active pattern is now always available without holding a pad.
u32 held_pattern() { return active_pattern_value(); }

u32 pattern_bars(u32 track, u32 pattern) {
    return pattern_cc::pattern_bars(track, pattern);
}
u32 pattern_playing_bar(u32 track) {
    return pattern_cc::pattern_playing_bar(track);
}
u32 send_mode() {
    if (pattern_modifier & kPatternModifierMute) return kPatternSendModeVolume;
    return send_mode_value;
}
u32 send_fader(u32 track) {
    if (pattern_modifier & kPatternModifierMute) return volume_fader_value(track);
    return send_fader_value(track);
}

u32 key_octave() {
    if (current_track >= kTracksSelectable) return 0;
    return static_cast<u32>(static_cast<i32>(key_octaves[current_track]));
}

namespace {
struct KeyFrame {
    bool drum;
    u32 track;
    i32 octave;
    u32 root, mask, muted_mask;
    bool has_volume;
    i32 volume_db;
    bool chromatic;
    bool brain_valid;
    u32 brain_root, brain_mask;
};
void prepare_key_frame(KeyFrame& frame) {
    frame.track = current_track;
    frame.drum = drum_track();
    frame.octave = current_track < kTracksSelectable
        ? static_cast<i32>(key_octaves[current_track]) : default_key_octave(frame.track);
    frame.root = frame.mask = frame.muted_mask = 0;
    frame.has_volume = false;
    frame.volume_db = 0;
    frame.chromatic = false;
    frame.brain_valid = false;
    frame.brain_root = frame.brain_mask = 0;
    if (!frame.drum) {
        frame.root = resolved_root(frame.mask);
        frame.chromatic = !pattern_cc::brain() &&
            pattern_cc::scale() == pattern_cc::kScaleChromatic;
        if (frame.chromatic) {
            u32 mode = 0;
            frame.brain_valid = brain_state(frame.brain_root, frame.brain_mask, mode);
        }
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
    const bool root = note % 12u == frame.root;
    if (root) state |= 2u;
    if (held[pad]) state |= 4u;
    if (note_active(frame.track, note)) state |= 256u;
    if (frame.chromatic && !root && frame.brain_valid &&
        !pitch_in_mask(note, frame.brain_root, frame.brain_mask))
        state |= kLedOutOfScale;
    return state;
}
}

u32 key_state(u32 column, u32 row_up) {
    if (current_mode == kModeScenes ||
        (current_mode == kModePatterns && scene_pick_active))
        return scene_pad_state(column, row_up);
    if (current_mode == kModeSettings) return settings_key_state(column, row_up);
    KeyFrame frame;
    prepare_key_frame(frame);
    return key_state_for(frame, column, row_up);
}

void key_states(u32* states) {
    if (!states) return;
    if (current_mode == kModeScenes ||
        (current_mode == kModePatterns && scene_pick_active)) {
        u32 project;
        if (!loaded_project(project)) {
            for (u32 i = 0; i < kPads; ++i) states[i] = 0;
            return;
        }
        const u32 order = pattern_cc::scene_order();
        const u32 current = byte(project + kSceneByte);
        for (u32 row_up = 0; row_up < 8; ++row_up)
            for (u32 column = 0; column < 8; ++column)
                states[row_up * 8u + column] =
                    scene_pad_state_for(project, order, current, column, row_up);
        return;
    }
    if (current_mode == kModeSettings) {
        for (u32 row_up = 0; row_up < 8; ++row_up)
            for (u32 column = 0; column < 8; ++column)
                states[row_up * 8u + column] = settings_key_state(column, row_up);
        return;
    }
    KeyFrame frame;
    prepare_key_frame(frame);
    for (u32 row_up = 0; row_up < 8; ++row_up)
        for (u32 column = 0; column < 8; ++column)
            states[row_up * 8u + column] = key_state_for(frame, column, row_up);
}

void settings_poll(u32 now_us) {
    scene_clock_us = now_us;
    if (scene_save_down || scene_confirm_pending || scene_pick_active) {
        u32 project;
        if (!loaded_project(project) || project != scene_save_project) {
            close_scene_save();
        } else if (scene_save_down && !scene_save_hold_started && now_us) {
            if (!scene_press_us) scene_press_us = now_us;
            const u32 elapsed = now_us - scene_press_us;
            if (elapsed >= kSceneHoldUs && elapsed < 0x80000000u) {
                scene_save_hold_started = 1;
                scene_confirm_pending = 0;
                scene_pick_active = 1;
            }
        }
    }
    pattern_cc::ensure_settings();
    if (current_mode != kModeSettings) {
        clear_settings_queue();
        return;
    }
    char text[48] = {};
    bool have_popup = false;
    for (u32 count = 0; count < kSettingsQueue; ++count) {
        if (current_mode != kModeSettings) {
            clear_settings_queue();
            return;
        }
        const u8 tail = settings_tail;
        if (tail == settings_head) break;
        const u8 packed = settings_queue[tail];
        settings_tail = static_cast<u8>((tail + 1u) % kSettingsQueue);
        const u8 action = packed >> 4;
        const u8 value = packed & 0x0fu;
        switch (action) {
            case kActionRoot:
                pattern_cc::set_root_note(value);
                popup_text(text, sizeof(text), "root note: ",
                           value < 12 ? kRootLabels[value] : nullptr);
                break;
            case kActionScale:
                pattern_cc::set_scale(value);
                popup_text(text, sizeof(text), "scale: ",
                           value < pattern_cc::kScaleChoices ? kScaleLabels[value] : nullptr);
                break;
            case kActionBrain:
                pattern_cc::set_brain(true);
                copy_text(text, "key/scale: brain", sizeof(text));
                break;
            case kActionQuant:
                pattern_cc::set_quantization(value);
                popup_text(text, sizeof(text), "launch quantization: ",
                           value < pattern_cc::kQuantizationChoices ? kQuantLabels[value] : nullptr);
                break;
            case kActionEnable: {
                const bool was = pattern_cc::enabled();
                pattern_cc::set_enabled(!was);
                if (was && !pattern_cc::enabled()) reset_launchpad_state();
                copy_text(text, pattern_cc::enabled() ? "launch XY: on" : "launch XY: off", sizeof(text));
                break;
            }
            case kActionSceneOrder: {
                const u32 next = pattern_cc::scene_order() ? 0u : 1u;
                pattern_cc::set_scene_order(next);
                copy_text(text, next ? "scenes: ascending" : "scenes: descending", sizeof(text));
                break;
            }
            default:
                continue;
        }
        have_popup = true;
    }
    if (have_popup)
        stock<void(const char*, u32, u32, u32)>(kPopup)(text, kPopupLine, 0, kPopupSeconds);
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
// the record pointer is in R0. Launch XY consumes the mode buttons, arrows and
// right-column CCs so they do not also reach stock's parameter path. Other CCs
// pass through unchanged, including pattern_cc's CC 108 to 123.
void sdk_pattern_notes_control_change_hook(opxy::u8* record) {
    using namespace opxy::platform::pattern_notes;
    bool consumed = false;
    if (record && record[0] == 0xb0) {
        const opxy::u32 number = record[1], value = record[2];
        const bool enabled = opxy::platform::pattern_cc::enabled();
        if (!enabled) {
            if (number == kUser) {
                consumed = true;
                if (value && current_mode != kModeSettings) set_mode(kModeSettings);
            }
        } else {
            consumed = launchpad_cc(number);
            if (value) {
                const opxy::u32 selected = mode_after(number, value, current_mode);
                if (selected != current_mode) {
                    set_mode(selected);
                } else if (current_mode == kModeKeys) {
                    opxy::u32 track = 0;
                    if (track_for_cc(number, value, track)) {
                        set_selected_track(track);
                    } else if (current_track < kTracksSelectable) {
                        key_octaves[current_track] = static_cast<opxy::i8>(
                            octave_after(number, value, key_octaves[current_track]));
                    }
                } else if (current_mode == kModePatterns) {
                    current_bank = static_cast<opxy::u8>(bank_after(number, value, current_bank));
                    set_page(page_after(number, value, current_page));
                }
            }
            if (current_mode == kModePatterns) {
                if (number == kPatternMuteCc) {
                    if (value) {
                        if (!(pattern_modifier & kPatternModifierMute)) {
                            pattern_modifier |= kPatternModifierMute;
                            mute_select_used = 0;
                        }
                    } else if (pattern_modifier & kPatternModifierMute) {
                        pattern_modifier &= static_cast<opxy::u8>(~kPatternModifierMute);
                        if (!mute_select_used) {
                            const opxy::u32 active = opxy::platform::pattern_notes::active_pattern();
                            if (active) opxy::platform::pattern_notes::toggle_track_mute((active - 1u) / 16u);
                        }
                        mute_select_used = 0;
                    }
                } else if (number == kPatternSend1Cc || number == kPatternSend2Cc) {
                    opxy::platform::pattern_notes::handle_send_button(number, value);
                } else if (number == kSceneSaveCc) {
                    opxy::platform::pattern_notes::scene_save_button(value);
                } else {
                    opxy::u32 bars = 0;
                    if (pattern_length_bar(number, bars)) {
                        if (value) {
                            if (held_length_bars != bars) {
                                held_length_bars = static_cast<opxy::u8>(bars);
                                const opxy::u32 active =
                                    opxy::platform::pattern_notes::active_pattern();
                                if (active) {
                                    const opxy::u32 index = active - 1u;
                                    opxy::platform::pattern_cc::queue_length(
                                        index / 16u, index % 16u, bars);
                                }
                            }
                        } else if (held_length_bars == bars) {
                            held_length_bars = 0;
                        }
                    }
                }
            }
        }
    }
    if (!consumed) opxy::platform::stock<void(const void*)>(0x8d58e708)(record);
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

opxy::u32 sdk_pattern_notes_active_pattern() {
    return opxy::platform::pattern_notes::active_pattern();
}

opxy::u32 sdk_pattern_notes_held_pattern() {
    return opxy::platform::pattern_notes::held_pattern();
}

opxy::u32 sdk_pattern_notes_send_mode() {
    return opxy::platform::pattern_notes::send_mode();
}

opxy::u32 sdk_pattern_notes_send_fader(opxy::u32 track) {
    return opxy::platform::pattern_notes::send_fader(track);
}

opxy::u32 sdk_pattern_notes_scene_overlay() {
    return opxy::platform::pattern_notes::scene_overlay_value();
}

opxy::u32 sdk_pattern_notes_pattern_bars(opxy::u32 track, opxy::u32 pattern) {
    return opxy::platform::pattern_notes::pattern_bars(track, pattern);
}

opxy::u32 sdk_pattern_notes_pattern_playing_bar(opxy::u32 track) {
    return opxy::platform::pattern_notes::pattern_playing_bar(track);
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

void sdk_pattern_notes_settings_poll(opxy::u32 now_us) {
    opxy::platform::pattern_notes::settings_poll(now_us);
}
