/// Private Liminal Operator v1. Only the matching active extension sees this event.
/// No changes to the SDK's Control, Hooks, ExtensionRecord or exported slots.
#pragma once
#include <opxy/extension/Extension.hpp>
namespace opxy::extensions::bars {
constexpr u32 service = 0x42415231; // BAR1, outside the physical key range
enum class Request { press, strip, badge };
enum class Reply { pass, normal, shifted, consume, select, grow, duplicate, draw };
struct Event final : Control {
    Request request;
    u32 button, channel, bars, edit;
    i32 ticks;
    bool held, shift, alternate, ready, playing;
    mutable Reply reply;
    mutable u32 result;
    mutable bool cancelTap;
    explicit Event(Request type) :
        Control(service, false, false, false, 0, service), request(type), button(0), channel(16),
        bars(0), edit(0), ticks(-1), held(false), shift(false), alternate(false),
        ready(false), playing(false), reply(Reply::pass), result(0), cancelTap(false) {}
    static const Event* get(const Control& input) {
        // Every ordinary stock control has no modifier, or a physical one.
        return input.key == service && input.modifier == service ? static_cast<const Event*>(&input) : nullptr;
    }
};
}
