/// @file
// Ported to OS 1.2.0 from etcetc000's open-xy commit 42f62f9 ("Hide factory
// presets whose engine the build does not install"), MIT licensed; on OS 1.2.1
// (kit 029) it sits on etcetc000's own 1.2.1 port of the same hook.
//
// Stock preset scan (1.2.1: db2, 8d4eed56 calls the type reader 8d4eead6;
// 1.2.0: 8d4eed56 and 8d4eead6): each
// preset's top-level "type" is read before the preset is listed, and a preset
// without one is never listed. A factory preset (content/presets) whose engine
// this build does not install, such as the default preset of a machine since
// removed, reads as typeless and so is hidden. The same holds for this kit's
// own sound pack, content/dlc/foundxy/, whatever pass lists it. User presets
// (/presets) stay listed: stock's cleanup deletes a user folder that lists no
// presets, so hiding them could delete them.
//
// Kit 028, duplicates: with the FoundXY layout, a factory preset at
// content/presets/<machine ID>/<file> of one of this build's own engines is hidden
// when content/dlc/foundxy/presets/<machine ID>/<file> exists and reads as the same
// engine. The check runs on the device at scan time through the same stock
// reader, so with the classic layout (no pack copy) nothing is hidden, and a
// pack that is missing or unreadable hides nothing. Stock engines, TE category
// folders (whose folder name is not the preset's engine), TE packs and the
// user's /presets are never touched.
#include "Registration.hpp"
#include "Stock.hpp"

/// Local name for `__UINT32_TYPE__` in machine preset recall.
using opxy::u32;
using opxy::platform::registry::StockString;
/// @brief Resolve stock for machine preset recall.
/// @param address Profile-specific location of the target.
/// @return Pointer into the storage used for machine preset recall.
using opxy::platform::stock;

extern "C" {
void sdk_preset_type(StockString* type, const StockString* path, u32 flags) __asm__("sdk_preset_type");
/// @brief This build's machines and stock's engines (startup.cpp.in).
/// @param name Stable lookup name.
/// @return Whether the selected entry can be dispatched.
int sdk_engine_installed(const void* name) __asm__("sdk_engine_installed");
int sdk_stock_engine_known(const void* name) __asm__("sdk_stock_engine_known");
}

namespace {
/// The scan's flags: bit 0 is set by the boot pass over content/presets
/// (1.2.1: 8d4ef0f2 passes 1 with "content/presets"; the /fat32/presets pass at
/// 8d4ef146 passes 0. Kit 029: both sites, the hook and the reader are 0x2a0
/// higher than in 1.2.0, matched by bytes; docs/kit-029/HOOKS.md H06/H07).
const u32 kFactoryPass = 1;

const char* text_of(const StockString* s) {
    return s->capacity >= 16 ? *reinterpret_cast<char* const*>(s->text) : s->text;
}

// 1 when the path lies inside this kit's pack. Bounded by the string's length.
int in_pack(const StockString* path) {
    static const char kPack[] = "content/dlc/foundxy/";
    const u32 want = sizeof(kPack) - 1;
    if (!path || path->length < want) return 0;
    const char* text = text_of(path);
    for (u32 start = 0; start + want <= path->length; ++start) {
        u32 i = 0;
        while (i < want && text[start + i] == kPack[i]) ++i;
        if (i == want) return 1;
    }
    return 0;
}

// Index just past "content/presets/" in the path, or 0 when it is not there.
u32 after_classic(const char* text, u32 length) {
    static const char kClassic[] = "content/presets/";
    const u32 want = sizeof(kClassic) - 1;
    for (u32 start = 0; start + want <= length; ++start) {
        u32 i = 0;
        while (i < want && text[start + i] == kClassic[i]) ++i;
        if (i == want) return start + want;
    }
    return 0;
}

// 1 when this factory preset is the classic copy of a preset the FoundXY pack
// holds for the same engine (see the top of the file).
int pack_has_copy(const StockString* type, const StockString* path) {
    static char probe_text[256];
    static const char kPackPresets[] = "content/dlc/foundxy/presets/";
    if (!path || sdk_stock_engine_known(type)) return 0;
    const char* text = text_of(path);
    const char* name = text_of(type);
    const u32 rest = after_classic(text, path->length);
    if (!rest) return 0;
    // Release 001: the pack twin sits at the same folder and file under the pack
    // (content/dlc/foundxy/presets/<folder>/<file>) and must name the same type,
    // so the folder needs no per-build table: it only has to be a folder.
    u32 n = rest;
    while (n < path->length && text[n] != '/') ++n;
    if (n == rest || n >= path->length) return 0;
    const u32 prefix = rest - 16u, tail = path->length - rest;
    const u32 total = prefix + (sizeof(kPackPresets) - 1) + tail;
    if (total + 1 > sizeof(probe_text)) return 0;
    u32 at = 0;
    for (u32 i = 0; i < prefix; ++i) probe_text[at++] = text[i];
    for (u32 i = 0; i + 1 < sizeof(kPackPresets); ++i) probe_text[at++] = kPackPresets[i];
    for (u32 i = 0; i < tail; ++i) probe_text[at++] = text[rest + i];
    probe_text[at] = 0;
    // A heap-form stock string over our own buffer; the reader takes it as const.
    StockString probe = *path;
    *reinterpret_cast<char**>(probe.text) = probe_text;
    probe.length = at;
    probe.capacity = sizeof(probe_text) - 1;
    StockString copy = {};
    copy.capacity = 15;
    stock<void(StockString*, const StockString*)>(0x8d4eead6)(&copy, &probe);
    // An engine ID is at most 15 characters, so a matching copy stays inline.
    if (copy.capacity >= 16 || copy.length != type->length) return 0;
    for (u32 i = 0; i < copy.length; ++i)
        if (copy.text[i] != name[i]) return 0;
    return 1;
}
}

/// @brief Replaces the scan's call of read_preset_type(out, path) (8d4eead6); the flags are the scan's own,
///     passed through in R2.
/// @param type Live stock string used by machine preset recall.
/// @param path Read-only stock string borrowed for this call.
/// @param flags Bit mask controlling the optional paths in this record.
void sdk_preset_type(StockString* type, const StockString* path, u32 flags) {
    stock<void(StockString*, const StockString*)>(0x8d4eead6)(type, path);
    if (!type->length) return;
    const int pack = in_pack(path);
    if (!(flags & kFactoryPass) && !pack) return;
    if (sdk_engine_installed(type) && (pack || !(flags & kFactoryPass) || !pack_has_copy(type, path))) return;
    // Empty, keeping the capacity and any heap storage, which stock frees.
    char* text = type->capacity >= 16 ? *reinterpret_cast<char**>(type->text) : type->text;
    text[0] = 0;
    type->length = 0;
}
