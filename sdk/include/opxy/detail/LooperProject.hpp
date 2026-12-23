#pragma once
// Found Motive patch (Looper 004e): which project is open, for the Looper extension.
// Stock saves and loads every project, the workspace included, through the two calls
// the companion hooks wrap (project_companion.cpp). On the screen board, those hooks
// keep `key`, the name of the open project's loop set: "<name>-<hash>" from a named
// project's path, and for /projects/workspace.xy the key of the project it holds,
// kept in a small sidecar beside it (workspace.fml) that each workspace save rewrites.
// A load uses the sidecar's key even when its size and CRC-32 binding no longer matches
// the file (a lost loop set is worse than a wrong one); `verified` says whether it did.
#include <opxy/core/Types.hpp>

namespace opxy { namespace looper_project {
const u32 key_bytes = 40, path_bytes = 128;
const u32 sidecar_magic = 0x504c4d46u;   // "FMLP"
struct Shared {
    volatile u32 loads;        // project loads that succeeded (the workspace at boot included)
    volatile u32 renames;      // named saves that gave the open project another key
    volatile u32 named_saves, workspace_saves;
    volatile u32 verified;     // 1 when the last workspace load's sidecar binding matched
    char key[key_bytes];       // the open project's loop set; "" for a new, unnamed one
    char renamed_from[key_bytes];
    char loaded_path[path_bytes];
    char workspace_path[path_bytes];   // the workspace's path as stock passed it (for its sidecar)
};
// The sidecar: binding and key.
struct Sidecar { u32 magic, bytes, crc; char key[key_bytes]; };

inline u32 length(const char* s) { u32 n = 0; while (s && s[n]) ++n; return n; }
inline void copy(char* to, const char* from, u32 size) {
    u32 n = 0;
    for (; from && from[n] && n + 1 < size; ++n) to[n] = from[n];
    to[n] = 0;
}
inline bool same(const char* a, const char* b) {
    u32 i = 0;
    for (; a[i] && a[i] == b[i]; ++i) {}
    return a[i] == b[i];
}
inline const char* base(const char* path) {
    const char* b = path;
    for (const char* p = path; p && *p; ++p) if (*p == '/') b = p + 1;
    return b;
}
inline bool ends_xy(const char* path) {
    const u32 n = length(path);
    return n >= 4 && path[n - 3] == '.' && (path[n - 2] | 32) == 'x' && (path[n - 1] | 32) == 'y';
}
inline bool workspace(const char* path) {
    const char* b = base(path);
    const char* w = "workspace.xy";
    u32 i = 0;
    for (; w[i] && b[i] && (b[i] | (b[i] >= 'A' && b[i] <= 'Z' ? 32 : 0)) == w[i]; ++i) {}
    return !w[i] && !b[i];
}
// FNV-1a over the path, case folded.
inline u32 hash(const char* s) {
    u32 h = 2166136261u;
    for (; s && *s; ++s) {
        const u32 c = static_cast<unsigned char>(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h = (h ^ c) * 16777619u;
    }
    return h;
}
// The part of a project path after its last "projects/" (the whole path without one),
// so a path stock writes with or without a volume prefix names the same project.
inline const char* relative(const char* path) {
    const char* r = path;
    for (const char* p = path; p && *p; ++p) {
        const char* w = "projects/";
        u32 i = 0;
        for (; w[i] && (p[i] | (p[i] >= 'A' && p[i] <= 'Z' ? 32 : 0)) == w[i]; ++i) {}
        if (!w[i] && (p == path || p[-1] == '/')) r = p + i;
    }
    return r;
}
// "song-1a2b3c4d": up to 16 letters, digits, '-' or '_' of the name (others '_'), lower
// case, and a hash of the path within the projects folder (case folded).
inline void key_of(const char* path, char* out) {
    const char* b = base(path);
    u32 n = length(b);
    if (ends_xy(b)) n -= 3;
    u32 k = 0;
    for (u32 i = 0; i < n && k < 16; ++i) {
        char c = b[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        out[k++] = ok ? c : '_';
    }
    if (!k) out[k++] = 'p';
    out[k++] = '-';
    const u32 h = hash(relative(path));
    for (u32 i = 0; i < 8; ++i) {
        const u32 d = (h >> (28 - 4 * i)) & 15u;
        out[k++] = static_cast<char>(d < 10 ? '0' + d : 'a' + d - 10);
    }
    out[k] = 0;
}
// song.xy -> song.fml
inline bool sidecar_path(const char* path, char* out, u32 size) {
    const u32 n = length(path);
    if (!ends_xy(path) || n + 2 >= size) return false;
    for (u32 i = 0; i < n - 2; ++i) out[i] = path[i];
    out[n - 2] = 'f'; out[n - 1] = 'm'; out[n] = 'l'; out[n + 1] = 0;
    return true;
}
// A key the extension can trust: 1..39 of [a-z0-9_-].
inline bool valid_key(const char* k) {
    u32 n = 0;
    for (; n < key_bytes && k[n]; ++n) {
        const char c = k[n];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
    }
    return n > 0 && n < key_bytes;
}

// The two hooks' work, shared by the firmware (project_companion.cpp) and the host
// tests. F: open(path, mode) -> handle or null, read(to, bytes, h), write(from,
// bytes, h), close(h), remove(path), measure(path, bytes&, crc&) -> bool.
template <class F> void saved(Shared& s, const char* path, bool measured, u32 bytes, u32 crc) {
    if (!ends_xy(path)) return;   // only a project file names a project
    if (workspace(path)) {
        s.workspace_saves = s.workspace_saves + 1;
        copy(s.workspace_path, path, path_bytes);
        char side[path_bytes];
        if (!sidecar_path(path, side, sizeof side)) return;
        if (!measured || !s.key[0]) { F::remove(side); return; }
        Sidecar r;
        r.magic = sidecar_magic; r.bytes = bytes; r.crc = crc;
        for (u32 i = 0; i < key_bytes; ++i) r.key[i] = 0;
        copy(r.key, s.key, key_bytes);
        if (auto h = F::open(side, "wb")) { F::write(&r, sizeof r, h); F::close(h); }
        return;
    }
    char k[key_bytes];
    key_of(path, k);
    if (!same(k, s.key)) {
        copy(s.renamed_from, s.key, key_bytes);
        copy(s.key, k, key_bytes);
        F::barrier();
        s.renames = s.renames + 1;
    }
    s.named_saves = s.named_saves + 1;
}
template <class F> void loaded(Shared& s, const char* path) {
    if (!ends_xy(path)) return;
    char k[key_bytes] = {};
    if (workspace(path)) {
        copy(s.workspace_path, path, path_bytes);
        char side[path_bytes];
        Sidecar r;
        u32 n = 0, bytes = 0, crc = 0;
        if (sidecar_path(path, side, sizeof side))
            if (auto h = F::open(side, "rb")) { n = F::read(&r, sizeof r, h); F::close(h); }
        s.verified = 0;
        if (n == sizeof r && r.magic == sidecar_magic) {
            r.key[key_bytes - 1] = 0;
            if (valid_key(r.key)) copy(k, r.key, key_bytes);
            s.verified = F::measure(path, bytes, crc) && bytes == r.bytes && crc == r.crc;
        }
    } else key_of(path, k);
    copy(s.key, k, key_bytes);
    copy(s.loaded_path, path, path_bytes);
    F::barrier();
    s.loads = s.loads + 1;
}
}}

#if defined(__bfin__)
extern "C" opxy::looper_project::Shared sdk_fm_project __asm__("sdk_fm_project");
namespace opxy { namespace looper_project { inline Shared& shared() { return sdk_fm_project; } }}
#else
namespace opxy { namespace looper_project {
inline Shared& shared() { static Shared local; return local; }   // host and browser builds (tests drive it)
}}
#endif
