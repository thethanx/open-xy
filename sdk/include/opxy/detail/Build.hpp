#pragma once

// Which build is compiling a machine, for size choices that keep the same
// output (kit 028). Machine sources test it in a plain if (gnu++11) instead of the
// preprocessor; a table used only in the other branch is not emitted.
namespace opxy {
#if defined(__wasm__)
constexpr bool preview_build = true;   // browser preview (WebAssembly, 512 KiB module budget)
#else
constexpr bool preview_build = false;  // device build and host tests
#endif
}
