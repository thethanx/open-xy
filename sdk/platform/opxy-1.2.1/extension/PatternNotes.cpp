// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes):
// a Launchpad note launches the pattern its grid cell names through the
// pattern_cc queue, or plays the mapped note in Keys mode. Pattern view:
// arrows select page (1..8, 9..16) and track bank (1..8, 9..16); the top four
// track-column buttons arm a pattern length target and confirm it on a second
// tap, the next two hold FX I/II send faders, the seventh holds the amber
// mixer for volume faders and bottom-row mutes, and the red bottom Shift
// pad selects bars 5 to 8 at the arming tap. A tap on the mixer changes no mute. Scene mode
// selects scenes; only used scenes are lit. Holding Scene 0.4 s shows used
// scenes red and pulsing for deletion. Keys mode maps an isomorphic note grid,
// with drum box, punch-in FX and column 8 controls on drum tracks. User mode sets
// root, scale, Brain, launch quantization, new pattern length, scene launch
// quantization and scene order. On an instrument track Keys mode always starts
// on the keys page (hybrid 6x6 grid); pressing Keys again switches to expanded
// view. Note hooks run on the MIDI task; launches queue for the
// pattern_cc controller update and settings pad presses queue for
// settings_poll(). Stock COM/System menus are not touched. A mute affects the
// whole track, survives pattern changes and shows the whole grid column red.
#include "PatternNotes.hpp"
#include "PatternCc.hpp"
#include "NoteContainer.hpp"
#include "Stock.hpp"
#include "StockSample.hpp"
#include "MachineRecord.hpp"
#include <opxy/detail/LooperMirror.hpp>

// The hooks and helpers the assembly stubs and the Launchpad extension call
// (pattern_notes_hooks.s, pattern_notes.cpp).
extern "C" {
opxy::u32 sdk_pattern_notes_note_on(opxy::u8* record) __asm__("sdk_pattern_notes_note_on");
opxy::u32 sdk_pattern_notes_note_off(opxy::u8* record) __asm__("sdk_pattern_notes_note_off");
void sdk_pattern_notes_control_change_hook(opxy::u8* record)
    __asm__("sdk_pattern_notes_control_change_hook");
void sdk_pattern_notes_midi_in(opxy::u8* record) __asm__("sdk_pattern_notes_midi_in");
void sdk_pattern_notes_usb_midi(opxy::u8* request) __asm__("sdk_pattern_notes_usb_midi");
opxy::u32 sdk_pattern_notes_page() __asm__("sdk_pattern_notes_page");
void sdk_pattern_notes_set_page(opxy::u32 value) __asm__("sdk_pattern_notes_set_page");
opxy::u32 sdk_pattern_notes_track_bank() __asm__("sdk_pattern_notes_track_bank");
void sdk_pattern_notes_set_track_bank(opxy::u32 value)
    __asm__("sdk_pattern_notes_set_track_bank");
opxy::u32 sdk_pattern_notes_mode() __asm__("sdk_pattern_notes_mode");
void sdk_pattern_notes_set_mode(opxy::u32 value) __asm__("sdk_pattern_notes_set_mode");
opxy::u32 sdk_pattern_notes_keys_loopview() __asm__("sdk_pattern_notes_keys_loopview");
opxy::u32 sdk_pattern_notes_keys_corner() __asm__("sdk_pattern_notes_keys_corner");
opxy::u32 sdk_pattern_notes_keys_column8() __asm__("sdk_pattern_notes_keys_column8");
opxy::u32 sdk_pattern_notes_keys_column8_fader()
    __asm__("sdk_pattern_notes_keys_column8_fader");
opxy::u32 sdk_pattern_notes_pattern_create_shift()
    __asm__("sdk_pattern_notes_pattern_create_shift");
opxy::u32 sdk_pattern_notes_selected_track() __asm__("sdk_pattern_notes_selected_track");
opxy::u32 sdk_pattern_notes_keys_track() __asm__("sdk_pattern_notes_keys_track");
opxy::u32 sdk_pattern_notes_keys_recording() __asm__("sdk_pattern_notes_keys_recording");
opxy::u32 sdk_pattern_notes_active_pattern() __asm__("sdk_pattern_notes_active_pattern");
opxy::u32 sdk_pattern_notes_held_pattern() __asm__("sdk_pattern_notes_held_pattern");
opxy::u32 sdk_pattern_notes_send_mode() __asm__("sdk_pattern_notes_send_mode");
opxy::u32 sdk_pattern_notes_send_fader(opxy::u32 track)
    __asm__("sdk_pattern_notes_send_fader");
opxy::u32 sdk_pattern_notes_pattern_bars(opxy::u32 track, opxy::u32 pattern)
    __asm__("sdk_pattern_notes_pattern_bars");
opxy::u32 sdk_pattern_notes_pattern_playing_bar(opxy::u32 track)
    __asm__("sdk_pattern_notes_pattern_playing_bar");
opxy::u32 sdk_pattern_notes_key_state(opxy::u32 column, opxy::u32 row_up)
    __asm__("sdk_pattern_notes_key_state");
void sdk_pattern_notes_key_states(opxy::u32* states) __asm__("sdk_pattern_notes_key_states");
void sdk_pattern_notes_settings_poll(opxy::u32 now_us) __asm__("sdk_pattern_notes_settings_poll");
opxy::u32 sdk_pattern_notes_enabled() __asm__("sdk_pattern_notes_enabled");
opxy::u32 sdk_pattern_notes_pattern_delete_view()
    __asm__("sdk_pattern_notes_pattern_delete_view");
opxy::u32 sdk_pattern_notes_pattern_delete_hold()
    __asm__("sdk_pattern_notes_pattern_delete_hold");
opxy::u32 sdk_pattern_notes_pattern_length_hold()
    __asm__("sdk_pattern_notes_pattern_length_hold");
void sdk_pattern_notes_reset() __asm__("sdk_pattern_notes_reset");
opxy::u32 sdk_pattern_notes_brain_start(opxy::u32 track, opxy::u32 note,
                                         const void* flags)
    __asm__("sdk_pattern_notes_brain_start");
opxy::u32 sdk_pattern_notes_brain_remap(opxy::u32 track, opxy::u32 note,
                                         const void* flags)
    __asm__("sdk_pattern_notes_brain_remap");
// Looper side command entry (live_input_menu.cpp) when the build links the
// live_input service; kit_absent (startup.cpp) otherwise.
bool sdk_live_input_side(opxy::u32 payload) __asm__("sdk_live_input_side");
int kit_absent() __asm__("kit_absent");
}

namespace opxy { namespace platform { namespace pattern_notes {
void release_held_notes();
void set_selected_track(u32 value);
void sync_keys_track();
namespace {
void set_stored_parameter(u32 track, u32 index, i32 value);
// Written by the MIDI task on a button press and by the extension at connect;
// one byte each, so a read never sees a half-written value.
volatile u8 current_page;
volatile u8 current_bank;
volatile u8 current_mode;
volatile u8 current_track;
// Keys mode on an instrument track: 1 shows the keys page layout (6x6 grid,
// pitch bend pads, Clear pads, and arpeggiator and filter top-corner pages); 0
// is the expanded view (8x8 grid only). Keys mode always enters with 1; a
// second Keys press toggles it. Cleared when Keys mode is left or reset.
volatile u8 keys_page_layout;
// Keys column 8 view in drum/keys page Keys mode (kKeysColumn8*). Reset when
// the layout or selected track changes and when Keys mode is left.
volatile u8 keys_column8_page;
// Keys top-corner page in drum/keys page Keys mode (kKeysCornerArp or
// kKeysCornerFilter). Left and Right arrows switch it; it resets to the
// arpeggiator page on mode, track or layout changes. keys_filter_target is
// 0..3 for Frequency, Resonance, Envelope, Key.
volatile u8 keys_corner_page;
volatile u8 keys_filter_target;
// Velocity column 8 view row 0 to 7 for notes sent to the Launchpad Keys
// track in Keys mode. Defaults to row 7 (velocity 127). A drum track keeps its
// own row so the velocity modifier pads can raise and lower the default hit.
volatile u8 keys_velocity_level = kKeysVelocityDefaultRow;
volatile u8 drum_velocity_level = kDrumVelocityDefaultRow;
// Custom scale edit: holding the custom scale pad shows the 12-note settings
// keyboard and lets note pads toggle pitch classes off and on.
volatile u8 custom_edit_held;
// Performance send previews: each track column saves both live FX sends when
// its first top-row pad is pressed and restores them when the last held pad on
// that track is released.
struct PerfSendHold {
    u8 count;
    u32 project, generation;
    i32 saved1, saved2;
};
volatile PerfSendHold perf_send_hold[8];
volatile u8 perf_send_pad[kPads];
// Drum page modifiers: holding the Shift pad and tapping a drum pad turns its
// level byte down to muted (-30 dB), and tapping it again restores the saved
// level. Two green velocity pads in column 7 raise or lower a drum hit by
// kDrumVelocityStep (48) from the drum velocity level.
volatile u8 drum_velocity_up, drum_velocity_down;
volatile i8 drum_mute_saved[kKeysTracks][kDrumNotes];
volatile u32 drum_mute_saved_mask[kKeysTracks];
volatile u32 drum_mute_project, drum_mute_generation;
// Keys Clear notes/Clear parameters pads: the pad and action tracked for the
// 0.4 s hold, and whether the hold is armed (the pad pulses until a second tap
// of the same pad applies it or a tap of the other Clear pad cancels it).
volatile u8 clear_hold_pad = 0xff, clear_hold_which, clear_hold_armed;
volatile u32 clear_hold_press_us, clear_hold_project, clear_hold_generation;
// Keys undo pad: long press 0.4 s and release to apply stock's single-track
// undo. The pad pulses when the hold is armed.
volatile u8 undo_hold_pad = 0xff, undo_hold_armed, undo_hold_track;
volatile u32 undo_hold_press_us, undo_hold_project, undo_hold_generation;
// Per-track Keys octaves; track 3 (index 2) starts one octave down.
volatile i8 key_octaves[kKeysTracks] = {0, 0, -1, 0, 0, 0, 0, 0};
// Mapped MIDI note held by each pad (index row_up * 8 + column), stored as
// note + 1 so 0 means none and MIDI note 0 is representable, and the fixed
// track it plays on. kCurrentTrackPad means the selected track; Performance
// pads store the punch-in FX track or the tape track.
volatile u8 held[kPads];
volatile u8 held_track[kPads];
// 1 when this pad's press started a stock note, 0 when its note-on was
// suppressed. A suppressed duplicate must not keep the note alive when the
// pad that started the note releases.
volatile u8 held_owner[kPads];
const u8 kCurrentTrackPad = 0xff;
u32 held_track_for(u32 pad) {
    const u8 track = held_track[pad];
    return track == kCurrentTrackPad ? current_track : track;
}
const u8 kNoPad = 0xff;
// Right-column pattern length target armed by the first tap on a bar button:
// length_pending_bars is 1..4, length_pending_high selects bars 5..8 (Shift
// was held at that first tap), and length_pending_active is the active pattern
// value it was armed for. length_button_down is the bar button held now, so
// repeat press values are ignored.
volatile u8 length_pending_bars, length_pending_high, length_button_down;
volatile u32 length_pending_active;
// Pattern copy chord: while a pattern pad is held, an empty pad in the same
// track receives a copy. The pad index lets the physical release clear it.
volatile u8 pattern_copy_active, pattern_copy_track, pattern_copy_source,
            pattern_copy_pad = kNoPad;
// Button holds and the generic Shift pad (the red bottom button of the
// Launchpad track column, CC 19). This is not the OP-XY Shift key.
// clock_us is the low 32 bits of motion time (microseconds).
volatile u8 scene_held, shift_pad_held;
volatile u8 scene_down, scene_hold_started, scene_delete_mode, scene_saved_during_hold;
volatile u32 scene_press_us, clock_us;
// Pattern delete long press: the pad and pattern held for deletion, and whether
// the press passed the hold threshold.
volatile u8 delete_hold_pad = kNoPad, delete_hold_track, delete_hold_pattern,
            delete_hold_armed;
volatile u32 delete_hold_press_us, delete_hold_project, delete_hold_generation;
// Session switches Pattern/Performance on release. Holding it 0.4 s in Pattern
// view latches the Pattern delete view until Session is pressed again or the
// mode changes.
volatile u8 session_down, session_hold_started, pattern_delete_mode;
volatile u32 session_press_us;
// Pattern view faders: pressing a send/mixer button immediately shows its
// temporary fader page. A release without a value change latches the page with
// persistent values; a value changed while held previews live and restores the
// previous live words on release without latching.
volatile u8 fader_latch, fader_latch_before, fader_button;
// Keys column 8 send/mixer hold: the button held (CC 29/39/49), the column 8
// view to return to, and the temporary live target in fader_hold.
volatile u8 keys_fader_button, keys_fader_before;
volatile u32 fader_press_us;
struct FaderHold {
    u8 mode, changed;
    u32 project, generation;
    i32 saved[pattern_cc::kTracks];
    i32 target[pattern_cc::kTracks];
};
volatile FaderHold fader_hold;
// The last pattern triggered from a pad; active_pattern() falls back to the
// current pattern of stock's selected track when this is unset or stale.
volatile u8 active_pattern_valid, active_pattern_track, active_pattern_index;
volatile u32 active_pattern_project;
// The stock selected-track byte last seen; a track change clears the active
// pattern cache so the bar display follows the newly selected track.
volatile u8 stock_track_seen;
// Keys mode follows the XY's selected track (840a0534). current_track is the
// active Keys track and changes when the XY selected track changes. Column 8
// bars, right-column bars and keys page bars use its current pattern.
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
    return track < kKeysTracks && note < 128u &&
           byte(kNoteMap + track * 128u + note) != 0;
}
// Stock's live-record flags beside the two play bytes: armed (recording latched
// with Record+Play) and Record held. Either one means notes played now are
// being recorded.
const u32 kRecordArmed = 0x860c9b3bu, kRecordHeld = 0x860c9b3cu;
bool live_recording() { return byte(kRecordArmed) || byte(kRecordHeld); }
bool note_in_table(u32 track, u32 note) {
    if (track >= kKeysTracks || note >= 128u) return false;
    u32 count = word(kNoteTableCount);
    if (count > kNoteTableEntries) count = kNoteTableEntries;
    for (u32 i = 0; i < count; ++i) {
        const u32 entry = kNoteTable + i * kNoteTableBytes;
        if (byte(entry + 0xc) == track && byte(entry + 0xd) == note) return true;
    }
    return false;
}
// Loopview Keys mode: queued looper mute commands are sent one at a time on
// the controller path, because live_input::side rejects a frame while the
// previous one is still active. The sequence survives queue clears.
const u32 kLoopviewQueueSize = 8;
volatile u8 loopview_queue[kLoopviewQueueSize];
volatile u8 loopview_head, loopview_tail, loopview_seq;
// Keys page pitch bend pads: written by the MIDI task and ramped on the
// controller path by apply_keys_bend(). keys_bend_cents follows the held pad
// towards +/-200 cents at 600 cents a second and returns to 0 on release.
volatile u8 keys_bend_up, keys_bend_down, keys_bend_track = kNoPad;
volatile i32 keys_bend_sent;
bool keys_bend_ticked;
u32 keys_bend_last_tick, keys_bend_carry, keys_bend_last_send;
i32 keys_bend_cents;
// Per-pad marker for a press that started no stock note and whose synthetic
// release stock calls straight away. A mask per pad, not one shared marker, so
// overlapping messages cannot clear or consume another pad's suppression.
volatile u8 suppress_pending[kPads];
const u32 kProjectDirty = 0x8d585ee8;
const u32 kRefreshTrack = 0x8d587668, kPublishTrack = 0x8d597730;
// kProject points to the current project data (scenes, patterns). Stock's GUI
// parameter object is separate and fixed at kProjectBase; its live track words
// start at kProjectBase + 0x4080, and 8d5acea8/8d5acf28 take kProjectBase.
const u32 kProject = 0x840a0524, kProjectGeneration = 0x840a0538;
const u32 kProjectBase = 0x86bd027c, kPadLevel = 0x1d, kPublishPad = 0x8d4d5f18;
const u32 kSceneOffset = 0x98, kSceneBytes = 33, kSceneByte = 6, kFlagsOffset = 16;
const u32 kSceneUsedOffset = 32;
const u32 kScenes = (0xd7c - kSceneOffset) / kSceneBytes;
// Stock's 58-word track parameter block at the fixed base + 0x4080; FX I and
// FX II sends are words 22 and 23 and track volume is word 41. The live setter
// only changes the live word and publishes, so the send restore never changes
// stored project data; settings_poll refreshes the held send live each update.
// Volume uses the persistent setter so it stays changed.
const u32 kProjectParameters = kProjectBase + 0x4080, kTrackParameterWords = 58;
const u32 kSetParameterLive = 0x8d5acea8, kSetParameter = 0x8d5acf28;
// Stock's track filter state: the track data block (8d587708) holds the filter
// type word at +0x28 and the on byte at +0x2c. The setters mark the project
// dirty; 8d4dc6dc(track, type, on) publishes the filter to the audio side (and
// caches it on the GUI side).
const u32 kFilterTypeGet = 0x8d5878d4, kFilterTypeSet = 0x8d58789c;
const u32 kFilterOnGet = 0x8d587970, kFilterOnSet = 0x8d587934;
const u32 kFilterPublish = 0x8d4dc6dc;
// Stock's mute setter (8d5934fc), called from stock's CC 9 handler at 8d58e7d2:
// writes the scene flag (8d585394) and publishes it to the audio side (8d4dc8d2).
// It ignores R0; pass stock's controller object as the handler does.
const u32 kController = 0x860c6adc, kMute = 0x8d5934fc;
// Stock's pattern-parameter clear and single-track undo entries:
// 8d587a68(pattern record) resets the lock-derived automation lists,
// 8d591948(controller) clears the undo identities, and
// 8d5929f0(controller) swaps the pattern notes and derived lists with the
// snapshot (returns 1 for undo, 2 for redo). The undo identity fields are
// controller + 0x4610 (track), +0x4614 (pattern) and +0x4618 (spent flag,
// nonzero after an undo).
const u32 kResetPatternAutomation = 0x8d587a68, kClearUndo = 0x8d591948,
          kPatternUndo = 0x8d5929f0;
const u32 kUndoIdentityTrack = kController + 0x4610;
const u32 kUndoIdentityPattern = kController + 0x4614;
const u32 kUndoSpent = kController + 0x4618;
// Stock's strip pitch-bend entry: 8d5974e0(controller, track, pressure, source)
// with full deflection +/-8191 and 0 centered (as bend_keys uses it).
const u32 kPitchBendContact = 0x8d5974e0;
const i32 kPitchBendFullPressure = 8191;
const i32 kPitchBendRangeCents = 200;
const u32 kPitchBendCentsPerSecond = 600;
const u32 kPitchBendSendEveryUs = 20000;
const u32 kPitchBendHoldEveryUs = 100000;
// Stock's player record: type at +0x34 and on byte at +0x30, written by
// stock's own setters (8d5861f0 and 8d5860a8). The arpeggio player is type 2;
// 8d57ef3c builds a missing player object, 8d57f114 replaces it, 8d5863d8
// returns the eight parameter words and 8d586474 writes one persistently.
const u32 kPlayerType = 0x8d586298, kSetPlayerType = 0x8d5861f0;
const u32 kSetPlayerOn = 0x8d5860a8;
const u32 kPlayerEnsure = 0x8d57ef3c, kPlayerRebuild = 0x8d57f114;
const u32 kPlayerParams = 0x8d5863d8, kSetPlayerParam = 0x8d586474;
const u32 kArpPlayerType = 2;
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
    "lydian", "mixolydian", "locrian", "custom"
};
const char* const kLengthLabels[pattern_cc::kPatternBars] = {
    "1 bar", "2 bars", "3 bars", "4 bars",
    "5 bars", "6 bars", "7 bars", "8 bars"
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
        return pattern_cc::root_note();
    }
    if (pattern_cc::scale() == pattern_cc::kScaleCustom) {
        mask = pattern_cc::custom_mask();
        return pattern_cc::root_note();
    }
    mask = pattern_cc::scale_mask(pattern_cc::scale());
    return pattern_cc::root_note();
}

// The selected key/scale as a root and pitch-class mask for the User settings
// keyboard. limited is false for chromatic (all 12 notes lit); an unresolved
// Brain shows only its saved root note.
struct SettingsScale {
    u32 root, mask;
    bool limited;
};
SettingsScale settings_scale() {
    SettingsScale s = {pattern_cc::root_note(), pattern_cc::kScaleCustomAll, false};
    if (pattern_cc::brain()) {
        u32 brain_root = 0, brain_mask = 0, brain_scale = 0;
        if (brain_state(brain_root, brain_mask, brain_scale)) {
            s.root = brain_root;
            s.mask = brain_mask;
        } else {
            s.root = pattern_cc::root_note();
            s.mask = 1u;
        }
        s.limited = true;
        return s;
    }
    const u32 scale = pattern_cc::scale();
    if (scale == pattern_cc::kScaleChromatic) return s;
    if (scale == pattern_cc::kScaleCustom) {
        s.mask = pattern_cc::custom_mask();
        s.limited = true;
        return s;
    }
    const u32 mask = pattern_cc::scale_mask(scale);
    if (mask) {
        s.mask = mask;
        s.limited = true;
    }
    return s;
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
    kActionRoot = 1, kActionScale, kActionBrain, kActionQuant,
    kActionSceneOrder, kActionSceneQuant, kActionNewPatternLength,
    kActionToggleNote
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
void clear_loopview_commands() {
    loopview_head = loopview_tail = 0;
}

void end_fader_modes();
bool loaded_project(u32& project);
bool hybrid_keys_layout();
void apply_default_keys_layout();

void clear_delete_hold() {
    delete_hold_pad = kNoPad;
    delete_hold_track = 0;
    delete_hold_pattern = 0;
    delete_hold_armed = 0;
    delete_hold_press_us = 0;
    delete_hold_project = 0;
    delete_hold_generation = 0;
}
void release_delete_hold() {
    if (delete_hold_pad == kNoPad) return;
    u32 project;
    if (pattern_delete_mode && delete_hold_armed &&
        loaded_project(project) &&
        fader_restore_allowed(project, word(kProjectGeneration),
                              delete_hold_project, delete_hold_generation) &&
        delete_hold_pattern < pattern_cc::pattern_count(delete_hold_track)) {
        if (active_pattern_valid && active_pattern_track == delete_hold_track)
            active_pattern_valid = 0;
        pattern_cc::queue_delete(delete_hold_track, delete_hold_pattern);
    }
    clear_delete_hold();
}
void clear_clear_hold() {
    clear_hold_pad = kNoPad;
    clear_hold_which = 0;
    clear_hold_armed = 0;
    clear_hold_press_us = 0;
    clear_hold_project = 0;
    clear_hold_generation = 0;
}
void clear_undo_hold() {
    undo_hold_pad = kNoPad;
    undo_hold_armed = 0;
    undo_hold_track = 0;
    undo_hold_press_us = 0;
    undo_hold_project = 0;
    undo_hold_generation = 0;
}
void clear_length_pending() {
    length_pending_bars = 0;
    length_pending_high = 0;
    length_pending_active = 0;
}
void clear_length_state() {
    clear_length_pending();
    length_button_down = 0;
}
void clear_pattern_modifiers() {
    clear_length_state();
    shift_pad_held = 0;
    clear_delete_hold();
    clear_clear_hold();
    clear_undo_hold();
    pattern_copy_active = 0;
    pattern_copy_track = 0;
    pattern_copy_source = 0;
    pattern_copy_pad = kNoPad;
    custom_edit_held = 0;
}
void enter_pattern_delete_view() {
    end_fader_modes();
    clear_pattern_modifiers();
    pattern_delete_mode = 1;
}
void leave_pattern_delete_view() {
    pattern_delete_mode = 0;
    clear_pattern_modifiers();
}
void clear_pattern_controls() {
    clear_pattern_modifiers();
    clear_loopview_commands();
    scene_down = 0;
    scene_hold_started = 0;
    scene_press_us = 0;
    scene_delete_mode = 0;
    scene_saved_during_hold = 0;
    session_down = 0;
    session_hold_started = 0;
    session_press_us = 0;
    pattern_delete_mode = 0;
    keys_page_layout = 0;
    keys_column8_page = kKeysColumn8Patterns1;
    keys_corner_page = kKeysCornerArp;
    keys_filter_target = 0;
    keys_bend_up = 0;
    keys_bend_down = 0;
    drum_velocity_up = 0;
    drum_velocity_down = 0;
}
void clear_pad_holds() {
    for (u32 i = 0; i < kPads; ++i) {
        suppress_pending[i] = 0;
        held_track[i] = kCurrentTrackPad;
        held_owner[i] = 0;
    }
    keys_bend_up = 0;
    keys_bend_down = 0;
    drum_velocity_up = 0;
    drum_velocity_down = 0;
    clear_length_state();
    clear_loopview_commands();
    clear_delete_hold();
    clear_clear_hold();
    clear_undo_hold();
}
void clear_drum_mute_saved() {
    for (u32 track = 0; track < kKeysTracks; ++track) {
        drum_mute_saved_mask[track] = 0;
        for (u32 i = 0; i < kDrumNotes; ++i) drum_mute_saved[track][i] = 0;
    }
}

void keys_bend_ramp(u32 now) {
    if (!keys_bend_ticked) {
        keys_bend_ticked = true;
        keys_bend_last_tick = now;
        return;
    }
    u32 elapsed = now - keys_bend_last_tick;
    if (elapsed > 1000000u) elapsed = 1000000u;  // a long gap moves one second at most
    keys_bend_last_tick = now;
    const u32 cent_us = 1000000u / kPitchBendCentsPerSecond;
    keys_bend_carry += elapsed;
    const i32 step = static_cast<i32>(keys_bend_carry / cent_us);
    keys_bend_carry %= cent_us;
    if (!step) return;
    const i32 direction = (keys_bend_up ? 1 : 0) - (keys_bend_down ? 1 : 0);
    if (direction) {
        keys_bend_cents += direction * step;
        if (keys_bend_cents > kPitchBendRangeCents) keys_bend_cents = kPitchBendRangeCents;
        if (keys_bend_cents < -kPitchBendRangeCents) keys_bend_cents = -kPitchBendRangeCents;
    } else if (keys_bend_cents > step) {
        keys_bend_cents -= step;
    } else if (keys_bend_cents < -step) {
        keys_bend_cents += step;
    } else {
        keys_bend_cents = 0;
    }
}

void apply_keys_bend(u32 now_us) {
    keys_bend_ramp(now_us);
    const u32 track = current_track;
    if (keys_bend_track != kNoPad && keys_bend_track != track) {
        if (keys_bend_sent)
            stock<void(u32, u32, i32, u32)>(kPitchBendContact)(
                kController, keys_bend_track, 0, 0);
        keys_bend_sent = 0;
        keys_bend_track = kNoPad;
    }
    if (keys_bend_track == kNoPad) keys_bend_track = static_cast<u8>(track);
    const i32 pressure = keys_bend_cents * kPitchBendFullPressure / kPitchBendRangeCents;
    if (pressure == keys_bend_sent) {
        if (!pressure || now_us - keys_bend_last_send < kPitchBendHoldEveryUs) return;
    } else if (now_us - keys_bend_last_send < kPitchBendSendEveryUs) {
        return;
    }
    keys_bend_sent = pressure;
    keys_bend_last_send = now_us;
    stock<void(u32, u32, i32, u32)>(kPitchBendContact)(
        kController, track, pressure, 0);
}

void release_keys_bend_now() {
    keys_bend_up = 0;
    keys_bend_down = 0;
    if (keys_bend_track != kNoPad && keys_bend_sent)
        stock<void(u32, u32, i32, u32)>(kPitchBendContact)(
            kController, keys_bend_track, 0, 0);
    keys_bend_track = kNoPad;
    keys_bend_sent = 0;
    keys_bend_cents = 0;
    keys_bend_carry = 0;
    keys_bend_ticked = false;
    keys_bend_last_tick = 0;
    keys_bend_last_send = 0;
}

void reset_launchpad_state() {
    release_keys_bend_now();
    end_fader_modes();
    release_held_notes();
    clear_pad_holds();
    clear_pattern_controls();
    clear_drum_mute_saved();
    drum_mute_project = 0;
    drum_mute_generation = 0;
    scene_held = 0;
    active_pattern_valid = 0;
    active_pattern_track = 0;
    active_pattern_index = 0;
    active_pattern_project = 0;
    current_page = 0;
    current_bank = 0;
    keys_velocity_level = kKeysVelocityDefaultRow;
    drum_velocity_level = kDrumVelocityDefaultRow;
    for (u32 i = 0; i < kKeysTracks; ++i)
        key_octaves[i] = static_cast<i8>(default_key_octave(i));
    const u32 track = byte(0x840a0534);
    stock_track_seen = static_cast<u8>(track < pattern_cc::kTracks ? track : 0xff);
    if (track < kKeysTracks) current_track = static_cast<u8>(track);
    apply_default_keys_layout();
}

// A User settings pad press (MIDI task): queue the change for settings_poll().
void settings_pad(u32 column, u32 row_up) {
    u32 value = 0;
    if (settings_custom_cell(column, row_up)) {
        custom_edit_held = 1;
        queue_action(kActionScale, static_cast<u8>(pattern_cc::kScaleCustom));
        return;
    }
    if (custom_edit_held) {
        u32 pitch = 0;
        if (settings_root_cell(column, row_up, pitch)) {
            const u32 root = pattern_cc::root_note();
            const u32 offset = (pitch + 12u - root) % 12u;
            if (offset != 0) queue_action(kActionToggleNote, static_cast<u8>(offset));
        }
        return;
    }
    if (settings_root_cell(column, row_up, value)) {
        queue_action(kActionRoot, static_cast<u8>(value));
    } else if (settings_brain_cell(column, row_up)) {
        queue_action(kActionBrain, 0);
    } else if (settings_scale_cell(column, row_up, value)) {
        queue_action(kActionScale, static_cast<u8>(value));
    } else if (settings_quant_cell(column, row_up)) {
        queue_action(kActionQuant, 0);
    } else if (settings_new_pattern_length_cell(column, row_up)) {
        queue_action(kActionNewPatternLength, 0);
    } else if (settings_scene_quant_cell(column, row_up)) {
        queue_action(kActionSceneQuant, 0);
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
    const u32 root = pattern_cc::root_note();
    if (custom_edit_held && settings_root_cell(column, row_up, value)) {
        const u32 offset = (value + 12u - root) % 12u;
        const bool on = offset == 0 || (pattern_cc::custom_mask() & (1u << offset)) != 0;
        u32 state = 1u | (row_up == 6 ? kLedWhiteKey : kLedBlackKey) | kLedCustomEdit;
        if (value == root) state |= 2u;
        if (!on) state |= kLedCustomOff;
        return state;
    }
    if (settings_root_cell(column, row_up, value)) {
        u32 state = settings_state(row_up == 6 ? kLedWhiteKey : kLedBlackKey,
                                   !brain && root == value);
        const SettingsScale selected_scale = settings_scale();
        if (selected_scale.limited &&
            !pitch_in_mask(value, selected_scale.root, selected_scale.mask))
            state |= kLedOutOfScale;
        return state;
    }
    if (settings_brain_cell(column, row_up))
        return settings_state(kLedBrain, brain);
    if (settings_custom_cell(column, row_up))
        return settings_state(kLedScale,
                              !brain && pattern_cc::scale() == pattern_cc::kScaleCustom);
    if (settings_scale_cell(column, row_up, value))
        return settings_state(kLedScale, !brain && pattern_cc::scale() == value);
    if (settings_quant_cell(column, row_up))
        return settings_state(kLedQuant, pattern_cc::quantization() != pattern_cc::kQuantOff);
    if (settings_new_pattern_length_cell(column, row_up)) {
        const u32 bars = pattern_cc::new_pattern_length();
        return 1u | kLedNewPatternLength | ((bars - 1u) << 1);
    }
    if (settings_scene_quant_cell(column, row_up))
        return settings_state(kLedSceneQuant, pattern_cc::scene_quantization() != pattern_cc::kQuantOff);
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

namespace {
bool drum_engine(u32 engine) {
    // Stock's drum predicate (8d5b79f0) is true for its drum sampler (3) and
    // Drumline/drum synth (4) engine IDs. Check the two stock drum engines
    // directly too, so Drumline always counts even if the drums hook is absent.
    return engine == 3u || engine == 4u ||
           stock<u32(u32)>(0x8d5b79f0)(engine) != 0;
}
}

bool drum_track() { return drum_engine(track_engine(current_track)); }

namespace {
// Whether a machine record with this engine ID names the loopview machine.
// The generated record's number is its engine ID as an address; match the
// record's native name, not its display name ("Looper").
bool loopview_engine(u32 engine) {
    if (engine == kNoEngine) return false;
    // Stock's 28-byte string layout (registration.hpp StockString): inline
    // characters at +4 while capacity < 16, length at +20, capacity at +24.
    struct StockName {
        u32 zero;
        char text[16];
        u32 length;
        u32 capacity;
    };
    static_assert(sizeof(StockName) == 28, "stock string layout");
    const u32 count = sdk_machine_record_count;
    for (u32 i = 0; i < count; ++i) {
        const opxy::platform::MachineRecord* record = sdk_machine_records[i];
        if (!record || !record->number || !record->name_matches) continue;
        if (reinterpret_cast<Address>(record->number) != engine) continue;
        StockName name = {};
        const char text[] = "loopview";
        for (u32 k = 0; k < 8u; ++k) name.text[k] = text[k];
        name.length = 8u;
        name.capacity = 15u;
        return record->name_matches(&name) != 0;
    }
    return false;
}
bool loopview_active() {
    if (!pattern_cc::enabled() || current_mode != kModeKeys) return false;
    if (current_track >= kKeysTracks) return false;
    return loopview_engine(track_engine(current_track));
}
}

u32 keys_loopview() { return loopview_active() ? 1u : 0u; }

namespace {
// Instrument Keys tracks without loopview always start on the hybrid page.
bool hybrid_keys_layout() {
    return current_mode == kModeKeys && !drum_track() && !loopview_active();
}
void apply_default_keys_layout() {
    keys_page_layout = hybrid_keys_layout() ? 1 : 0;
}
}

namespace {
// A sample drum key has a sample when stock's pad record exists and either
// its frame count word (+0) is positive or its sample path (+0x20, 96 bytes)
// is non-empty. A fresh project can hold the path before stock fills in the
// frame count, so the path is the more reliable test. Drumline (4) and owned
// synthesis drum kits have no per-key sample: all 24 pads stay available.
bool drum_note_has_sample(u32 track, u32 note) {
    const u32 engine = track_engine(track);
    if (engine != 3u && drum_engine(engine)) return true;
    const unsigned char* record = static_cast<const unsigned char*>(pad_region(track, note));
    if (!record) return false;
    if (static_cast<i32>(pad_word(record, pad_record::kFrames)) > 0) return true;
    const char* path = reinterpret_cast<const char*>(record + 0x20);
    for (u32 i = 0; i < 96u; ++i) {
        if (path[i] != '\0') return true;
    }
    return false;
}
// Pattern record layout (docs/abi-1.2.1.md): track blocks hold 16 records of
// 0x53f4 bytes; each record's note list starts at +0x457c, its step locks at
// +0x258 (42 halfwords a step, 0x54 bytes, 128 steps), its 64-bit step masks at
// +0x2c58, the mask union at +0x3058 and the slide byte at +0x3060.
const u32 kMutePatternsOffset = 0xd7c, kMuteTrackBytes = 0x53f44;
const u32 kMutePatternBytes = 0x53f4, kMuteNotesOffset = 0x457c;
const u32 kRecordEditedFlag = 0x14, kRecordEditedBit = 8;
const u32 kRecordLocks = 0x258, kRecordLockStepBytes = 0x54, kRecordLockSteps = 128;
const u32 kRecordMasks = 0x2c58, kRecordMaskBytes = 8;
const u32 kRecordMaskUnion = 0x3058, kRecordSlide = 0x3060;

// Stock's signed per-key level byte for one drum note, or 0 dB when the key
// has no pad record.
i32 drum_note_level(u32 track, u32 note) {
    const unsigned char* record = static_cast<const unsigned char*>(pad_region(track, note));
    return record ? static_cast<signed char>(record[kPadLevel]) : 0;
}
// Write one drum pad's saved level byte and publish it, mirroring stock's own
// per-key editor (8d4d5f18) and dirty marker (8d585ee8).
void write_drum_level(u32 track, u32 note, i32 db) {
    unsigned char* record = static_cast<unsigned char*>(pad_region(track, note));
    if (!record) return;
    const i32 current = static_cast<signed char>(record[kPadLevel]);
    if (current == db) return;
    record[kPadLevel] = static_cast<unsigned char>(static_cast<signed char>(db));
    stock<void()>(kProjectDirty)();
    stock<void(u32)>(kPublishPad)(note);
}
// Hold the red mute pad and tap a drum pad: an unmuted pad saves its level and
// goes to off/muted; a muted pad returns to the saved level (0 dB if none).
void toggle_drum_mute(u32 track, u32 note) {
    if (track >= kKeysTracks || note < kDrumFirstNote ||
        note >= kDrumFirstNote + kDrumNotes) return;
    const u32 project = word(kProject);
    const u32 generation = word(kProjectGeneration);
    if (project != drum_mute_project || generation != drum_mute_generation) {
        clear_drum_mute_saved();
        drum_mute_project = project;
        drum_mute_generation = generation;
    }
    const unsigned char* record = static_cast<const unsigned char*>(pad_region(track, note));
    if (!record) return;
    const u32 index = note - kDrumFirstNote;
    const u32 bit = 1u << index;
    const i32 current = static_cast<signed char>(record[kPadLevel]);
    if (volume_muted(current)) {
        i32 restore = 0;
        if (drum_mute_saved_mask[track] & bit)
            restore = static_cast<signed char>(drum_mute_saved[track][index]);
        write_drum_level(track, note, restore);
        drum_mute_saved_mask[track] &= ~bit;
    } else {
        drum_mute_saved[track][index] = static_cast<i8>(static_cast<signed char>(current));
        drum_mute_saved_mask[track] |= bit;
        write_drum_level(track, note, kVolumeMutedDb);
    }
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
    const u32 active = track * 16u + pattern + 1u;
    if (length_pending_bars && length_pending_active != active)
        clear_length_pending();
    active_pattern_track = static_cast<u8>(track);
    active_pattern_index = static_cast<u8>(pattern);
    active_pattern_project = word(kProject);
    active_pattern_valid = 1;
}
// Stock's player object table: each track's player object pointer, or null;
// the object's method table has all-notes-off at entry 10 (+0x28).
const u32 kPlayerObjects = 0x84efc768;
bool arp_on(u32 track) {
    return track < kKeysTracks && stock<u32(u32)>(kPlayerOn)(track) != 0;
}
bool arp_hold_on(u32 track) {
    if (track >= kKeysTracks) return false;
    const i32* params = stock<const i32*(u32)>(kPlayerParams)(track);
    return params && params[3] != 0;
}
// Stop the track player's sounding notes through its method table's
// all-notes-off. Turning the arpeggiator off while a held note still triggers
// it otherwise leaves that note sounding until the arpeggiator is turned back
// on and another note is pressed and released.
void stop_arp_player(u32 track) {
    if (track >= kKeysTracks) return;
    void* object = *at<void*>(kPlayerObjects + track * 4u);
    if (!object) return;
    const void* const* vtable = *reinterpret_cast<const void* const* const*>(object);
    if (!vtable || !vtable[10]) return;
    union { const void* raw; void (*call)(void*); } entry;
    entry.raw = vtable[10];
    entry.call(object);
}
// Hybrid Keys arpeggiator button: turn the track's player on or off. Turning
// it off stops the player's sounding notes first. Turning it on when the track
// player is not already an arpeggiator selects type 2, rebuilds the player
// object and writes stock's default arpeggio parameters. The arpeggiator
// controls always follow the Launchpad Keys track, never stock's selected
// (XY active) track.
void toggle_hybrid_arp() {
    const u32 track = keys_track();
    if (track >= kKeysTracks) return;
    if (arp_on(track)) {
        stop_arp_player(track);
        stock<void(u32, u32)>(kSetPlayerOn)(track, 0);
        return;
    }
    const u32 type = stock<u32(u32)>(kPlayerType)(track);
    if (type != kArpPlayerType) {
        stock<void(u32, u32)>(kSetPlayerType)(track, kArpPlayerType);
        stock<void(u32, u32, u32)>(kPlayerRebuild)(track, kArpPlayerType, 0);
        for (u32 slot = 0; slot < 8; ++slot) {
            const i32 word = (slot == 0 || slot == 4) ? static_cast<i32>(8000u << 16) : 0;
            stock<void(u32, u32, i32)>(kSetPlayerParam)(track, slot, word);
        }
    } else {
        stock<void(u32)>(kPlayerEnsure)(track);
    }
    stock<void(u32, u32)>(kSetPlayerOn)(track, 1);
}
// Hold pad: toggle arpeggiator parameter word 3 between off (0) and on
// (0x7fffffff), stock's hold toggle values, while the arpeggiator is on.
void toggle_hybrid_arp_hold() {
    const u32 track = keys_track();
    if (track >= kKeysTracks || !arp_on(track)) return;
    const i32* params = stock<const i32*(u32)>(kPlayerParams)(track);
    if (!params) return;
    const bool on = params[3] != 0;
    stock<void(u32, u32, i32)>(kSetPlayerParam)(track, 3, on ? 0 : kArpHoldOn);
}
// Step controls: slot 0 rate (9 choices), slot 1 type (6 choices), slot 2
// octaves (4 choices), up or down one choice with wrap, while the arpeggiator
// is on.
void step_hybrid_arp_option(u32 slot, bool up) {
    const u32 track = keys_track();
    if (track >= kKeysTracks || slot > 2 || !arp_on(track)) return;
    const i32* params = stock<const i32*(u32)>(kPlayerParams)(track);
    if (!params) return;
    const u32 choices = slot == 0 ? kArpSpeedChoices
                      : slot == 1 ? kArpPatternChoices : kArpRangeChoices;
    const u32 current = arp_option_index(params[slot], choices);
    const u32 next = arp_step_index(current, choices, up);
    stock<void(u32, u32, i32)>(kSetPlayerParam)(track, slot, arp_option_word(next, choices));
}
u32 track_pattern_value(u32 track) {
    u32 project, live;
    if (track >= pattern_cc::kTracks || !loaded_project(project) || !scene_live(project, live))
        return 0;
    const u32 pattern = byte(live + track);
    if (pattern >= pattern_cc::kPatterns || pattern >= pattern_cc::pattern_count(track))
        return 0;
    return track * 16u + pattern + 1u;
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
    return track_pattern_value(byte(0x840a0534));
}
// Stock's single-track undo is available when the active track's current
// pattern matches the snapshot identity and the undo is not spent (redo state).
bool undo_available(u32 track) {
    if (track >= kKeysTracks) return false;
    const u32 active = track_pattern_value(track);
    if (!active) return false;
    const u32 index = active - 1u;
    if (index / 16u != track) return false;
    if (word(kUndoIdentityTrack) != track) return false;
    if (word(kUndoIdentityPattern) != index % 16u) return false;
    return byte(kUndoSpent) == 0;
}
void apply_pattern_undo(u32 track) {
    if (!undo_available(track)) return;
    if (stock<u32(u32)>(kPatternUndo)(kController) != 1u) return;
    stock<void()>(kProjectDirty)();
    stock<void(u32)>(kRefreshTrack)(track);
    stock<void(u32, u32)>(kPublishTrack)(kController, track);
}
// Clear notes deletes the active Keys-track pattern's notes and keeps its
// parameter locks; Clear parameters zeroes its step locks, masks, union, slide
// and the lock-derived automation lists, and keeps its notes.
bool clear_active_pattern_notes() {
    const u32 active = track_pattern_value(current_track);
    u32 project;
    if (!active || !loaded_project(project)) return false;
    const u32 index = active - 1u, track = index / 16u, pattern = index % 16u;
    const u32 record = project + kMutePatternsOffset + track * kMuteTrackBytes +
                       pattern * kMutePatternBytes;
    notes::Container& list = *at<notes::Container>(record + kMuteNotesOffset);
    if (!notes::clear(list)) return false;
    *at<u8>(record + kRecordEditedFlag) &= static_cast<u8>(~kRecordEditedBit);
    stock<void(u32)>(kClearUndo)(kController);
    stock<void()>(kProjectDirty)();
    stock<void(u32)>(kRefreshTrack)(track);
    stock<void(u32, u32)>(kPublishTrack)(kController, track);
    return true;
}
bool clear_active_pattern_params() {
    const u32 active = track_pattern_value(current_track);
    u32 project;
    if (!active || !loaded_project(project)) return false;
    const u32 index = active - 1u, track = index / 16u, pattern = index % 16u;
    const u32 record = project + kMutePatternsOffset + track * kMuteTrackBytes +
                       pattern * kMutePatternBytes;
    u8* values = at<u8>(record + kRecordLocks);
    for (u32 i = 0; i < kRecordLockSteps * kRecordLockStepBytes; ++i)
        values[i] = 0;
    u8* masks = at<u8>(record + kRecordMasks);
    for (u32 i = 0; i < kRecordLockSteps * kRecordMaskBytes; ++i)
        masks[i] = 0;
    u8* union_mask = at<u8>(record + kRecordMaskUnion);
    for (u32 i = 0; i < kRecordMaskBytes; ++i)
        union_mask[i] = 0;
    *at<u8>(record + kRecordSlide) = 0;
    // Stock's clear locks also resets the four lock-derived automation lists
    // (their count words are at record +0x4f04, +0x5108, +0x530c and +0x5390)
    // and clears the undo identities. Without the list reset, playback keeps
    // applying the old parameter locks after a clear.
    stock<void(u32)>(kResetPatternAutomation)(record);
    stock<void(u32)>(kClearUndo)(kController);
    stock<void()>(kProjectDirty)();
    stock<void(u32)>(kRefreshTrack)(track);
    stock<void(u32, u32)>(kPublishTrack)(kController, track);
    return true;
}
void apply_clear_hold(u8 which, u32 project, u32 generation) {
    u32 current_project;
    if (!loaded_project(current_project) || current_project != project ||
        word(kProjectGeneration) != generation) return;
    if (which == 1) clear_active_pattern_notes();
    else if (which == 2) clear_active_pattern_params();
}
// First press starts tracking the 0.4 s hold; when the hold arms, the pad
// pulses and stays armed after release. Pressing the same Clear pad again
// applies the clear; pressing the other Clear pad cancels it (and starts a new
// hold for the pressed pad).
void start_clear_hold(u32 pad, u32 which) {
    u32 project;
    if (!loaded_project(project)) return;
    if (clear_hold_armed) {
        const u8 armed_which = clear_hold_which;
        const u32 armed_project = clear_hold_project;
        const u32 armed_generation = clear_hold_generation;
        const bool same = armed_which == which;
        clear_clear_hold();
        if (same) {
            apply_clear_hold(armed_which, armed_project, armed_generation);
            return;
        }
    }
    clear_hold_pad = static_cast<u8>(pad);
    clear_hold_which = static_cast<u8>(which);
    clear_hold_armed = 0;
    clear_hold_press_us = clock_us;
    clear_hold_project = project;
    clear_hold_generation = word(kProjectGeneration);
}
void release_clear_hold(u8 pad) {
    if (clear_hold_pad != pad || clear_hold_armed) return;
    clear_clear_hold();
}
void start_undo_hold(u32 pad) {
    u32 project;
    if (!loaded_project(project) || !undo_available(current_track)) return;
    clear_undo_hold();
    undo_hold_pad = static_cast<u8>(pad);
    undo_hold_armed = 0;
    undo_hold_press_us = clock_us;
    undo_hold_project = project;
    undo_hold_generation = word(kProjectGeneration);
    undo_hold_track = current_track;
}
void release_undo_hold(u8 pad) {
    if (undo_hold_pad != pad) return;
    const bool armed = undo_hold_armed != 0;
    const u32 project = undo_hold_project, generation = undo_hold_generation;
    const u32 track = undo_hold_track;
    clear_undo_hold();
    if (!armed) return;
    u32 current_project;
    if (!loaded_project(current_project) || current_project != project ||
        word(kProjectGeneration) != generation || track != current_track) return;
    apply_pattern_undo(track);
}
void toggle_filter_on() {
    const u32 type = stock<u32(u32)>(kFilterTypeGet)(current_track);
    const u32 on = stock<u32(u32)>(kFilterOnGet)(current_track) ? 0u : 1u;
    stock<void(u32, u32)>(kFilterOnSet)(current_track, on);
    stock<void(u32, u32, u32)>(kFilterPublish)(current_track, type, on);
}
void set_filter_type(u32 type) {
    if (type > 18u) return;
    const u32 on = stock<u32(u32)>(kFilterOnGet)(current_track) ? 1u : 0u;
    stock<void(u32, u32)>(kFilterTypeSet)(current_track, type);
    stock<void(u32, u32, u32)>(kFilterPublish)(current_track, type, on);
}
void step_filter_type(i32 direction) {
    set_filter_type(filter_type_step(
        stock<u32(u32)>(kFilterTypeGet)(current_track), direction));
}
u32 keys_corner_page_current() {
    return keys_corner_page == kKeysCornerFilter ? kKeysCornerFilter : kKeysCornerArp;
}
bool handle_hybrid_controls(u32 column, u32 row_up) {
    if (hybrid_undo_cell(column, row_up)) {
        start_undo_hold(pad_index(column, row_up));
        return true;
    }
    if (hybrid_clear_notes_cell(column, row_up)) {
        start_clear_hold(pad_index(column, row_up), 1);
        return true;
    }
    if (hybrid_clear_params_cell(column, row_up)) {
        start_clear_hold(pad_index(column, row_up), 2);
        return true;
    }
    const u32 page = keys_corner_page_current();
    if (page == kKeysCornerArp) {
        if (hybrid_arp_toggle_cell(column, row_up)) {
            toggle_hybrid_arp();
            return true;
        }
        if (hybrid_arp_hold_cell(column, row_up)) {
            toggle_hybrid_arp_hold();
            return true;
        }
        ArpControl control = kArpRateDown;
        if (hybrid_arp_control_cell(column, row_up, control)) {
            const bool up = control == kArpRateUp || control == kArpTypeUp ||
                            control == kArpOctaveUp;
            const u32 slot = (control == kArpRateDown || control == kArpRateUp) ? 0u
                           : (control == kArpTypeUp || control == kArpTypeDown) ? 1u : 2u;
            step_hybrid_arp_option(slot, up);
            return true;
        }
        return false;
    }
    if (page == kKeysCornerFilter) {
        FilterControl control = kFilterControlOnOff;
        if (hybrid_filter_cell(column, row_up, control)) {
            if (control == kFilterControlOnOff) {
                toggle_filter_on();
                return true;
            }
            if (control == kFilterControlTypeLeft || control == kFilterControlTypeRight) {
                step_filter_type(control == kFilterControlTypeRight ? 1 : -1);
                return true;
            }
            keys_filter_target = static_cast<u8>(control - kFilterControlFrequency);
            return true;
        }
        u32 index = 0;
        if (hybrid_filter_fader_cell(column, row_up, index)) {
            const u32 param = filter_control_param(
                static_cast<FilterControl>(kFilterControlFrequency + keys_filter_target));
            u32 project;
            if (param <= 19u && loaded_project(project))
                set_stored_parameter(current_track, param, filter_fader_level_word(index));
            return true;
        }
        return false;
    }
    return false;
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
// Delete a saved scene by clearing its used byte. The live record is left
// alone so deleting the current scene cannot wipe the playing arrangement;
// selecting or saving that slot later overwrites it.
bool delete_scene_slot(u32 project, u32 scene) {
    if (scene >= kSceneUiScenes || !scene_used(project, scene)) return false;
    *at<u8>(project + kSceneOffset + scene * kSceneBytes + kSceneUsedOffset) = 0;
    stock<void()>(kProjectDirty)();
    return true;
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
    const bool used = scene_used(project, scene);
    if (scene_delete_mode) return used ? (1u | kLedSceneUsed | kLedSceneDelete) : 0u;
    const bool queued = pattern_cc::queued_scene() == scene + 1u;
    if (queued)
        return 1u | kLedSceneQueued | (used ? kLedSceneUsed : 0u) |
               (scene == current ? kLedSceneCurrent : 0u);
    if (!used) return 0;
    return scene_led_state(scene == current, true);
}
u32 scene_pad_state(u32 column, u32 row_up) {
    u32 project;
    if (!loaded_project(project)) return 0;
    return scene_pad_state_for(project, pattern_cc::scene_order(),
                               byte(project + kSceneByte), column, row_up);
}
bool is_send_mode(u32 mode) {
    return mode == kPatternSendModeFx1 || mode == kPatternSendModeFx2;
}
u32 send_parameter_index(u32 mode) {
    return mode == kPatternSendModeFx1 ? kPatternSend1Param : kPatternSend2Param;
}
u32 fader_parameter_index(u32 mode) {
    return is_send_mode(mode) ? send_parameter_index(mode) : kPatternVolumeParam;
}
i32 track_parameter(u32 track, u32 index) {
    return *at<const volatile i32>(
        kProjectParameters + (track * kTrackParameterWords + index) * 4u);
}
void set_live_parameter(u32 track, u32 index, i32 value) {
    stock<void(u32, u32, u32, i32)>(kSetParameterLive)(kProjectBase, track, index, value);
}
void set_stored_parameter(u32 track, u32 index, i32 value) {
    stock<void(u32, u32, u32, i32)>(kSetParameter)(kProjectBase, track, index, value);
}
bool keys_patterns2_available(u32 track) {
    if (track >= pattern_cc::kTracks) return false;
    const u32 count = pattern_cc::pattern_count(track);
    if (count <= 8u) return false;
    for (u32 pattern = 8u; pattern < count; ++pattern)
        if (!pattern_cc::pattern_empty(track, pattern)) return true;
    return false;
}
u32 keys_column8_view_for_mode(u32 mode) {
    if (mode == kPatternSendModeFx1) return kKeysColumn8Send1;
    if (mode == kPatternSendModeFx2) return kKeysColumn8Send2;
    if (mode == kPatternSendModeVolume) return kKeysColumn8Volume;
    return kKeysColumn8Patterns1;
}
u32 keys_column8_view_for_cc(u32 number) {
    return keys_column8_view_for_mode(fader_mode_for_cc(number));
}
bool keys_column8_active() {
    if (!pattern_cc::enabled() || current_mode != kModeKeys) return false;
    if (current_track >= kKeysTracks) return false;
    if (loopview_active()) return false;
    if (drum_track()) return true;
    return keys_page_layout != 0;
}
void keys_column8_cycle(i32 direction) {
    if (!keys_column8_active()) return;
    keys_column8_page = static_cast<u8>(keys_column8_step(
        keys_column8(), direction, keys_patterns2_available(keys_track())));
}
void keys_column8_press(u32 column, u32 row_up) {
    if (column != 7 || row_up >= 8) return;
    const u32 page = keys_column8();
    if (page == kKeysColumn8None) return;
    if (page == kKeysColumn8Patterns1 || page == kKeysColumn8Patterns2) {
        u32 pattern = 0;
        if (!keys_column8_pattern(page, row_up, pattern)) return;
        const u32 count = pattern_cc::pattern_count(current_track);
        if (pattern < count) {
            set_active_pattern(current_track, pattern);
            pattern_cc::control_change(pattern_cc::kFirstCc + current_track,
                                       pattern + 1u);
        } else if (pattern == count && count < pattern_cc::kPatterns && shift_pad_held) {
            // Shift held: only the next pattern pad is red and creates and
            // launches the next pattern.
            pattern_cc::queue_create(current_track);
            set_active_pattern(current_track, count);
        }
        return;
    }
    if (page == kKeysColumn8Velocity) {
        if (drum_track()) drum_velocity_level = static_cast<u8>(row_up);
        else keys_velocity_level = static_cast<u8>(row_up);
        return;
    }
    u32 project;
    if (!loaded_project(project)) return;
    if (page == kKeysColumn8Volume) {
        if (row_up == kPatternVolumeRowMute) {
            toggle_track_mute(current_track);
            return;
        }
        set_stored_parameter(current_track, kPatternVolumeParam,
                             pattern_volume_level_word(row_up));
    } else if (page == kKeysColumn8Send1) {
        set_stored_parameter(current_track, kPatternSend1Param,
                             pattern_send_level_word(row_up));
    } else if (page == kKeysColumn8Send2) {
        set_stored_parameter(current_track, kPatternSend2Param,
                             pattern_send_level_word(row_up));
    }
}
bool send_loopview_side(u32 payload) {
    typedef bool Side(u32);
    Side* side = &sdk_live_input_side;
    Address absent = reinterpret_cast<Address>(&kit_absent);
    __asm__("" : "+r"(side), "+r"(absent));
    if (reinterpret_cast<Address>(side) == absent) return false;
    return side(payload);
}
void service_loopview_commands() {
    const u8 tail = loopview_tail;
    if (tail == loopview_head) return;
    if (!send_loopview_side(loopview_mute_payload(loopview_queue[tail], loopview_seq))) return;
    loopview_tail = static_cast<u8>((tail + 1u) % kLoopviewQueueSize);
    loopview_seq = static_cast<u8>((loopview_seq + 1u) & 3u);
}
void queue_loopview_mute(u32 loop) {
    const u8 head = loopview_head;
    const u8 next = static_cast<u8>((head + 1u) % kLoopviewQueueSize);
    if (next == loopview_tail) return;
    loopview_queue[head] = static_cast<u8>(loop & 3u);
    loopview_head = next;
}
void loopview_press(u32 column, u32 row_up) {
    u32 param = 0, role = 0;
    if (loopview_fader_cell(column, row_up, param, role)) {
        u32 project;
        if (!loaded_project(project)) return;
        set_stored_parameter(current_track, param, pattern_send_level_word(row_up));
        return;
    }
    if (loopview_filter_on_cell(column, row_up)) {
        toggle_filter_on();
        return;
    }
    u32 choice = 0;
    if (loopview_filter_choice_cell(column, row_up, choice)) {
        set_filter_type(loopview_filter_type(choice));
        return;
    }
    u32 loop = 0;
    if (loopview_loop_cell(column, row_up, loop)) {
        const u32 word = opxy::looper_mirror::gui()[2u + 3u * loop];
        if ((word & 3u) == opxy::looper_mirror::kLoop) queue_loopview_mute(loop);
    }
}
u32 loopview_state(u32 column, u32 row_up) {
    u32 param = 0, role = 0;
    if (loopview_fader_cell(column, row_up, param, role)) {
        const i32 value = track_parameter(current_track, param);
        const u32 word = value < 0 ? 0u : static_cast<u32>(value);
        return loopview_fader_pad_state(role, pattern_send_fader_row(word), row_up);
    }
    if (loopview_filter_on_cell(column, row_up)) {
        const bool on = stock<u32(u32)>(kFilterOnGet)(current_track) != 0;
        return 1u | kLedLoopview | (kLoopviewRoleFilterOn << kLoopviewRoleShift) |
               (on ? kLoopviewMark : 0u);
    }
    u32 choice = 0;
    if (loopview_filter_choice_cell(column, row_up, choice)) {
        const u32 type = stock<u32(u32)>(kFilterTypeGet)(current_track);
        const bool selected = type == loopview_filter_type(choice);
        return 1u | kLedLoopview | (kLoopviewRoleFilterChoice << kLoopviewRoleShift) |
               (selected ? kLoopviewMark : 0u);
    }
    u32 loop = 0;
    if (loopview_loop_cell(column, row_up, loop)) {
        const u32 word = opxy::looper_mirror::gui()[2u + 3u * loop];
        if ((word & 3u) != opxy::looper_mirror::kLoop) return 0;
        const bool muted = (word & 16u) == 0;
        return 1u | kLedLoopview | (kLoopviewRoleLoopMute << kLoopviewRoleShift) |
               (muted ? kLoopviewMark : 0u);
    }
    return 0;
}
void clear_fader_hold() {
    fader_hold.mode = 0;
    fader_hold.changed = 0;
    fader_hold.project = 0;
    fader_hold.generation = 0;
}
void restore_fader_hold() {
    const u32 mode = fader_hold.mode;
    if (!mode) return;
    u32 project;
    if (loaded_project(project) &&
        fader_restore_allowed(project, word(kProjectGeneration),
                              fader_hold.project, fader_hold.generation)) {
        const u32 index = fader_parameter_index(mode);
        for (u32 track = 0; track < pattern_cc::kTracks; ++track) {
            if (track_parameter(track, index) != fader_hold.saved[track])
                set_live_parameter(track, index, fader_hold.saved[track]);
        }
    }
    clear_fader_hold();
}
void restore_perf_send_track(u32 column) {
    if (column >= 8) return;
    if (!perf_send_hold[column].count && !perf_send_hold[column].project) return;
    const u32 project = perf_send_hold[column].project;
    const u32 generation = perf_send_hold[column].generation;
    const i32 saved1 = perf_send_hold[column].saved1;
    const i32 saved2 = perf_send_hold[column].saved2;
    perf_send_hold[column].count = 0;
    perf_send_hold[column].project = 0;
    perf_send_hold[column].generation = 0;
    u32 current;
    if (!loaded_project(current) ||
        !fader_restore_allowed(current, word(kProjectGeneration), project, generation))
        return;
    if (track_parameter(column, kPatternSend1Param) != saved1)
        set_live_parameter(column, kPatternSend1Param, saved1);
    if (track_parameter(column, kPatternSend2Param) != saved2)
        set_live_parameter(column, kPatternSend2Param, saved2);
}
void restore_perf_send_hold(u32 pad) {
    if (pad >= kPads || !perf_send_pad[pad]) return;
    perf_send_pad[pad] = 0;
    const u32 column = pad % 8u;
    if (!perf_send_hold[column].count) return;
    --perf_send_hold[column].count;
    if (!perf_send_hold[column].count) restore_perf_send_track(column);
}
void restore_perf_send_holds() {
    for (u32 pad = 0; pad < kPads; ++pad) perf_send_pad[pad] = 0;
    for (u32 column = 0; column < 8; ++column) restore_perf_send_track(column);
}
void end_fader_modes() {
    restore_fader_hold();
    restore_perf_send_holds();
    fader_latch = kPatternSendModeOff;
    fader_latch_before = kPatternSendModeOff;
    fader_button = 0;
    keys_fader_button = 0;
    keys_fader_before = 0;
    fader_press_us = 0;
}
bool fader_hold_valid() {
    if (!fader_hold.mode) return false;
    u32 project;
    if (loaded_project(project) &&
        fader_restore_allowed(project, word(kProjectGeneration),
                              fader_hold.project, fader_hold.generation)) return true;
    clear_fader_hold();  // project changed: never restore old words
    return false;
}
void begin_fader_hold(u32 mode) {
    u32 project;
    if (!loaded_project(project) || !mode) return;
    restore_fader_hold();
    const u32 index = fader_parameter_index(mode);
    fader_hold.project = project;
    fader_hold.generation = word(kProjectGeneration);
    fader_hold.mode = static_cast<u8>(mode);
    fader_hold.changed = 0;
    for (u32 track = 0; track < pattern_cc::kTracks; ++track) {
        const i32 value = track_parameter(track, index);
        fader_hold.saved[track] = value;
        fader_hold.target[track] = value;
    }
}
void refresh_fader_hold() {
    if (!fader_hold_valid()) return;
    const u32 index = fader_parameter_index(fader_hold.mode);
    for (u32 track = 0; track < pattern_cc::kTracks; ++track) {
        if (track_parameter(track, index) != fader_hold.target[track])
            set_live_parameter(track, index, fader_hold.target[track]);
    }
}
void fader_button_press(u32 number) {
    if (fader_button) return;
    fader_button = static_cast<u8>(number);
    fader_latch_before = fader_latch;
    fader_latch = kPatternSendModeOff;
    fader_press_us = clock_us;
    begin_fader_hold(fader_mode_for_cc(number));
}
void fader_button_release(u32 number) {
    if (fader_button != number) return;
    const bool changed = fader_hold.mode && fader_hold.changed;
    restore_fader_hold();
    if (!changed)
        fader_latch = static_cast<u8>(fader_toggle_after(fader_latch_before, number));
    fader_latch_before = kPatternSendModeOff;
    fader_button = 0;
    fader_press_us = 0;
}
void handle_fader_button(u32 number, u32 value) {
    if (value) fader_button_press(number);
    else fader_button_release(number);
}
bool keys_fader_temp() {
    return keys_fader_button && fader_hold.mode && fader_hold_valid();
}
void keys_fader_button_press(u32 number) {
    if (keys_fader_button || !keys_column8_active()) return;
    const u32 mode = fader_mode_for_cc(number);
    if (!mode) return;
    keys_fader_button = static_cast<u8>(number);
    keys_fader_before = static_cast<u8>(keys_column8());
    begin_fader_hold(mode);
    if (!fader_hold.mode) {
        keys_fader_button = 0;
        keys_fader_before = 0;
    }
}
void keys_fader_button_release(u32 number) {
    if (keys_fader_button != number) return;
    const bool had_hold = fader_hold.mode != 0;
    const bool changed = had_hold && fader_hold.changed;
    const u32 before = keys_fader_before;
    restore_fader_hold();
    if (had_hold && !changed) {
        const u32 target = keys_column8_view_for_cc(number);
        keys_column8_page = static_cast<u8>(before == target ? kKeysColumn8Patterns1 : target);
    } else {
        keys_column8_page = static_cast<u8>(before);
    }
    keys_fader_button = 0;
    keys_fader_before = 0;
}
void keys_handle_fader_button(u32 number, u32 value) {
    if (value) keys_fader_button_press(number);
    else keys_fader_button_release(number);
}
void apply_keys_fader_pad(u32 row_up) {
    if (!keys_fader_button || !fader_hold.mode) return;
    if (!keys_column8_active() || current_track >= kKeysTracks) return;
    if (!fader_hold_valid()) return;
    if (fader_hold.mode == kPatternSendModeVolume && row_up == kPatternVolumeRowMute) {
        toggle_track_mute(current_track);
        fader_hold.changed = 1;
        return;
    }
    if (row_up >= kPatternVolumeLevels) return;
    const i32 value = fader_hold.mode == kPatternSendModeVolume
        ? pattern_volume_level_word(row_up) : pattern_send_level_word(row_up);
    if (value != fader_hold.target[current_track]) fader_hold.changed = 1;
    fader_hold.target[current_track] = value;
    set_live_parameter(current_track, fader_parameter_index(fader_hold.mode), value);
}
void keys_column8_pad_press(u32 row_up) {
    if (keys_fader_button) {
        apply_keys_fader_pad(row_up);
        return;
    }
    keys_column8_press(7, row_up);
}
void shift_pad_button(u32 value) {
    shift_pad_held = value ? 1 : 0;
}
void scene_button_press() {
    scene_held = 1;
    if (current_mode != kModeScenes) return;
    if (scene_delete_mode) {
        scene_delete_mode = 0;
        scene_down = 0;
        scene_hold_started = 0;
        scene_press_us = 0;
        return;
    }
    scene_down = 1;
    scene_hold_started = 0;
    scene_press_us = clock_us;
}
void scene_button_release() {
    scene_held = 0;
    scene_down = 0;
    scene_hold_started = 0;
    scene_press_us = 0;
    if (scene_saved_during_hold) {
        scene_saved_during_hold = 0;
        if (current_mode == kModeScenes) set_mode(kModePatterns);
    }
}
// Session press starts a tap candidate, or leaves the Pattern delete view
// without switching mode. A hold in Pattern view enters delete view from
// settings_poll(). Release performs the Pattern/Performance switch only for a
// short tap.
void session_button_press() {
    if (current_mode == kModePatterns && pattern_delete_mode) {
        leave_pattern_delete_view();
        session_down = 0;
        session_hold_started = 0;
        session_press_us = 0;
        return;
    }
    session_down = 1;
    session_hold_started = 0;
    session_press_us = clock_us;
}
void session_button_release() {
    const bool was_down = session_down != 0;
    const bool held = session_hold_started != 0;
    session_down = 0;
    session_hold_started = 0;
    session_press_us = 0;
    if (!was_down) return;
    if (current_mode == kModePatterns && held) return;
    set_mode(session_release_mode(current_mode));
}
// A pad press on a latched fader page persists the value; on a held button it
// changes every track column's live word only and is restored on release.
void apply_fader_pad(u32 column, u32 row_up) {
    if (current_bank >= kTrackBanks) return;
    const u32 track = current_bank * 8u + column;
    if (track >= pattern_cc::kTracks) return;
    if (fader_hold.mode) {
        if (!fader_hold_valid()) return;
        if (fader_hold.mode == kPatternSendModeVolume && row_up == kPatternVolumeRowMute) {
            toggle_track_mute(track);
            return;
        }
        if (row_up >= kPatternVolumeLevels ||
            (fader_hold.mode == kPatternSendModeVolume && row_up == kPatternVolumeRowMute))
            return;
        const i32 value = fader_hold.mode == kPatternSendModeVolume
            ? pattern_volume_level_word(row_up) : pattern_send_level_word(row_up);
        if (value != fader_hold.target[track]) fader_hold.changed = 1;
        fader_hold.target[track] = value;
        set_live_parameter(track, fader_parameter_index(fader_hold.mode), value);
        return;
    }
    const u32 mode = fader_latch;
    if (!mode) return;
    u32 project;
    if (!loaded_project(project)) return;
    if (mode == kPatternSendModeVolume) {
        if (row_up == kPatternVolumeRowMute) { toggle_track_mute(track); return; }
        if (row_up >= kPatternVolumeLevels) return;
        set_stored_parameter(track, kPatternVolumeParam, pattern_volume_level_word(row_up));
        return;
    }
    if (!is_send_mode(mode)) return;
    set_stored_parameter(track, send_parameter_index(mode), pattern_send_level_word(row_up));
}
u32 send_fader_value(u32 track) {
    if (track >= pattern_cc::kTracks) return 0xffffffffu;
    if (fader_hold.mode) {
        if (!fader_hold_valid()) return 0xffffffffu;
        const i32 value = fader_hold.target[track];
        const u32 word = value < 0 ? 0u : static_cast<u32>(value);
        return fader_hold.mode == kPatternSendModeVolume ? pattern_volume_fader_row(word)
                                                         : pattern_send_fader_row(word);
    }
    const u32 mode = fader_latch;
    if (!mode) return 0xffffffffu;
    u32 project;
    if (!loaded_project(project)) return 0xffffffffu;
    const i32 value = track_parameter(track, fader_parameter_index(mode));
    const u32 word = value < 0 ? 0u : static_cast<u32>(value);
    return mode == kPatternSendModeVolume ? pattern_volume_fader_row(word)
                                          : pattern_send_fader_row(word);
}

u8 held_code(u32 note) { return static_cast<u8>(note + 1u); }
u32 held_mapped(u8 code) { return code ? static_cast<u32>(code) - 1u : 0xffffffffu; }
// True when any held pad maps to this pitch on this track. Used to pick a
// safe no-op release pitch that cannot collide with a physically held pad.
bool held_pitch_elsewhere(u32 pad, u32 track, u32 note) {
    for (u32 i = 0; i < kPads; ++i) {
        if (i == pad) continue;
        const u8 code = held[i];
        if (!code || held_mapped(code) != note) continue;
        if (held_track_for(i) == track) return true;
    }
    return false;
}
// True when another held pad on this track owns a sounding stock note for the
// same pitch. Suppressed duplicate pads do not own a note, so they never block
// a new press on the same pitch.
bool pitch_owned_elsewhere(u32 pad, u32 track, u32 note) {
    for (u32 i = 0; i < kPads; ++i) {
        if (i == pad || !held_owner[i]) continue;
        const u8 code = held[i];
        if (!code || held_mapped(code) != note) continue;
        if (held_track_for(i) == track) return true;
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
void silence_note(u8* record) {
    record[2] = 0;
    record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
}
u32 suppress_note_on(u8* record, u32 pad) {
    // Velocity 0 sends stock down its release path; note_off recognises the
    // pad's pending marker and turns that synthetic release into a no-op.
    suppress_pending[pad] = 1;
    silence_note(record);
    return current_track;
}
}

bool held_on_track(u32 track, u32 note) {
    for (u32 i = 0; i < kPads; ++i) {
        if (!held_owner[i]) continue;
        const u8 code = held[i];
        if (!code || held_mapped(code) != note) continue;
        if (held_track_for(i) == track) return true;
    }
    return false;
}
// --- STUCK-NOTE PROBE -------------------------------------------------------
// Keys-mode stuck-note probe: writes user/keys_probe.txt and nothing else.
// This is a permanent diagnostic; keep this block and its probe:: calls.
#if defined(__bfin__)
namespace probe {
const u32 kFileOpen = 0x8fed0348, kFileWrite = 0x8fed0780, kFileClose = 0x8fed00ae;
const char kPath[] = "user/keys_probe.txt";
const u32 kPlaying = 0x860c9b39;
const u32 kRingSize = 64, kRingMask = 63, kBufferSize = 8192;
enum Kind { kNoteOn = 1, kNoteOff = 2, kBrain = 3, kMidiIn = 4, kUsbMidi = 5 };
struct Event {
    u8 kind, mode, selected, pad;
    u8 held_before, held_after, htr_before, htr_after;
    u8 in_status, in_note, in_vel, in_flags;
    u8 out_note, out_vel, out_flags, ret;
    u8 map_before, tbl_before, brain_held, flags10;
    u32 clock, seq;
};
struct NotePre {
    u8 mode, selected, pad, held_before, htr_before;
    u8 in_status, in_note, in_vel, in_flags;
};
volatile Event ring[kRingSize];
volatile u8 head, tail;
volatile u32 seq_no, dropped;
char text[kBufferSize];
u32 used, boot_us, last_snap_us, last_flush_us;
u8 last_mode = 0xff, last_sel = 0xff, last_play = 0xff, last_stock_sel = 0xff;
bool started, dirty;
struct Line {
    char b[360];
    u32 n;
    Line() : n(0) {}
    void ch(char c) { if (n + 1 < sizeof b) b[n++] = c; }
    void str(const char* s) { while (*s) ch(*s++); }
    void num(u32 v) {
        char d[10];
        u32 k = 0;
        if (!v) ch('0');
        else {
            while (v) { d[k++] = static_cast<char>('0' + v % 10u); v /= 10u; }
            while (k) ch(d[--k]);
        }
    }
    void hex(u32 v, u32 digits) {
        static const char digits_text[] = "0123456789abcdef";
        for (u32 i = digits; i--;) ch(digits_text[(v >> (4u * i)) & 15u]);
    }
    void key(const char* name) { ch(' '); str(name); ch('='); }
};
void append(const Line& l) {
    if (l.n + 1u > kBufferSize) return;
    if (used + l.n + 1u > kBufferSize) {
        // Rolling window: drop the oldest lines so the newest stay in RAM.
        const u32 target = kBufferSize / 2u;
        u32 drop = 0;
        while (drop < used && drop < target) {
            while (drop < used && text[drop] != '\n') ++drop;
            if (drop < used) ++drop;
        }
        if (drop == 0 || drop >= used) drop = used;
        for (u32 i = drop; i < used; ++i) text[i - drop] = text[i];
        used -= drop;
    }
    if (used + l.n + 1u > kBufferSize) return;
    for (u32 i = 0; i < l.n; ++i) text[used++] = l.b[i];
    text[used++] = '\n';
    dirty = true;
}
void label_ms(Line& l, u32 now) { l.key("ms"); l.num((now - boot_us) / 1000u); }
u32 playing_now() { return (byte(kPlaying) || byte(kPlaying + 1u)) ? 1u : 0u; }
void push(const Event& e) {
    const u8 h = head;
    const u8 next = static_cast<u8>((h + 1u) & kRingMask);
    if (next == tail) { ++dropped; return; }
    volatile Event& slot = ring[h];
    slot.kind = e.kind; slot.mode = e.mode; slot.selected = e.selected; slot.pad = e.pad;
    slot.held_before = e.held_before; slot.held_after = e.held_after;
    slot.htr_before = e.htr_before; slot.htr_after = e.htr_after;
    slot.in_status = e.in_status; slot.in_note = e.in_note;
    slot.in_vel = e.in_vel; slot.in_flags = e.in_flags;
    slot.out_note = e.out_note; slot.out_vel = e.out_vel; slot.out_flags = e.out_flags;
    slot.ret = e.ret; slot.map_before = e.map_before; slot.tbl_before = e.tbl_before;
    slot.brain_held = e.brain_held;
    slot.flags10 = e.flags10;
    slot.clock = clock_us;
    slot.seq = ++seq_no;
    head = next;
}
NotePre pre_note(const u8* record) {
    NotePre p = {};
    p.mode = current_mode;
    p.selected = current_track;
    p.pad = 0xff;
    p.htr_before = kCurrentTrackPad;
    if (!record) return p;
    p.in_status = record[0]; p.in_note = record[1];
    p.in_vel = record[2]; p.in_flags = record[0x11];
    u32 column, row_up;
    if ((p.in_status == 0x90 || p.in_status == 0x80) &&
        grid_cell(p.in_note, column, row_up)) {
        const u32 pad = pad_index(column, row_up);
        p.pad = static_cast<u8>(pad);
        p.held_before = held[pad];
        p.htr_before = held_track[pad];
    }
    return p;
}
void post_note(u8 kind, const NotePre& pre, const u8* record, u32 track) {
    if (!record || !pattern_cc::enabled()) return;
    const bool release = pre.in_status == 0x80 ||
        (pre.in_status == 0x90 && pre.in_vel == 0);
    if (kind == kNoteOn && pre.in_status != 0x90) return;
    if (kind == kNoteOff && !release) return;
    if (pre.mode != kModeKeys && pre.mode != kModePerformance && pre.pad == 0xff)
        return;
    Event e = {};
    e.kind = kind;
    e.mode = pre.mode; e.selected = pre.selected; e.pad = pre.pad;
    e.held_before = pre.held_before;
    e.htr_before = pre.htr_before;
    e.htr_after = kCurrentTrackPad;
    if (pre.pad < kPads) {
        e.held_after = held[pre.pad];
        e.htr_after = held_track[pre.pad];
    }
    e.in_status = pre.in_status; e.in_note = pre.in_note;
    e.in_vel = pre.in_vel; e.in_flags = pre.in_flags;
    e.out_note = record[1]; e.out_vel = record[2]; e.out_flags = record[0x11];
    e.ret = track < 16u ? static_cast<u8>(track) : 0xff;
    if (kind == kNoteOff && track < 16u) {
        e.map_before = note_active(track, record[1]) ? 1u : 0u;
        e.tbl_before = note_in_table(track, record[1]) ? 1u : 0u;
    }
    push(e);
}
Event current_event(u8 kind) {
    Event e = {};
    e.kind = kind;
    e.mode = current_mode;
    e.selected = current_track;
    e.pad = 0xff;
    e.htr_before = kCurrentTrackPad;
    e.htr_after = kCurrentTrackPad;
    return e;
}
void midi_in(const u8* record) {
    if (!record) return;
    Event e = current_event(kMidiIn);
    e.in_status = record[0];
    e.in_note = record[1];
    e.in_vel = record[2];
    e.flags10 = record[0x10];
    e.in_flags = record[0x11];
    u32 column, row_up;
    if ((e.in_status == 0x90 || e.in_status == 0x80) &&
        grid_cell(e.in_note, column, row_up))
        e.pad = static_cast<u8>(pad_index(column, row_up));
    push(e);
}
void usb_midi(const u8* request) {
    if (!request) return;
    const u32 base = reinterpret_cast<u32>(request);
    const u32 status = word(base + 0x10u);
    u32 actual = word(base + 0x18u);
    const u32 buffer = word(base + 0x2cu);
    if (actual > 64u) actual = 64u;
    if (status != 0u || !buffer || actual == 0u) {
        Event e = current_event(kUsbMidi);
        e.out_note = static_cast<u8>(status & 0xffu);
        e.out_vel = static_cast<u8>(actual);
        e.ret = 0xff;
        e.flags10 = 1;
        push(e);
        return;
    }
    const u8* data = reinterpret_cast<const u8*>(static_cast<u32>(buffer));
    const u32 packets = actual / 4u;
    for (u32 i = 0; i < packets; ++i) {
        Event e = current_event(kUsbMidi);
        e.in_status = data[i * 4u];
        e.in_note = data[i * 4u + 1u];
        e.in_vel = data[i * 4u + 2u];
        e.in_flags = data[i * 4u + 3u];
        e.out_vel = static_cast<u8>(actual);
        e.ret = static_cast<u8>(i);
        push(e);
    }
    if (actual % 4u) {
        Event e = current_event(kUsbMidi);
        e.out_vel = static_cast<u8>(actual);
        e.ret = 0xfe;
        e.flags10 = static_cast<u8>(actual % 4u);
        push(e);
    }
}
u32 brain_last_in[16], brain_last_out[16];
u8 brain_last_held[16], brain_valid[16];
void brain_event(u32 track, u32 note_in, u32 note_out) {
    if (track >= 16u) return;
    const u8 held_now = held_on_track(track, note_in) ? 1u : 0u;
    if (brain_valid[track] && brain_last_in[track] == note_in &&
        brain_last_out[track] == note_out && brain_last_held[track] == held_now) return;
    brain_valid[track] = 1;
    brain_last_in[track] = note_in; brain_last_out[track] = note_out;
    brain_last_held[track] = held_now;
    Event e = current_event(kBrain);
    e.in_note = note_in; e.out_note = note_out;
    e.ret = static_cast<u8>(track); e.brain_held = held_now;
    push(e);
}
void format_event(Line& l, const Event& e) {
    if (e.kind == kUsbMidi) {
        l.str("kp usb");
        label_ms(l, e.clock);
        l.key("s"); l.num(e.seq);
        l.key("len"); l.num(e.out_vel);
        if (e.ret == 0xff) {
            l.key("err"); l.hex(e.out_note, 2);
            return;
        }
        if (e.ret == 0xfe) {
            l.key("tail"); l.num(e.flags10);
            return;
        }
        l.key("i"); l.num(e.ret);
        l.key("b"); l.hex(e.in_status, 2); l.ch(' ');
        l.hex(e.in_note, 2); l.ch(' ');
        l.hex(e.in_vel, 2); l.ch(' ');
        l.hex(e.in_flags, 2);
        return;
    }
    if (e.kind == kMidiIn) {
        l.str("kp midi");
        label_ms(l, e.clock);
        l.key("s"); l.num(e.seq);
        l.key("m"); l.num(e.mode);
        l.key("sel"); l.num(e.selected);
        l.key("st"); l.hex(e.in_status, 2);
        l.key("d1"); l.num(e.in_note);
        l.key("d2"); l.num(e.in_vel);
        l.key("f10"); l.hex(e.flags10, 2);
        l.key("f11"); l.hex(e.in_flags, 2);
        l.key("pad");
        if (e.pad < kPads) {
            l.num(e.pad); l.ch('('); l.num(e.pad % 8u); l.ch(',');
            l.num(e.pad / 8u); l.ch(')');
        } else l.str("-");
        return;
    }
    l.str("kp ev ");
    if (e.kind == kNoteOn) l.str("on");
    else if (e.kind == kNoteOff) l.str("off");
    else l.str("brain");
    label_ms(l, e.clock);
    l.key("s"); l.num(e.seq);
    l.key("m"); l.num(e.mode);
    l.key("sel"); l.num(e.selected);
    if (e.kind == kBrain) {
        l.key("in"); l.num(e.in_note);
        l.key("out"); l.num(e.out_note);
        l.key("tr"); l.num(e.ret);
        l.key("held"); l.num(e.brain_held);
        return;
    }
    l.key("st"); l.hex(e.in_status, 2);
    l.key("in"); l.num(e.in_note);
    l.key("v"); l.num(e.in_vel);
    l.key("f"); l.hex(e.in_flags, 2);
    l.key("out"); l.num(e.out_note);
    l.key("ov"); l.num(e.out_vel);
    l.key("of"); l.hex(e.out_flags, 2);
    l.key("ret"); if (e.ret < 16u) l.num(e.ret); else l.str("?");
    l.key("pad");
    if (e.pad < kPads) {
        l.num(e.pad); l.ch('('); l.num(e.pad % 8u); l.ch(','); l.num(e.pad / 8u); l.ch(')');
    } else l.str("-");
    l.key("held");
    if (e.held_before) l.num(static_cast<u32>(e.held_before) - 1u); else l.str("-");
    l.ch('>');
    if (e.held_after) l.num(static_cast<u32>(e.held_after) - 1u); else l.str("-");
    l.key("htr");
    if (e.htr_before == kCurrentTrackPad) l.str("sel"); else l.num(e.htr_before);
    l.ch('>');
    if (e.htr_after == kCurrentTrackPad) l.str("sel"); else l.num(e.htr_after);
    if (e.kind == kNoteOff) {
        l.key("map"); l.num(e.map_before);
        l.key("tbl"); l.num(e.tbl_before);
    }
}
u32 map_count(u32 track) {
    if (track >= kKeysTracks) return 0;
    u32 count = 0;
    for (u32 note = 0; note < 128u; ++note)
        if (note_active(track, note)) ++count;
    return count;
}
u32 table_count(u32 track, u32 all_count) {
    u32 count = 0;
    for (u32 i = 0; i < all_count; ++i) {
        const u32 entry = kNoteTable + i * kNoteTableBytes;
        if (byte(entry + 0xcu) == track && byte(entry + 0xdu) < 128u) ++count;
    }
    return count;
}
void snapshot(u32 now) {
    Line l;
    l.str("kp snap");
    label_ms(l, now);
    l.key("m"); l.num(current_mode);
    l.key("sel"); l.num(current_track);
    l.key("stockSel"); l.num(byte(0x840a0534));
    l.key("play"); l.num(playing_now());
    l.key("ptr"); l.hex(word(kProject), 8);
    l.key("gen"); l.hex(word(kProjectGeneration), 8);
    l.key("held");
    u32 held_count = 0;
    for (u32 i = 0; i < kPads; ++i) {
        if (!held[i]) continue;
        if (held_count < 6u) {
            l.ch(' '); l.num(i); l.ch(':'); l.num(held_track_for(i)); l.ch(':');
            l.num(held_mapped(held[i])); l.ch(':');
            l.num(held_owner[i] ? 1u : 0u);
        }
        ++held_count;
    }
    if (!held_count) l.ch('-');
    else if (held_count > 6u) { l.ch('+'); l.num(held_count); }
    const u32 sel = current_track;
    l.key("map");
    u32 selected_map = 0;
    if (sel < kKeysTracks) {
        for (u32 note = 0; note < 128u; ++note) {
            if (!note_active(sel, note)) continue;
            if (selected_map < 6u) { l.ch(' '); l.num(note); }
            ++selected_map;
        }
    }
    if (!selected_map) l.ch('-');
    else if (selected_map > 6u) { l.ch('+'); l.num(selected_map); }
    u32 all_count = word(kNoteTableCount);
    if (all_count > kNoteTableEntries) all_count = kNoteTableEntries;
    l.key("tbl");
    u32 selected_table = 0;
    if (sel < kKeysTracks) {
        for (u32 i = 0; i < all_count; ++i) {
            const u32 entry = kNoteTable + i * kNoteTableBytes;
            if (byte(entry + 0xcu) != sel || byte(entry + 0xdu) >= 128u) continue;
            if (selected_table < 6u) { l.ch(' '); l.num(byte(entry + 0xdu)); }
            ++selected_table;
        }
    }
    if (!selected_table) l.ch('-');
    else if (selected_table > 6u) { l.ch('+'); l.num(selected_table); }
    l.key("mapTr");
    bool any_map = false;
    for (u32 t = 0; t < kKeysTracks; ++t) {
        const u32 count = map_count(t);
        if (!count) continue;
        l.ch(' '); l.num(t); l.ch(':'); l.num(count);
        any_map = true;
    }
    if (!any_map) l.ch('-');
    l.key("tblTr");
    bool any_table = false;
    for (u32 t = 0; t < kKeysTracks; ++t) {
        const u32 count = table_count(t, all_count);
        if (!count) continue;
        l.ch(' '); l.num(t); l.ch(':'); l.num(count);
        any_table = true;
    }
    if (!any_table) l.ch('-');
    l.key("tblAll"); l.num(all_count);
    l.key("drop"); l.num(dropped);
    append(l);
}
bool state_active() {
    for (u32 i = 0; i < kPads; ++i) if (held[i]) return true;
    u32 all_count = word(kNoteTableCount);
    if (all_count > kNoteTableEntries) all_count = kNoteTableEntries;
    for (u32 t = 0; t < kKeysTracks; ++t)
        if (map_count(t) || table_count(t, all_count)) return true;
    return false;
}
void flush(u32 now, bool force) {
    if (!dirty || !used) return;
    const u32 since = now - last_flush_us;
    if (!force && since < 1000000u && since < 0x80000000u) return;
    void* file = stock<void*(const char*, const char*)>(kFileOpen)(kPath, "wb");
    if (!file) { last_flush_us = now; return; }
    stock<u32(const void*, u32, u32, void*)>(kFileWrite)(text, 1, used, file);
    stock<int(void*)>(kFileClose)(file);
    dirty = false;
    last_flush_us = now;
}
void tick(u32 now_us) {
    if (!started) {
        started = true;
        boot_us = now_us;
        last_snap_us = now_us;
        last_flush_us = now_us;
        last_mode = current_mode; last_sel = current_track;
        last_play = static_cast<u8>(playing_now());
        last_stock_sel = byte(0x840a0534);
        Line l;
        l.str("kp start v6");
        label_ms(l, now_us);
        l.key("m"); l.num(current_mode);
        l.key("sel"); l.num(current_track);
        l.key("play"); l.num(playing_now());
        l.key("ptr"); l.hex(word(kProject), 8);
        l.key("gen"); l.hex(word(kProjectGeneration), 8);
        append(l);
    }
    for (;;) {
        const u8 t = tail;
        if (t == head) break;
        volatile Event& slot = ring[t];
        Event e = {};
        e.kind = slot.kind; e.mode = slot.mode; e.selected = slot.selected; e.pad = slot.pad;
        e.held_before = slot.held_before; e.held_after = slot.held_after;
        e.htr_before = slot.htr_before; e.htr_after = slot.htr_after;
        e.in_status = slot.in_status; e.in_note = slot.in_note;
        e.in_vel = slot.in_vel; e.in_flags = slot.in_flags;
        e.out_note = slot.out_note; e.out_vel = slot.out_vel; e.out_flags = slot.out_flags;
        e.ret = slot.ret; e.map_before = slot.map_before; e.tbl_before = slot.tbl_before;
        e.brain_held = slot.brain_held; e.flags10 = slot.flags10;
        e.clock = slot.clock; e.seq = slot.seq;
        tail = static_cast<u8>((t + 1u) & kRingMask);
        Line l;
        format_event(l, e);
        append(l);
    }
    const u8 play = static_cast<u8>(playing_now());
    const u8 stock_sel = byte(0x840a0534);
    const bool changed = current_mode != last_mode || current_track != last_sel ||
        play != last_play || stock_sel != last_stock_sel;
    if (changed) {
        last_mode = current_mode; last_sel = current_track;
        last_play = play; last_stock_sel = stock_sel;
    }
    bool do_snapshot = changed;
    if (!do_snapshot && state_active()) {
        const u32 since = now_us - last_snap_us;
        if (since >= 1000000u && since < 0x80000000u) do_snapshot = true;
    }
    if (do_snapshot) {
        snapshot(now_us);
        last_snap_us = now_us;
    }
    flush(now_us, changed);
}
}
#endif

u32 keys_corner() {
    if (!keys_column8_active()) return kKeysCornerNone;
    return keys_corner_page_current();
}
u32 keys_column8() {
    if (!keys_column8_active()) return kKeysColumn8None;
    if (keys_fader_temp()) return keys_column8_view_for_mode(fader_hold.mode);
    const u32 page = keys_column8_page <= kKeysColumn8Send2
        ? keys_column8_page : kKeysColumn8Patterns1;
    if (page == kKeysColumn8Patterns2 &&
        !keys_patterns2_available(current_track)) return kKeysColumn8Patterns1;
    return page;
}
u32 pattern_create_shift() {
    if (!pattern_cc::enabled()) return 0;
    if (current_mode == kModePatterns) return shift_pad_held ? 1u : 0u;
    if (current_mode == kModeKeys) {
        const u32 page = keys_column8();
        if (page == kKeysColumn8Patterns1 || page == kKeysColumn8Patterns2)
            return shift_pad_held ? 1u : 0u;
    }
    return 0;
}
u32 keys_column8_fader() {
    if (!keys_column8_active() || current_track >= kKeysTracks)
        return kKeysColumn8None;
    const u32 page = keys_column8();
    if (page == kKeysColumn8Velocity)
        return drum_track() ? drum_velocity_level : keys_velocity_level;
    u32 index;
    if (page == kKeysColumn8Volume) index = kPatternVolumeParam;
    else if (page == kKeysColumn8Send1) index = kPatternSend1Param;
    else if (page == kKeysColumn8Send2) index = kPatternSend2Param;
    else return kKeysColumn8None;
    i32 value = 0;
    if (keys_fader_temp()) {
        value = fader_hold.target[current_track];
    } else {
        u32 project;
        if (!loaded_project(project)) return kKeysColumn8None;
        value = track_parameter(current_track, index);
    }
    const u32 word = value < 0 ? 0u : static_cast<u32>(value);
    return page == kKeysColumn8Volume ? pattern_volume_fader_row(word)
                                      : pattern_send_fader_row(word);
}

u32 brain_note(u32 track, u32 note, const void* flags) {
    // Stock's Brain map (8d58c250) snaps live notes to the Brain scale. Drum
    // tracks play non-tonal sample notes, and Launchpad-held notes must keep
    // their mapped pitch so the release always matches: both stay unchanged.
    u32 result;
    if (pattern_cc::enabled()) {
        if (track < pattern_cc::kTracks && held_on_track(track, note)) result = note & 0xffu;
        else if (track < pattern_cc::kTracks &&
                 stock<u32(u32)>(0x8d5b79f0)(stock<u32(u32)>(0x8d58781c)(track)) != 0)
            result = note & 0xffu;
        else result = stock<u32(u32, u32, const void*)>(0x8d58c250)(track, note, flags);
    } else {
        result = stock<u32(u32, u32, const void*)>(0x8d58c250)(track, note, flags);
    }
#if defined(__bfin__)
    probe::brain_event(track, note, result);
#endif
    return result;
}

u32 note_on_impl(u8* record) {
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
    if (current_mode == kModeKeys) sync_keys_track();
    const u32 pad = pad_index(column, row_up);
    const u8 velocity = record[2];
    if (!velocity) {
        // A Launchpad release (note on, velocity 0): stock takes its release
        // path and calls the note-off handler, which maps the held note back.
        if (current_mode == kModeKeys) {
            bool modifier_up = false;
            if (drum_track()) {
                if (drum_velocity_cell(column, row_up, modifier_up)) {
                    if (modifier_up) drum_velocity_up = 0; else drum_velocity_down = 0;
                }
            } else if (keys_page_layout && hybrid_bend_cell(column, row_up, modifier_up)) {
                if (modifier_up) keys_bend_up = 0; else keys_bend_down = 0;
            }
        }
        release_clear_hold(pad);
        release_undo_hold(pad);
        if (settings_custom_cell(column, row_up)) custom_edit_held = 0;
        restore_perf_send_hold(pad);
        if (delete_hold_pad == pad) release_delete_hold();
        if (pattern_copy_active && pad == pattern_copy_pad) {
            pattern_copy_active = 0;
            pattern_copy_pad = kNoPad;
            pattern_copy_track = 0;
            pattern_copy_source = 0;
        }
        if (suppress_pending[pad]) suppress_pending[pad] = 0;
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        return current_track;
    }
    if (current_mode == kModeSettings) {
        settings_pad(column, row_up);
        return suppress_note_on(record, pad);
    }
    if (current_mode == kModePerformance) {
        u32 note = 0;
        i32 send_word = 0;
        if (performance_cell(column, row_up, note)) {
            if (held[pad]) return suppress_note_on(record, pad);
            held[pad] = held_code(note);
            held_track[pad] = static_cast<u8>(kPunchInTrack);
            held_owner[pad] = 1;
            record[1] = static_cast<u8>(note);
            return kPunchInTrack;
        }
        if (performance_tape_cell(column, row_up, note)) {
            if (held[pad]) return suppress_note_on(record, pad);
            held[pad] = held_code(note);
            held_track[pad] = static_cast<u8>(kTapeTrack);
            held_owner[pad] = 1;
            record[1] = static_cast<u8>(note);
            return kTapeTrack;
        }
        if (performance_send_cell(column, row_up, send_word)) {
            if (perf_send_pad[pad]) return suppress_note_on(record, pad);
            u32 project;
            if (loaded_project(project)) {
                if (!perf_send_hold[column].count) {
                    perf_send_hold[column].project = project;
                    perf_send_hold[column].generation = word(kProjectGeneration);
                    perf_send_hold[column].saved1 = track_parameter(column, kPatternSend1Param);
                    perf_send_hold[column].saved2 = track_parameter(column, kPatternSend2Param);
                }
                ++perf_send_hold[column].count;
                perf_send_pad[pad] = 1;
                set_live_parameter(column, kPatternSend1Param, send_word);
                set_live_parameter(column, kPatternSend2Param, send_word);
            }
            return suppress_note_on(record, pad);
        }
        silence_note(record);
        return current_track;
    }
    if (current_mode == kModeKeys) {
        if (loopview_active()) {
            loopview_press(column, row_up);
            return suppress_note_on(record, pad);
        }
        u32 mapped, track = current_track;
        const bool drum = drum_track();
        if (drum) {
            if (column == 7) {
                keys_column8_pad_press(row_up);
                return suppress_note_on(record, pad);
            }
            if (handle_hybrid_controls(column, row_up))
                return suppress_note_on(record, pad);
            bool velocity_up = false;
            if (drum_velocity_cell(column, row_up, velocity_up)) {
                if (velocity_up) drum_velocity_up = 1; else drum_velocity_down = 1;
                return suppress_note_on(record, pad);
            }
            // Shift pad + drum pad mutes or restores that pad's saved level.
            if (shift_pad_held) {
                if (drum_cell(column, row_up, mapped) &&
                    drum_note_has_sample(track, mapped))
                    toggle_drum_mute(track, mapped);
                return suppress_note_on(record, pad);
            }
            if (!drum_cell(column, row_up, mapped) ||
                !drum_note_has_sample(track, mapped)) {
                return suppress_note_on(record, pad);
            }
            if (volume_muted(drum_note_level(track, mapped)))
                return suppress_note_on(record, pad);
        } else if (keys_page_layout) {
            if (column == 7) {
                keys_column8_pad_press(row_up);
                return suppress_note_on(record, pad);
            }
            if (handle_hybrid_controls(column, row_up))
                return suppress_note_on(record, pad);
            bool bend_up = false;
            if (hybrid_bend_cell(column, row_up, bend_up)) {
                if (bend_up) keys_bend_up = 1; else keys_bend_down = 1;
                return suppress_note_on(record, pad);
            }
            if (!hybrid_grid_cell(column, row_up))
                return suppress_note_on(record, pad);
            {
                u32 mask = 0;
                const u32 root = resolved_root(mask);
                mapped = key_note_mask(column, row_up, root, mask,
                                       static_cast<i32>(key_octaves[current_track]));
                if (mapped > 127u) return suppress_note_on(record, pad);
            }
        } else {
            u32 mask = 0;
            const u32 root = resolved_root(mask);
            mapped = key_note_mask(column, row_up, root, mask,
                                   static_cast<i32>(key_octaves[current_track]));
            if (mapped > 127u) return suppress_note_on(record, pad);
        }
        if (held[pad]) return suppress_note_on(record, pad);
        held[pad] = held_code(mapped);
        held_track[pad] = kCurrentTrackPad;
        held_owner[pad] = 0;
        if (pitch_owned_elsewhere(pad, track, mapped))
            return suppress_note_on(record, pad);
        held_owner[pad] = 1;
        record[1] = static_cast<u8>(mapped);
        // Keys mode velocity view: send the chosen velocity and clear the
        // fixed-velocity flag so stock uses the record velocity. Drum hits use
        // the drum velocity level (default row 5 = 96) and apply the held
        // velocity modifier (+48 or -48).
        record[2] = keys_velocity_value(
            drum ? drum_velocity_level : keys_velocity_level);
        if (drum)
            record[2] = drum_velocity_value(record[2], drum_velocity_up != 0,
                                            drum_velocity_down != 0);
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        return track;
    }
    if (current_mode == kModeScenes) {
        silence_note(record);
        u32 project;
        if (!loaded_project(project)) return current_track;
        const u32 scene = scene_for_pad_current(column, row_up);
        if (scene >= kSceneUiScenes) return current_track;
        if (scene_delete_mode) {
            delete_scene_slot(project, scene);
        } else if (scene_held && !scene_used(project, scene)) {
            if (save_scene_slot(project, scene)) {
                scene_saved_during_hold = 1;
                scene_down = 0;
                scene_hold_started = 0;
                scene_press_us = 0;
                scene_delete_mode = 0;
            }
        } else {
            pattern_cc::queue_scene(scene);
        }
        return current_track;
    }
    suppress_pending[pad] = 1;
    silence_note(record);
    u32 project;
    if (!loaded_project(project)) return current_track;
    if (pattern_delete_mode) {
        u32 track = 0, pattern = 0;
        if (!request_for_bank(record[1], current_page, current_bank, track, pattern))
            return current_track;
        if (pattern < pattern_cc::pattern_count(track) && delete_hold_pad == kNoPad) {
            delete_hold_pad = static_cast<u8>(pad);
            delete_hold_track = static_cast<u8>(track);
            delete_hold_pattern = static_cast<u8>(pattern);
            delete_hold_armed = 0;
            delete_hold_press_us = clock_us;
            delete_hold_project = project;
            delete_hold_generation = word(kProjectGeneration);
        }
        return current_track;
    }
    if (fader_hold.mode || fader_latch) {
        apply_fader_pad(column, row_up);
        return current_track;
    }
    u32 track = 0, pattern = 0;
    if (!request_for_bank(record[1], current_page, current_bank, track, pattern))
        return current_track;
    const u32 count = pattern_cc::pattern_count(track);
    if (pattern_copy_active && pattern_copy_track == track &&
        pattern != pattern_copy_source) {
        const bool empty_target =
            (pattern == count && count < pattern_cc::kPatterns) ||
            (pattern < count && pattern_cc::pattern_empty(track, pattern));
        if (empty_target) {
            pattern_cc::queue_copy(track, pattern_copy_source, pattern);
            return current_track;
        }
    }
    if (pattern >= count) {
        // With the Shift pad held, only the next pattern pad (at the count)
        // is red and creates and launches the next pattern.
        if (shift_pad_held && pattern == count && count < pattern_cc::kPatterns) {
            pattern_cc::queue_create(track);
            set_active_pattern(track, count);
        }
        return current_track;
    }
    pattern_copy_active = 1;
    pattern_copy_track = static_cast<u8>(track);
    pattern_copy_source = static_cast<u8>(pattern);
    pattern_copy_pad = static_cast<u8>(pad);
    set_active_pattern(track, pattern);
    pattern_cc::control_change(pattern_cc::kFirstCc + track, pattern + 1);
    return current_track;
}

u32 note_off_impl(u8* record) {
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
    if (current_mode == kModeKeys && !suppress_pending[pad]) {
        bool modifier_up = false;
        if (drum_track()) {
            if (drum_velocity_cell(column, row_up, modifier_up)) {
                if (modifier_up) drum_velocity_up = 0; else drum_velocity_down = 0;
            }
        } else if (keys_page_layout && hybrid_bend_cell(column, row_up, modifier_up)) {
            if (modifier_up) keys_bend_up = 0; else keys_bend_down = 0;
        }
    }
    if (suppress_pending[pad]) {
        // Synthetic release of a press that started no stock note.
        suppress_pending[pad] = 0;
        suppress_release(record);
        return current_track;
    }
    if (delete_hold_pad == pad) release_delete_hold();
    release_clear_hold(pad);
    release_undo_hold(pad);
    if (settings_custom_cell(column, row_up)) custom_edit_held = 0;
    if (current_mode == kModePerformance) restore_perf_send_hold(pad);
    if (current_mode == kModePatterns && pattern_copy_active &&
        pad == pattern_copy_pad) {
        pattern_copy_active = 0;
        pattern_copy_pad = kNoPad;
        pattern_copy_track = 0;
        pattern_copy_source = 0;
    }
    const u8 code = held[pad];
    if (!code) {
        // Not a held Keys pad in this table: a duplicate release copy or a pad
        // that started no note. Release nothing on stock.
        suppress_release(record);
        return current_track;
    }
    const u32 mapped = held_mapped(code);
    const u8 fixed_track = held_track[pad];
    const bool owner = held_owner[pad] != 0;
    held[pad] = 0;
    held_track[pad] = kCurrentTrackPad;
    held_owner[pad] = 0;
    record[1] = static_cast<u8>(mapped);
    if (!owner) {
        // This pad's note-on was suppressed because another pad owned the
        // pitch. Its release must not cut that note or a newer note.
        suppress_release(record);
        return current_track;
    }
    if (fixed_track != kCurrentTrackPad) {
        // Release a punch-in FX or tape key note on its fixed track.
        record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
        return fixed_track;
    }
    // The pad that started the note always releases it, even if a suppressed
    // duplicate pad still maps to the same pitch (and its release is missing).
    // Keep the selected-track path so the stub sets P1 to 840a0534, as
    // stock's 8d58e2fa does for a track-routed record.
    record[0x11] = static_cast<u8>(record[0x11] | 1u);
    return current_track;
}

u32 note_off(u8* record) {
#if defined(__bfin__)
    const probe::NotePre pre = probe::pre_note(record);
#endif
    const u32 track = note_off_impl(record);
#if defined(__bfin__)
    probe::post_note(probe::kNoteOff, pre, record, track);
#endif
    return track;
}

u32 note_on(u8* record) {
#if defined(__bfin__)
    const probe::NotePre pre = probe::pre_note(record);
#endif
    const u32 track = note_on_impl(record);
#if defined(__bfin__)
    probe::post_note(probe::kNoteOn, pre, record, track);
#endif
    return track;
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
    end_fader_modes();
    release_held_notes();
    clear_pattern_controls();
    current_mode = static_cast<u8>(value);
    keys_page_layout = 0;
    if (current_mode == kModeKeys) {
        sync_keys_track();
        // Instrument tracks always enter on the hybrid keys page; expanded
        // view is reached only by pressing Keys again in Keys mode.
        apply_default_keys_layout();
    }
    clear_settings_queue();
}

u32 selected_track() {
    const u32 track = byte(0x840a0534);
    return track < pattern_cc::kTracks ? track : current_track;
}

u32 keys_track() {
    return current_track < kKeysTracks ? current_track : 0;
}

void sync_keys_track() {
    if (current_mode != kModeKeys) return;
    const u32 track = byte(0x840a0534);
    if (track < kKeysTracks && track != current_track)
        set_selected_track(track);
}

u32 keys_recording() { return live_recording() ? 1u : 0u; }

void release_held_notes() {
    u8 record[0x14] = {};
    record[0] = 0x80;
    releasing_held = true;
    for (u32 i = 0; i < kPads; ++i) {
        const u8 code = held[i];
        if (!code) continue;
        const u8 mapped = static_cast<u8>(held_mapped(code));
        const u8 fixed_track = held_track[i];
        const bool owner = held_owner[i] != 0;
        held[i] = 0;
        held_track[i] = kCurrentTrackPad;
        held_owner[i] = 0;
        if (!owner) continue;
        record[1] = mapped;
        record[0x11] = fixed_track == kCurrentTrackPad ? 1 : 0;
        releasing_track = fixed_track == kCurrentTrackPad ? current_track : fixed_track;
        stock<void(u8*)>(kNoteOffHandler)(record);
    }
    releasing_held = false;
}

void set_selected_track(u32 value) {
    if (value >= kKeysTracks) return;
    const bool changed = value != current_track;
    if (changed) {
        end_fader_modes();
        release_held_notes();
        clear_pad_holds();
        keys_column8_page = kKeysColumn8Patterns1;
        keys_corner_page = kKeysCornerArp;
        keys_filter_target = 0;
    }
    current_track = static_cast<u8>(value);
    // A newly selected instrument track starts on the hybrid keys page, not in
    // expanded view.
    if (changed) apply_default_keys_layout();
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
    if (!pattern_cc::enabled() || current_mode != kModePatterns) return kPatternSendModeOff;
    if (fader_hold.mode && fader_hold_valid()) return fader_hold.mode;
    return fader_latch;
}
u32 send_fader(u32 track) {
    if (!pattern_cc::enabled() || current_mode != kModePatterns) return 0xffffffffu;
    if (fader_hold.mode && !fader_hold_valid()) return 0xffffffffu;
    return send_fader_value(track);
}
void reset() { reset_launchpad_state(); }

u32 pattern_delete_view() { return pattern_delete_mode ? 1u : 0u; }
u32 pattern_delete_hold() {
    if (!pattern_delete_mode || delete_hold_pad == kNoPad || !delete_hold_armed)
        return 0;
    return static_cast<u32>(delete_hold_track) * 16u +
           static_cast<u32>(delete_hold_pattern) + 1u;
}
u32 pattern_length_hold() {
    if (!pattern_cc::enabled() ||
        (current_mode != kModePatterns && current_mode != kModeKeys) ||
        !length_pending_bars) return 0;
    const u32 active = current_mode == kModePatterns
        ? active_pattern() : track_pattern_value(current_track);
    if (!active || active != length_pending_active) return 0;
    return length_pending_bars | (length_pending_high ? 0x10u : 0u);
}

u32 key_octave() {
    if (current_track >= kKeysTracks) return 0;
    return static_cast<u32>(static_cast<i32>(key_octaves[current_track]));
}

namespace {
struct KeyFrame {
    bool drum;
    bool hybrid;
    bool loopview;
    u32 track;
    i32 octave;
    u32 root, mask, muted_mask;
    bool chromatic;
    bool brain_valid;
    u32 brain_root, brain_mask;
};
void prepare_key_frame(KeyFrame& frame) {
    frame.track = current_track;
    frame.loopview = loopview_active();
    if (frame.loopview) {
        frame.drum = false;
        frame.hybrid = false;
        frame.octave = 0;
        frame.root = frame.mask = frame.muted_mask = 0;
        frame.chromatic = false;
        frame.brain_valid = false;
        frame.brain_root = frame.brain_mask = 0;
        return;
    }
    frame.drum = drum_track();
    frame.hybrid = !frame.drum && keys_page_layout != 0;
    frame.octave = current_track < kKeysTracks
        ? static_cast<i32>(key_octaves[current_track]) : default_key_octave(frame.track);
    frame.root = frame.mask = frame.muted_mask = 0;
    frame.chromatic = false;
    frame.brain_valid = false;
    frame.brain_root = frame.brain_mask = 0;
    if (!frame.drum) {
        frame.root = resolved_root(frame.mask);
        if (pattern_cc::brain() && !frame.mask) {
            // Brain has no resolved scale: use the saved root and show only the
            // root notes, leaving every chromatic pad dark.
            frame.chromatic = true;
            frame.brain_valid = true;
            frame.brain_root = frame.root;
            frame.brain_mask = 1u;
        } else {
            frame.chromatic = !pattern_cc::brain() &&
                pattern_cc::scale() == pattern_cc::kScaleChromatic;
            if (frame.chromatic) {
                u32 mode = 0;
                frame.brain_valid = brain_state(frame.brain_root, frame.brain_mask, mode);
            }
        }
        return;
    }
    for (u32 i = 0; i < kDrumNotes; ++i)
        if (frame.track < kKeysTracks &&
            volume_muted(drum_note_level(frame.track, kDrumFirstNote + i)))
            frame.muted_mask |= 1u << i;
}
u32 filter_target_role(u32 target) {
    if (target == 0u) return kLoopviewRoleCutoff;
    if (target == 1u) return kLoopviewRoleResonance;
    if (target == 2u) return kLoopviewRoleFilterEnvelope;
    return kLoopviewRoleFilterKey;
}
// Clear, arpeggiator and filter controls shared by hybrid instrument Keys mode
// and the drum page. The Clear pads work on every top-corner page.
bool key_control_state(const KeyFrame& frame, u32 column, u32 row_up, u32& state) {
    if (hybrid_undo_cell(column, row_up)) {
        const bool pad = undo_hold_pad == pad_index(column, row_up);
        state = 1u | kLedUndo;
        if (undo_available(frame.track)) state |= 2u;
        if (pad && undo_hold_armed) state |= 4u;
        return true;
    }
    if (hybrid_clear_notes_cell(column, row_up) || hybrid_clear_params_cell(column, row_up)) {
        state = 1u | kLedClear;
        if (clear_hold_pad == pad_index(column, row_up) && clear_hold_armed)
            state |= 4u;
        return true;
    }
    const u32 page = keys_corner_page_current();
    if (page == kKeysCornerArp) {
        if (hybrid_arp_toggle_cell(column, row_up)) {
            state = 1u | kLedArpToggle;
            if (arp_on(frame.track)) state |= 2u;
            return true;
        }
        if (hybrid_arp_hold_cell(column, row_up)) {
            state = 1u | kLedArpToggle;
            if (arp_on(frame.track) && arp_hold_on(frame.track)) state |= 2u;
            return true;
        }
        ArpControl control = kArpRateDown;
        if (hybrid_arp_control_cell(column, row_up, control)) {
            state = 1u | kLedArpOption;
            if (arp_on(frame.track)) state |= 2u;
            return true;
        }
        return false;
    }
    if (page == kKeysCornerFilter) {
        const u32 on = stock<u32(u32)>(kFilterOnGet)(frame.track) ? 1u : 0u;
        FilterControl control = kFilterControlOnOff;
        if (hybrid_filter_cell(column, row_up, control)) {
            if (control == kFilterControlOnOff) {
                state = 1u | kLedLoopview |
                        (kLoopviewRoleFilterOn << kLoopviewRoleShift) |
                        (on ? kLoopviewMark : 0u);
                return true;
            }
            if (control == kFilterControlTypeLeft || control == kFilterControlTypeRight) {
                state = 1u | kLedLoopview |
                        (kLoopviewRoleFilterChoice << kLoopviewRoleShift) |
                        (on ? kLoopviewMark : 0u);
                return true;
            }
            const u32 target = static_cast<u32>(control - kFilterControlFrequency);
            state = 1u | kLedLoopview |
                    (filter_target_role(target) << kLoopviewRoleShift) |
                    (target == keys_filter_target ? kLoopviewMark : 0u);
            return true;
        }
        u32 index = 0;
        if (hybrid_filter_fader_cell(column, row_up, index)) {
            const u32 target = keys_filter_target <= 3u ? keys_filter_target : 0u;
            const u32 param = filter_control_param(
                static_cast<FilterControl>(kFilterControlFrequency + target));
            const u32 level = filter_fader_row(track_parameter(frame.track, param));
            if (index > level) { state = 0; return true; }
            state = 1u | kLedLoopview |
                    (filter_target_role(target) << kLoopviewRoleShift) |
                    (index == level ? kLoopviewMark : 0u);
            return true;
        }
        return false;
    }
    return false;
}
u32 key_state_for(const KeyFrame& frame, u32 column, u32 row_up) {
    if (column >= 8 || row_up >= 8) return 0;
    if (frame.loopview) return loopview_state(column, row_up);
    const u32 pad = pad_index(column, row_up);
    if (frame.drum) {
        u32 control_state = 0;
        if (key_control_state(frame, column, row_up, control_state))
            return control_state;
        bool velocity_up = false;
        if (drum_velocity_cell(column, row_up, velocity_up)) {
            u32 state = 1u | (velocity_up ? kLedPitchBendUp : kLedPitchBendDown);
            if (velocity_up ? drum_velocity_up : drum_velocity_down) state |= 4u;
            return state;
        }
        u32 note = 0;
        if (!drum_cell(column, row_up, note) ||
            !drum_note_has_sample(frame.track, note)) return 0;
        u32 state = 1u | 8u;
        if (held[pad]) state |= 4u;
        if (frame.muted_mask & (1u << (note - kDrumFirstNote))) state |= 32u;
        if (note_active(frame.track, note)) state |= 256u;
        return state;
    }
    if (frame.hybrid) {
        u32 control_state = 0;
        if (key_control_state(frame, column, row_up, control_state))
            return control_state;
        bool bend_up = false;
        if (hybrid_bend_cell(column, row_up, bend_up)) {
            u32 state = 1u | (bend_up ? kLedPitchBendUp : kLedPitchBendDown);
            if (bend_up ? keys_bend_up : keys_bend_down) state |= 4u;
            return state;
        }
        if (!hybrid_grid_cell(column, row_up)) return 0;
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

u32 performance_state(u32 column, u32 row_up) {
    const u32 pad = pad_index(column, row_up);
    u32 note = 0;
    if (performance_cell(column, row_up, note)) {
        bool instrument = false;
        performance_pad_group(column, row_up, instrument);
        u32 state = 1u | 16u | (instrument ? 0u : kLedPerformancePercussion);
        if (held[pad]) state |= 4u;
        if (note_active(kPunchInTrack, note)) state |= 256u;
        return state;
    }
    if (performance_tape_cell(column, row_up, note)) {
        u32 state = 1u | opxy::pattern_notes::kLedPerformanceTape;
        if (held[pad]) state |= 4u;
        if (note_active(kTapeTrack, note)) state |= 256u;
        return state;
    }
    i32 word = 0;
    if (performance_send_cell(column, row_up, word)) {
        return 1u | (row_up == kPerformanceSendHighRow
                         ? opxy::pattern_notes::kLedPerformanceSendHigh
                         : opxy::pattern_notes::kLedPerformanceSendLow);
    }
    return 0;
}
u32 key_state(u32 column, u32 row_up) {
    if (current_mode == kModeScenes) return scene_pad_state(column, row_up);
    if (current_mode == kModeSettings) return settings_key_state(column, row_up);
    if (current_mode == kModePerformance) return performance_state(column, row_up);
    KeyFrame frame;
    prepare_key_frame(frame);
    return key_state_for(frame, column, row_up);
}

void key_states(u32* states) {
    if (!states) return;
    if (current_mode == kModeScenes) {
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
    if (current_mode == kModePerformance) {
        for (u32 row_up = 0; row_up < 8; ++row_up)
            for (u32 column = 0; column < 8; ++column)
                states[row_up * 8u + column] = performance_state(column, row_up);
        return;
    }
    KeyFrame frame;
    prepare_key_frame(frame);
    for (u32 row_up = 0; row_up < 8; ++row_up)
        for (u32 column = 0; column < 8; ++column)
            states[row_up * 8u + column] = key_state_for(frame, column, row_up);
}

void settings_poll(u32 now_us) {
    clock_us = now_us;
    // A project reload cancels any pending or armed hold started in the old
    // project so stale pulses do not survive the switch.
    u32 hold_project;
    if (clear_hold_pad != kNoPad &&
        (!loaded_project(hold_project) || hold_project != clear_hold_project ||
         word(kProjectGeneration) != clear_hold_generation))
        clear_clear_hold();
    if (undo_hold_pad != kNoPad &&
        (!loaded_project(hold_project) || hold_project != undo_hold_project ||
         word(kProjectGeneration) != undo_hold_generation))
        clear_undo_hold();
    if (delete_hold_pad != kNoPad &&
        (!loaded_project(hold_project) || hold_project != delete_hold_project ||
         word(kProjectGeneration) != delete_hold_generation))
        clear_delete_hold();
    const u32 stock_track = byte(0x840a0534);
    if (stock_track < pattern_cc::kTracks) {
        if (stock_track != stock_track_seen) {
            stock_track_seen = static_cast<u8>(stock_track);
            active_pattern_valid = 0;
        }
    } else {
        stock_track_seen = 0xff;
    }
    sync_keys_track();
    // A pending length target belongs to the active pattern it was armed for.
    // Discard it when the active pattern changes or leaves Pattern/Keys mode.
    if (length_pending_bars) {
        if (current_mode != kModePatterns && current_mode != kModeKeys) {
            clear_length_pending();
        } else {
            const u32 active = current_mode == kModePatterns
                ? active_pattern_value() : track_pattern_value(current_track);
            if (!active || active != length_pending_active) clear_length_pending();
        }
    }
    refresh_fader_hold();
    service_loopview_commands();
#if defined(__bfin__)
    probe::tick(now_us);
#endif
    apply_keys_bend(now_us);
    if (scene_down && !scene_hold_started && current_mode == kModeScenes && now_us) {
        if (!scene_press_us) scene_press_us = now_us;
        const u32 elapsed = now_us - scene_press_us;
        if (elapsed >= kButtonHoldUs && elapsed < 0x80000000u) {
            scene_hold_started = 1;
            scene_delete_mode = 1;
        }
    }
    if (current_mode == kModePatterns && session_down && !session_hold_started && now_us) {
        if (!session_press_us) session_press_us = now_us;
        const u32 elapsed = now_us - session_press_us;
        if (elapsed >= kButtonHoldUs && elapsed < 0x80000000u) {
            session_hold_started = 1;
            enter_pattern_delete_view();
        }
    }
    if (pattern_delete_mode && delete_hold_pad != kNoPad &&
        !delete_hold_armed && now_us) {
        if (!delete_hold_press_us) delete_hold_press_us = now_us;
        const u32 elapsed = now_us - delete_hold_press_us;
        if (elapsed >= kButtonHoldUs && elapsed < 0x80000000u)
            delete_hold_armed = 1;
    }
    if (clear_hold_pad != kNoPad && !clear_hold_armed && now_us) {
        if (!clear_hold_press_us) clear_hold_press_us = now_us;
        const u32 elapsed = now_us - clear_hold_press_us;
        if (elapsed >= kButtonHoldUs && elapsed < 0x80000000u)
            clear_hold_armed = 1;
    }
    if (undo_hold_pad != kNoPad && !undo_hold_armed && now_us) {
        if (!undo_hold_press_us) undo_hold_press_us = now_us;
        const u32 elapsed = now_us - undo_hold_press_us;
        if (elapsed >= kButtonHoldUs && elapsed < 0x80000000u)
            undo_hold_armed = 1;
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
                if (value == pattern_cc::kScaleCustom && pattern_cc::brain()) {
                    u32 brain_root = 0, brain_mask = 0, brain_scale = 0;
                    if (brain_state(brain_root, brain_mask, brain_scale))
                        pattern_cc::set_custom_key(brain_root, brain_mask);
                    else
                        pattern_cc::set_scale(value);
                } else {
                    pattern_cc::set_scale(value);
                }
                popup_text(text, sizeof(text), "scale: ",
                           value < pattern_cc::kScaleChoices ? kScaleLabels[value] : nullptr);
                break;
            case kActionToggleNote: {
                if (value != 0) {
                    const u32 mask = pattern_cc::custom_mask();
                    const u32 next = (mask ^ (1u << value)) | 1u;
                    if (next != mask) pattern_cc::set_custom_mask(next);
                }
                continue;
            }
            case kActionBrain:
                pattern_cc::set_brain(true);
                copy_text(text, "key/scale: brain", sizeof(text));
                break;
            case kActionQuant: {
                const u32 next = (pattern_cc::quantization() + 1u) % pattern_cc::kQuantizationChoices;
                pattern_cc::set_quantization(next);
                popup_text(text, sizeof(text), "launch quantization: ",
                           next < pattern_cc::kQuantizationChoices ? kQuantLabels[next] : nullptr);
                break;
            }
            case kActionSceneQuant: {
                const u32 next = (pattern_cc::scene_quantization() + 1u) % pattern_cc::kQuantizationChoices;
                pattern_cc::set_scene_quantization(next);
                popup_text(text, sizeof(text), "scene launch quantize: ",
                           next < pattern_cc::kQuantizationChoices ? kQuantLabels[next] : nullptr);
                break;
            }
            case kActionNewPatternLength: {
                const u32 next = (pattern_cc::new_pattern_length() % pattern_cc::kPatternBars) + 1u;
                pattern_cc::set_new_pattern_length(next);
                popup_text(text, sizeof(text), "new pattern length: ",
                           next >= 1u && next <= pattern_cc::kPatternBars
                               ? kLengthLabels[next - 1u] : nullptr);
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

// Stock's USB-MIDI parser stops at the first packet with a non-zero cable
// nibble. The Launchpad sends a cable 1 duplicate after each cable 0 event, so
// a 16-byte transfer with two events loses the second event. Keep only cable 0
// packets and put a cable 1 sentinel after them so stock stops after the kept
// events.
void compact_usb_midi_packets(u8* data, u32 length) {
    if (!data || length < 4u || (length & 3u) != 0u) return;
    const u32 packets = length / 4u;
    u32 kept = 0;
    for (u32 i = 0; i < packets; ++i) {
        const u8* src = data + i * 4u;
        if ((src[0] >> 4) != 0u) continue;
        if (kept != i) {
            u8* dst = data + kept * 4u;
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst[3] = src[3];
        }
        ++kept;
    }
    if (kept < packets) {
        u8* sentinel = data + kept * 4u;
        sentinel[0] = 0x19;
        sentinel[1] = 0;
        sentinel[2] = 0;
        sentinel[3] = 0;
    }
}

void filter_usb_midi_packets(u8* request) {
#if defined(__bfin__)
    if (!request) return;
    const u32 base = reinterpret_cast<u32>(request);
    if (word(base + 0x10u) != 0u) return;
    u32 actual = word(base + 0x18u);
    const u32 buffer = word(base + 0x2cu);
    if (!buffer || actual < 4u) return;
    if (actual > 64u) actual = 64u;
    compact_usb_midi_packets(
        reinterpret_cast<u8*>(static_cast<u32>(buffer)), actual);
#else
    (void)request;
#endif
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

// 8d579cfe, stock's MIDI-in callback: log every message before the status
// filter, dispatcher and note handlers.
void sdk_pattern_notes_midi_in(opxy::u8* record) {
#if defined(__bfin__)
    opxy::platform::pattern_notes::probe::midi_in(record);
#else
    (void)record;
#endif
}

// 8c06a5a0, stock's USB-MIDI bulk IN completion: log raw 4-byte USB-MIDI
// packets, then drop cable 1 duplicates before stock's parser sees them.
void sdk_pattern_notes_usb_midi(opxy::u8* request) {
#if defined(__bfin__)
    opxy::platform::pattern_notes::probe::usb_midi(request);
    opxy::platform::pattern_notes::filter_usb_midi_packets(request);
#else
    (void)request;
#endif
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
            bool scene_save_chord = false;
            if (number == kScene) {
                if (value) scene_button_press(); else scene_button_release();
            }
            if (number == kSession) {
                if (value && scene_held) {
                    opxy::u32 project;
                    if (loaded_project(project) && save_scene_lowest(project)) {
                        scene_saved_during_hold = 1;
                        scene_down = 0;
                        scene_hold_started = 0;
                        scene_press_us = 0;
                        scene_delete_mode = 0;
                    }
                    scene_save_chord = true;
                } else if (value) {
                    session_button_press();
                } else {
                    session_button_release();
                }
            }
            if (!scene_save_chord && number != kSession && value) {
                const opxy::u32 selected = mode_after(number, value, current_mode);
                if (selected != current_mode) {
                    set_mode(selected);
                } else if (current_mode == kModeKeys) {
                    sync_keys_track();
                    if (number == kKeys) {
                        if (hybrid_keys_layout()) {
                            end_fader_modes();
                            keys_page_layout = keys_page_layout ? 0 : 1;
                            keys_column8_page = kKeysColumn8Patterns1;
                            keys_corner_page = kKeysCornerArp;
                            keys_filter_target = 0;
                            clear_length_pending();
                            clear_clear_hold();
                            release_held_notes();
                            keys_bend_up = 0;
                            keys_bend_down = 0;
                            drum_velocity_up = 0;
                            drum_velocity_down = 0;
                        }
                    } else if (number == kArrowLeft || number == kArrowRight) {
                        const opxy::i32 direction = number == kArrowRight ? 1 : -1;
                        if (shift_pad_held) {
                            if (keys_column8_active()) keys_column8_cycle(direction);
                        } else if (keys_column8_active()) {
                            keys_corner_page = static_cast<opxy::u8>(
                                keys_corner_step(keys_corner_page, direction));
                            clear_clear_hold();
                        }
                    } else if (number == kArrowUp || number == kArrowDown) {
                        if (current_track < kKeysTracks)
                            key_octaves[current_track] = static_cast<opxy::i8>(
                                octave_after(number, value, key_octaves[current_track]));
                    }
                } else if (current_mode == kModePatterns) {
                    current_bank = static_cast<opxy::u8>(bank_after(number, value, current_bank));
                    set_page(page_after(number, value, current_page));
                }
            }
            if (current_mode == kModeKeys) sync_keys_track();
            if (current_mode == kModePatterns && pattern_delete_mode) {
                // Delete view: only pads act; right-column controls are inert.
            } else if (current_mode == kModePatterns || current_mode == kModeKeys) {
                if (number == kPatternMixerCc || number == kPatternSend1Cc ||
                    number == kPatternSend2Cc) {
                    if (current_mode == kModePatterns) handle_fader_button(number, value);
                    else keys_handle_fader_button(number, value);
                } else if (number == kPatternShiftPadCc) {
                    shift_pad_button(value);
                } else {
                    opxy::u32 bars = 0;
                    if (pattern_length_bar(number, bars)) {
                        if (value) {
                            if (length_button_down != bars) {
                                length_button_down = static_cast<opxy::u8>(bars);
                                const opxy::u32 active = current_mode == kModePatterns
                                    ? active_pattern() : track_pattern_value(current_track);
                                if (length_pending_bars && length_pending_active != active)
                                    clear_length_pending();
                                if (!active) {
                                    clear_length_pending();
                                } else if (length_pending_bars == bars &&
                                           length_pending_active == active) {
                                    // Second tap on the pulsing pad confirms it.
                                    const opxy::u32 target =
                                        bars + (length_pending_high ? 4u : 0u);
                                    const opxy::u32 index = active - 1u;
                                    opxy::platform::pattern_cc::queue_length(
                                        index / 16u, index % 16u, target);
                                    clear_length_pending();
                                } else {
                                    // First tap arms the target; another bar
                                    // button replaces it.
                                    length_pending_bars = static_cast<opxy::u8>(bars);
                                    length_pending_high = shift_pad_held ? 1 : 0;
                                    length_pending_active = active;
                                }
                            }
                        } else if (length_button_down == bars) {
                            length_button_down = 0;
                        }
                    }
                }
            }
        }
    }
    if (!consumed) opxy::platform::stock<void(const void*)>(0x8d58e708)(record);
}

opxy::u32 sdk_pattern_notes_page() { return opxy::platform::pattern_notes::page(); }
void sdk_pattern_notes_set_page(opxy::u32 value) { opxy::platform::pattern_notes::set_page(value); }
opxy::u32 sdk_pattern_notes_track_bank() { return opxy::platform::pattern_notes::track_bank(); }
void sdk_pattern_notes_set_track_bank(opxy::u32 value) { opxy::platform::pattern_notes::set_track_bank(value); }
opxy::u32 sdk_pattern_notes_mode() { return opxy::platform::pattern_notes::mode(); }
void sdk_pattern_notes_set_mode(opxy::u32 value) { opxy::platform::pattern_notes::set_mode(value); }
opxy::u32 sdk_pattern_notes_keys_loopview() { return opxy::platform::pattern_notes::keys_loopview(); }
opxy::u32 sdk_pattern_notes_keys_column8() { return opxy::platform::pattern_notes::keys_column8(); }
opxy::u32 sdk_pattern_notes_keys_corner() { return opxy::platform::pattern_notes::keys_corner(); }
opxy::u32 sdk_pattern_notes_pattern_create_shift() {
    return opxy::platform::pattern_notes::pattern_create_shift();
}
opxy::u32 sdk_pattern_notes_keys_column8_fader() {
    return opxy::platform::pattern_notes::keys_column8_fader();
}
opxy::u32 sdk_pattern_notes_selected_track() { return opxy::platform::pattern_notes::selected_track(); }
opxy::u32 sdk_pattern_notes_keys_track() { return opxy::platform::pattern_notes::keys_track(); }
opxy::u32 sdk_pattern_notes_keys_recording() {
    return opxy::platform::pattern_notes::keys_recording();
}
opxy::u32 sdk_pattern_notes_active_pattern() { return opxy::platform::pattern_notes::active_pattern(); }
opxy::u32 sdk_pattern_notes_held_pattern() { return opxy::platform::pattern_notes::held_pattern(); }
opxy::u32 sdk_pattern_notes_send_mode() { return opxy::platform::pattern_notes::send_mode(); }
opxy::u32 sdk_pattern_notes_send_fader(opxy::u32 track) { return opxy::platform::pattern_notes::send_fader(track); }
opxy::u32 sdk_pattern_notes_pattern_bars(opxy::u32 track, opxy::u32 pattern) {
    return opxy::platform::pattern_notes::pattern_bars(track, pattern);
}
opxy::u32 sdk_pattern_notes_pattern_playing_bar(opxy::u32 track) {
    return opxy::platform::pattern_notes::pattern_playing_bar(track);
}
opxy::u32 sdk_pattern_notes_key_state(opxy::u32 column, opxy::u32 row_up) {
    return opxy::platform::pattern_notes::key_state(column, row_up);
}
void sdk_pattern_notes_key_states(opxy::u32* states) { opxy::platform::pattern_notes::key_states(states); }
opxy::u32 sdk_pattern_notes_enabled() { return opxy::platform::pattern_notes::enabled() ? 1u : 0u; }
opxy::u32 sdk_pattern_notes_brain_start(opxy::u32 track, opxy::u32 note, const void* flags) {
    return opxy::platform::pattern_notes::brain_note(track, note, flags);
}
opxy::u32 sdk_pattern_notes_brain_remap(opxy::u32 track, opxy::u32 note, const void* flags) {
    return opxy::platform::pattern_notes::brain_note(track, note, flags);
}
void sdk_pattern_notes_settings_poll(opxy::u32 now_us) { opxy::platform::pattern_notes::settings_poll(now_us); }
void sdk_pattern_notes_reset() { opxy::platform::pattern_notes::reset(); }
opxy::u32 sdk_pattern_notes_pattern_delete_view() {
    return opxy::platform::pattern_notes::pattern_delete_view();
}
opxy::u32 sdk_pattern_notes_pattern_delete_hold() {
    return opxy::platform::pattern_notes::pattern_delete_hold();
}
opxy::u32 sdk_pattern_notes_pattern_length_hold() {
    return opxy::platform::pattern_notes::pattern_length_hold();
}
