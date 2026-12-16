#pragma once

#include <commons.pc.h>
#include <misc/Path.h>

//#define COMMON_DEBUG_PATH_RESOLVE

namespace cmn::file {

template <typename FS = RealFilesystem>
class _PathArray;

// Alias for production code
using PathArray = _PathArray<>;

std::optional<file::Path> find_parent(const file::PathArray& pathArray);

#ifdef USE_STD_FILESYSTEM
[[nodiscard]] std::optional<file::PathArray> lexically_relative(const file::PathArray&, const file::Path& base, uint8_t max_levels = 0);
#endif

/**
 * @class PathArray
 * @brief Handles an array of file paths.
 *
 * This class manages an array of file::Path objects. It can initialize the array
 * from a std::string or a file::Path object, and can handle path patterns and placeholders.
 */
template <typename FS>
class _PathArray {
public:
    struct DeferredFileCheck {
        std::string path;
        int start;
        int end;
        int padding;
    };

    static inline const std::regex& pattern = detail::path_array_pattern;

private:
    using Paths_t = std::vector<file::Path>;
    using Source_t = std::string;
    
    std::variant<Source_t, Paths_t> _paths = Paths_t{}; ///< Member to store the list of file paths

    FS fs; // Object to interact with the filesystem

    /**
     * @brief Add a file::Path to _paths if it's not empty.
     *
     * @param path The file::Path to add.
     */
    void add_path_if_not_empty(const file::Path& path) {
        assert(std::holds_alternative<Paths_t>(_paths));
        
        if (!path.empty()) {
            std::get<Paths_t>(_paths).push_back(path);
#ifdef COMMON_DEBUG_PATH_RESOLVE
            Print("Added path to _paths: ", path.str());
#endif
        }
#ifndef NDEBUG
        else FormatWarning("Not adding empty path: ", path);
#endif
    }

public:
    bool contains_patterns() const {
        if(not needs_resolving())
            return false;
        auto & source = std::get<Source_t>(_paths);
        if(utils::contains(source, '*'))
            return true;
        if(utils::contains(source, '%')) {
            /// need number pattern regex
            std::smatch match;
            if (std::regex_search(source, match, pattern)) {
                return true;
            }
        }
        return false;
    }
    
    static std::vector<file::Path> ensure_loaded_static(
        const Source_t& source,
        const auto& fs, const file::Path& base = file::from_launch_dir())
    {
        bool has_to_be_filtered = false;
        std::vector<file::Path> result;
        std::vector<DeferredFileCheck> deferredFileChecks;
        std::optional<std::vector<file::Path>> to_be_resolved;
        bool matched_patterns{false};
        
        result = parse_path(source, matched_patterns, to_be_resolved, deferredFileChecks, has_to_be_filtered);
        
        const auto lookup = [&base](const file::Path& path) {
            const auto joined = path.is_absolute() ? path : base / path;
            return joined.lexically_normal().value_or(joined);
        };
#ifdef COMMON_DEBUG_PATH_RESOLVE
        Print("ensure_loaded_static() called");
        Print("Current paths size: ", result.size());
        if (!deferredFileChecks.empty())
            Print("There are deferred file checks to process: ", deferredFileChecks.size());
        if (to_be_resolved.has_value())
            Print("There are paths to be resolved: ", to_be_resolved->size());
#endif

        if (not deferredFileChecks.empty()) {
            std::ostringstream ss;
            for (const auto& dfc : deferredFileChecks) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
                Print("Processing DeferredFileCheck: path=", dfc.path, ", start=", dfc.start, ", padding=", dfc.padding);
#endif
                for (int i = dfc.start; ; ++i) {
                    ss.str("");
                    ss << std::setw(dfc.padding) << std::setfill('0') << i;
                    auto replaced_path = std::regex_replace(dfc.path, pattern, ss.str());
                    file::Path filePath(replaced_path);
                    if (not fs.exists(lookup(filePath))) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
                        Print("File does not exist, breaking: ", filePath.str());
#endif
                        break;
                    }
#ifdef COMMON_DEBUG_PATH_RESOLVE
                    Print("Deferred check added existing path: ", filePath.str());
#endif
                    if(not filePath.empty())
                        result.push_back(filePath);
                }
            }
            deferredFileChecks.clear();
        }

        if (to_be_resolved.has_value() && not to_be_resolved->empty()) {
            for(const auto& path : *to_be_resolved) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
                Print("Resolving paths for pattern: ", path);
#endif
                const file::Path expression(path);
                const auto parent_path = expression.remove_filename();
                auto directory = lookup(parent_path);
                if(directory.empty())
                    directory = ".";
                if (not fs.is_folder(directory))
                    continue;
                auto all_files = fs.find_files(directory);
                
                // Replace * with .* and escape other special characters
                std::string regex_str = "^" + escape_regex(expression.filename()) + "$";
                std::regex star_replace("\\*");
                regex_str = std::regex_replace(regex_str, star_replace, ".*");
                try {
                    std::regex file_matcher(regex_str);
                    
                    for (const auto& file : all_files) {
                        const auto name = file.filename();
                        if (std::regex_match(name, file_matcher)) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
                            Print("Pattern matched file: ", file.str());
#endif
                            result.emplace_back(parent_path / name);
                        }
                    }
                }
                catch (const std::regex_error& e) {
                    // Invalid regex, treat it as a regular path
                    result.push_back(file::Path(path));
                    FormatWarning("Cannot parse regex: ", regex_str, " (", e.what(), ")");
                }
                std::sort(result.begin(), result.end());
            }
            has_to_be_filtered = true;
        }

        if (has_to_be_filtered) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
            Print("Filtering paths for existence. Paths count before filtering: ", result.size());
#endif
            std::vector<file::Path> existing_paths;
            std::copy_if(result.begin(), result.end(), std::back_inserter(existing_paths), [&](const file::Path& p) { return fs.exists(lookup(p)); });
            result = std::move(existing_paths);
            has_to_be_filtered = false;
#ifdef COMMON_DEBUG_PATH_RESOLVE
            Print("Paths count after filtering: ", result.size());
#endif
        }
        
        return result;
    }
    
public:
    /// Expand patterns against the given directory (the launch directory by default)
    /// while preserving the spelling of relative matches.
    [[nodiscard]] _PathArray resolved_at(const file::Path& base = file::from_launch_dir()) const {
        if(not needs_resolving())
            throw RuntimeError("Cannot resolve already resolved path ", *this," at ", base,".");
        
        const auto& source = std::get<Source_t>(_paths);
        if(source.empty())
            return from_files({});

        if(source.find_first_of("*%") == std::string::npos)
            return from_file(file::Path(source));
        
        return ensure_loaded_static(std::get<Source_t>(_paths), fs, base);
    }
    
    /// Potentially expand if needed:
    [[nodiscard]] _PathArray resolve_if(const file::Path& base = file::from_launch_dir()) const {
        if(not needs_resolving())
            return *this;
        
        return resolved_at(base);
    }
    
    [[nodiscard]] std::optional<std::tuple<Path, _PathArray>> filenames(std::optional<file::Path> parent = std::nullopt) const {
        if(not parent)
            parent = file::find_parent(*this);
        if(not parent)
            return std::nullopt;

        if(parent->empty())
            return std::make_tuple(*parent, *this);

        auto relative = file::lexically_relative(*this, *parent);
        if(not relative)
            return std::nullopt;
        return std::make_tuple(*parent, *relative);
    }

public:
    /**
     * @brief Constructor for initializing with a std::string.
     *
     * @param input The input std::string. It can be a path pattern, a single path, or an array of paths.
     */
    _PathArray() = default;
    _PathArray(const _PathArray& other) :
          _paths(other._paths),
          fs(other.fs)
    { }
    _PathArray(_PathArray&& other) :
          _paths(std::move(other._paths)),
          fs(std::move(other.fs))
    { }
    _PathArray& operator=(const _PathArray& other) {
        _paths = other._paths;
        fs = other.fs;
        return *this;
    }
    _PathArray& operator=(_PathArray&& other) {
        _paths = std::move(other._paths);
        fs = std::move(other.fs);
        return *this;
    }
    
    /// for this constructor we could be dealing with
    /// 1. a pattern we need to resolve
    /// 2. a direct string input that resolves to a single path
    /// 3. an array input (as if-fromstr method)
    static _PathArray from_input(StringLike auto&& input) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
        Print("Constructing PathArray from input: ", input);
#endif
        std::string_view sv = utils::string_like_view(std::forward<decltype(input)>(input));
        
        if(utils::beginsWith(sv, "PathArray<")
           && sv.back() == '>')
        {
            throw InvalidArgumentException("Cannot instantiate with an unresolved PathArray: ", sv);
        }
        
        // Check if input is an array of paths
        // If it is, it must already be expanded, so we can translate directly.
        if(sv.size() > 1 && sv.front() == '[' && sv.back() == ']')
        {
#ifdef COMMON_DEBUG_PATH_RESOLVE
            Print("Input appears to be a JSON-like array of paths.");
#endif
            std::vector<std::string> temp_paths = Meta::fromStr<std::vector<std::string>>(sv);
            _PathArray result;
            result._paths = Paths_t{};
            auto& paths = std::get<Paths_t>(result._paths);
            for (const auto& path_str : temp_paths) {
                if(not path_str.empty())
                    paths.emplace_back(path_str);
            }
            return result;
        }

        auto decoded = Meta::fromStr<std::string>(sv);
        if(sv.size() > 1 && sv.front() == sv.back() && is_in(sv.front(), '"', '\'')) {
            // A string may hold a serialized list of files or a filename containing brackets.
            const auto text = utils::trim(std::string_view(decoded));
            Paths_t paths;
            if(text.starts_with('[') && not glz::read<glz::opts_validate{}>(paths, text))
                return from_files(std::move(paths));
        }
        return from_expression(std::move(decoded));
    }

    /// Stores decoded scalar source text, preserving any quotes or brackets in the path itself.
    static _PathArray from_expression(std::string source) {
        _PathArray result;
        result._paths = std::move(source);
        return result;
    }
    
    /// pretty much explicitly an already resolved list
    _PathArray(std::vector<file::Path> paths) : _paths(std::move(paths)) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
        Print("Constructing PathArray from vector of paths. Count: ", size());
#endif
    }
    
    /* _PathArray(const std::vector<file::Path>& paths) : _paths(paths) {
        if(paths.size() == 1) {
            _source = paths.front().str();
        } else
            _source = Meta::toStr(paths);
    }*/
    
    /**
     * @brief Three-way comparison operator (spaceship operator).
     *
     * Compares the two _PathArray objects lexicographically.
     *
     * @param other The other _PathArray to compare with.
     * @return A value of type std::strong_ordering.
     */
    auto operator<=>(const _PathArray& other) const {
        // First, you can check the sizes for quick comparison
        /*if (auto cmp = _paths.size() <=> other._paths.size(); cmp != 0) {
            return cmp;
        }

        // Sizes are equal, compare the elements lexicographically
        for (auto it1 = _paths.begin(), it2 = other._paths.begin(); it1 != _paths.end(); ++it1, ++it2) {
            if (auto cmp = *it1 <=> *it2; cmp != 0) {
                return cmp;
            }
        }

        return std::strong_ordering::equal;*/
        return _paths <=> other._paths;
        //return source() <=> other.source();
    }
    
    bool operator==(const _PathArray& other) const {
        return _paths == other._paths;
        //return other.source()  == source();
    }
    bool operator!=(const _PathArray& other) const {
        return _paths != other._paths;
        //return other.source() != source();
    }
    
    static _PathArray fromStr(cmn::StringLike auto&& str) {
        return from_input(std::forward<decltype(str)>(str));
    }
    /// A resolved file may contain characters that would be patterns in a source expression.
    static _PathArray from_file(const file::Path& path) {
        return from_files({path});
    }
    /// Stores nonempty paths in order as literals, including names with pattern characters.
    static _PathArray from_files(std::vector<file::Path> paths) {
        std::erase_if(paths, [](const auto& path) { return path.empty(); });
        return _PathArray{std::move(paths)};
    }
    std::string blocking_toStr() const {
        if(needs_resolving()) {
            return resolved_at().blocking_toStr();
        }
        
        if(std::holds_alternative<Paths_t>(_paths)) {
            return Meta::toStr(std::get<Paths_t>(_paths));
        } else {
            return Meta::toStr(std::get<Source_t>(_paths));
        }
    }
    std::string toStr() const {
        /*if (has_to_be_resolved()) {
            return "PathArray<to be resolved:" + source() + ">";
        }*/

        if(std::holds_alternative<Paths_t>(_paths)) {
            return Meta::toStr(std::get<Paths_t>(_paths));
        } else {
            return Meta::toStr(std::get<Source_t>(_paths));
        }
    }
    glz::generic to_json() const {
        if(std::holds_alternative<Paths_t>(_paths)) {
            return cvt2json(std::get<Paths_t>(_paths));
        } else {
            return glz::generic(std::get<Source_t>(_paths));
        }
    }
    static consteval std::string_view class_name() {
        return "PathArray";
    }
    
    static std::string escape_regex(const std::string& str) {
        // List of regex special characters that need to be escaped, including the backslash
        static const std::regex esc("[.^$|()\\[\\]{}+?\\\\]");
        return std::regex_replace(str, esc, "\\$&");
    }
    
    /**
    * @brief Parse the pattern and return an array of file::Path.
    *
    * This function identifies different types of patterns in the input path,
    * such as %0.100.6d, %0.6d, %6d, and *. Based on these patterns,
    * it finds and returns all file::Path objects that match.
    *
    * @param path The path pattern to parse.
    * @return A vector of file::Path objects that match the pattern.
    */
    template<typename T>
    static std::vector<file::Path> parse_path(const std::string& path, bool& matched_patterns, T&& to_be_resolved, auto& deferredFileChecks, bool& has_to_be_filtered) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
        Print("parse_path called with: ", path);
#endif
        std::smatch match;
        std::vector<file::Path> parsed_paths;
        FS fs;

        if (std::regex_search(path, match, pattern)) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
            Print("Path contains a pattern");
#endif
            matched_patterns = true;
            std::ostringstream ss;
            
            // Handle cases like %0.100.6d
            if (match[1].length() && match[2].length() && match[3].length()) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
                Print("Detected pattern %0.<end>.<pad>d with start=", match[1], ", end=", match[2], ", padding=", match[3]);
#endif
                int start = std::stoi(match[1]);
                int end = std::stoi(match[2]);
                int padding = std::stoi(match[3]);
                
                // Iterate over the range and apply padding
                for (int i = start; i <= end; ++i) {
                    ss.str("");
                    ss << std::setw(padding) << std::setfill('0') << i;
                    auto replaced_path = std::regex_replace(path, pattern, ss.str());
                    file::Path filePath(replaced_path);
#ifdef COMMON_DEBUG_PATH_RESOLVE
                    Print("Generated path from pattern: ", filePath.str());
#endif
                    parsed_paths.push_back(filePath);
                }

                // A bounded range keeps existing files on either side of gaps.
                has_to_be_filtered = true;
            }
            // Handle cases like %10.6d
            else if (match[4].length() && match[5].length()) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
                Print("Detected pattern %<start>.<pad>d with start=", match[4], ", padding=", match[5]);
#endif
                int padding = std::stoi(match[5]);
                int starting_index = std::stoi(match[4]);
                deferredFileChecks.push_back({ path, starting_index, -1, padding });
            }
            // Handle cases like %6d
            else if (match[6].length()) {
#ifdef COMMON_DEBUG_PATH_RESOLVE
                Print("Detected pattern %<pad>d with padding=", match[6]);
#endif
                int padding = std::stoi(match[6]);
                deferredFileChecks.push_back({ path, 0, -1, padding });
                
            } else if (match.str() == "*") {
#ifdef COMMON_DEBUG_PATH_RESOLVE
                Print("Detected wildcard pattern *");
#endif
                if(not to_be_resolved)
                    to_be_resolved.emplace();
                to_be_resolved->push_back(path);
            }
            
        } else {
            // No pattern found, treat it as a regular path
#ifdef COMMON_DEBUG_PATH_RESOLVE
            Print("No pattern found, regular path: ", path);
#endif
            parsed_paths.push_back(file::Path(path));
        }

        return parsed_paths;
    }
    
    /// Returns the scalar source text while this value holds an expression.
    [[nodiscard]] std::optional<std::string_view> expression() const noexcept {
        if(const auto* source = std::get_if<Source_t>(&_paths))
            return std::string_view(*source);
        return std::nullopt;
    }

    bool needs_resolving() const noexcept {
        return std::holds_alternative<Source_t>(_paths);
    }
    
    /**
     * @brief Check if _paths is empty.
     *
     * @return True if empty, otherwise False.
     */
    [[nodiscard]] bool empty() const {
        if(needs_resolving())
            throw RuntimeError("Trying to get empty state of an unresolved PathArray.");
        return std::get<Paths_t>(_paths).empty();
    }
    
    /**
     * @brief Get the beginning iterator for _paths.
     *
     * @return An iterator to the beginning of _paths.
     */
    auto begin() const -> Paths_t::const_iterator {
        if(needs_resolving())
            throw RuntimeError("Trying to iterate an unresolved PathArray.");
        return std::get<Paths_t>(_paths).begin();
    }
    
    /**
     * @brief Get the ending iterator for _paths.
     *
     * @return An iterator to the end of _paths.
     */
    auto end() const -> Paths_t::const_iterator {
        if(needs_resolving())
            throw RuntimeError("Trying to iterate an unresolved PathArray.");
        return std::get<Paths_t>(_paths).end();
    }
    
    [[nodiscard]] size_t size() const {
        if(needs_resolving())
            throw RuntimeError("Trying to get the size of an unresolved PathArray.");
        return std::get<Paths_t>(_paths).size();
    }
    
    /**
     * @brief Get the paths stored in _paths.
     *
     * @return A constant reference to _paths.
     */
    [[nodiscard]] const std::vector<file::Path>& get_paths() const {
        if(needs_resolving())
            throw RuntimeError("Trying to get files from an unresolved PathArray.");
        return std::get<Paths_t>(_paths);
    }
    
    /**
     * @brief Access the file::Path at the given index.
     *
     * @param index The index of the path to access.
     * @return A constant reference to the file::Path object at the specified index.
     */
    const file::Path& operator[](std::size_t index) const {
        if (index >= size()) {
            throw std::out_of_range("Index out of range");
        }
        return std::get<Paths_t>(_paths)[index];
    }
    
    [[nodiscard]] bool empty_or_invalid() const noexcept {
        if(needs_resolving()) {
            return std::get<Source_t>(_paths).empty();
        } else {
            return empty();
        }
    }
    
    [[nodiscard]] bool resolves_to_empty(const file::Path& base = file::from_launch_dir()) const {
        return needs_resolving() ? resolved_at(base).empty() : empty();
    }
    
    [[nodiscard]] bool is_valid_expression() const noexcept {
        const auto* source = std::get_if<Source_t>(&_paths);
        return source && not source->empty();
    }

    [[nodiscard]] bool is_single_file(std::string_view extension = {}) const {
        return has_single_match(extension);
    }

    /// Checks whether the resolved list contains exactly one path.
    [[nodiscard]] bool has_single_match(std::string_view extension = {}) const {
        return size() == 1
            && (extension.empty() || std::get<Paths_t>(_paths).front().has_extension(extension));
    }

    [[nodiscard]] bool all_files_are(std::string_view extension) const {
        return not empty() && std::ranges::all_of(std::get<Paths_t>(_paths), [extension](const auto& path) {
            return path.has_extension(extension);
        });
    }

    [[nodiscard]] bool any_files_are(std::string_view extension) const {
        return not empty() && std::ranges::any_of(std::get<Paths_t>(_paths), [extension](const auto& path) {
            return path.has_extension(extension);
        });
    }
};

namespace detail {
    [[nodiscard]] inline constexpr bool is_ascii_alnum(char c) noexcept
    {
        return  ('0' <= c && c <= '9') ||
            ('A' <= c && c <= 'Z') ||
            ('a' <= c && c <= 'z');
    }

    [[nodiscard]] inline constexpr bool is_allowed(char c) noexcept
    {
        return is_ascii_alnum(c) || c == '-' || c == '_' || c == '.';
    }
}

/// Returns a filename-safe copy while preserving the historical sanitization
/// behavior used by Commons. ASCII letters, digits, `-`, `_`, and `.` are
/// retained, internal runs of literal spaces become one space, and all other
/// characters are removed. Leading and trailing spaces are discarded.
///
/// Use the two-argument overload when removed characters must act as word
/// separators instead of disappearing.
/// @param in Filename or filename fragment to sanitize.
/// @return Sanitized text with legacy space-preserving behavior.
template<cmn::StringLike Str>
[[nodiscard]] constexpr inline std::string sanitize_filename(Str&& in)
{
    std::string_view src{ std::forward<Str>(in) };
    std::string      out;
    out.reserve(src.size());        // <= 1 allocation (ignored in const-expr)

    bool have_output = false;     // have we emitted any non-space yet?
    bool pending_space = false;     // one space waiting to be flushed

    for (char c : src)
    {
        // drop everything we never allow
        if (!(detail::is_allowed(c) || c == ' '))
            continue;

        if (c == ' ')
        {
            if (!have_output)       // still in leading spaces: skip
                continue;
            pending_space = true;   // might become an inner space
            continue;
        }

        // flush exactly one queued space (if it was inner)
        if (pending_space)
        {
            out.push_back(' ');
            pending_space = false;
        }
        out.push_back(c);
        have_output = true;
    }
    // any space still pending here was trailing -> discard it
    return out;
}

/// Returns a filename-safe copy using `replacement` as a separator.
///
/// Runs containing ASCII whitespace, invalid filename/path characters, or the
/// replacement character itself are converted to one replacement character.
/// Leading and trailing runs are discarded, so the result never begins or
/// ends with `replacement`. Valid characters are ASCII letters, digits, `-`,
/// `_`, and `.`; choosing one of those as `replacement` also collapses existing
/// occurrences of it. This overload is useful for stable slugs and suffixes,
/// while the one-argument overload intentionally retains its legacy behavior.
/// @param in Filename or filename fragment to sanitize.
/// @param replacement Separator emitted for each invalid-character run.
/// @return Sanitized text without leading, trailing, or repeated replacements.
template<cmn::StringLike Str>
[[nodiscard]] constexpr inline std::string sanitize_filename(Str&& in, char replacement)
{
    std::string_view src{ std::forward<Str>(in) };
    std::string out;
    out.reserve(src.size());

    bool pending_replacement = false;
    for(char c : src) {
        const bool separator = c == ' ' || c == '\t' || c == '\n'
                            || c == '\r' || c == '\f' || c == '\v'
                            || !detail::is_allowed(c)
                            || c == replacement;
        if(separator) {
            pending_replacement = !out.empty();
            continue;
        }

        if(pending_replacement) {
            out.push_back(replacement);
            pending_replacement = false;
        }
        out.push_back(c);
    }
    return out;
}

std::string find_basename(const file::PathArray& pathArray);

/// Builds a comparison key from a filename, independent of its directory,
/// punctuation, case, and file encoding suffix.
///
/// The basename is selected first and its real extension is removed. If the
/// remaining stem ends in one of `encoded_extensions`, preceded by `.`, `-`,
/// or `_`, that encoded extension is removed as well. The result is lowercased
/// and filtered to ASCII alphanumeric characters. Extension names are matched
/// case-insensitively and may be supplied with or without a leading dot; empty
/// extension entries are ignored.
///
/// `encoded_extensions` deliberately carries no media policy: callers provide
/// the set relevant to their own file format or import workflow.
/// @param filename Path or basename from which to build the key.
/// @param encoded_extensions Optional extensions encoded at the end of the
/// stem, such as `mp4` in `camera_mp4.jpg`.
/// @return A lowercase ASCII-alphanumeric key, possibly empty.
std::string normalized_filename_key(
    std::string_view filename,
    std::span<const std::string_view> encoded_extensions = {});

/// Produces the lowercase source-prefix spellings commonly encoded in derived
/// filenames.
///
/// The basename and stem are always candidates. When an extension exists,
/// `stem_extension`, `stem-extension`, and `stem.extension` are included too.
/// Empty and duplicate candidates are removed, then the result is ordered from
/// longest to shortest (with lexical ordering as a stable tie-breaker) so a
/// caller can strip the most specific matching prefix first.
/// @param filename Path or basename whose source-prefix spellings are needed.
/// @return Unique lowercase candidates ordered from most to least specific.
std::vector<std::string> filename_prefix_candidates(std::string_view filename);

}
