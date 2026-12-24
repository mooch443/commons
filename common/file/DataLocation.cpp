#include "DataLocation.h"
#include <misc/CommandLine.h>
#include <misc/GlobalSettings.h>

namespace cmn::file {

static auto& instance_mutex() {
    static auto m = new LOGGED_MUTEX("DataLocation::instance_mutex");
    return *m;
}
static DataLocation* _instance = nullptr;

void DataLocation::set_instance(DataLocation* ptr) {
    auto guard = LOGGED_LOCK(instance_mutex());
    // we are not deleting right now, because we don't know if the instance is still in use
    // probably should reconsider this mechanism
    /*if (_instance) {
		delete _instance;
	}*/
    if (_instance != ptr) {
        CommandLine::set_launch_dir_source(ptr ? &ptr->launch_dir : nullptr);
        _instance = ptr;
    }
}

DataLocation& DataLocation::create() {
    // Keep a live reference because the host can initialize CommandLine after sharing DataLocation.
    static DataLocation _owned_instance{CommandLine::instance().launch_dir()};
    set_instance(&_owned_instance);
    return _owned_instance;
}

DataLocation* DataLocation::instance_if_set() noexcept {
    auto guard = LOGGED_LOCK(instance_mutex());
    return _instance;
}

DataLocation* DataLocation::instance_or_throw() {
    DataLocation* result;
    {
        auto guard = LOGGED_LOCK(instance_mutex());
        result = _instance;
    } // release lock before any throw so U_EXCEPTION cannot re-enter
    if (!result)
        throw U_EXCEPTION("DataLocation::create() must be called before accessing the instance.");
    return result;
}

void DataLocation::unregister_locations() {
    auto ptr = DataLocation::instance_or_throw();
    std::lock_guard<std::mutex> guard(ptr->location_mutex);
    ptr->location_funcs.clear();
    ptr->array_funcs.clear();
}

void DataLocation::register_paths(std::string purpose, DataLocation::ArrayResolver&& fn)
{
    purpose = utils::trim(utils::lowercase(purpose));
    
    auto ptr = DataLocation::instance_or_throw();
    std::lock_guard<std::mutex> guard(ptr->location_mutex);
    if(ptr->array_funcs.find(purpose) != ptr->array_funcs.end()) {
        throw U_EXCEPTION("Purpose ",purpose," already found in map with keys ",extract_keys(ptr->location_funcs),". Cannot register twice.");
    }

#ifndef NDEBUG
    if(not READ_SETTING_WITH_DEFAULT(quiet, false))
        Print("Registering array purpose ", purpose);
#endif
    ptr->array_funcs.insert({purpose, std::move(fn)});
}

void DataLocation::register_path(std::string purpose, Resolver&& fn)
{
    purpose = utils::trim(utils::lowercase(purpose));

    auto ptr = DataLocation::instance_or_throw();
    std::lock_guard<std::mutex> guard(ptr->location_mutex);
    if(ptr->location_funcs.find(purpose) != ptr->location_funcs.end()) {
        throw U_EXCEPTION("Purpose ",purpose," already found in map with keys ",extract_keys(ptr->location_funcs),". Cannot register twice.");
    }
    
#ifndef NDEBUG
    if(not READ_SETTING_WITH_DEFAULT(quiet, false))
        Print("Registering purpose ", purpose);
#endif
    ptr->location_funcs.insert({purpose, fn});
}

void DataLocation::replace_path(std::string purpose, Resolver&& fn)
{
    purpose = utils::trim(utils::lowercase(purpose));

    auto ptr = DataLocation::instance_or_throw();
    std::lock_guard<std::mutex> guard(ptr->location_mutex);
    auto it = ptr->location_funcs.find(purpose);
    if(it != ptr->location_funcs.end())
        ptr->location_funcs.erase(it);
    
#ifndef NDEBUG
    //Print("Replacing purpose ", purpose);
#endif
    ptr->location_funcs.insert({purpose, std::move(fn)});
}

// Copy the resolver under the registry lock so callers can invoke it after releasing the lock.
DataLocation::Resolver DataLocation::lookup(const std::string& purpose) {
    auto ptr = instance_or_throw();
    std::lock_guard<std::mutex> guard(ptr->location_mutex);
    const auto it = ptr->location_funcs.find(utils::trim(utils::lowercase(purpose)));
    if(it == ptr->location_funcs.end()) {
        FormatExcept("Cannot find purpose ", purpose, " in map with keys ", extract_keys(ptr->location_funcs), ".");
        return {};
    }
    if(not it->second)
        throw InvalidArgumentException("Cannot find path resolver for purpose ", purpose, ".");
    return it->second;
}

std::optional<DataLocation::ArrayResolver> DataLocation::array_lookup(const std::string& purpose) {
    auto ptr = instance_if_set();
    if(not ptr)
        return std::nullopt;

    std::lock_guard guard{ptr->location_mutex};
    const auto it = ptr->array_funcs.find(utils::trim(utils::lowercase(purpose)));
    if(it == ptr->array_funcs.end()) {
        return std::nullopt;
    }
    if(not it->second)
        return std::nullopt;
    return it->second;
}

file::Path DataLocation::parse(const std::string& purpose, file::Path path, const Configuration* settings) {
    const auto resolve = lookup(purpose);
    if(not resolve)
        return path;
    if(settings)
        return resolve(*settings, path);
    return GlobalSettings::read([&](const Configuration& config) {
        return resolve(config, path);
    });
}

// Resolve each source match against the launch directory using the same settings map.
PathArray DataLocation::parse_files(const std::string& purpose, const PathArray& source, const Configuration* settings) {
    const auto array_fn = array_lookup(purpose);
    if(array_fn) {
        if(settings) {
            return array_fn.value()(*settings, source);
        }
        return GlobalSettings::read([&](const Configuration& config) {
            return array_fn.value()(config, source);
        });
    }

    const auto base = file::from_launch_dir();
    std::optional<PathArray> matches;
    const auto& expanded = source.needs_resolving() ? matches.emplace(source.resolved_at(base)) : source;
    if(expanded.empty())
        return expanded;

    const auto resolve = lookup(purpose);
    const auto apply = [&](const Configuration& map) {
        std::vector<Path> paths;
        paths.reserve(expanded.size());
        for(const auto& path : expanded) {
            const auto joined = path.is_absolute() ? path : base / path;
            const auto absolute = joined.lexically_normal().value_or(joined);
            paths.push_back(resolve ? resolve(map, absolute) : absolute);
        }
        return PathArray::from_files(std::move(paths));
    };
    if(settings)
        return apply(*settings);
    return GlobalSettings::read([&](const Configuration& config) {
        return apply(config);
    });
}

bool DataLocation::is_registered(std::string purpose) {
    purpose = utils::trim(utils::lowercase(purpose));

    auto ptr = DataLocation::instance_if_set();
    if(not ptr)
        return false;
    std::lock_guard<std::mutex> guard(ptr->location_mutex);
    return ptr->location_funcs.contains(purpose);
}

bool DataLocation::is_registered_for_arrays(std::string purpose) {
    purpose = utils::trim(utils::lowercase(purpose));

    auto ptr = DataLocation::instance_if_set();
    if(not ptr)
        return false;
    std::lock_guard<std::mutex> guard(ptr->location_mutex);
    return ptr->array_funcs.contains(purpose);
}

}
