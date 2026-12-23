/// @file

#pragma once
#include "InputMonitor.hpp"
#include <opxy/extension/LiveInput.hpp>

namespace opxy { namespace platform { namespace live_input_transport {

constexpr u32 track = 12, /**< Stock track index for this operation. */
    words = 58, /**< 32-bit storage in the order expected by the adapter. */
    slot = 57; /**< Zero-based position in the owning table. */
// Bits 29–31 tag the word, 24–28 carry stock's scale context, 6–23
// hold the declared choice indices, and 0–5 carry the monitor lease.
constexpr u32 tag = 0x40000000u, /**< Discriminator checked before decoding this record. */
    option_mask = 0x1fffffc0u; /**< Bits representing active option entries. */
/// @brief Resolve option bits for the external audio page.
/// @param controls Read-only controls borrowed for this call.
/// @param choices Available options in declaration order.
/// @param scale Scale of the stored value relative to unity.
/// @return Option bits in the representation used by the external audio page.
inline u32 option_bits(const live_input::Controls& controls, const u32* choices, u32 scale) {
    u32 result = scale << 24;
    u32 shift = 6;
    for (u32 row = 0; row < live_input::row_count; ++row) {
        const auto& spec = controls.rows[row];
        result |= (choices[row] ^ spec.initial) << shift;
        shift += live_input::width(spec.count);
    }
    return result;
}
/// @brief Resolve brain for the external audio page.
/// @param value Source value in the caller's representation.
/// @return Brain with an explicit zero fallback.
inline u32 brain(u32 value) {
    const u32 scale = (value >> 24) & 31u;
    if (!scale || scale > 24) return 0;
    const u32 base = (scale - 1) % 12;
    const u32 intervals = scale > 12 ? 0xb35u : 0xab5u;
    return ((intervals << base) | (intervals >> (12 - base))) & 0xfffu;
}
/// @brief Resolve parameters for the external audio page.
/// @param controls Read-only controls borrowed for this call.
/// @param value Source value in the caller's representation.
/// @return Computed parameters for this operation.
// With a declared button, bits 24-28 carry it instead of the scale:
// bit 24 held, bits 25-27 the press count, bit 28 the command bit (003b).
constexpr u32 button_bits(u32 presses, bool held, u32 command = 0) {
    return ((presses & 7u) << 1) | (held ? 1u : 0u) | ((command & 1u) << 4);
}
inline live_input::Parameters parameters(const live_input::Controls& controls, u32 value, bool button = false) {
    live_input::Parameters result = {};
    if (button) {
        result.held = (value >> 24) & 1u;
        result.presses = (value >> 25) & 7u;
        result.command = (value >> 28) & 1u;
    } else result.brain = brain(value);
    u32 shift = 6;
    for (u32 row = 0; row < live_input::row_count; ++row) {
        const auto& spec = controls.rows[row];
        const u32 bits = live_input::width(spec.count);
        const u32 choice = ((value >> shift) & ((1u << bits) - 1u)) ^ spec.initial;
        result.choices[row] = choice < spec.count ? choice : spec.initial;
        shift += bits;
    }
    return result;
}
// Found Motive patch (Looper 003d): side frames. With a declared button, the GUI
// can send a short payload (live_input::side) in place of the choice bits. The
// first row with a field value that is no valid choice marks the frame; the other
// choice bit positions (6-23) carry the payload, low bit first. The audio role
// keeps the last real choices across a side frame.
constexpr u32 choice_mask = 0x00ffffc0u;
inline bool side_marker(const live_input::Controls& controls, u32& shift, u32& bits, u32& mark) {
    u32 at = 6;
    for (u32 row = 0; row < live_input::row_count; ++row) {
        const auto& spec = controls.rows[row];
        const u32 w = live_input::width(spec.count);
        // Found Motive patch (Looper 001c): the marker is the row's all-ones field when
        // that is no valid choice (as before, so 004g's frames are unchanged), else the
        // field of the first choice past the end (count). With 004h's six bar choices
        // and "2" first chosen, all-ones read as choice 5, a real one, so no row marked
        // a frame and every side frame was refused.
        if (w && spec.count < (1u << w)) {
            const u32 ones = (1u << w) - 1u;
            mark = (ones ^ spec.initial) >= spec.count ? ones : (spec.count ^ spec.initial) & ones;
            shift = at; bits = w; return true;
        }
        at += w;
    }
    return false;
}
inline bool side_marker(const live_input::Controls& controls, u32& shift, u32& bits) {
    u32 mark;
    return side_marker(controls, shift, bits, mark);
}
inline u32 side_capacity(const live_input::Controls& controls) {
    u32 shift, bits;
    return side_marker(controls, shift, bits) ? live_input::choice_bits - bits : 0;
}
// The choice bits of a side frame carrying payload (marker set).
inline u32 side_pack(const live_input::Controls& controls, u32 payload) {
    u32 shift, bits, mark;
    if (!side_marker(controls, shift, bits, mark)) return 0;
    u32 result = mark << shift, k = 0;
    for (u32 at = 6; at < 6 + live_input::choice_bits; ++at) {
        if (at >= shift && at < shift + bits) continue;
        if ((payload >> k++) & 1u) result |= 1u << at;
    }
    return result;
}
// Whether a word is a side frame, and its payload.
inline bool side_unpack(const live_input::Controls& controls, u32 value, u32& payload) {
    u32 shift, bits, mark;
    if (!side_marker(controls, shift, bits, mark)) return false;
    const u32 field = (1u << bits) - 1u;
    if (((value >> shift) & field) != mark) return false;
    payload = 0;
    u32 k = 0;
    for (u32 at = 6; at < 6 + live_input::choice_bits; ++at) {
        if (at >= shift && at < shift + bits) continue;
        payload |= ((value >> at) & 1u) << k++;
    }
    return true;
}
/// @brief Check the monitoring condition for the external audio page.
/// @param value Source value in the caller's representation.
/// @return Whether the monitoring check succeeded.
constexpr bool monitoring(u32 value) {
    return (value & input_monitor::mask) == input_monitor::mark ||
           (value & input_monitor::mask) == input_monitor::released;
}
/// @brief Check the tagged condition for the external audio page.
/// @param value Source value in the caller's representation.
/// @return True when `(value & input_monitor::mask) == tag || monitoring(value)`.
constexpr bool tagged(u32 value) {
    return (value & input_monitor::mask) == tag || monitoring(value);
}

}}}
