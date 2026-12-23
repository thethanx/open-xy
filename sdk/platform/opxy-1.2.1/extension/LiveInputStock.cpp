/// @file

#include "Stock.hpp"
#include "LiveInputTransport.hpp"
#if defined(__bfin__)
#include "Barrier.hpp"
#endif

extern "C" {
/// @brief Discard processing history after a change of input.
void sdk_live_input_reset() __asm__("sdk_live_input_reset");
/// @brief Resolve the registered rows for the external audio page.
/// @return Pointer into the storage used for the external audio page.
const opxy::live_input::Controls* sdk_live_input_controls() __asm__("sdk_live_input_controls");
/// @brief Initialize external processing before the first block.
void sdk_live_input_prepare(const opxy::live_input::Parameters&) __asm__("sdk_live_input_prepare");
/// @brief Process the external input through the selected extension.
void sdk_live_input_process(opxy::i32*) __asm__("sdk_live_input_process");
void sdk_live_input_rendered(opxy::u32) __asm__("sdk_live_input_rendered");
void sdk_live_input_finish() __asm__("sdk_live_input_finish");
opxy::u32 sdk_live_input_button() __asm__("sdk_live_input_button");
}

namespace {
using namespace opxy::platform::live_input_transport;
constexpr opxy::u32 line = 2, /**< Active encoder row. */
    inactive = 5; /**< Retained inactive for the external audio page. */
/// Value observed on the last update.
opxy::u32 previous = inactive;
/// Tracks whether rendered applies during the external audio page.
bool rendered;
/// Configuration retained for the current selection.
opxy::u32 settings;
}

/// @brief Record completion of an input block for the current source.
/// @param source_word Packed input before conversion.
void sdk_live_input_rendered(opxy::u32 source_word) {
    // Match stock's five-way Aux source selection (8d50fdf4).
    const opxy::u32 source = ((source_word >> 8) * 5u) >> 23;
    // Mic, headset mic and line are the three analog sources.
    if (source > line) return;
    if (source != previous) sdk_live_input_reset();
    previous = source;
    rendered = true;
    const opxy::u32 token = opxy::platform::word(0x84eab39c + (track * words + slot) * 4);
    const auto* controls = sdk_live_input_controls();
    // Found Motive patch (003d): a side frame keeps the last real choices.
    opxy::u32 payload = 0;
    const bool side = controls && sdk_live_input_button() && tagged(token) && side_unpack(*controls, token, payload);
    if (side) settings = (settings & choice_mask) | (token & ~choice_mask);
    else if (tagged(token)) settings = token;
    if (controls) {
        auto values = parameters(*controls, settings, sdk_live_input_button() != 0);
        values.transport = opxy::platform::audio_transport();
        values.side = side ? 0x80000000u | payload : 0;
        sdk_live_input_prepare(values);
    }
    sdk_live_input_process(opxy::platform::at<opxy::i32>(0x11903600));
}

/// @brief Complete processing of the current external audio block.
void sdk_live_input_finish() {
    if (!rendered) previous = inactive;
    rendered = false;
}

// Found Motive patch: stock's background worker and its sample pool for the
// processor, the calls Sample Studio's player makes (sample_studio_audio.cpp,
// sample_studio_host.cpp; Max Mockett, MIT).
namespace opxy { namespace live_input {
namespace {
constexpr u32 sample_pool = 0x08039edc;  // the mutex, then the dlmalloc mspace
}
void post(void (*job)(u32), u32 arg) {
    platform::stock<void(u32, u32, void (*)(u32), void (*)(u32))>(0x8d4dd728)(arg, 0, job, nullptr);
}
void* pool_allocate(u32 bytes) {
    const u32 mutex = platform::word(sample_pool), space = platform::word(sample_pool + 4);
    platform::stock<void(u32, i32)>(0x8c03e6f4)(mutex, -1);
    void* p = platform::stock<void*(u32, u32)>(0x8c048788)(space, bytes);
    platform::stock<void(u32, u32, u32, u32)>(0x8c03e9c8)(mutex, 0, 0, 0);
    return p;
}
void pool_free(void* block) {
    const u32 mutex = platform::word(sample_pool), space = platform::word(sample_pool + 4);
    platform::stock<void(u32, i32)>(0x8c03e6f4)(mutex, -1);
    platform::stock<void(u32, void*)>(0x8c048a26)(space, block);
    platform::stock<void(u32, u32, u32, u32)>(0x8c03e9c8)(mutex, 0, 0, 0);
}
u32 pool_in_use() { return platform::stock<u32()>(0x8d509608)(); }
// Found Motive patch (Looper 003b): the card through stock's newlib, inside a
// posted job on either board (fopen 8fed0348, fread 8fed05bc, fwrite 8fed0780,
// fclose 8fed00ae, rename 8c040bd8, remove 8c040c24, mkdir 8c0bd5bc), and the
// main board's popup (8d549168) and clock (8d5be3a0): Sample Studio's calls.
File* file_open(const char* path, const char* mode) {
    return platform::stock<File*(const char*, const char*)>(0x8fed0348)(path, mode);
}
u32 file_read(void* to, u32 size, u32 count, File* file) {
    return platform::stock<u32(void*, u32, u32, File*)>(0x8fed05bc)(to, size, count, file);
}
u32 file_write(const void* from, u32 size, u32 count, File* file) {
    return platform::stock<u32(const void*, u32, u32, File*)>(0x8fed0780)(from, size, count, file);
}
void file_close(File* file) { platform::stock<int(File*)>(0x8fed00ae)(file); }
bool rename_file(const char* from, const char* to) {
    return platform::stock<u32(const char*, const char*)>(0x8c040bd8)(from, to) != 0;
}
void remove_file(const char* path) { platform::stock<u32(const char*)>(0x8c040c24)(path); }
void make_folder(const char* path) { platform::stock<i32(const char*, u32)>(0x8c0bd5bc)(path, 0); }
bool file_exists(const char* path) {
    File* file = file_open(path, "rb");
    if (!file) return false;
    file_close(file);
    return true;
}
namespace { char popup_text[32]; }
void popup(const char* text) {
    u32 n = 0;
    for (; n + 1 < sizeof popup_text && text && text[n]; ++n) popup_text[n] = text[n];
    popup_text[n] = 0;
    platform::stock<void(const char*, u32, u32, u32)>(0x8d549168)(popup_text, 1, 0, 0x3f000000u);
}
u32 now_ms() {
    u32 time[2] = {0, 0};
    platform::stock<void(u32*)>(0x8d5be3a0)(time);
    return time[0] / 1000u + time[1] * 4294967u;
}
void barrier() {
#if defined(__bfin__)
    platform::barrier();
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}
}}
