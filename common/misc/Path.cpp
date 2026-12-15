#include "Path.h"
#include "detail/WindowsPath.h"
#include <cstdlib>
#if WIN32 && !defined(__EMSCRIPTEN__)
#include <direct.h>
#define PATH_BUF_SIZE MAX_PATH
#define OS_SEP '\\'
#define NOT_OS_SEP '/'
#else//if !defined(__EMSCRIPTEN__)
#include <dirent.h>
#define PATH_BUF_SIZE PATH_MAX
#define OS_SEP '/'
#define NOT_OS_SEP '\\'
#endif

#if defined(__EMSCRIPTEN__)
#define OS_SEP '/'
#define NOT_OS_SEP '\\'
#endif

#include <errno.h>

#include <sys/stat.h>

#if defined(__EMSCRIPTEN__)
#include <misc/emscripten/WebContent.h>
#endif

namespace cmn::file {
namespace {

bool has_windows_drive_prefix(std::string_view path) noexcept {
    return path.size() >= 2 && path[1] == ':'
        && ((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z'));
}

#if defined(__APPLE__) || defined(__linux__) || defined(__EMSCRIPTEN__)
bool is_same_drive(const fs::path& target, const fs::path& base)
{
    static constexpr auto root_cases = std::to_array<std::string_view>({
#if defined(__APPLE__)
        "/",
        "Volumes"
#elif defined(__linux__)
        "/",
        "mnt"
#else
        "/"
#endif
    });
    
    auto t = target.lexically_normal();
    auto b = base.lexically_normal();
    
    auto it = t.begin();
    auto bit = b.begin();
    
    if(it != t.end()
       && bit != b.end()
       && contains(root_cases, *it))
    {
        if(*it != *bit) {
            return false;
        }
        
        ++it;
        ++bit;
        
        if(bit != b.end()
           && it != t.end())
        {
            if(*it != *bit) {
                return false;
            } else if(contains(root_cases, *it)) {
                ++it;
                ++bit;
                
                if(it == t.end() || bit == b.end())
                    return it == t.end() && bit == b.end();

                return *it == *bit;
            }
        }
    }
    return true;
}
#endif

#if defined(_WIN32)
std::optional<std::wstring> windows_wide_path(std::string_view path) {
    if(path.empty())
        return std::wstring{};
    if(not std::in_range<int>(path.size()) || path.find('\0') != std::string_view::npos)
        return std::nullopt;

    const auto size = static_cast<int>(path.size());
    const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(), size, nullptr, 0);
    if(length == 0)
        return std::nullopt;

    std::wstring wide(length, L'\0');
    if(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(), size, wide.data(), length) == 0)
        return std::nullopt;
    return wide;
}

std::optional<std::string> windows_utf8_path(std::wstring_view path) {
    if(path.empty())
        return std::string{};
    if(not std::in_range<int>(path.size()) || path.find(L'\0') != std::wstring_view::npos)
        return std::nullopt;

    const auto size = static_cast<int>(path.size());
    const auto length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path.data(), size, nullptr, 0, nullptr, nullptr);
    if(length == 0)
        return std::nullopt;

    std::string utf8(length, '\0');
    if(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path.data(), size, utf8.data(), length, nullptr, nullptr) == 0)
        return std::nullopt;
    return utf8;
}

DWORD windows_file_attributes(std::string_view path) {
    const auto wide = windows_wide_path(path);
    return wide ? GetFileAttributesW(wide->c_str()) : INVALID_FILE_ATTRIBUTES;
}
#endif

#ifdef USE_STD_FILESYSTEM
/**
 * @brief Computes a relative path that can be joined to the original base to recover the target.
 *
 * A `..` in the base can invalidate a common prefix. For example, the lexical
 * path from `/work/scratch/../project` to `/work/scratch/raw.mov` can be
 * `raw.mov`. Joining it to the base gives `/work/project/raw.mov`.
 * Compare the lexically normalized result of the join with the normalized
 * target. This checks path components without accessing the filesystem.
 *
 * @return The relative spelling if it passes this check, or an empty path if
 * no relative spelling was produced or it would resolve to a different target.
 */
fs::path checked_lexically_relative(const fs::path& path, const fs::path& base) {
    const auto relative = path.lexically_relative(base);
    if(not relative.empty()
       && Path((base / relative).lexically_normal()) == Path(path.lexically_normal()))
    {
        return relative;
    }
    return {};
}

std::string_view windows_volume(std::string_view path) {
    if(has_windows_drive_prefix(path)) {
        if(path.size() >= 3 && path[2] == OS_SEP)
            return path.substr(0, 2);
        return {};
    }

    if(path.size() < 3 || path[0] != OS_SEP || path[1] != OS_SEP)
        return {};

    const auto server_end = path.find(OS_SEP, 2);
    if(server_end == std::string_view::npos || server_end == 2
       || is_in(path.substr(2, server_end - 2), ".", "..", "?"))
    {
        return {};
    }

    const auto share_start = server_end + 1;
    const auto share_end = path.find(OS_SEP, share_start);
    const auto share = path.substr(share_start, share_end - share_start);
    if(share.empty() || is_in(share, ".", ".."))
        return {};

    return path.substr(0, share_end);
}
#endif

}

#ifdef USE_STD_FILESYSTEM
Path::operator fs::path() const {
#if defined(_WIN32)
    if(auto wide = windows_wide_path(str());
       wide)
    {
        return fs::path{std::move(*wide)};
    }
    throw fs::filesystem_error("Cannot convert Windows path from UTF-8", std::make_error_code(std::errc::illegal_byte_sequence));
#else
    return fs::path{str()};
#endif
}

Path Path::absolute() const {
    if(_stat_cache.absolute.has_value()
       && not _stat_cache.too_old())
    {
        return _stat_cache.absolute.value();
    }
    
    _stat_cache.absolute = Path(fs::absolute(fs::path(*this))).str();
    _stat_cache.update();
    return _stat_cache.absolute.value();
}
std::optional<Path> Path::canonical() const {
    try {
        return Path(fs::weakly_canonical(fs::path(*this)));
    } catch(const std::exception& ex) {
#ifndef NDEBUG
        FormatExcept("Cannot turn ", *this, " into canonical form: ", ex.what());
#endif
        return std::nullopt;
    }
}
#else
    std::string getCanonicalPath(const std::string& filePath) {
        std::vector<std::string> pathComponents;
        std::string normalizedFilePath = filePath;
        std::istringstream iss(normalizedFilePath);
        std::string component;
        std::string driveLetter;

#if defined(_WIN32) || defined(_WIN64)
        std::replace(normalizedFilePath.begin(), normalizedFilePath.end(), '/', '\\');
        if (normalizedFilePath.length() >= 2 and normalizedFilePath[1] == ':') {
            driveLetter = normalizedFilePath.substr(0, 2);
            normalizedFilePath = normalizedFilePath.substr(2);
            iss.str(normalizedFilePath);
        }
#endif

        while (std::getline(iss, component, OS_SEP)) {
            if (component == "..") {
                if (not pathComponents.empty()) {
                    pathComponents.pop_back();
                }
            }
            else if (not component.empty() and component != ".") {
                pathComponents.push_back(component);
            }
        }

        std::ostringstream oss;
        if (not driveLetter.empty()) {
            oss << driveLetter;
        }

        if (filePath[0] == OS_SEP or not driveLetter.empty()) {
            oss << OS_SEP;
        }

        for (size_t i = 0; i < pathComponents.size(); ++i) {
            oss << pathComponents[i];
            if (i < pathComponents.size() - 1) {
                oss << OS_SEP;
            }
        }

        return oss.str();
    }

    std::string joinPaths(const std::string& basePath, const std::string& relPath) {
        std::string driveLetter;

#if defined(_WIN32) || defined(_WIN64)
        if (relPath.length() >= 2 and relPath[1] == ':') {
            return getCanonicalPath(relPath);
        }
#endif

        return getCanonicalPath(basePath + std::string(1, OS_SEP) + relPath);
    }

    Path Path::absolute() const {
#if defined(_WIN32) || defined(_WIN64)
        if ((_str.length() >= 2 and _str[1] == ':') or (_str.length() >= 1 and _str[0] == OS_SEP)) {
            return Path(getCanonicalPath(_str));
        }
#else
        if (_str.length() >= 1 and _str[0] == OS_SEP) {
            return Path(getCanonicalPath(_str));
        }
#endif

        std::string currentWorkingDirectory = cwd().str();
        std::string fullPath = joinPaths(currentWorkingDirectory, _str);
        return Path(getCanonicalPath(fullPath));
    }

#endif
    
    void Path::Stat::update() {
        if(assigned_at == 0u)
            assigned_at = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }

    bool Path::Stat::too_old() {
        /*if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() - assigned_at.get() > std::chrono::seconds(60).count()) {
            assigned_at = 0u;
            exists.reset();
            is_folder.reset();
            return true;
        }*/
        return false;
    }

    Path::Path(const std::string& s)
        : Path(std::string_view(s))
    {
    }

    Path::Path(const char* c)
        : Path(std::string_view(c))
    {}

    Path::Path(std::string_view sv)
        : _str(std::string(sv))
    {
        for (size_t i = 0, N = _str.length(); i < N; ++i) {
            if(i + 1 == N) {
                // Keep the separator that distinguishes a drive root from a drive-relative path.
                while(N > 1 && (_str.back() == OS_SEP || _str.back() == NOT_OS_SEP))
                {
                    if(N == 3 && has_windows_drive_prefix(_str)) {
                        _str.back() = OS_SEP;
                        _stat_cache._lastSepPos = 2;
                        break;
                    }
                    _str.pop_back();
                    --N;
                }
                
                break;
            }
            
            if (_str[i] == NOT_OS_SEP) {
                _str[i] = OS_SEP;
                _stat_cache._lastSepPos = i;
            } else if(_str[i] == OS_SEP) {
                _stat_cache._lastSepPos = i;
            }
        }
    }

    Path& Path::operator/=(const Path &other) {
        //_str += other.str();
        if(empty())
            *this = other;
        else
            *this = *this / other.str();
        return *this;
    }

    bool Path::is_absolute() const noexcept {
#if WIN32
        return _str[0] == OS_SEP || (_str.length() >= 3 && _str[1] == ':');
#else
        return !_str.empty() && _str[0] == OS_SEP;
#endif
    }

    std::string Path::filename() const {
        if(empty())
            return _str;
        
        const char *ptr = _str.data() + _str.length() - 1;
        for(; ptr >= _str.data(); ptr--) {
            if(*ptr == OS_SEP)
                return (std::string)std::string_view(ptr+1u, size_t(_str.data() + _str.length() - (ptr+1u)));
        }
        
        return _str;
    }

#if defined(USE_STD_FILESYSTEM)
std::optional<Path> Path::lexically_normal() const {
    try {
        return Path(fs::path(*this).lexically_normal());
    } catch(const std::system_error&) {
        return std::nullopt;
    }
}

std::optional<bool> Path::equivalent(const Path& other) const noexcept {
    try {
        std::error_code ec;
        const auto result = fs::equivalent(fs::path(*this), fs::path(other), ec);
        if(ec)
            return std::nullopt;
        return result;
    } catch(const std::exception&) {
        return std::nullopt;
    }
}

fs::path detail::windows_lexically_relative(const Path& path, const Path& base) {
    const auto volume = windows_volume(path.str());
    const auto base_volume = windows_volume(base.str());
    if(volume != base_volume
       && not (has_windows_drive_prefix(volume) && has_windows_drive_prefix(base_volume)
               && utils::lowercase_char(volume.front()) == utils::lowercase_char(base_volume.front())))
    {
        return {};
    }

    if(not volume.empty()) {
        // A UNC volume includes the share as well as the server. Compare only the paths inside that volume.
        const auto path_in_volume = [size = volume.size()](std::string_view value) {
            const auto suffix = value.find_first_not_of(OS_SEP, size);
            const auto root = fs::path("/");
            return suffix == std::string_view::npos ? root : root / fs::path(Path(value.substr(suffix)));
        };
        return checked_lexically_relative(path_in_volume(path.str()), path_in_volume(base.str()));
    }

    if(path.str().starts_with(OS_SEP) || base.str().starts_with(OS_SEP)
       || has_windows_drive_prefix(path.str()) || has_windows_drive_prefix(base.str()))
    {
        return {};
    }
    return checked_lexically_relative(fs::path(path), fs::path(base));
}

std::optional<Path> Path::lexically_relative(const Path &other) const {
    if(empty() || other.empty())
        return std::nullopt;

    try {
#if defined(__APPLE__) || defined(__linux__) || defined(__EMSCRIPTEN__)
        if(not is_same_drive(fs::path(other), fs::path(*this))) {
            return std::nullopt;
        }
#endif
        const auto p = OS_SEP == '\\'
            ? detail::windows_lexically_relative(*this, other)
            : checked_lexically_relative(fs::path(*this), fs::path(other));
        if(p.empty())
            return std::nullopt;
        return Path(p);
        
    } catch(const std::system_error&) {
        return std::nullopt;
    }
}
#endif
    
std::vector<std::string> Path::split() const {
    return utils::split(str(), OS_SEP);
}

    std::pair<Path, Path> Path::split(size_t position) const
    {
        size_t before_len = 0, count = 0;
        
        for (size_t i=0; i<=_str.length(); i++) {
            if(i == _str.length() || _str[i] == OS_SEP) {
                if(++count > position) {
                    before_len = i;
                    break;
                }
            }
        }
        
        if(count != position+1)
            throw U_EXCEPTION("Path only contains ",count," segments (requested split at ",position,").");
        
        return {Path(std::string_view(_str.data(), before_len)), Path(std::string_view(_str.data() + before_len, _str.length() - before_len))};
    }

    Path Path::remove_filename() const {
        return Path(std::string_view(_str.data(), _str.length() - filename().length()));
    }

    Path operator/(const Path& lhs, const RelativePath& rhs) {
        return lhs / rhs.path();
    }

    Path operator/(const Path& lhs, const Path& rhs) {
        if(lhs.empty())
            return rhs;
        
        // Handle the case where the right-hand side is an absolute path
        std::string_view rv(rhs.str());
        // Check if rhs is an absolute path
        if (not rv.empty() && rv.front() == OS_SEP) {
            throw std::invalid_argument("Cannot concatenate an absolute path to the right of any path.");
        }

        // Remove trailing separator from lhs if present
        std::string_view lv(lhs.str());
        if (not lv.empty() && lv.back() == OS_SEP) {
            lv = lv.substr(0, lv.length() - 1);
        }

        // Handle the case where lhs or rhs is empty
        if (lv.empty()) {
#if !defined(WIN32)
            return Path(std::string(1, OS_SEP) + std::string(rv));
#else
            return Path(std::string(1, OS_SEP) + std::string(rv));
#endif
        }
        if (rv.empty()) {
            return Path(std::string(lv));
        }

        // Concatenate and return the new path
        return Path(std::string(lv) + OS_SEP + std::string(rv));
    }

    /*Path operator+(const Path& lhs, const Path& rhs) {
        return Path(lhs.str() + rhs.str());
    }*/

    inline bool file_exists(const std::string &path) {
#ifdef WIN32
        return windows_file_attributes(path) != INVALID_FILE_ATTRIBUTES;
#else
        struct stat buffer;
        return (stat (path.c_str(), &buffer) == 0);
#endif
    }

    bool Path::exists() const {
#ifdef __EMSCRIPTEN__
        if(WebContent::is_content_path(c_str()))
            return file_exists(_str);
#endif
        if (_stat_cache.exists.has_value())
            return _stat_cache.exists.value();

        //std::this_thread::sleep_for(std::chrono::milliseconds(size_t(float(rand()) / float(RAND_MAX) * 50 + 100)));
        _stat_cache.exists = file_exists(_str);
        _stat_cache.assigned_at = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        return _stat_cache.exists.value();
    }

    std::vector<char> Path::retrieve_data() const {
#if defined(__EMSCRIPTEN__)
        if(str().starts_with("https://") || str().starts_with("http://")) {
            auto response = WebContent::http_get(c_str());
            if(response.status < 200 || response.status >= 300)
                throw U_EXCEPTION("Cannot download ", *this, " (HTTP ", response.status, ").");
            return std::move(response.bytes);
        }
#endif
        std::ifstream input(str(), std::ios::binary);
        if (!input.is_open()) {
            throw cmn::U_EXCEPTION("Cannot read file ", str(), " cwd:", cwd(), " exists:", exists());
        }

        return std::vector<char>(std::istreambuf_iterator<char>(input), {});

    }

    std::string Path::read_file() const {
#if defined(__EMSCRIPTEN__)
        auto data = retrieve_data();
        return std::string(data.begin(), data.end());
#else
#if defined(WIN32)
        std::ifstream input;
        if(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, c_str(), -1, nullptr, 0))
            input.open(std::filesystem::u8path(str()), std::ios::binary);
        // Paths from narrow Windows APIs can use the active code page.
        if(not input.is_open())
            input.open(str(), std::ios::binary);
#else
        std::ifstream input(str(), std::ios::binary);
#endif
        if(!input.is_open())
            throw cmn::U_EXCEPTION("Cannot read file ", str(), " cwd:", cwd(), " exists:", exists());
        
        std::stringstream ss;
        ss << input.rdbuf();
        
        return ss.str();
#endif
    }

    file::Path cwd() {
#if defined(_WIN32)
        const std::unique_ptr<wchar_t, decltype(&std::free)> wide(_wgetcwd(nullptr, PATH_BUF_SIZE), &std::free);
        if(wide) {
            if(auto utf8 = windows_utf8_path(wide.get());
               utf8)
            {
                return file::Path(*utf8);
            }
        }
        return {};
#else
        char buffer[PATH_BUF_SIZE];
        std::string cwd;
        if(getcwd(buffer, PATH_BUF_SIZE) != 0) {
            cwd = buffer;
        }
        return file::Path(cwd);
#endif
    }

    uint64_t Path::file_size() const {
#if defined(WIN32) && !defined(__EMSCRIPTEN__)
        WIN32_FILE_ATTRIBUTE_DATA fInfo;
        const auto wide = windows_wide_path(str());
        if(not wide || not GetFileAttributesExW(wide->c_str(), GetFileExInfoStandard, &fInfo)
           || (fInfo.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            throw U_EXCEPTION("Cannot stat file ", *this, ". It does not exist, it is a folder, or we do not have access rights.");
        }
        return (static_cast<ULONGLONG>(fInfo.nFileSizeHigh) << sizeof(fInfo.nFileSizeLow) * 8) | fInfo.nFileSizeLow;
#else
        struct stat sbuf;
        if (stat(c_str(), &sbuf) == -1)
            throw U_EXCEPTION("Cannot stat file ",str(),". It does not exist or we do not have access rights.");
        return narrow_cast<uint64_t>(sbuf.st_size);
#endif
    }
        
    uint64_t Path::last_modified() const {
    #if defined(WIN32) && !defined(__EMSCRIPTEN__)
            WIN32_FILE_ATTRIBUTE_DATA fInfo;
            const auto wide = windows_wide_path(str());
            if(not wide || not GetFileAttributesExW(wide->c_str(), GetFileExInfoStandard, &fInfo)
               || (fInfo.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            {
                throw U_EXCEPTION("Cannot stat file ", *this, ".");
            }
            return (static_cast<ULONGLONG>(fInfo.nFileSizeHigh) << sizeof(fInfo.nFileSizeLow) * 8) | fInfo.nFileSizeLow;
    #else
        struct stat sbuf;
        if (stat(c_str(), &sbuf) == -1)
            throw U_EXCEPTION("Cannot get file attributes for ", str());
            
        #ifdef __APPLE__ // macOS uses st_mtimespec instead of st_mtim
            return narrow_cast<uint64_t>(sbuf.st_mtimespec.tv_sec);
        #else
            #if defined(_BSD_SOURCE) || _XOPEN_SOURCE >= 500 || _POSIX_C_SOURCE >= 200809L
                // High resolution timestamp
                return narrow_cast<uint64_t>(sbuf.st_mtim.tv_sec);
            #else
                // Traditional timestamp
                return narrow_cast<uint64_t>(sbuf.st_mtime);
            #endif
        #endif
    #endif
        }

    std::string_view Path::extension() const & {
        if(empty())
            return std::string_view();
        
        const char *ptr = &_str.back();
        for(; ptr != _str.data(); --ptr) {
            if (*ptr == '.') {
                return std::string_view(ptr+1, size_t(&_str.back() - ptr));
            } else if(*ptr == OS_SEP) {
                return std::string_view();
            }
        }
        
        return std::string_view();
    }
    
    bool Path::has_extension(std::string_view ext) const {
        if(ext.empty())
            return not extension().empty();
        assert(utils::lowercase(ext) == ext);
        return not extension().empty()
            && utils::lowercase(extension()) == ext;
    }
    
    bool Path::create_folder() const {
        if(exists())
            return true;
        
        std::vector<std::string> folders;
        Path tmp = *this;
        while (!tmp.empty()) {
            if (tmp.exists()) {
                break;
            }
            
            folders.insert(folders.begin(), tmp.str());
            tmp = tmp.remove_filename();
        }
        
        for(auto &folder : folders) {
#if WIN32 && !defined(__EMSCRIPTEN__)
            if(not folder.empty() && folder.back() == ':')
                continue;
            const auto wide = windows_wide_path(folder);
            if(wide && CreateDirectoryW(wide->c_str(), nullptr))
                continue;
            const auto error = wide ? GetLastError() : ERROR_NO_UNICODE_TRANSLATION;
#else
            if(mkdir(folder.c_str(), 0777) == 0)
                continue;
            const auto error = errno;
#endif
            FormatExcept("Cannot create folder ", folder, " (error: ", error, ").");
            return false;
        }
        
        return true;
    }
    
    bool Path::is_folder() const {
#ifdef __EMSCRIPTEN__
        if(WebContent::is_content_path(c_str())) {
            struct stat info{};
            return stat(c_str(), &info) == 0 && S_ISDIR(info.st_mode);
        }
#endif
        if (_stat_cache.is_folder.has_value() && not _stat_cache.too_old()) {
            return _stat_cache.is_folder.value();
        }

        //std::this_thread::sleep_for(std::chrono::milliseconds(size_t(float(rand()) / float(RAND_MAX) * 500 + 100)));

        _stat_cache.is_folder = false;

#if WIN32 && !defined(__EMSCRIPTEN__)
        const auto ftyp = windows_file_attributes(str());
        if (ftyp == INVALID_FILE_ATTRIBUTES) {
            return false;  //something is wrong with your path!
        }
        if (ftyp & FILE_ATTRIBUTE_DIRECTORY) {
            _stat_cache.is_folder = true;
        }
//#elif defined(__EMSCRIPTEN__)
    //       //!TODO: [EMSCRIPTEN]
    //       return false;
#else
        struct stat path_stat;
        if(empty()
           || stat(str().c_str(), &path_stat) != 0)
        {
            // does not exist
        } else
            _stat_cache.is_folder = S_ISDIR(path_stat.st_mode);
#endif
        _stat_cache.update();
        return _stat_cache.is_folder.value();

    }
    
    bool Path::is_regular() const {
#ifdef __EMSCRIPTEN__
        if(WebContent::is_content_path(c_str())) {
            struct stat info{};
            return stat(c_str(), &info) == 0 && S_ISREG(info.st_mode);
        }
#endif
        if(empty())
            return false;
        
        if (_stat_cache.is_regular.has_value() && not _stat_cache.too_old()) {
            return _stat_cache.is_regular.value();
        }

        //std::this_thread::sleep_for(std::chrono::milliseconds(size_t(float(rand()) / float(RAND_MAX) * 500 + 100))); 

        _stat_cache.is_regular = false;
#if defined(_WIN32)
        const auto attributes = windows_file_attributes(str());
        if(attributes != INVALID_FILE_ATTRIBUTES)
            _stat_cache.is_regular = (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
#else
        struct stat path_stat;
        if (empty()
            || stat(str().c_str(), &path_stat) != 0)
        {
            // does not exist
        }
        else _stat_cache.is_regular = S_ISREG(path_stat.st_mode);
#endif
        _stat_cache.update();
        return _stat_cache.is_regular.value();
    }
    
    bool Path::delete_file() const {
        if(!exists())
            return false;
        
        if(!is_regular())
            throw U_EXCEPTION("Cannot delete non-regular file ",str(),".");
        
        _stat_cache.exists.reset();
#if defined(_WIN32)
        const auto wide = windows_wide_path(str());
        return wide && DeleteFileW(wide->c_str());
#else
        return std::remove(str().c_str()) == 0;
#endif
    }
    
    bool Path::delete_folder(bool recursively) const {
        if(!exists())
            return false;
        
        if(!is_folder())
            throw U_EXCEPTION("Cannot folder-delete a non-folder ",str(),".");
        
        if(recursively) {
            auto files = find_files();
            for(auto &file : files) {
                if(file.is_folder()) {
                    if(!file.delete_folder(true))
                        throw U_EXCEPTION("Cannot delete folder ",file.str(),".");
                    
                } else if(file.is_regular()) {
                    if(!file.delete_file())
                        throw U_EXCEPTION("Cannot delete file ",file.str(),".");
                    
                } else
                    throw U_EXCEPTION("Unknown file type ",file.str(),".");
            }
        }
#if defined(WIN32) && !defined(__EMSCRIPTEN__)
        const auto wide = windows_wide_path(str());
        return wide && RemoveDirectoryW(wide->c_str());
#else
        return rmdir(str().c_str()) == 0;
#endif
    }
        
        bool valid_extension(const file::Path& path, const std::string& filter_extension) {
            if(filter_extension.empty())
                return true;
            
            auto extensions = utils::split(utils::lowercase(filter_extension), ';');
            if(path.has_extension()) {
                return contains(extensions, utils::lowercase((std::string)path.extension()));
            }
            
            return false;
        }
    
    std::set<Path> Path::find_files(const std::string& filter_extension) const {
        //std::this_thread::sleep_for(std::chrono::milliseconds(size_t(float(rand()) / float(RAND_MAX) * 500 + 500)));

        if (not is_folder())
            throw U_EXCEPTION("We tried to list files at ", *this, ", but either this does not exist, it is not a folder, or we do not have access to it.");
        if (not empty() && not exists())
            throw U_EXCEPTION("We tried to list files at ", *this, ", but it does not exist.");

        std::set<Path> result;

    #if defined(_WIN32)
        WIN32_FIND_DATAW findFileData;
        const auto pattern = *this / "*";
        const auto wide = windows_wide_path(pattern.str());
        const auto hFind = wide ? FindFirstFileW(wide->c_str(), &findFileData) : INVALID_HANDLE_VALUE;
        if(hFind == INVALID_HANDLE_VALUE) {
            throw U_EXCEPTION("Folder ", *this, " exists but cannot be read.");
        }
        const std::unique_ptr<void, decltype(&FindClose)> handle(hFind, &FindClose);
        do {
            const auto file = windows_utf8_path(findFileData.cFileName);
            if(file && *file != "." && *file != ".."
               && ((findFileData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || valid_extension(*file, filter_extension)))
            {
                result.insert(*this / *file);
            }
        } while(FindNextFileW(handle.get(), &findFileData));
    #else
        DIR* dir;
        struct dirent* ent;
        if ((dir = opendir(empty() ? "/" : str().c_str())) != NULL) {
            while ((ent = readdir(dir)) != NULL) {
                const std::string file = ent->d_name;
                if (file != "." && file != "..") {
                    if (ent->d_type & DT_DIR || valid_extension(file, filter_extension)) {
                        result.insert(*this / file);
                    }
                }
            }
            closedir(dir);
        }
        else {
            throw U_EXCEPTION("Folder " + str() + " exists but cannot be read.");
        }
    #endif
        return result;
    }

    Path Path::replace_extension(std::string_view ext) const {
        auto e = extension();
        return (std::string)std::string_view(_str.data(), size_t(max(0, e.data() - _str.data() - 1))) + "." + (std::string)ext;
    }

    Path Path::add_extension(std::string_view ext) const {
        if(not has_extension(utils::lowercase(ext)))
        {
            return Path(_str + "." + (std::string)ext);
        }
        return *this;
    }
    
    Path Path::remove_extension(const std::string& only) const {
        if(has_extension() && (only.empty() || extension() == only)) {
            return Path(_str.substr(0, _str.length() - extension().length() - 1));
        }
        return *this;
    }
    
    int copy_file( const char* srce_file, const char* dest_file )
    {
#ifndef USE_STD_FILESYSTEM
#if defined(_WIN32)
        const auto source = windows_wide_path(srce_file);
        const auto destination = windows_wide_path(dest_file);
        return source && destination && CopyFileW(source->c_str(), destination->c_str(), FALSE) ? 0 : 1;
#else
        try {
            std::ifstream srce( srce_file, std::ios::binary ) ;
            std::ofstream dest( dest_file, std::ios::binary ) ;
            dest << srce.rdbuf() ;
        } catch (std::exception& e) {
            FormatExcept("Caught an exception copying '", srce_file,"' to '", dest_file,"': ",e.what(),"");
            return 1;
        }
        
        return 0;
#endif
#else
        try {
            fs::copy(fs::path(Path(srce_file)), fs::path(Path(dest_file)), fs::copy_options::overwrite_existing);
            
        } catch(const std::filesystem::filesystem_error& e) {
            FormatExcept("Caught an exception copying '",srce_file,"' to '",dest_file,"': ", e.what());
            return 1;
        }
        return 0;
#endif
    }
    
    bool Path::move_to(const file::Path &to) {
#ifndef USE_STD_FILESYSTEM
#if defined(_WIN32)
        const auto source = windows_wide_path(str());
        const auto destination = windows_wide_path(to.str());
        if(source && destination && _wrename(source->c_str(), destination->c_str()) == 0) {
#else
        if(std::rename(c_str(), to.c_str()) == 0) {
#endif
#else
        try {
            fs::rename(fs::path(*this), fs::path(to));
#endif
            _stat_cache.exists.reset();
#ifndef NDEBUG
            assert(!exists() && file::Path(to.str()).exists());
#endif
            return true;
#ifdef USE_STD_FILESYSTEM
        } catch (std::filesystem::filesystem_error& e) {
            // do nothing
    #ifndef NDEBUG
            Print("Filesystem error: '",e.what(),"'");
    #endif
#endif
        }
        
        if(copy_file(c_str(), to.c_str()) != 0) {
            FormatExcept("Failed renaming file ",str()," to ",to.str(),", so I tried copying. That also failed. Make sure the second location is writable (this means that the file is still available in the first location, it just failed to be moved).");
            
        } else {
            if(!delete_file())
                FormatWarning("Cannot remove file ",str()," from its original location after moving. This might mean that it has been left there and you will have to empty your temp folder manually.");
            return true;
        }
        
        return false;
    }
        
    FilePtr Path::fopen(const std::string& access_rights) const {
#if WIN32 && !defined(__EMSCRIPTEN__)
        FILE* fptr = nullptr;
        const auto wide = windows_wide_path(str());
        const auto mode = windows_wide_path(access_rights);
        if(wide && mode)
            ::_wfopen_s(&fptr, wide->c_str(), mode->c_str());
        else
            errno = EINVAL;
        FilePtr f{fptr};
#else
        FilePtr f{std::fopen(c_str(), access_rights.c_str())};
#endif
        if(!f)
            FormatError("fopen failed (", str(), "), errno = ", errno);
        return f;
    }
        
#if defined(WIN32) && !defined(__EMSCRIPTEN__)
#define pclose _pclose
#define popen _popen
#endif
        
    std::string exec(const char* cmd) {
        std::array<char, 256> buffer;
        std::string result;
        std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);
        if (!pipe) {
            throw std::runtime_error("popen() failed!");
        }
        while (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
            result += buffer.data();
        }
        if(!result.empty() && result[result.length()-1] == '\n')
            result = result.substr(0,result.length()-1);
        if(!result.empty() && result[0] == '\"')
            result = result.substr(1);
        
        return result;
    }
        
    void cd(const file::Path& path) {
#if defined(WIN32)
        const auto wide = windows_wide_path(path.str());
        if(wide && SetCurrentDirectoryW(wide->c_str()))
#else
        if (!chdir(path.c_str()))
#endif
            Print(" * cwd -> ", path.absolute());
        else {
            FormatError("Cannot change directory to ",path,". ");
        }
    }
        
    glz::generic Path::to_json() const {
        return glz::generic(c_str());
    }
    
    bool Path::aliases(const Path& other) const {
        auto parent = remove_filename();
        if(parent.empty())
            parent = ".";
        auto other_parent = other.remove_filename();
        if(other_parent.empty())
            other_parent = ".";
        
        return other != *this
                && other.filename() == filename()
                && other.is_regular()
                && parent.equivalent(other_parent).value_or(false);
    }

#ifdef USE_STD_FILESYSTEM
    Path::Path(const fs::path& p)
#if defined(_WIN32)
        : Path([&p] {
            if(auto utf8 = windows_utf8_path(p.native());
               utf8)
            {
                return std::move(*utf8);
            }
            throw fs::filesystem_error("Cannot convert Windows path to UTF-8", std::make_error_code(std::errc::illegal_byte_sequence));
        }())
#else
        : Path(p.native())
#endif
    {}
#endif
}

std::ostream& operator<<(std::ostream& os, const cmn::file::Path& p) {
    return os << p.str();
}

