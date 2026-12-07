#ifndef _GLOBALSETTINGS_H
#define _GLOBALSETTINGS_H

#include <commons.pc.h>
#include <misc/SpriteMap.h>
#include <misc/Deprecations.h>
#include <misc/Path.h>

#ifdef _WIN32
#undef max
#undef min
#endif

#define SETTING(NAME) (cmn::setting_config(#NAME))
#define BOOL_SETTING(NAME) (cmn::bool_setting_config(#NAME))
#define OPTIONAL_SETTING(NAME, ...) (cmn::optional_setting_config< __VA_ARGS__ >( #NAME ))
#define READ_SETTING(NAME, ...) (cmn::read_setting_config< __VA_ARGS__ >( #NAME ))
#define READ_SETTING_WITH_DEFAULT(NAME, ...) (cmn::read_setting_with_default_config( #NAME , __VA_ARGS__ ))

ENUM_CLASS(cmn::,
    AccessLevelType,
    PUBLIC,
    INIT,
    LOAD,
    STARTUP,
    SYSTEM
)

ENUM_CLASS(cmn::,       
    SeasonType,
    SPRING,
    SUMMER,
    AUTUMN,
    WINTER,
    EASTER,
    CHRISTMAS,
    HALLOWEEN,
    STAR_WARS_DAY,
    PRIDE_MONTH,
    NEW_YEAR
)

namespace cmn {
    class CommandLine;
    /*namespace detail {
        struct g_GSettingsSingletonStruct;
    }*/
    
    using AccessLevel = AccessLevelType::Class;
    using docs_map_t = std::unordered_map<std::string, std::string, MultiStringHash, MultiStringEqual>;
    using user_access_map_t = std::unordered_map<std::string, AccessLevel, MultiStringHash, MultiStringEqual>;

    using NoType = std::nullopt_t;

struct HistoryItem {
    timestamp_t timestamp;
    sprite::Map values;
};

class ParameterHistory {
    std::optional<AccessLevel> _monitor_level;
    std::set<std::string_view> _ignored_prefixes, _ignored_names;
    
    std::atomic<bool> _locked{false};
    std::vector<HistoryItem> _items;
    size_t _index{0u};
    
public:
    static constexpr auto merge_time_threshold = 500ms;
    
public:
    std::optional<sprite::ConstReference> last_value_of(std::string_view) const;
    std::optional<sprite::ConstReference> historic_value_of(std::string_view) const;
    bool empty() const noexcept;
    bool can_redo() const noexcept;
    size_t size() const;
    
    std::vector<HistoryItem>::const_iterator begin() const;
    std::vector<HistoryItem>::const_iterator end() const;
    std::vector<HistoryItem>::const_reverse_iterator rbegin() const;
    std::vector<HistoryItem>::const_reverse_iterator rend() const;
    
    HistoryItem& push();
    const HistoryItem& pop();
    
    void clear();
    void reset(std::optional<AccessLevel> = std::nullopt);
    void before_value_changed(AccessLevel, sprite::Map& source, std::string_view key);
    void value_changed(AccessLevel, sprite::Map& source, std::string_view key);
    void ignore_prefix(std::string_view);
    void ignore(std::initializer_list<std::string_view>);
    bool matches_ignored_prefix(std::string_view) const;
    bool matches_ignored_name(std::string_view) const;
    void set_monitor_level(std::optional<AccessLevel>);
    
    ParameterHistory() = default;
    ParameterHistory(ParameterHistory&& other)
        : _locked(other.locked()),
          _items(std::move(other._items)),
          _index(other._index)
    {}
    ParameterHistory(const ParameterHistory& other)
        : _locked(false),
          _items(other._items),
          _index(other._index)
    {}
    ParameterHistory& operator=(ParameterHistory&& other) {
        _locked = other.locked();
        _items = std::move(other._items);
        _index = other._index;
        return *this;
    }
    ParameterHistory& operator=(const ParameterHistory& other) {
        _locked = false;
        _items = other._items;
        _index = other._index;
        return *this;
    }
    
    void print() const;
    
    void run_locked(auto&& fn) {
        lock();
        try {
            fn();
        } catch(...) {
            unlock();
            throw;
        }
        unlock();
    }
    
    std::optional<std::tuple<std::chrono::microseconds, size_t>> time_since(std::optional<std::string_view>) const;
    const HistoryItem& last() const;
    std::optional<size_t> last_changed(std::string_view) const;
    std::optional<std::set<std::string>> redo(sprite::Map&);
    std::optional<std::set<std::string>> undo(sprite::Map&);
    
protected:
    void lock();
    void unlock();
    bool locked() const;
    HistoryItem& last();
};

    struct Configuration {
        cmn::sprite::Map values, examples, defaults;
        std::shared_ptr<const Deprecations> deprecations;
        docs_map_t docs;
        user_access_map_t access;
        std::unordered_map<std::string, std::function<std::string(std::optional<uint8_t>)>, MultiStringHash, MultiStringEqual> doc_generators;
        
        std::optional<file::Path> opened_pv;
        ParameterHistory history;
        
        std::optional<std::set<std::string>> undo();
        std::optional<std::set<std::string>> redo();
        
        void set_access(std::string_view name, cmn::AccessLevel w)
        {
            assert(values.has(name));
            access[(std::string)name] = w;
        }
        std::optional<AccessLevel> access_level(std::string_view name) const noexcept
        {
            if(auto it = access.find(name);
               it != access.end())
            {
                return it->second;
            }
            return std::nullopt;
        }
        AccessLevel _access_level(std::string_view name) const noexcept
        {
            if(auto it = access.find(name);
               it != access.end())
            {
                return it->second;
            }
            return AccessLevelType::PUBLIC;
        }
        
        
        std::optional<sprite::ConstReference> get_default(std::string_view name) const
        {
            auto value = defaults.at(name);
            if(value.valid()) {
                return value;
            }
            return std::nullopt;
        }
        
        bool has(std::string_view name) const noexcept {
            return values.has(name);
        }
        bool has_example(std::string_view name) const {
            return examples.has(name);
        }
        
        auto at(cmn::StringLike auto&& name) const {
            return values.at(name);
        }
        auto def(cmn::StringLike auto&& name) const {
            return defaults.at(name);
        }
        auto value_with_default(cmn::StringLike auto&& name, auto&& d) const {
            return values.value_with_default(std::forward<decltype(name)>(name), std::forward<decltype(d)>(d));
        }
    };
    
    /**
     * @class GlobalSettings
     */
    class GlobalSettings {
    public:
        enum class Access {
            CONFIGURATION,
            CURRENT
        };
        
        /**
         * Configuration options for loading settings.
         */
        struct LoadOptions {
            sprite::MapSource source = sprite::MapSource("<none>");
            Deprecations deprecations{};
            AccessLevel access = AccessLevelType::PUBLIC;
            bool correct_deprecations = true;
            std::vector<std::string> exclude = {};
            sprite::Map* target = nullptr;
            const sprite::Map* additional = nullptr;
        };
        
    protected:
        Configuration _config;
        
        /**
         * A map that contains all the settings.
         */
        sprite::Map _current_defaults, _current_defaults_with_config;
        
        //friend struct detail::g_GSettingsSingletonStruct;
        static std::shared_mutex& mutex();
        static std::shared_mutex& defaults_mutex();
        static std::mutex& instance_mutex();
        static GlobalSettings*& instance_storage();
        static bool& is_reading_config_flag();
        static bool& is_writing_config_flag();
        static Access& current_access();
        
    public:
        GlobalSettings();

        /**
         * Destructor of @class GlobalSettings.
         */
        ~GlobalSettings();
        
    private:
        static std::atomic<Float2_t>& invalid_raw() {
            static std::atomic<Float2_t> _invalid{ infinity<Float2_t>()
            };
            return _invalid;
        }
        
    public:
        static Float2_t invalid() {
            return invalid_raw().load();
        }
        
        static constexpr bool is_invalid_inf(Float2_t v) {
            return cmn::isinf(v);
        }
        static constexpr bool is_invalid_nan(Float2_t v) {
            return cmn::isnan(v);
        }
        static bool is_invalid_(Float2_t v) {
            return v == invalid();
        }

        static void set_invalid(Float2_t v) {
            if(std::isnan(v)) {
                set_is_invalid_fn(is_invalid_nan);
            } else if(std::isinf(v)) {
                set_is_invalid_fn(is_invalid_inf);
            } else
                set_is_invalid_fn(is_invalid_);
            
            invalid_raw() = v;
        }

        static auto& is_invalid_mutex() {
            static std::shared_mutex mutex;
            return mutex;
        }
        static auto& is_invalid_fn() {
            static std::function<bool(Float2_t)> _is_invalid = is_invalid_inf;
            return _is_invalid;
        }
        
        static bool is_invalid(float v) {
            std::shared_lock guard(is_invalid_mutex());
            return is_invalid_fn()(v);
        }
        
        static void set_is_invalid_fn(auto&& fn) {
            std::unique_lock guard(is_invalid_mutex());
            is_invalid_fn() = std::move(fn);
        }
        
        //! Explicitly create and register the owned singleton instance.
        //! Must be called before any read/write/instance() access.
        static GlobalSettings& create();

        //! return the instance, throwing if none has been set yet
        static GlobalSettings* instance(GlobalSettings* ptr = nullptr) {
            GlobalSettings* result;
            {
                std::unique_lock guard(instance_mutex());
                auto& _instance = instance_storage();
                if(ptr)
                    _instance = ptr;
                result = _instance;
            } // release lock before any throw so RuntimeError ctor cannot re-enter
            if(!result)
                throw RuntimeError("GlobalSettings::create() must be called before accessing the instance.");
            return result;
        }

        //! return the instance without throwing — nullptr if none has been set yet
        static GlobalSettings* instance_if_set() noexcept {
            std::unique_lock guard(instance_mutex());
            return instance_storage();
        }

        static void set_instance(GlobalSettings*);
        
        class MutableSnapshot {
        public:
            Configuration config;
            sprite::Map current_defaults, current_defaults_with_config;
            std::unique_ptr<CommandLine> command_line;
            MutableSnapshot() = default;
            explicit MutableSnapshot(const Configuration&);
            void apply(const ExtendableVector& = {}) const;
        };
        
        class Snapshot : public MutableSnapshot {
            std::atomic<bool> pending{true};

        public:
            // Requires the configuration supplied by read() or write().
            explicit Snapshot(const Configuration&);
            // Rolls back under write(); release the last owner outside read() callbacks.
            ~Snapshot();
            void commit() { pending = false; }
            // Requires the configuration supplied by write().
            void rollback(Configuration&);
        };

        static std::shared_ptr<Snapshot> snapshot(const Configuration& config) {
            return std::make_shared<Snapshot>(config);
        }

        static std::shared_ptr<MutableSnapshot> mutable_snapshot();

        
        template<Access access>
        struct ReadG {
            ReadG() {
                is_reading_config_flag() = true;
                current_access() = access;
            }
            ~ReadG() {
                is_reading_config_flag() = false;
            }
        };
        template<Access access>
        struct WriteG {
            WriteG() {
                is_reading_config_flag() = true;
                is_writing_config_flag() = true;
                current_access() = access;
            }
            ~WriteG() {
                is_writing_config_flag() = false;
                is_reading_config_flag() = false;
            }
        };
        
        template<typename Fn>
        static auto write(Fn&& fn) {
            static constexpr Access access = std::invocable<Fn, Configuration&> ? Access::CONFIGURATION : Access::CURRENT;
            
            if(is_writing_config_flag()) {
                if constexpr(access == Access::CONFIGURATION) {
                    return fn(instance()->_config);
                    
                } else if constexpr(access == Access::CURRENT) {
                    static_assert(std::invocable<Fn, sprite::Map&, sprite::Map&>, "We are not accessing a configuration object, so we need to accept the two (current, with_config) maps.");
                    
                    return fn(instance()->_current_defaults, instance()->_current_defaults_with_config);
                    
                } else {
                    static_assert(access == (Access)(size_t)-1, "Unknown access type.");
                }
                //
                
            } else if(is_reading_config_flag()) {
                throw RuntimeError("Cannot call write recursively with read.");
            }
            
            /// set reading flag
            WriteG<access> g;
            
            if constexpr(access == Access::CONFIGURATION) {
                std::unique_lock guard{mutex()};
                return fn(instance()->_config);
                
            } else if constexpr(access == Access::CURRENT) {
                static_assert(std::invocable<Fn, sprite::Map&, sprite::Map&>, "We are not accessing a configuration object, so we need to accept the two (current, with_config) maps.");
                
                std::unique_lock guard{defaults_mutex()};
                return fn(instance()->_current_defaults, instance()->_current_defaults_with_config);
                
            } else {
                static_assert(access == (Access)(size_t)-1, "Unknown access type.");
            }
        }

        template<typename Fn>
        static auto read(Fn&& fn) {
            static constexpr Access access = std::invocable<Fn, const Configuration&> ? Access::CONFIGURATION : Access::CURRENT;
            
            if(is_reading_config_flag()
               || is_writing_config_flag())
            {
                if constexpr(access == Access::CONFIGURATION) {
                    return fn(instance()->_config);
                    
                } else if constexpr(access == Access::CURRENT) {
                    static_assert(std::invocable<Fn, const sprite::Map&, const sprite::Map&>, "We are not accessing a configuration object, so we need to accept the two (current, with_config) maps.");
                    return fn(instance()->_current_defaults, instance()->_current_defaults_with_config);
                    
                } else {
                    static_assert(access == (Access)(size_t)-1, "Unknown access type.");
                }
                
                //throw RuntimeError("Cannot call write recursively.");
            }
            
            /// set reading flag
            ReadG<access> g;
            
            if constexpr(access == Access::CONFIGURATION) {
                std::shared_lock guard{mutex()};
                return fn(instance()->_config);
                
            } else if constexpr(access == Access::CURRENT) {
                static_assert(std::invocable<Fn, const sprite::Map&, const sprite::Map&>, "We are not accessing a configuration object, so we need to accept the two (current, with_config) maps.");
                
                std::shared_lock guard{defaults_mutex()};
                return fn(instance()->_current_defaults, instance()->_current_defaults_with_config);
                
            } else {
                static_assert(access == (Access)(size_t)-1, "Unknown access type.");
            }
        }

        /**
         * Returns a reference to the settings map.
         */
        //static Configuration& config();
        //static sprite::Map& map();
        static std::shared_ptr<const sprite::PropertyType> at(std::string_view);
        //static const sprite::Map& defaults();
        //static std::shared_ptr<const sprite::PropertyType> get_default(std::string_view name);
        static std::optional<sprite::Map> current_defaults(std::string_view);
        static void current_defaults(std::string_view, const sprite::Map&);
        //static sprite::Map get_current_defaults();
        //static sprite::Map& current_defaults_with_config();
        //static docs_map_t& docs();
        
        static void reset();
        
        template<typename T>
        static std::optional<T> get_with_type(const sprite::Map& map, std::string_view name) {
            auto v = map.at(name);
            if(v.valid()) {
                return v.value<T>();
            }
            return std::nullopt;
        }
        static sprite::ConstReference read_without_type(const sprite::Map& map, std::string_view name) {
            return map.at(name);
        }
        static sprite::Reference write_without_type(sprite::Map& map, std::string_view name) {
            return map[name];
        }
        
        static auto read_default_from_all(std::string_view name) {
            auto v = read([name](const sprite::Map& current, [[maybe_unused]] const sprite::Map& with_config)
            {
                return read_without_type(current, name);
            });
            
            if(v.valid())
                return v;
            
            return read([name](const Configuration& config) {
                return read_without_type(config.defaults, name);
            });
        }
        
        /**
         * ====================================================
         * Accessors for values, defaults, examples maps
         * ====================================================
         */
        template<typename T>
        static bool is_type(std::string_view name) {
            return read([name](const Configuration& c) {
                auto v = read_without_type(c.values, name);
                return v.valid() ? v->is_type<T>() : false;
            });
        }
        template<typename T>
        static T read_value_with_default(std::string_view name, T default_value) {
            return read([name, &default_value](const Configuration& c) -> T {
                if constexpr(std::same_as<T, NoType>) {
                    auto v = read_without_type(c.values, name);
                    return v.valid() ? v->value<T>() : default_value;
                } else {
                    auto v = get_with_type<T>(c.values, name);
                    return v ? *v : default_value;
                }
            });
        }
        template<typename T>
        static auto read_value(std::string_view name) {
            return read([name](const Configuration& c) {
                if constexpr(std::same_as<T, NoType>)
                    return read_without_type(c.values, name);
                else
                    return get_with_type<T>(c.values, name);
            });
        }
        template<typename T>
        static auto read_deref_value(std::string_view name) {
            auto v = read([name](const Configuration& c) {
                if constexpr (std::same_as<T, NoType>)
                    return read_without_type(c.values, name);
                else
                    return get_with_type<T>(c.values, name);
            });
#ifndef NDEBUG
            if (not v.has_value()) {
                throw RuntimeError("Cannot dereference value for setting: ", name, " and type ", cmn::type_name<T>(), " where v is of type ", cmn::type_name<decltype(v)>());
            }
#endif
            return v.value();
        }
        template<typename T>
        static auto write_value(std::string_view name) {
            return write([name](Configuration& c) {
                if constexpr(std::same_as<T, NoType>)
                    return write_without_type(c.values, name);
                else
                    return get_with_type<T>(c.values, name);
            });
        }
        static bool has_value(std::string_view name) {
            return read([name](const Configuration& c) {
                return c.values.has(name);
            });
        }
        
        template<typename T>
        static auto read_default(std::string_view name) {
            return read([name](const Configuration& c) {
                if constexpr(std::same_as<T, NoType>)
                    return read_without_type(c.defaults, name);
                else
                    return get_with_type<T>(c.defaults, name);
            });
        }
        static bool has_default(std::string_view name) {
            return read([name](const Configuration& c) {
                return c.defaults.has(name);
            });
        }
        
        template<typename T>
        static auto read_current_default(std::string_view name) {
            return read([name](const sprite::Map& current, auto&) {
                if constexpr(std::same_as<T, NoType>)
                    return read_without_type(current, name);
                else
                    return get_with_type<T>(current, name);
            });
        }
        static bool has_current_default(std::string_view name) {
            return read([name](const sprite::Map& current, auto&) {
                return current.has(name);
            });
        }
        
        template<typename T>
        static auto read_current_default_with_config(std::string_view name) {
            return read([name](const sprite::Map&, const sprite::Map& with_config) {
                if constexpr(std::same_as<T, NoType>)
                    return read_without_type(with_config, name);
                else
                    return get_with_type<T>(with_config, name);
            });
        }
        static bool has_current_default_with_config(std::string_view name) {
            return read([name](const sprite::Map&, const sprite::Map& with_config) {
                return with_config.has(name);
            });
        }
        
        template<typename T>
        static auto read_example(std::string_view name) {
            return read([name](const Configuration& c) {
                if constexpr(std::same_as<T, NoType>)
                    return read_without_type(c.examples, name);
                else
                    return get_with_type<T>(c.examples, name);
            });
        }
        static bool has_example(std::string_view name) {
            return read([name](const Configuration& c) {
                return c.examples.has(name);
            });
        }
        
        static std::optional<std::string_view> read_doc(std::string_view name) {
            return read([name](const Configuration& c) -> std::optional<std::string_view> {
                auto it = c.docs.find(name);
                if(it != c.docs.end())
                    return std::string_view(it->second);
                return std::nullopt;
            });
        }
        
        /**
         * ====================================================
         * Some methods related to callbacks on the values map.
         * ====================================================
         */
        
        template<sprite::RegisterInit init = sprite::RegisterInit::DO_TRIGGER, StringLike Str>
        static cmn::CallbackFuture register_callbacks(std::initializer_list<Str> names, auto&& fn) {
            return write([&](Configuration& config){
                return config.values.register_callbacks<init>(std::move(names), std::forward<decltype(fn)>(fn));
            });
        }
        template<sprite::RegisterInit init = sprite::RegisterInit::DO_TRIGGER, StringLike Str>
        static cmn::CallbackFuture register_callbacks(const std::vector<Str>& names, auto&& fn) {
            return write([&](Configuration& config){
                return config.values.register_callbacks<init>(names, std::forward<decltype(fn)>(fn));
            });
        }
        template<sprite::RegisterInit init = sprite::RegisterInit::DO_TRIGGER, StringLike Str, size_t N>
        static cmn::CallbackFuture register_callbacks(const std::array<Str, N>& names, auto&& fn) {
            return write([&](Configuration& config){
                return config.values.register_callbacks<init>(names, std::forward<decltype(fn)>(fn));
            });
        }
        static void unregister_callbacks(cmn::CallbackFuture&& callback) {
            return write([&](Configuration& config){
                config.values.unregister_callbacks(std::move(callback));
            });
        }
        
        static void do_print(std::string_view name, bool value) {
            return write([=](Configuration& config){
                config.values.do_print(name, value);
            });
        }
        
        static auto register_shutdown_callback(auto&& fn) {
            return write([&](Configuration& config){
                return config.values.register_shutdown_callback(std::forward<decltype(fn)>(fn));
            });
        }
        
        static auto keys() {
            return read([](const Configuration& c) {
                auto keys = c.values.keys();
                return std::vector<std::string>{keys.begin(), keys.end()};
            });
        }
        
        static void set_defaults(const sprite::Map&);
        static void set_current_defaults(const sprite::Map&);
        static void set_current_defaults_with_config(const sprite::Map&);
        
        static bool is_runtime_quiet(const sprite::Map* = nullptr);
        
        //! Returns true if this key may be modified by the user.
        static bool has_access(const std::string& name, AccessLevel level);
        static AccessLevel access_level(std::string_view name);
        static void set_access_level(const std::string& name, AccessLevel access_level);
        
        //static user_access_map_t& access_levels();
        
        /**
         * @param name
         */
        static sprite::Reference _get(std::string_view name);
        
        template<typename T>
            requires std::is_same_v<std::remove_reference_t<T>, const char*>
                        || std::is_lvalue_reference_v<T&&>
                        || std::is_array_v<std::remove_reference_t<T>>
        static sprite::Reference get(T&& name) {
            if constexpr(std::is_same_v<std::remove_reference_t<T>, const char*>)
                return _get(std::string_view(name));
            else if constexpr(std::is_array_v<std::remove_reference_t<T>>)
                return _get(std::string_view(name, std::size(name) - 1));
            else
                return _get(name);
        }
        
        /**
         * Returns reference. Creates object if it doesnt exist.
         * @param name
         */
        template<typename T>
        static sprite::Reference get_create(std::string_view name, const T& default_value) {
            return write([&](Configuration& config) -> sprite::Reference {
                if(config.values.has(name)) {
                    return config.values.at(name);
                }
                
                auto &p = config.values.insert((std::string)name, default_value);
                return sprite::Reference(config.values, p);
            });
        }
        
        /**
         * Loads parameters from a file.
         * @param filename Name of the file
         */
        static std::map<std::string, std::string> load_from_file(
            const std::string& filename,
            LoadOptions options
        );
        
        /**
         * Loads parameters from a string.
         * @param str the string
         */
        static std::map<std::string, std::string> load_from_string(
            const std::string& str,
            LoadOptions options
        );

        /**
         * Returns the current season based on the local date.
         */
        static SeasonType::Class currentSeason();
        static std::pair<int,int> calculateEasterDate(int year);
    };
    
    /*namespace detail {
        struct g_GSettingsSingletonStruct {
            GlobalSettings g_GlobalSettingsInstance;
        };
        
        extern g_GSettingsSingletonStruct g_GSettingsSingleton;
    }*/
}

namespace cmn {
    template<typename T>
    inline auto read_setting_config(std::string_view name);

    struct SafeWriteWrapper {
        std::string_view _name;
        
        template<typename T>
        void operator=(const T& value) {
            GlobalSettings::write([&](Configuration& config) {
                config.values[_name] = value;
            });
        }
        
        template<typename T>
        auto value() const {
            return read_setting_config<T>(_name);
        }
        
        auto to_json() const {
            return GlobalSettings::read([name = _name](const Configuration& config){
                auto value = config.values.at(name);
                if(!value.valid()) {
                    throw InvalidArgumentException("Cannot find variable ", name, " in map with keys ", config.values.keys());
                }
                return value.get().to_json();
            });
        }
        
        auto valueString() const {
            return GlobalSettings::read([name = _name](const Configuration& config){
                auto value = config.values.at(name);
                if(!value.valid()) {
                    throw InvalidArgumentException("Cannot find variable ", name, " in map with keys ", config.values.keys());
                }
                return value.get().valueString();
            });
        }
        
        void copy_to(sprite::Map& target) const {
            return GlobalSettings::read([name = _name, target = &target](const Configuration& config){
                auto value = config.values.at(name);
                if(!value.valid()) {
                    throw InvalidArgumentException("Cannot find variable ", name, " in map with keys ", config.values.keys());
                }
                return value.get().copy_to(*target);
            });
        }
        
        std::string toStr() const { return "Ref<"+std::string(_name)+">("+valueString()+")"; }
        consteval static std::string_view class_name() { return "SafeWriteWrapper"; }
    };

    inline SafeWriteWrapper setting_config(std::string_view name) {
        return SafeWriteWrapper{ name };
    }

    inline bool bool_setting_config(std::string_view name) {
        return GlobalSettings::read([name](const Configuration& config) {
            auto value = config.values.at(name);
            if(!value.valid()) {
                return false;
            }
            try {
                return value.value<bool>();
            } catch(...) {
                return Meta::fromStr<bool>(value.get().valueString());
            }
        });
    }

    template<typename T>
    inline auto optional_setting_config(std::string_view name) {
        return GlobalSettings::read([name](const Configuration& config) -> std::optional<T> {
            auto value = config.values.at(name);
            if(value.valid()) {
                try {
                    return value.value<T>();
                } catch(...) {
                    return Meta::fromStr<T>(value.get().valueString());
                }
            }
            return std::nullopt;
        });
    }

    template<typename T>
    inline auto read_setting_config(std::string_view name) {
        return GlobalSettings::read([name](const Configuration& config) -> T {
            auto value = config.values.at(name);
            if(value.valid()) {
                try {
                    return value.value<T>();
                } catch(...) {
                    return Meta::fromStr<T>(value.get().valueString());
                }
            }
#ifndef NDEBUG
            throw RuntimeError("Cannot dereference value for setting: ", name, " and type ", cmn::type_name<T>());
#else
            return T{};
#endif
        });
    }

    template<typename T>
    inline auto read_setting_with_default_config(std::string_view name, T&& default_value) {
        return GlobalSettings::read([name, &default_value](const Configuration& config) -> std::remove_reference_t<T> {
            auto value = config.values.at(name);
            if(!value.valid()) {
                return default_value;
            }
            try {
                return value.value<std::remove_cvref_t<T>>();
            } catch(...) {
                return Meta::fromStr<std::remove_cvref_t<T>>(value.get().valueString());
            }
        });
    }


    template<typename Fn, typename T = std::remove_cvref_t<typename cmn::detail::arg_type<Fn>::type>>
        requires std::invocable<Fn, T&>
    inline void safely_change_setting(std::string_view key, Fn &&fn) {
        GlobalSettings::write([&](Configuration& config)
        {
            if(not config.values.has(key)) {
                config.values.insert(key, T{});
            }
            
            auto copy = config.values.at(key).value<T>();
            fn(copy); /// copy is modified
            config.values[key] = std::move(copy);
        });
    };

    inline SafeWriteWrapper setting(std::string_view name) {
        return setting_config(name);
    }

    inline bool bool_setting(std::string_view name) {
        return bool_setting_config(name);
    }

    template<typename T>
    inline auto optional_setting(std::string_view name) {
        return optional_setting_config<T>(name);
    }

    template<typename T>
    inline auto read_setting(std::string_view name) {
        return read_setting_config<T>(name);
    }

    template<typename T>
    inline auto read_setting_with_default(std::string_view name, T&& default_value) {
        return read_setting_with_default_config(name, std::forward<T>(default_value));
    }
}

#endif //_GLOBALSETTINGS_H
