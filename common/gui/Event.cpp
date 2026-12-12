#include "Event.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace cmn::gui {

#ifdef __EMSCRIPTEN__
EM_JS(int, browser_uses_command_modifier, (), {
    if (typeof navigator === "undefined")
        return 0;

    const platform = (navigator.userAgentData && navigator.userAgentData.platform)
        || navigator.platform || "";
    return /^(Mac|iPhone|iPad|iPod)/i.test(platform) ? 1 : 0;
});

bool detail::uses_command_modifier() {
    static const bool uses_command = browser_uses_command_modifier() != 0;
    return uses_command;
}
#endif

std::string Event::toStr() const {
    return "Event<" + Meta::toStr((uint32_t)type) + ">";
}

}
