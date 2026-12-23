#include "Stock.hpp"
#include "NoteContainer.hpp"
bool bar_edit_page(unsigned,unsigned,opxy::platform::notes::Container*);
#include <opxy/detail/BarControlsInput.hpp>

using opxy::u32;
using opxy::u8;

extern "C" {
u32 sdk_bar_press(void*, const u32*) __asm__("sdk_bar_press");
u32 sdk_bar_shift_press(void*, const u32*) __asm__("sdk_bar_shift_press");
u32 sdk_bar_stock_press(void*, const u32*) __asm__("sdk_bar_stock_press");
u32 sdk_bar_stock_shift_press(void*, const u32*) __asm__("sdk_bar_stock_shift_press");
}

namespace {
using namespace opxy::platform;

const u32 bar_key = 25;

// GUI only. Keep values across events, never a borrowed panel/event pointer.
// A zero count means the last numbered selection no longer owns BAR-up.
struct PagePin {
    u32 track, page, count, project, generation, pattern;
};
PagePin pin;

u32 current_pattern(u32 t) { return stock<u32(u32)>(0x8d586014)(t); }
u32 edit_page(u32 t) { return stock<u32(u32)>(0x8d585fb4)(t); }
void pin_editor(u32 t, u32 page) {
    stock<void(u32, u32)>(0x8d587458)(t, page);
    if (byte(kPlaying) || byte(kPlaying + 1)) *at<volatile u8>(kPlaying + 0x17) = 0;
}

struct BarPanel {
    void* controller;
    const u32* event;
    u32 key() const { return event[0]; }
    bool bar_held() const { return stock<u32(u32)>(0x8d5b7d7c)(bar_key) != 0; }
    void cancel_bar_tap() { static_cast<u8*>(controller)[8] = 0; }
    u32 track() const { return byte(kSelectedTrack); }
    bool shift_held() const { return opxy::platform::shift_held(); }
    static u32 bar_count(u32 t) { return stock<u32(u32)>(0x8d585fe4)(t); }
    static bool ready() { return !word(0x840a0528) && word(0x840a0524); }
    bool copy_bar(u32 t, u32 source, u32 destination) {
        stock<void(u32, u32)>(0x8d5819cc)(t, source);
        return stock<u32(u32, u32)>(0x8d582680)(t, destination) != 0;
    }
    void set_count(u32 t, u32 count) { stock<void(u32, u32)>(0x8d587508)(t, count); }
    void notify_track(u32 t) { stock<void(u32, u32)>(0x8d592190)(0x860c6adc, t); }
    void select_page(u32 t, u32 page) {
        if (t<8 && !byte(kPlaying) && !byte(kPlaying+1) && !word(0x840a0528)) {
            auto* selected=stock<notes::Container*(u32,u32)>(0x8d5875c8)(t,1);
            if (selected && bar_edit_page(t,page,selected))
                stock<void(u32)>(0x8d587668)(t); // Same dirty notification as stock step insertion.
        }
        pin_editor(t, page);
        pin.count = 0;
        if (!ready() || edit_page(t) != page) return;
        const u32 count = bar_count(t);
        if (page < count && count <= 8)
            pin = {t, page, count, word(0x840a0524), word(0x840a0538), current_pattern(t)};
    }
    u32 original(bool shifted) const {
        pin.count = 0;  // Scale or another stock operation supersedes navigation.
        return shifted ? sdk_bar_stock_shift_press(controller, event)
                       : sdk_bar_stock_press(controller, event);
    }
};
}

// The SDK calls this after stock processes the queued key. Keyboard keys
// (including the numbered accidentals) have a separate, immediate path.
void bar_controls::queued_control(const opxy::extensions::Context&,
                                  const opxy::extensions::Control& key,
                                  const opxy::extensions::Actions&) {
    if (!pin.count) return;
    if (key.pressed) {
        pin.count = 0;  // New BAR hold, length edit, track change or other control.
        return;
    }
    if (key.key != bar_key) return;
    const PagePin held = pin;
    pin.count = 0;  // Consume once, even if a stale or disabled release is rejected.
    if (!key.accepted || key.modifier != opxy::extensions::keys::none ||
        !BarPanel::ready() || byte(kSelectedTrack) != held.track ||
        word(0x840a0524) != held.project || word(0x840a0538) != held.generation ||
        !held.pattern || current_pattern(held.track) != held.pattern ||
        BarPanel::bar_count(held.track) != held.count || held.count < 2) return;

    // Repair just the extra stock step, including last-to-first wrap. Replaying
    // select_page() would also exchange dense notes and dirty the project again.
    const u32 next = held.page + 1 == held.count ? 0 : held.page + 1;
    if (edit_page(held.track) == next) pin_editor(held.track, held.page);
}

u32 sdk_bar_press(void* controller, const u32* event) {
    BarPanel panel = {controller, event};
    return bar_controls::press(panel, false);
}

u32 sdk_bar_shift_press(void* controller, const u32* event) {
    BarPanel panel = {controller, event};
    return bar_controls::press(panel, true);
}
