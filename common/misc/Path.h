#pragma once
#include <commons.pc.h>

#ifdef __APPLE__
    #include <Availability.h>

    #ifdef __MAC_OS_X_VERSION_MAX_ALLOWED
        #if __MAC_OS_X_VERSION_MAX_ALLOWED < 101500
            #undef __cpp_lib_filesystem
        #endif
    #endif
#endif

#if __cplusplus >= 201703L && defined(__has_include) && __has_include(<filesystem>)
    #include <filesystem>
    #define USE_STD_FILESYSTEM
    namespace fs = std::filesystem;
#elif defined(__cpp_lib_filesystem)
    #undef __cpp_lib_filesystem
#endif

namespace cmn::file {
template<typename T, typename TIter = decltype(std::begin(std::declval<T>())),
         typename V = decltype(std::end(std::declval<T>()))>
constexpr auto enumerate(T& iterable) {
    struct iterator {
        size_t i;
        TIter iter;
        bool operator != (const iterator& other) const { return iter != other.iter; }
        void operator ++ () { ++i; ++iter; }
        auto operator * () const { return std::tie(i, *iter); }
    };
    struct iterable_wrapper {
        T& iterable;
        auto begin() { return iterator{0, std::begin(iterable)}; }
        auto end() { return iterator{0, std::end(iterable)}; }
    };
    return iterable_wrapper{iterable};
}

class Path {
public:
    //using ManagedFile = std::unique_ptr<FILE, decltype(&fclose)>;

protected:
    //! The full path without trailing slashes except at a filesystem root,
    //  but with file extension and filename
    GETTER(std::string, str);

    mutable struct Stat {
        std::optional<bool> exists, is_folder, is_regular;
        std::optional<std::string> absolute;
        timestamp_t assigned_at{ 0u };
        size_t _lastSepPos{std::string::npos};
        bool too_old();
        void update();
    } _stat_cache;
    
public:
    Path(const std::string& s = "");
    Path(const char* c);
    Path(std::string_view sv);
    
    // Accessors
    const char* c_str() const noexcept { return _str.c_str(); }
    
    //! Concatenation
    //  Path p = "Users" / username / "Desktop"
    Path& operator/=(const Path&);
    Path& append(const Path&);
    
    //! Comparison operators:
    auto operator<=>(const Path& other) const noexcept {
        return _str <=> other._str;
    }
    bool operator==(const Path& other) const noexcept {
        return _str == other._str;
    }
    bool operator!=(const Path& other) const noexcept {
        return _str != other._str;
    }
    
    constexpr static char os_sep() noexcept {
#if WIN32 && !defined(__EMSCRIPTEN__)
        return '\\';
#else
        return '/';
#endif
    }
    constexpr static char not_os_sep() noexcept {
#if WIN32 && !defined(__EMSCRIPTEN__)
        return '/';
#else
        return '\\';
#endif
    }
    [[nodiscard]] bool is_absolute() const noexcept;
    [[nodiscard]] bool empty() const noexcept { return _str.empty(); }
    
#ifdef USE_STD_FILESYSTEM
    [[nodiscard]] std::optional<Path> lexically_normal() const;
    [[nodiscard]] std::optional<Path> lexically_relative(const Path&) const;
    [[nodiscard]] std::optional<bool> equivalent(const Path& other) const noexcept;

    explicit operator fs::path() const;
    explicit Path(const fs::path&);
#else
    [[nodiscard]] std::optional<Path> lexically_normal() const {
        return std::nullopt;
    }
    [[nodiscard]] std::optional<Path> lexically_relative(const Path&) const {
        return std::nullopt;
    }
    [[nodiscard]] std::optional<bool> equivalent(const Path&) const noexcept {
        return std::nullopt;
    }
#endif
    [[nodiscard]] bool aliases(const Path& other) const;

    //! Returns the last filename, removes the path
    std::string filename() const;
    
    //! Returns path, removes last filename
    [[nodiscard]] Path remove_filename() const;
    
    std::pair<Path, Path> split(size_t position) const;
    std::vector<std::string> split() const;
    
    //! Checks if the given file exists
    [[nodiscard]] bool exists() const;

    //! Returns the file size and throws exceptions if it does not exist or is a dir
    [[nodiscard]] uint64_t file_size() const;
    
    //! Returns the last modified time
    [[nodiscard]] uint64_t last_modified() const;
    
    //! Recursively creates the folders for this path
    bool create_folder() const;
    
    //! Check whether the given filename exists and is a folder
    [[nodiscard]] bool is_folder() const;
    
    //! Finds all files under the given path. Exception if the given
    //  path is not a folder.
    [[nodiscard]] std::set<file::Path> find_files(const std::string& filter_extension = "") const;
    
    //! Checks whether the given path is a regular file.
    [[nodiscard]] bool is_regular() const;
    
    //! Deletes the file if it exists and is a file - otherwise returns false.
    bool delete_file() const;
    
    //! Deletes the folder, if this file is a folder.
    bool delete_folder(bool recursively) const;
    
    //! Moves the file to given destination
    bool move_to(const file::Path& to);
    
    [[nodiscard]] Path replace_extension(std::string_view ext) const;
    [[nodiscard]] Path add_extension(std::string_view ext) const;
    [[nodiscard]] bool has_extension(std::string_view ext = {}) const;
    [[nodiscard]] Path remove_extension(const std::string& = "") const;
    
    FilePtr fopen(const std::string& access_rights) const;
    std::vector<char> retrieve_data() const;
    std::string read_file() const;
    
    std::string_view extension() const &;
    std::string_view extension() const && = delete;
    
    [[nodiscard]] file::Path absolute() const;
    [[nodiscard]] std::optional<file::Path> canonical() const;
    
    explicit operator std::string() const { return str(); }
    std::string toStr() const { return Meta::toStr<std::string>(str()); }
    glz::generic to_json() const;
    static consteval std::string_view class_name() { return "path"; }
    static file::Path fromStr(cmn::StringLike auto&& str) {
        return Path(Meta::fromStr<std::string>(str));
    }
};

namespace detail {
inline const std::regex path_array_pattern{ R"(%0?(\d+)\.(\d+)\.(\d+)d|%0?(\d+)\.(\d+)d|%0?(\d+)d|\*)" };
}

class Filename {
    Path _path;

public:
    Filename() = default;

    explicit Filename(StringLike auto&& value)
        : _path(utils::string_like_view(value))
    {
        const auto name = utils::string_like_view(value);
        if(name.find_first_of("/\\") != std::string_view::npos
           || _path.is_absolute()
#if defined(WIN32)
           || (name.size() == 2 && name.back() == ':')
#endif
           || is_in(name, ".", ".."))
        {
            throw InvalidArgumentException("Expected a filename without directory components, got ", name, ".");
        }
        if(std::regex_search(name.begin(), name.end(), detail::path_array_pattern))
            throw InvalidArgumentException("Expected a filename without patterns, got ", name, ".");
    }

    explicit Filename(const Path& path) : Filename(path.str()) {}

    const std::string& str() const { return _path.str(); }
    const Path& path() const & { return _path; }
    Path path() && { return std::move(_path); }
    bool operator==(const Filename&) const = default;

    static consteval std::string_view class_name() { return "filename"; }
    static Filename fromStr(StringLike auto&& value) {
        return Filename(Meta::fromStr<std::string>(value));
    }
    std::string toStr() const { return _path.toStr(); }
    glz::generic to_json() const { return _path.to_json(); }
};

class RelativePath {
    Path _path;

public:
    RelativePath() = default;

    /// Accepts an empty value or a literal relative subdirectory such as an output prefix.
    explicit RelativePath(StringLike auto&& value)
        : _path(utils::string_like_view(value))
    {
        const auto name = utils::string_like_view(value);
        if(_path.is_absolute()
#if defined(WIN32)
           || (name.size() == 2 && name.back() == ':')
#endif
           || is_in(name, ".", ".."))
        {
            throw InvalidArgumentException("Expected a relative subdirectory, got ", name, ".");
        }
        if(std::regex_search(name.begin(), name.end(), detail::path_array_pattern))
            throw InvalidArgumentException("Expected a relative path without patterns, got ", name, ".");
    }

    explicit RelativePath(const Path& path) : RelativePath(path.str()) {}
    
    bool empty() const noexcept { return _path.empty(); }
    const std::string& str() const { return _path.str(); }
    const Path& path() const & { return _path; }
    Path path() && { return std::move(_path); }
    bool operator==(const RelativePath&) const = default;

    static consteval std::string_view class_name() { return "relpath"; }
    static RelativePath fromStr(StringLike auto&& value) {
        return RelativePath(Meta::fromStr<file::Path>(value));
    }
    std::string toStr() const { return _path.toStr(); }
    glz::generic to_json() const { return _path.to_json(); }
};

Path operator/( const Path& lhs, const Path& rhs );
Path operator/(const Path& base, const RelativePath& suffix);
//Path operator+( const Path& lhs, const Path& rhs);

std::string exec(const char* cmd);

bool valid_extension(const file::Path&, const std::string& filter_extension);

Path cwd();
/// Resolves a path from the launch directory, or from cwd before command-line initialization.
/// With no path, returns the directory itself.
Path from_launch_dir(const Path& path = {});
void cd(const file::Path&);

struct UseNotOsSep {};

template<char separator, typename Container>
std::string make_path( Container&& parts) {
    std::stringstream ss;
    bool was_empty = true;
    size_t count{0u};
    for(const auto &[index, part] : enumerate(parts)) {
        if(part && *part != '\0') {
            if(not was_empty || count > 0 || (count == 0 && index > 0))
                ss << separator;
            ss << part;
            was_empty = false;
            ++count;
        } else {
            was_empty = true;
        }
    }
    return ss.str();
}

template<typename Container = std::initializer_list<const char*>>
inline std::string make_path( Container&& parts, UseNotOsSep) {
    return make_path<file::Path::not_os_sep()>(std::forward<Container>(parts));
}
template<typename Container = std::initializer_list<const char*>>
inline std::string make_path( Container&& parts) {
    return make_path<file::Path::os_sep()>(std::forward<Container>(parts));
}
template<char separator = file::Path::os_sep(), typename... Args>
inline std::string make_path(cmn::StringLike auto&& first, Args... args) {
    std::array<const char*, sizeof...(Args) + 1> parts{first, args...};
    return make_path<separator>(parts);
}

// FilesystemInterface that both real and mock classes should implement
struct FilesystemInterface {
    virtual std::set<file::Path> find_files(const file::Path&) const = 0;
    virtual bool is_folder(const file::Path&) const = 0;
    virtual bool exists(const file::Path&) const = 0;
    virtual ~FilesystemInterface() = default;
};

// RealFilesystem that uses the actual filesystem calls
struct RealFilesystem : FilesystemInterface {
    inline std::set<file::Path> find_files(const file::Path& path) const override {
        return path.find_files(); // Actual implementation
    }

    inline bool is_folder(const file::Path& path) const override {
        return path.is_folder(); // Actual implementation
    }
    
    inline bool exists(const file::Path& path) const override {
        return path.exists(); // Actual implementation
    }
};

}

std::ostream& operator<<(std::ostream& os, const cmn::file::Path& p);

namespace glz {

template <>
struct from<JSON, cmn::file::Path>
{
    template <auto Opts>
    static void op(cmn::file::Path& value, auto&&... args)
    {
       std::string str;
       parse<JSON>::op<Opts>(str, args...);
        value = cmn::file::Path(str);
    }
};

template <>
struct to<JSON, cmn::file::Path>
{
    template <auto Opts>
    static void op(cmn::file::Path& value, auto&&... args) noexcept
    {
        serialize<JSON>::op<Opts>(value.str(), args...);
    }
};

}
