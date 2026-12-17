// The pattern_notes capability (docs/extensions.md#patterns-from-pad-notes): a
// Launchpad pad note launches the pattern its grid cell names, through the
// pattern_cc queue and paste, and the note does not reach the instrument. A pad
// for the pattern already current on its track toggles that track's mute in the
// current scene instead. The top arrows select one of two pages of eight
// patterns (1 to 8 or 9 to 16).
//
// The note hook runs on the MIDI task. A launch only queues: stock's paste and
// publish run from the pattern_cc controller update, as they do for a CC. A
// mute toggle calls stock's mute setter directly, as stock's CC 9 handler does
// on the same task.
#include "pattern_notes.hpp"
#include "pattern_cc.hpp"
#include "stock.hpp"

// The hooks and helpers the assembly stubs and the Launchpad extension call
// (pattern_notes_hooks.s, pattern_notes.cpp).
extern "C" {
void sdk_pattern_notes_note_on(opxy::u8* record) __asm__("sdk_pattern_notes_note_on");
void sdk_pattern_notes_control_change_hook(opxy::u8* record)
    __asm__("sdk_pattern_notes_control_change_hook");
opxy::u32 sdk_pattern_notes_page() __asm__("sdk_pattern_notes_page");
void sdk_pattern_notes_set_page(opxy::u32 value) __asm__("sdk_pattern_notes_set_page");
}

namespace opxy { namespace platform { namespace pattern_notes {
namespace {
// Written by the MIDI task on an arrow press and by the extension at connect;
// one byte, so a read never sees a half-written value.
volatile u8 current_page;
const u32 kProject = 0x840a0524;
const u32 kSceneOffset = 0x98, kSceneBytes = 33, kSceneByte = 6, kFlagsOffset = 16;
const u32 kScenes = (0xd7c - kSceneOffset) / kSceneBytes;
// Stock's mute setter (8d5934fc), called from stock's CC 9 handler at 8d58e7d2:
// writes the scene flag (8d585394) and publishes it to the audio side (8d4dc8d2).
// It ignores R0; pass stock's controller object as the handler does.
const u32 kController = 0x860c6adc, kMute = 0x8d5934fc;
}

void note_on(u8* record) {
    // The message record: status at +0, note at +1, velocity at +2, and the
    // note handler's flags at +0x11 (bit 0 uses velocity 0x7f whatever the
    // record holds). Only a channel 1 note on (0x90) can be a pad.
    if (!record || record[0] != 0x90) return;
    u32 track, pattern;
    if (!request_for(record[1], current_page, track, pattern)) return;
    const u8 velocity = record[2];
    // Stock's note-on handler reads this velocity next: 0 sends the message to
    // the release path, which finds no held note. Clear bit 0 of the flags so
    // stock reads the velocity byte instead of 0x7f.
    record[2] = 0;
    record[0x11] = static_cast<u8>(record[0x11] & 0xfe);
    if (!velocity) return;
    const u32 project = word(kProject);
    if (project && !word(kProject + 4)) {
        const u32 scene = byte(project + kSceneByte);
        if (scene < kScenes) {
            const u32 live = project + kSceneOffset + scene * kSceneBytes;
            if (byte(live + track) == pattern) {
                const u32 flags = byte(live + kFlagsOffset + track);
                stock<void(u32, u32, u32)>(kMute)(kController, track, mute_after(flags));
                return;
            }
        }
    }
    pattern_cc::control_change(pattern_cc::kFirstCc + track, pattern + 1);
}

u32 page() { return current_page; }

void set_page(u32 value) {
    if (value < kPages) current_page = static_cast<u8>(value);
}

}}}

// 8d58ec90, stock's dispatcher call of its control-change handler (8d58e708):
// the record pointer is in R0. The arrows select a page; every CC still
// reaches stock's handler, including the pattern_cc hook inside it.
void sdk_pattern_notes_control_change_hook(opxy::u8* record) {
    using namespace opxy::platform::pattern_notes;
    if (record && record[0] == 0xb0)
        set_page(page_after(record[1], record[2], current_page));
    opxy::platform::stock<void(const void*)>(0x8d58e708)(record);
}

void sdk_pattern_notes_note_on(opxy::u8* record) {
    opxy::platform::pattern_notes::note_on(record);
}

opxy::u32 sdk_pattern_notes_page() {
    return opxy::platform::pattern_notes::page();
}

void sdk_pattern_notes_set_page(opxy::u32 value) {
    opxy::platform::pattern_notes::set_page(value);
}
