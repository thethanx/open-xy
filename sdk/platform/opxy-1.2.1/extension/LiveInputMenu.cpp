/// @file

#include "LiveInputTransport.hpp"
#include "Stock.hpp"
#include <opxy/extension/LiveInput.hpp>

extern "C" {
/// @brief Resolve the registered rows for the external audio page.
/// @return Pointer into the storage used for the external audio page.
const opxy::live_input::Controls* sdk_live_input_controls() __asm__("sdk_live_input_controls");
opxy::u32 sdk_live_input_page() __asm__("sdk_live_input_page");
bool sdk_live_input_toggle_page() __asm__("sdk_live_input_toggle_page");
bool sdk_live_input_turn(opxy::u32, const opxy::i32*) __asm__("sdk_live_input_turn");
const char* sdk_live_input_caption(opxy::u32, bool) __asm__("sdk_live_input_caption");
const char* sdk_live_input_page_hint() __asm__("sdk_live_input_page_hint");
void sdk_live_input_publish() __asm__("sdk_live_input_publish");
opxy::u32 sdk_live_input_option_bits() __asm__("sdk_live_input_option_bits");
opxy::u32 sdk_live_input_button() __asm__("sdk_live_input_button");
opxy::u32 sdk_live_input_bank() __asm__("sdk_live_input_bank");
bool sdk_live_input_side(opxy::u32 payload) __asm__("sdk_live_input_side");
}

namespace {
using namespace opxy;
using namespace opxy::platform;
using namespace live_input_transport;

/// Controls published to the live input page.
constexpr u32 gui_parameters = 0x86bd027c;
/// Current page of the live input menu.
constexpr u32 selected_page = 0x0801eae4;
/// Current destination chosen by the GUI.
u32 selected[live_input::row_count];
// Found Motive patch: the banked rows' values for each choice of the bank row.
u32 banks[live_input::max_banks][live_input::row_count];
/// Whether the scale follows the active context.
u32 automatic_scale;
bool initialized, /**< Tracks whether initialized applies during the external audio page. */
    extra_page, /**< Tracks whether extra page applies during the external audio page. */
    external_held;
u32 command_bit;   // Found Motive patch (003b): flipped by live_input::command()
u32 last_published;   // Found Motive patch (003c debug): live_input::published()
u32 side_payload, side_ticks, side_since;   // Found Motive patch (003d): the side frame being sent
bool side_active;

/// @brief Resolve shift controls for the external audio page.
/// @return Pointer into the storage used for the external audio page.
const live_input::Controls* shift_controls() {
    const auto* controls = sdk_live_input_controls();
    if (controls && !initialized) {
        for (u32 row = 0; row < live_input::row_count; ++row) {
            selected[row] = controls->rows[row].initial;
            for (u32 b = 0; b < live_input::max_banks; ++b) banks[b][row] = controls->rows[row].initial;
        }
        initialized = true;
    }
    return controls;
}

// Moves the bank row to `to`, keeping the banked rows' values for the old choice
// and bringing back the new one's.
// The bank row plus one (0: no banks), and the banked rows (a bit each).
u32 bank_row() { return sdk_live_input_bank() & 15u; }
u32 banked_rows() { return sdk_live_input_bank() >> 8 & 0x7fu; }

void switch_bank(const live_input::Controls& controls, u32 to) {
    const u32 row = bank_row() - 1, from = selected[row];
    if (to == from || to >= controls.rows[row].count || from >= live_input::max_banks) return;
    for (u32 r = 0; r < live_input::row_count; ++r) {
        if (!(banked_rows() >> r & 1u) || r == row) continue;
        banks[from][r] = selected[r];
        selected[r] = banks[to][r];
    }
    selected[row] = to;
}

/// @brief Test for extra before using the optional data.
/// @param controls Read-only controls borrowed for this call.
/// @return True when `live_input::has_rows(controls, live_input::first_rows, live_input::row_count)`.
bool has_extra(const live_input::Controls& controls) {
    return live_input::has_rows(controls, live_input::first_rows, live_input::row_count);
}

/// @brief Resolve the row associated with the current selection.
/// @param encoder Physical control position before parameter remapping.
/// @return Row for in the representation used by the external audio page.
u32 row_for(u32 encoder) {
    return extra_page ? live_input::first_rows + encoder :
        encoder ? encoder - 1 : live_input::row_count;
}

/// @brief Resolve brain scale for the external audio page.
/// @return Brain scale with an explicit zero fallback.
u32 brain_scale() {
    // Stock's resolved Brain getter 8d58b324 selects a triple from 860bf520
    // at +0x0c, +0x40 or +0x74 by the flags at +0 and +8. Its keyboard uses
    // the first word as the root pitch class and the third as the scale
    // family (0 major, 1 minor; 8d5ab190).
    constexpr u32 project = 0x840a0524, resolved = 0x860bf520;
    if (!word(project) || word(project + 4)) return 0;
    const u32 source = resolved +
        (byte(resolved) ? 0x0c : byte(resolved + 8) ? 0x40 : 0x74);
    const u32 base = word(source), family = word(source + 8);
    if (base >= 12 || family >= 2) return 0;
    return 1 + base + 12 * family;
}

// The declared button: its encoder's entry in stock's held-key list, the
// press path proven on Foundrum (stock cancels a click on any jitter detent;
// the held list does not). Only on Aux 5 M1 without Shift. GUI only.
u32 button_state(u32 encoder) {
    static u32 presses;
    static bool was_held;
    const bool held = external_held || (byte(kSelectedTrack) == track && word(selected_page) == 0 &&
                                        !shift_held() && encoder_held(encoder - 1));
    if (held && !was_held) presses = (presses + 1) & 7u;
    was_held = held;
    return button_bits(presses, held, command_bit);
}

/// @brief Advance the external audio page for one service pass.
/// @param value Source value in the caller's representation.
/// @param count Number of valid elements.
/// @param event Incoming event borrowed until return.
/// @return Whether the step check succeeded.
bool step(u32& value, u32 count, const i32* event) {
    if (event && event[0]) {
        if (event[0] > 0 && value + 1 < count) ++value;
        if (event[0] < 0 && value) --value;
        sdk_live_input_publish();
    }
    return true;
}

}

/// @brief Identify the active bank of external audio controls.
/// @return Page selected for live input controls.
opxy::u32 sdk_live_input_page() {
    if (byte(kSelectedTrack) != track || word(selected_page) != 0 ||
        !shift_held() || !shift_controls()) return 0;
    return extra_page ? 2 : 1;
}

/// @brief Switch between the two input control banks.
/// @return False if `!sdk_live_input_page() || !has_extra(*shift_controls())` or a subsequent check fails.
bool sdk_live_input_toggle_page() {
    if (!sdk_live_input_page() || !has_extra(*shift_controls())) return false;
    extra_page = !extra_page;
    return true;
}

/// @brief Read the prompt associated with the selected control bank.
/// @return Borrowed pointer, null if no matching record is available.
const char* sdk_live_input_page_hint() {
    const auto* controls = shift_controls();
    if (!controls || !has_extra(*controls)) return nullptr;
    return extra_page ? controls->first_page_hint : controls->second_page_hint;
}

/// @brief Handle encoder movement on the external audio page.
/// @return Whether the gesture was handled by this path.
bool sdk_live_input_turn(opxy::u32 encoder, const opxy::i32* event) {
    if (encoder >= 8 || !sdk_live_input_page()) return false;
    const u32 row = row_for(encoder % 4);
    const auto& controls = *shift_controls();
    if (row >= live_input::row_count || !controls.rows[row].count) return false;
    if (bank_row() && row == bank_row() - 1) {
        u32 to = selected[row];
        if (event && event[0]) {
            if (event[0] > 0 && to + 1 < controls.rows[row].count) ++to;
            if (event[0] < 0 && to) --to;
            switch_bank(controls, to);
            sdk_live_input_publish();
        }
        return true;
    }
    return step(selected[row], controls.rows[row].count, event);
}

namespace opxy { namespace live_input {
void button(bool held) {
    external_held = held && sdk_live_input_button() != 0;
    sdk_live_input_publish();
}
u32 step_bank(i32 delta) {
    const auto* controls = shift_controls();
    if (!controls || !bank_row()) return 0;
    const u32 row = bank_row() - 1, count = controls->rows[row].count;
    const i32 to = static_cast<i32>(selected[row]) + delta;
    switch_bank(*controls, to < 0 ? 0 : static_cast<u32>(to) >= count ? count - 1 : static_cast<u32>(to));
    sdk_live_input_publish();
    return selected[row];
}
u32 choice(u32 row) {
    return shift_controls() && row < row_count ? selected[row] : 0;
}
u32 published() { return last_published; }
void gui_transport(u32& bpm_x10, bool& playing, u32& ticks96) {
    bpm_x10 = platform::project_bpm_x10();
    playing = platform::byte(platform::kPlaying) || platform::byte(platform::kPlaying + 1);
    ticks96 = platform::word(platform::kTicks96);
}
u32 project_generation() { return platform::word(0x840a0538u); }   // Found Motive patch (Looper 004e)
bool project_loading() { return platform::word(0x840a0528u) != 0; }
// Found Motive patch (Looper 004g): the controller and page checks synth_controls.cpp
// makes for an engine-page press (instrument controller vtable 8400dff8, page word
// 080238bc 0 on the engine page, the top controller from 8c0944b0).
u32 engine_page_keys() {
    if (byte(kSelectedTrack) >= 8 || word(0x080238bcu) != 0) return 0;
    if (*stock<const u32*()>(0x8c0944b0u)() != 0x8400dff8u) return 0;
    u32 keys = 0x80000000u;
    for (u32 e = 0; e < 4; ++e) if (encoder_held(e)) keys |= 1u << e;
    if (shift_held()) keys |= 16u;
    return keys;
}
// Found Motive patch (Looper 004h): the engine page's encoders edit the rows as the
// Aux 5 Shift page does.
u32 step_row(u32 row, i32 delta) {
    const auto* controls = shift_controls();
    if (!controls || row >= row_count || !controls->rows[row].count || (bank_row() && row == bank_row() - 1)) return 0;
    const i32 to = static_cast<i32>(selected[row]) + delta, top = static_cast<i32>(controls->rows[row].count) - 1;
    selected[row] = static_cast<u32>(to < 0 ? 0 : to > top ? top : to);
    sdk_live_input_publish();
    return selected[row];
}
void set_banked(u32 bank, u32 row, u32 value) {
    const auto* controls = shift_controls();
    if (!controls || !bank_row() || bank >= max_banks || row >= row_count || !(banked_rows() >> row & 1u) ||
        row == bank_row() - 1 || value >= controls->rows[row].count) return;
    if (bank == selected[bank_row() - 1]) selected[row] = value;
    else banks[bank][row] = value;
    sdk_live_input_publish();
}
u32 side_bits() {
    const auto* controls = shift_controls();
    return controls && sdk_live_input_button() ? side_capacity(*controls) : 0;
}
bool side(u32 payload) {
    const u32 bits = side_bits();
    if (!bits || side_active || (bits < 32 && payload >> bits)) return false;
    side_payload = payload;
    side_active = true;
    side_ticks = 0;
    side_since = now_ms();
    sdk_live_input_publish();
    return true;
}
u32 command() {
    if (!sdk_live_input_button()) return 0;
    command_bit ^= 1u;
    sdk_live_input_publish();
    return command_bit;
}
}}

bool sdk_live_input_side(opxy::u32 payload) { return opxy::live_input::side(payload); }

/// @brief Format the choice shown for an external audio control.
/// @return Borrowed pointer, null if no matching record is available.
const char* sdk_live_input_caption(opxy::u32 encoder, bool label) {
    if (encoder >= live_input::second_rows) return nullptr;
    const u32 row = row_for(encoder);
    const auto* controls = shift_controls();
    if (!controls || row >= live_input::row_count || !controls->rows[row].count) return nullptr;
    const auto& spec = controls->rows[row];
    return label ? spec.label : spec.labels[selected[row]];
}

/// @brief Compute the packed width required by the external audio choices.
/// @return Encoded input choices, zero if no controls are available.
opxy::u32 sdk_live_input_option_bits() {
    const auto* controls = shift_controls();
    return controls ? option_bits(*controls, selected, automatic_scale) : 0;
}

/// @brief Make updated GUI selections visible to the audio board.
void sdk_live_input_publish() {
    if (extra_page && !sdk_live_input_page()) extra_page = false;
    if (!shift_controls()) return;
    const u32 button = sdk_live_input_button();
    automatic_scale = button ? button_state(button) : brain_scale();
    u32 options = sdk_live_input_option_bits();
    if (side_active) {   // Found Motive patch (003d): 8 ms and two GUI ticks, then the choices again
        if (side_ticks >= 2 && live_input::now_ms() - side_since >= 8) side_active = false;
        else {
            ++side_ticks;
            options = (options & ~choice_mask) | side_pack(*shift_controls(), side_payload);
        }
    }
    const u32 address = gui_parameters + 0x4080 + (track * words + slot) * 4;
    const u32 previous = word(address);
    const u32 value = (monitoring(previous) ? previous & ~option_mask : tag) | options;
    last_published = value;
    if (previous != value)
        stock<void(u32, u32, u32, i32)>(0x8d5acea8)(gui_parameters, track, slot, static_cast<i32>(value));
}
