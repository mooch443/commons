#pragma once

#include <commons.pc.h>
#include <file/PathArray.h>
#include <misc/GlobalSettings.h>

namespace cmn::file {

class DataLocation {
    using Resolver = std::function<Path(const Configuration&, Path)>;
    using ArrayResolver = std::function<PathArray(const Configuration&, const PathArray&)>;
    std::mutex location_mutex;
    std::map<std::string, Resolver> location_funcs;
    std::map<std::string, ArrayResolver> array_funcs;
public:
    static Resolver lookup(const std::string& purpose);
    static std::optional<ArrayResolver> array_lookup(const std::string& purpose);
private:
    static PathArray parse_files(const std::string& purpose, const PathArray& source, const Configuration* settings);
public:
    static void register_path(std::string purpose, Resolver&& fn);
    static void register_paths(std::string purpose, ArrayResolver&& fn);

    static void replace_path(std::string purpose, Resolver&& fn);
    /// Resolve an already chosen path for its purpose. For input and output files,
    /// callers supply the filename and extension. An absolute path keeps its location.
    static file::Path parse(const std::string& purpose, file::Path path = file::Path(), const Configuration* settings = nullptr);
    /// Expand source patterns and apply the registered scalar resolver to each absolute input.
    template<std::same_as<PathArray> Array>
    static PathArray parse(const std::string& purpose, const Array& source, const Configuration* settings = nullptr) {
        return parse_files(purpose, source, settings);
    }
    static bool is_registered(std::string purpose);
    static bool is_registered_for_arrays(std::string purpose);
    /// Clears all registered path resolvers while keeping the singleton available.
    static void unregister_locations();

    //! Explicitly create and register the owned singleton instance.
    //! Call before registering or resolving paths unless set_instance() has supplied the registry.
    static DataLocation& create();

    //! managing instances in order to support Windows DLLs
    static DataLocation* instance_or_throw();
    static DataLocation* instance_if_set() noexcept;
    static void set_instance(DataLocation* instance);
private:
    explicit DataLocation(const Path& launch) : launch_dir(launch) {}
    const Path& launch_dir;
};

}
