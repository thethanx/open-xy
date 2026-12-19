#pragma once
#include "transport.hpp"
#include "types.hpp"

namespace opxy { namespace live_input {

// Rows 0–2 are encoders 2–4 on page one. Rows 3–6 are encoders
// 1–4 on page two. An empty row has no label or choices.
constexpr u32 first_rows = 3, second_rows = 4, row_count = first_rows + second_rows;
constexpr u32 choice_bits = 18, max_choices = 32;
struct Row { const char* label; const char* const* labels; u32 count, initial; };
struct Controls {
    Row rows[row_count];
    const char* first_page_hint;
    const char* second_page_hint;
};
// Found Motive patch: with "bank" declared in extension.json ({"row": r,
// "rows": [...]}), the listed rows keep a separate value for each choice of
// row r, so one set of rows edits several targets (Looper's slots).
constexpr u32 max_banks = 8;
constexpr u32 bank_word(u32 row, u32 rows) { return (row + 1) | rows << 8; }
constexpr bool bank_fits(const Controls& controls, u32 row) {
    return row < row_count && controls.rows[row].count && controls.rows[row].count <= max_banks;
}
struct Parameters {
    u32 choices[row_count]; // indices in Controls row order
    u32 brain; // current pitch-class mask, or zero when unavailable
    // Found Motive patch over #424. With "button" declared in extension.json
    // (an Aux 5 M1 encoder, pressed without Shift): a 3-bit count of presses
    // (mod 8) and 1 while held; brain is then 0. Both 0 without a button.
    u32 presses, held;
    // The audio-role transport for this block, as sample engines receive it.
    Transport transport;
    // Found Motive patch (Looper 003b): with a button, a bit the GUI's command()
    // flips; each change is one command. 0 without a button.
    u32 command;
    // Found Motive patch (Looper 003d): with a button, bit 31 set while this
    // block's word is a side frame from live_input::side(); the low bits are its
    // payload. 0 otherwise.
    u32 side;
};
constexpr u32 button_presses = 8;

// Found Motive patch, GUI role (an extension's queued_control): a second
// source for the declared button, pressed and released as its encoder is
// (from any track), and steps of the bank row by delta (clamped). step_bank
// returns the bank row's choice after it; choice reads any row's value.
void button(bool held);
u32 step_bank(i32 delta);
u32 choice(u32 row);
// Found Motive patch (Looper 003b), GUI role, with a declared button: flips
// the command bit (Parameters::command) and publishes it; returns its new
// value. popup shows stock's short popup (up to 31 characters, as Sample
// Studio's). now_ms is stock's clock. With "tick" declared in extension.json
// the extension's input_tick() runs on every GUI controller update.
u32 command();
void popup(const char* text);
u32 now_ms();
// Found Motive patch (Looper 003c debug), GUI role: the Aux 5 live word publish
// last wrote (button bits 24-28 as in Parameters), and the GUI's own transport:
// the project tempo in tenths of BPM (0: none) and whether stock is playing.
u32 published();
// (003d: also the GUI's tick position, 96 a quarter note.)
void gui_transport(u32& bpm_x10, bool& playing, u32& ticks96);
// Found Motive patch (Looper 004e), GUI role: stock's project generation word, which
// changes whenever another project is swapped in (a load or a new project), and stock's
// project-loading flag. Opaque: compare for change only.
u32 project_generation();
bool project_loading();
// Found Motive patch (Looper 004g), GUI role: on an instrument track's engine page
// (tracks 1-8, M1 page, the instrument controller on top), bit 31 set, bits 0-3 the
// encoders whose click switch is held (stock's held-key list) and bit 4 Shift.
// 0 anywhere else.
u32 engine_page_keys();
// Found Motive patch (Looper 004h), GUI role: steps a row's choice by delta (clamped;
// a banked row's value for the bank row's current choice) and returns it; and sets a
// banked row's value for any choice of the bank row (a project's saved loops). Both publish.
u32 step_row(u32 row, i32 delta);
void set_banked(u32 bank, u32 row, u32 value);
// Found Motive patch (Looper 003d), GUI role, with a declared button: sends a
// payload of side_bits() bits to the audio role (Parameters::side) in place of
// the choices, for at least 8 ms and two GUI ticks. false while the previous
// one is still being sent, or without room (side_bits() == 0).
bool side(u32 payload);
u32 side_bits();
// Found Motive patch (Looper 003b), either role, only inside a posted job:
// files on the card through stock's newlib, as Sample Studio's editor (main
// board) and player (audio board) use them. Paths start with /fat32/.
typedef void File;
File* file_open(const char* path, const char* mode);
u32 file_read(void* to, u32 size, u32 count, File* file);
u32 file_write(const void* from, u32 size, u32 count, File* file);
void file_close(File* file);
bool rename_file(const char* from, const char* to);
void remove_file(const char* path);
void make_folder(const char* path);
bool file_exists(const char* path);

// Found Motive patch, audio role (prepare_input or process_input): stock's
// background worker (job(arg) runs there, later) and its sample pool, as
// Sample Studio uses them. Allocate and free only inside a posted job.
// post also works from the GUI role (the main board's worker), as Sample
// Studio's editor posts.
void post(void (*job)(u32), u32 arg);
void* pool_allocate(u32 bytes);
void pool_free(void* block);
u32 pool_in_use();
const u32 pool_capacity = 0x03f00000u, pool_headroom = 8u << 20;
void barrier();

constexpr u32 width(u32 count) {
    return count <= 1 ? 0 : 1 + width((count + 1) / 2);
}
constexpr u32 caption_bytes(const char* caption, u32 size = 0) {
    return !caption || size == 32 || !caption[size] ? size : caption_bytes(caption, size + 1);
}
constexpr bool choices_fit(const Row& row, u32 prefix, u32 i = 0) {
    return i == row.count || (row.labels[i] && prefix + caption_bytes(row.labels[i]) <= 31 &&
                              choices_fit(row, prefix, i + 1));
}
constexpr bool row_valid(const Row& row, const char* hint) {
    return !row.count ? !row.label && !row.labels && !row.initial :
        row.label && row.labels && row.count <= max_choices && row.initial < row.count &&
        choices_fit(row, caption_bytes(row.label) + 3 + (hint ? 3 + caption_bytes(hint) : 0));
}
constexpr bool has_rows(const Controls& controls, u32 from, u32 end) {
    return from < end && (controls.rows[from].count || has_rows(controls, from + 1, end));
}
constexpr bool rows_valid(const Controls& controls, u32 i, u32 remaining) {
    return i == row_count || (row_valid(controls.rows[i], i == first_rows - 1 ? controls.second_page_hint :
        i == row_count - 1 ? controls.first_page_hint : nullptr) &&
        width(controls.rows[i].count) <= remaining &&
        rows_valid(controls, i + 1, remaining - width(controls.rows[i].count)));
}
constexpr bool valid_controls(const Controls& controls) {
    return has_rows(controls, 0, first_rows) && rows_valid(controls, 0, choice_bits);
}

}}
