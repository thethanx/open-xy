/// GUI service. No pointers to a panel or a project survive the callback.
#pragma once
#include <opxy/extension/Bar.hpp>
namespace opxy::platform::bars {
bool available();
void finish_release();
void request(extensions::bars::Event&);
void forward(const u32* event, bool enabled, void (*stockDispatch)(const u32*));
}
