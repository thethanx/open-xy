#include <ExtensionRuntime.hpp>
#include <extension_collection.cpp>
using namespace opxy;
using namespace opxy::platform;
namespace {
bool capture_enabled = true, observer_enabled = true;
u32 sequence = 0;
void first(const extensions::ProjectFile& e) { if (e.saved) sequence = 10 * sequence + 1; }
void second(const extensions::ProjectFile& e) { if (e.measured) sequence = 10 * sequence + 2; }
constexpr auto capture_hooks = extensions::Hooks().withProjectFile(first).with_context(nullptr);
constexpr auto observer_hooks = extensions::Hooks().withProjectFile(second).with_input_activity(nullptr);
const ExtensionRecord capture = {extension_kind, "capture", 0, 0, 0, &capture_hooks};
const ExtensionRecord observer = {extension_kind, "observer", 0, 0, 0, &observer_hooks};
}
extern "C" const ExtensionRecord* sdk_extension_capture_entry() { return capture_enabled ? &capture : nullptr; }
extern "C" const ExtensionRecord* sdk_extension_observer_entry() { return observer_enabled ? &observer : nullptr; }
#define CHECK(value) do { if (!(value)) return __LINE__; } while (false)
int main() {
    const extensions::ProjectFile file{"workspace.xy", true, true, 5, 123};
    CHECK(sdk_extension_project(nullptr) == 2 && !sequence);
    CHECK(sdk_extension_project(&file) == 2 && sequence == 12);
    u32 count = 99;
    const ExtensionRecord* const* records = extension_collection(count);
    CHECK(count == 2 && records[0] == &capture && records[1] == &observer);
    capture_enabled = false;
    CHECK(sdk_extension_project(&file) == 1 && sequence == 122);
    records = extension_collection(count);
    CHECK(count == 1 && records[0] == &observer);
    observer_enabled = false;
    CHECK(sdk_extension_project(&file) == 0 && sequence == 122);
    records = extension_collection(count);
    CHECK(records && count == 0);
    capture_enabled = true;
    records = extension_collection(count);
    CHECK(count == 1 && records[0] == &capture);
    return 0;
}
