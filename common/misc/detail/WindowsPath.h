#pragma once
#include <misc/Path.h>

#ifdef USE_STD_FILESYSTEM
namespace cmn::file::detail {
    fs::path windows_lexically_relative(const Path& path, const Path& base);
}
#endif
