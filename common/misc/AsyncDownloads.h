#pragma once
#include <commons.pc.h>

namespace AsyncDownloads {

struct Download {
    std::string url;
    uint64_t size, downloaded;

    std::string toStr() const;
    static std::string_view class_name() { return "Download"; }
};

#ifdef __EMSCRIPTEN__
// Returns a snapshot of active transfers. A size of zero means unknown.
std::vector<Download> downloads();
#else
inline std::vector<Download> downloads() { return {}; }
#endif

}
