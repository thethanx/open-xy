#include "Stock.hpp"
#include "NoteContainer.hpp"
bool bar_edit_page(unsigned,unsigned,opxy::platform::notes::Container*);
#include "BarService.hpp"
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
PagePin pin, pending;
u32 released_at;
u32 clock_us() {
    opxy::extensions::Time now = 0;
    stock<void(opxy::extensions::Time*)>(OPXY_STOCK(8d5be3a0))(&now);
    return u32(now);
}

u32 current_pattern(u32 t) { return stock<u32(u32)>(OPXY_STOCK(8d586014))(t); }
u32 edit_page(u32 t) { return stock<u32(u32)>(OPXY_STOCK(8d585fb4))(t); }
void pin_editor(u32 t, u32 page) {
    stock<void(u32, u32)>(OPXY_STOCK(8d587458))(t, page);
    if (byte(kPlaying) || byte(kPlaying + 1)) *at<volatile u8>(kPlaying + 0x17) = 0;
}

struct BarPanel {
    void* controller;
    const u32* event;
    u32 key() const { return event[0]; }
    bool bar_held() const { return stock<u32(u32)>(OPXY_STOCK(8d5b7d7c))(bar_key) != 0; }
    void cancel_bar_tap() { static_cast<u8*>(controller)[8] = 0; }
    u32 track() const { return byte(kSelectedTrack); }
    bool shift_held() const { return opxy::platform::shift_held(); }
    static u32 bar_count(u32 t) { return stock<u32(u32)>(OPXY_STOCK(8d585fe4))(t); }
    static bool ready() { return !word(OPXY_STOCK(840a0528)) && word(OPXY_STOCK(840a0524)); }
    bool copy_bar(u32 t, u32 source, u32 destination) {
        stock<void(u32, u32)>(OPXY_STOCK(8d5819cc))(t, source);
        return stock<u32(u32, u32)>(OPXY_STOCK(8d582680))(t, destination) != 0;
    }
    void set_count(u32 t, u32 count) { stock<void(u32, u32)>(OPXY_STOCK(8d587508))(t, count); }
    void notify_track(u32 t) { stock<void(u32, u32)>(OPXY_STOCK(8d592190))(OPXY_STOCK(860c6adc), t); }
    void select_page(u32 t, u32 page) {
        cancel_bar_tap();
        if (t<8 && !byte(kPlaying) && !byte(kPlaying+1) && !word(OPXY_STOCK(840a0528))) {
            auto* selected=stock<notes::Container*(u32,u32)>(OPXY_STOCK(8d5875c8))(t,1);
            if (selected && bar_edit_page(t,page,selected))
                stock<void(u32)>(OPXY_STOCK(8d587668))(t); // Same dirty notification as stock step insertion.
        }
        pin_editor(t, page);
        pin.count = 0;
        if (!ready() || edit_page(t) != page) return;
        const u32 count = bar_count(t);
        if (page < count && count <= 8)
            pin = {t, page, count, word(OPXY_STOCK(840a0524)), word(OPXY_STOCK(840a0538)), current_pattern(t)};
    }
    u32 original(bool shifted) const {
        pin.count = 0;
        return shifted ? sdk_bar_stock_shift_press(controller, event)
                       : sdk_bar_stock_press(controller, event);
    }
    u32 dispatch(bool alt) {
        using namespace opxy::extensions::bars;
        pending.count = 0;
        // The panel entry point is press-only. Only the key word is guaranteed.
        if (!bars::available() || !controller || !event) return original(alt);
        Event e(Request::press);
        e.button = key();
        e.channel = track();
        e.held = bar_held();
        e.shift = shift_held();
        e.alternate = alt;
        e.ready = e.channel < 16 && ready();
        if (e.ready) e.bars = bar_count(e.channel);
        bars::request(e);
        const u32 t = e.channel;
        switch (e.reply) {
        case Reply::select:
            if (e.held && !e.shift && !alt && e.ready && e.result < e.bars && e.bars <= 8)
                select_page(t, e.result);
            return 1;
        case Reply::grow:
        case Reply::duplicate:
            pin.count = 0;
            if (key() != 54 || !e.ready || e.bars < 4 || e.bars >= 8) return 1;
            if (e.reply == Reply::duplicate &&
                (!alt || e.result != e.bars - 4 || !copy_bar(t, e.result, e.bars))) return 1;
            set_count(t, e.bars + 1);
            notify_track(t);
            return 1;
        case Reply::normal:
            if (e.cancelTap) cancel_bar_tap();
            return original(false);
        case Reply::shifted: return original(alt);
        case Reply::consume:
            if (key() == 54 || alt || e.shift) pin.count = 0;
            cancel_bar_tap();
            return 1;
        default: return original(alt);
        }
    }
};

bool same_editor(const PagePin& p) {
    return p.count >= 2 && p.count <= 8 && p.track < 16 && p.page < p.count &&
        BarPanel::ready() && byte(kSelectedTrack) == p.track && word(OPXY_STOCK(840a0524)) == p.project &&
        word(OPXY_STOCK(840a0538)) == p.generation && p.pattern && current_pattern(p.track) == p.pattern &&
        BarPanel::bar_count(p.track) == p.count;
}
}

namespace opxy::platform::bars {
// Only stock owns the physical up event. Keep the numbered selection across keyboard up.
// A separate BAR tap always cancels the last release before its own dispatch.
static u32 successor(const PagePin& p) { return p.page + 1 == p.count ? 0 : p.page + 1; }

void finish_release() {
    if (!pending.count) return;
    const PagePin p = pending;
    pending.count = 0;
    // One UI frame at most. A delayed or unrelated render must never move a page.
    if (u32(clock_us() - released_at) <= 50000 && available() && same_editor(p) &&
        edit_page(p.track) == successor(p)) pin_editor(p.track, p.page);
}

void forward(const u32* event, bool enabled, void (*deliver)(const u32*)) {
    const u32 code = event[0];
    if (event[1] || !enabled || code == bar_key) pending.count = 0;
    if (!pin.count) { deliver(event); return; }
    if (code != bar_key || event[1]) {
        if (event[1] && (code < 26 || code >= 50)) pin.count = 0;
        deliver(event);
        return;
    }
    const PagePin held = pin;
    pin.count = 0;
    const bool own = enabled && available() && same_editor(held) && edit_page(held.track) == held.page;
    deliver(event);
    if (own && !pin.count && same_editor(held)) {
        const u32 page = edit_page(held.track);
        if (page == successor(held)) pin_editor(held.track, held.page);
        else if (page == held.page) {
            released_at = clock_us();
            pending = held;
        }
    }
}
}

u32 sdk_bar_press(void* controller, const u32* event) {
    return BarPanel{controller, event}.dispatch(false);
}
u32 sdk_bar_shift_press(void* controller, const u32* event) {
    return BarPanel{controller, event}.dispatch(true);
}
