#include "Context.h"
#include <gui/dyn/State.h>
#include <gui/dyn/Action.h>
#include <gui/DynamicGUI.h>
#include <gui/dyn/ParseText.h>
#include <misc/Path.h>
#include <misc/DisplayValue.h>
#include <file/PathArray.h>
#include <file/DataLocation.h>
#include <gui/ParseLayoutTypes.h>
#include <misc/AsyncDownloads.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/heap.h>
#endif

namespace cmn::gui::dyn {

robin_hood::unordered_map<std::string, LocalSettingTypes::Factory, MultiStringHash, MultiStringEqual>& LocalSettingTypes::registry() {
    static robin_hood::unordered_map<std::string, Factory, MultiStringHash, MultiStringEqual> map;
    return map;
}

void LocalSettingTypes::ensure_defaults() {
    static std::once_flag once;
    std::call_once(once, [] {
        register_type<bool>("bool");
        register_type<int>("int");
        register_type<uint64_t>("uint");
        register_type<float>("float");
        register_type<double>("double");
        register_type<std::string>("string");
        register_type<file::Path>("path");
        register_type<file::Filename>("filename");
        register_type<file::PathArray>("path_array");
        registry()["bool_array"] = [](sprite::Map& map, std::string_view local_name, const glz::generic* value, bool has_value) {
            std::vector<uint8_t> values;
            if(has_value && value != nullptr) {
                if(value->is_array()) {
                    for(const auto& item : value->get_array()) {
                        if(item.is_boolean())
                            values.push_back(item.get<bool>() ? 1 : 0);
                        else if(item.is_number())
                            values.push_back(item.get<double>() != 0.0 ? 1 : 0);
                        else if(item.is_string())
                            values.push_back(convert_to_bool(item.get<std::string>()) ? 1 : 0);
                        else
                            throw InvalidArgumentException("bool_array values must be booleans, numbers, or strings.");
                    }
                } else if(value->is_string()) {
                    const auto& v = value->get<std::string>();
                    for(const auto& part : util::parse_array_parts(util::truncate(std::string_view(v))))
                        values.push_back(convert_to_bool(part) ? 1 : 0);
                } else {
                    throw InvalidArgumentException("bool_array local settings must use a JSON array or string array.");
                }
            }
            const auto name = std::string(local_name);
            map[name] = values;
        };
        register_type<std::vector<int>>("int_array");
        register_type<std::vector<Vec2>>("vec2_array");
        register_type<std::vector<uint64_t>>("uint_array");
        register_type<std::vector<float>>("float_array");
        register_type<std::vector<double>>("double_array");
        register_type<std::vector<std::string>>("string_array");
        register_type<Vec2>("vec2");
        register_type<Size2>("size");
        register_type<Color>("color");
        register_type<glz::generic>("json");
    });
}

bool LocalSettingTypes::has(std::string_view alias) {
    ensure_defaults();
    return registry().contains(std::string(alias));
}

std::vector<std::string> LocalSettingTypes::available_names() {
    ensure_defaults();
    std::vector<std::string> names;
    names.reserve(registry().size());
    for(const auto& [name, _] : registry())
        names.push_back(name);
    std::sort(names.begin(), names.end());
    return names;
}

void LocalSettingTypes::make(sprite::Map& map, std::string_view alias, std::string_view local_name, const glz::generic* value, bool has_value) {
    ensure_defaults();
    auto it = registry().find(std::string(alias));
    if(it == registry().end()) {
        throw InvalidArgumentException(
            "Unknown DynamicGUI local setting type ", alias, ". Available types: ", available_names(), "."
        );
    }
    it->second(map, local_name, value, has_value);
}

void CurrentObjectHandler::register_tooltipable(std::weak_ptr<LabeledField> field, std::weak_ptr<Drawable> ptr) {
    _textfields.emplace_back(std::make_tuple(field, ptr));
}

void CurrentObjectHandler::register_tooltipable(std::weak_ptr<Drawable> ptr) {
    _textfields.emplace_back(ptr);
}

void CurrentObjectHandler::unregister_tooltipable(std::weak_ptr<Drawable> field) {
    auto ptr = field.lock();
    if(not ptr)
        return; /// invalid input
    
    for(auto it = _textfields.begin(); it != _textfields.end();) {
        if(std::holds_alternative<std::weak_ptr<Drawable>>(*it)) {
            if(auto lock = std::get<std::weak_ptr<Drawable>>(*it).lock();
               lock == nullptr)
            {
                it = _textfields.erase(it);
                
            } else if(lock == ptr) {
                _textfields.erase(it);
                return;
                
            } else {
                ++it;
            }
            
        } else {
            ++it;
        }
    }
}

void CurrentObjectHandler::unregister_tooltipable(std::weak_ptr<LabeledField> field) {
    auto ptr = field.lock();
    if(not ptr)
        return; /// invalid input
    
    for(auto it = _textfields.begin(); it != _textfields.end();) {
        using type_t = std::tuple<std::weak_ptr<LabeledField>, std::weak_ptr<Drawable>>;
        if(std::holds_alternative<type_t>(*it)) {
            auto &tuple = std::get<type_t>(*it);
            if(auto lock = std::get<0>(tuple).lock();
               lock == nullptr)
            {
                it = _textfields.erase(it);
                
            } else if(lock == ptr) {
                _textfields.erase(it);
                return;
                
            } else {
                ++it;
            }
            
        } else {
            ++it;
        }
    }
}

bool CurrentObjectHandler::has_pending_global_path_lookup(std::string_view parameter) const {
    using FieldEntry = std::tuple<std::weak_ptr<LabeledField>, std::weak_ptr<Drawable>>;
    for(const auto& entry : _textfields) {
        const auto* field_entry = std::get_if<FieldEntry>(&entry);
        if(not field_entry)
            continue;

        const auto field = std::get<0>(*field_entry).lock();
        const LabeledField* value = field.get();
        if(const auto* combo = dynamic_cast<const LabeledCombobox*>(value))
            value = combo->_combo->value_field();

        if(const auto* paths = dynamic_cast<const LabeledPathArray*>(value);
           paths && not paths->local_settings()
           && paths->parameter_name() == parameter
           && paths->has_pending_lookup())
        {
            return true;
        }
    }
    return false;
}

void CurrentObjectHandler::update_tooltips(DrawStructure &graph) {
    std::shared_ptr<Drawable> found = nullptr;
    TooltipData name{TooltipData::Both{.name = "<null>", .docs = ""}};
    std::unique_ptr<sprite::Reference> ref;
    
    for(auto it = _textfields.begin(); it != _textfields.end(); ) {
        if(std::holds_alternative<std::weak_ptr<Drawable>>(*it)) {
            auto container = std::get<std::weak_ptr<Drawable>>(*it);
            auto ptr = container.lock();
            
            /// underlying object has been deleted
            if(not ptr) {
                it = _textfields.erase(it);
                continue;
            } else {
                ++it;
            }
            
            if(ptr->is_staged()
               && ptr->hovered()
               && ptr->type() == Type::ENTANGLED)
            {
                auto data = static_cast<Entangled*>(ptr.get())->tooltip_data();
                if(data) {
                    found = ptr;
                    name = data.value();
                    break;
                }
            }
            
        } else {
            using type_t = std::tuple<std::weak_ptr<LabeledField>, std::weak_ptr<Drawable>>;
            auto &[_field, _ptr] = std::get<type_t>(*it);
            auto ptr = _field.lock();
            
            if(not ptr) {
                it = _textfields.erase(it);
                continue;
            } else {
                ++it;
            }
            
            ptr->text()->set_clickable(true);
            
            Drawable* hover_object = dynamic_cast<const LabeledCombobox*>(ptr.get()) ? ptr->representative().get() : ptr->tooltip_object().get();
            if(hover_object
               && hover_object->type() == Type::ENTANGLED
               && static_cast< Entangled*>(hover_object)->tooltip_object())
            {
                hover_object = static_cast< Entangled*>(hover_object)->tooltip_object();
            }
            
            if(hover_object
               && hover_object->is_staged()
               && hover_object->hovered())
            {
                found = ptr->tooltip_object();
                name = ptr->tooltip();
                break;
            }
        }
    }
    
    if(found) {
        ref = std::make_unique<sprite::Reference>(GlobalSettings::write_value<NoType>(name.title()));
    }
    
    const Drawable* hover_object = found.get();
    if(found
       && found->type() == Type::ENTANGLED
       && static_cast< Entangled*>(found.get())->tooltip_object())
    {
        hover_object = static_cast< Entangled*>(found.get())->tooltip_object();
    }
       

    if(found
       && ref
       && hover_object->hovered()
       && hover_object->is_staged())
    {
        //auto ptr = state._settings_tooltip.to<SettingsTooltip>();
        //if(ptr && ptr->other()
        //   && (not ptr->other()->parent() || not ptr->other()->parent()->stage()))
        {
            // dont draw
            //state._settings_tooltip.to<SettingsTooltip>()->set_other(nullptr);
        } //else {
        //if(name.title().empty())
        //    Print("Error!");
        
        set_tooltip(name, found);
        add_tooltip(graph);
        //}
        
    } else {
        set_tooltip(nullptr);
    }
}

void CurrentObjectHandler::add_tooltip(DrawStructure &graph) {
    if(_tooltip_object) {
        if(auto lock = _tooltip_object->other().lock();
           lock && lock->is_staged() && lock->hovered())
        {
            graph.wrap_object(*_tooltip_object);
        } else {
            _tooltip_object = nullptr;
        }
    }
}

void CurrentObjectHandler::set_tooltip(TooltipData parameter, std::weak_ptr<Drawable> other) {
    if(not _tooltip_object)
        _tooltip_object = std::make_shared<SettingsTooltip>();
    _tooltip_object->set_other(other);
    _tooltip_object->set_parameter(parameter);
}

void CurrentObjectHandler::set_tooltip(std::nullptr_t) {
    _tooltip_object = nullptr;
}

CurrentObjectHandler::VariableValue::VariableValue(const VariableValue& other) {
    if(other.is_string()) {
        set(other.string());
    } else if(other.is_dynamic()) {
        set(other.dynamic());
    }
}

CurrentObjectHandler::VariableValue::VariableValue(VariableValue&& other) noexcept {
    if(other.is_string()) {
        set(other.string());
    } else if(other.is_dynamic()) {
        set(std::move(other.storage.dynamic_value));
    }
    other.reset();
}

CurrentObjectHandler::VariableValue& CurrentObjectHandler::VariableValue::operator=(const VariableValue& other) {
    if(this == &other) {
        return *this;
    }

    if(other.is_string()) {
        set(other.string());
    } else if(other.is_dynamic()) {
        set(other.dynamic());
    } else {
        reset();
    }
    return *this;
}

CurrentObjectHandler::VariableValue& CurrentObjectHandler::VariableValue::operator=(VariableValue&& other) noexcept {
    if(this == &other) {
        return *this;
    }

    if(other.is_string()) {
        set(other.string());
    } else if(other.is_dynamic()) {
        set(std::move(other.storage.dynamic_value));
    } else {
        reset();
    }
    other.reset();
    return *this;
}

CurrentObjectHandler::VariableValue::~VariableValue() {
    reset();
}

void CurrentObjectHandler::VariableValue::reset() noexcept {
    switch(kind) {
        case Kind::string:
            std::destroy_at(std::addressof(storage.string_value));
            break;
        case Kind::dynamic:
            std::destroy_at(std::addressof(storage.dynamic_value));
            break;
        case Kind::none:
            break;
    }

    kind = Kind::none;
}

void CurrentObjectHandler::VariableValue::set(std::string_view value) {
    if(is_string() && storage.string_value == value) {
        return;
    }

    reset();
    std::construct_at(std::addressof(storage.string_value), value);
    kind = Kind::string;
}

void CurrentObjectHandler::VariableValue::set(std::shared_ptr<VarBase_t> value) {
    if(is_dynamic() && storage.dynamic_value == value) {
        return;
    }

    reset();
    std::construct_at(std::addressof(storage.dynamic_value), std::move(value));
    kind = Kind::dynamic;
}

std::string_view CurrentObjectHandler::VariableValue::string() const {
    return is_string() ? std::string_view(storage.string_value) : std::string_view{};
}

std::shared_ptr<VarBase_t> CurrentObjectHandler::VariableValue::dynamic() const {
    return is_dynamic() ? storage.dynamic_value : nullptr;
}

bool CurrentObjectHandler::VariableValue::operator==(const VariableValue& other) const {
    if(kind != other.kind) {
        return false;
    }

    switch(kind) {
        case Kind::none:
            return true;
        case Kind::string:
            return storage.string_value == other.storage.string_value;
        case Kind::dynamic:
            return storage.dynamic_value == other.storage.dynamic_value;
    }

    return false;
}

CurrentObjectHandler::ScopedVariables::ScopedVariables(CurrentObjectHandler& handler)
    : _handler(&handler)
{
    _handler->push_variable_scope();
}

CurrentObjectHandler::ScopedVariables::ScopedVariables(ScopedVariables&& other) noexcept
    : _handler(other._handler),
      _active(other._active)
{
    other._handler = nullptr;
    other._active = false;
}

CurrentObjectHandler::ScopedVariables& CurrentObjectHandler::ScopedVariables::operator=(ScopedVariables&& other) noexcept
{
    if(this == &other) {
        return *this;
    }
    
    restore();
    
    _handler = other._handler;
    _active = other._active;
    
    other._handler = nullptr;
    other._active = false;
    return *this;
}

CurrentObjectHandler::ScopedVariables::~ScopedVariables() {
    restore();
}

void CurrentObjectHandler::ScopedVariables::restore() {
    if(not _active || not _handler) {
        return;
    }
    
    _handler->pop_variable_scope();
    
    _active = false;
}

void CurrentObjectHandler::invalidate_cached_variable_values() {
    if(_variable_values_version == std::numeric_limits<uint64_t>::max()) {
        _cached_variable_values.clear();
        _variable_values_version = 1;
        return;
    }
    
    ++_variable_values_version;
}

void CurrentObjectHandler::invalidate_scoped_cached_variable_values() {
    if(_scoped_variable_values_version == std::numeric_limits<uint64_t>::max()) {
        _cached_variable_values.clear();
        _scoped_variable_values_version = 1;
        return;
    }
    
    ++_scoped_variable_values_version;
}

void CurrentObjectHandler::push_variable_scope() {
    _scoped_variable_values.emplace_back();
}

void CurrentObjectHandler::pop_variable_scope() {
    if(_scoped_variable_values.empty()) {
        return;
    }
    
    auto had_values = not _scoped_variable_values.back().empty();
    _scoped_variable_values.pop_back();
    
    if(had_values) {
        invalidate_scoped_cached_variable_values();
    }
}

void CurrentObjectHandler::set_scoped_variable_value(std::string_view name, std::string_view value) {
    if(_scoped_variable_values.empty()) {
        set_variable_value(name, value);
        return;
    }
    
    auto& scope = _scoped_variable_values.back();
    VariableValue new_value(value);
    auto it = scope.find(name);
    if(it != scope.end() && it->second == new_value) {
        return;
    }
    
    scope[std::string(name)] = std::move(new_value);
    
    invalidate_scoped_cached_variable_values();
}

void CurrentObjectHandler::set_scoped_variable_value(std::string_view name, std::shared_ptr<VarBase_t> value) {
    if(_scoped_variable_values.empty()) {
        set_variable_value(name, std::move(value));
        return;
    }
    
    auto& scope = _scoped_variable_values.back();
    VariableValue new_value(value);
    auto it = scope.find(name);
    if(it != scope.end() && it->second == new_value) {
        return;
    }
    
    scope[std::string(name)] = VariableValue(std::move(value));
    
    invalidate_scoped_cached_variable_values();
}

void CurrentObjectHandler::set_variable_value(std::string_view name, std::string_view value)
{
    VariableValue new_value(value);
    auto it = _variable_values.find(name);
    if(it != _variable_values.end() && it->second == new_value) {
        return;
    }
    
    _variable_values[std::string(name)] = std::move(new_value);
    
    invalidate_cached_variable_values();
}

void CurrentObjectHandler::set_variable_value(std::string_view name, std::shared_ptr<VarBase_t> value)
{
    VariableValue new_value(value);
    auto it = _variable_values.find(name);
    if(it != _variable_values.end() && it->second == new_value) {
        return;
    }
    
    _variable_values[std::string(name)] = VariableValue(std::move(value));
    
    invalidate_cached_variable_values();
}

void CurrentObjectHandler::remove_variable(std::string_view name)
{
    auto it = _variable_values.find(name);
    if(it != _variable_values.end()) {
        _variable_values.erase(it);
        invalidate_cached_variable_values();
    }
}

void CurrentObjectHandler::clear_variable_values() {
    if(_variable_values.empty()
       && _cached_variable_values.empty()
       && _scoped_variable_values.empty())
    {
        return;
    }
    
    bool had_global = not _variable_values.empty();
    bool had_scoped = false;
    for(const auto& scope : _scoped_variable_values) {
        if(not scope.empty()) {
            had_scoped = true;
            break;
        }
    }
    
    _variable_values.clear();
    _scoped_variable_values.clear();
    _cached_variable_values.clear();
    
    if(had_global) {
        invalidate_cached_variable_values();
    }
    if(had_scoped) {
        invalidate_scoped_cached_variable_values();
    }
}

std::optional<std::string_view> CurrentObjectHandler::get_variable_value(std::string_view name) const
{
    for(auto it = _scoped_variable_values.rbegin();
        it != _scoped_variable_values.rend();
        ++it)
    {
        if(auto scoped_it = it->find(name);
           scoped_it != it->end())
        {
            if(scoped_it->second.is_dynamic()) {
                throw InvalidArgumentException("Cannot get_variable_value for a dynamic variable (",name,"). Ask for dynamic first.");
            }
            return scoped_it->second.is_string()
                ? std::optional<std::string_view>(scoped_it->second.string())
                : std::nullopt;
        }
    }
    
    if(auto it = _variable_values.find(name);
       it != _variable_values.end())
    {
        if(it->second.is_dynamic()) {
            throw InvalidArgumentException("Cannot get_variable_value for a dynamic variable (",name,"). Ask for dynamic first.");
        }
        return it->second.is_string()
            ? std::optional<std::string_view>(it->second.string())
            : std::nullopt;
    }
    
    return std::nullopt;
}

std::shared_ptr<VarBase_t> CurrentObjectHandler::get_dynamic_variable(std::string_view name) const
{
    for(auto it = _scoped_variable_values.rbegin();
        it != _scoped_variable_values.rend();
        ++it)
    {
        if(auto scoped_it = it->find(name);
           scoped_it != it->end())
        {
            return scoped_it->second.is_dynamic()
                ? scoped_it->second.dynamic()
                : nullptr;
        }
    }
    
    if(auto it = _variable_values.find(name);
       it != _variable_values.end())
    {
        return it->second.is_dynamic()
            ? it->second.dynamic()
            : nullptr;
    }
    
    return nullptr;
}

std::optional<std::string> CurrentObjectHandler::evaluate_variable_value(std::string_view name, const VarProps& props) const
{
    if(auto variable = get_dynamic_variable(name);
       variable != nullptr)
    {
        return variable->value_string(props);
    }
    
    auto value = get_variable_value(name);
    if(value.has_value())
        return std::string(*value);
    return std::nullopt;
}

std::optional<std::string_view> CurrentObjectHandler::get_cached_variable_value(std::string_view name) const
{
    if(auto it = _cached_variable_values.find(name);
       it != _cached_variable_values.end()
       && it->second.global_version == _variable_values_version
       && it->second.scoped_version == _scoped_variable_values_version)
    {
        return std::string_view(it->second.value);
    }
    
    return std::nullopt;
}

void CurrentObjectHandler::set_cached_variable_value(std::string_view name, std::string_view value)
{
    auto& cached = _cached_variable_values[std::string(name)];
    cached.global_version = _variable_values_version;
    cached.scoped_version = _scoped_variable_values_version;
    cached.value = std::string(value);
}

CurrentObjectHandler::ScopedVariableSnapshot CurrentObjectHandler::capture_scoped_variable_values() const
{
    ScopedVariableSnapshot snapshot;
    snapshot.values = _scoped_variable_values;
    return snapshot;
}

void CurrentObjectHandler::restore_scoped_variable_values(const ScopedVariableSnapshot& snapshot)
{
    if(_scoped_variable_values == snapshot.values) {
        return;
    }

    _scoped_variable_values = snapshot.values;
    invalidate_scoped_cached_variable_values();
}

void CurrentObjectHandler::push_scoped_variable_values(const ScopedVariableSnapshot& snapshot)
{
    /*if(_scoped_variable_values == snapshot.values) {
        return;
    }*/

    if(snapshot.empty())
        return;

    for(auto &values : snapshot.values) {
        for(auto &[name, val] : values) {
            _scoped_variable_values.back()[name] = val;
        }
    }

    invalidate_scoped_cached_variable_values();
}

void CurrentObjectHandler::restore_scoped_variable_values(ScopedVariableSnapshot&& snapshot)
{
    if(_scoped_variable_values == snapshot.values) {
        return;
    }

    _scoped_variable_values = std::move(snapshot.values);
    invalidate_scoped_cached_variable_values();
}

CurrentObjectHandler::ScopedVariables CurrentObjectHandler::scope() {
    return ScopedVariables(*this);
}

std::shared_ptr<Drawable> CurrentObjectHandler::retrieve_named(std::string_view name)
{
    if(auto it = _named_entities.find(name);
       it != _named_entities.end())
    {
        auto lock = it->second.lock();
        if(not lock)
            _named_entities.erase(it);
        return lock;
    }
    return nullptr;
}

void CurrentObjectHandler::register_named(const std::string &name, const std::shared_ptr<Drawable>& ptr)
{
    if(not ptr)
        throw InvalidArgumentException("Cannot register a null pointer for name ",name,".");
    ptr->on_delete([weak = weak_from_this(), name, ptr = std::weak_ptr(ptr)]() {
        //Print("Deleting ", name, " from named entities.");
        /// drawables can outlive the handler (e.g. during app shutdown,
        /// when scene data is destroyed after the dynamic GUI state) -
        /// in that case there is nothing left to clean up
        auto self = weak.lock();
        if(not self)
            return;

        if(auto it = self->_named_entities.find(name);
           it != self->_named_entities.end())
        {
            if(it->second.lock() == ptr.lock())
                self->_named_entities.erase(it);
#ifndef NDEBUG
            else
                Print("Error: ", name, " is not the same as the one in the map.");
#endif
        }
    });
    _named_entities[name] = ptr;
}

void CurrentObjectHandler::reset() {
    _current_object.reset();
}

void CurrentObjectHandler::select(const std::shared_ptr<Drawable> & ptr) {
    _current_object = std::weak_ptr(ptr);
}

std::shared_ptr<Drawable> CurrentObjectHandler::get() const {
    return _current_object.lock();
}

Context::Context(std::initializer_list<std::variant<ActionPair, VariablePair>> init_list)
{
    for (auto& item : init_list) {
        std::visit([this](auto& pair) mutable {
            using T = std::decay_t<decltype(pair)>;
            if constexpr(std::same_as<T, ActionPair>) {
                actions[pair.first] = std::move(pair.second);
            } else if constexpr(std::same_as<T, VariablePair>) {
                variables[pair.first] = std::move(pair.second);
                //variables.insert(pair);
            } else {
                static_assert(std::same_as<T, void>, "Unknown type");
            }
        }, item);
        
    }
}

/*bool Context::has(std::string_view name) const noexcept {
    if(variables.contains(name))
        return true;
    return system_variables().contains(name);
}*/

bool Context::has(std::string_view name, const State& state) const noexcept {
    if(auto handler = state._current_object_handler.lock();
       handler)
    {
        if(handler->get_dynamic_variable(name) != nullptr) {
            return true;
        }
        if(handler->get_variable_value(name).has_value()) {
            return false;
        }
    }
    
    if(variables.contains(name))
        return true;
    return system_variables().contains(name);
}

std::optional<decltype(Context::variables)::const_iterator> Context::find(std::string_view name) const noexcept
{
    auto it = variables.find(name);
    if(it != variables.end())
        return it;
    
    it = system_variables().find(name);
    if(it != system_variables().end())
        return it;
    return std::nullopt;
}

bool Context::is_local_setting_name(std::string_view name) noexcept {
    return utils::beginsWith(name, "local.");
}

std::string_view Context::local_setting_key(std::string_view name) {
    if(!is_local_setting_name(name))
        throw InvalidArgumentException("Expected local setting name but got '", name, "'.");

    auto key = name.substr(std::string_view("local.").size());
    if(key.empty() || key.find('.') != std::string_view::npos)
        throw InvalidArgumentException("Local settings support one-level names as local.name, got '", name, "'.");
    return key;
}

std::string Context::local_setting_value_string(std::string_view name) const {
    const auto key = local_setting_key(name);
    const auto local_name = std::string(key);
    if(!local_settings.has(local_name))
        throw InvalidArgumentException("DynamicGUI local setting '", name, "' has not been declared.");
    return local_settings[local_name].get().valueString();
}

bool Context::has_local_setting(std::string_view name) const {
    const auto key = local_setting_key(name);
    const auto local_name = std::string(key);
    return local_settings.has(local_name);
}

void Context::update_local_setting(CurrentObjectHandler* handler, std::string_view name, std::function<void(sprite::Reference&)> fn) const {
    if(not handler)
        throw InvalidArgumentException("Handler is nullptr");

    const auto key = local_setting_key(name);
    const auto local_name = std::string(key);
    if(!local_settings.has(local_name))
        throw InvalidArgumentException("DynamicGUI local setting ", name, " has not been declared.");

    sprite::Reference ref = local_settings[local_name];
    auto previous_value = ref.get().valueString();
    fn(ref);

    if(previous_value != ref.get().valueString()) {
        handler->invalidate_cached_variable_values();
    }
}

std::optional<std::string> Context::local_setting_alias(std::string_view name) const {
    const auto key = local_setting_key(name);
    auto it = local_setting_aliases.find(std::string(key));
    if(it == local_setting_aliases.end())
        return std::nullopt;
    return it->second;
}

void Context::apply_local_settings(const DefaultSettings& defaults) const {
    LocalSettingTypes::ensure_defaults();

    for(auto it = local_setting_aliases.begin(); it != local_setting_aliases.end();) {
        if(!defaults.locals.contains(it->first)) {
            if(local_settings.has(it->first))
                local_settings.erase(it->first);
            it = local_setting_aliases.erase(it);
        } else {
            ++it;
        }
    }

    for(const auto& [name, setting] : defaults.locals) {
        if(name.empty() || name.find('.') != std::string::npos)
            throw InvalidArgumentException("DynamicGUI local setting names must be one-level names, got '", name, "'.");

        auto alias_it = local_setting_aliases.find(name);
        const bool alias_changed = alias_it != local_setting_aliases.end() && alias_it->second != setting.type;
        const bool missing = !local_settings.has(name);

        if(alias_changed && local_settings.has(name))
            local_settings.erase(name);

        if(alias_changed || missing) {
            LocalSettingTypes::make(
                local_settings,
                setting.type,
                name,
                setting.has_value ? &setting.value : nullptr,
                setting.has_value
            );
            local_setting_aliases[name] = setting.type;
        }
    }
}

template<typename T, bool allow_null_ambiguity = false>
T convert_number(std::string_view a) {
    if constexpr(are_the_same<bool, T>) {
        return convert_to_bool(a);
    }
    
    T A{};
    
    /// this is to support "null" == 0 explicitly (and some variations)
    if constexpr(allow_null_ambiguity) {
        bool truth_value = convert_to_bool(a);
        
        if constexpr(std::is_floating_point_v<std::remove_cvref_t<T>>) {
            if(truth_value)
                A = T(Meta::fromStr<double>(a));
            
        } else if constexpr(std::is_integral_v<std::remove_cvref_t<T>>) {
            if(truth_value)
                A = T(Meta::fromStr<int64_t>(a));
            
        } else {
            if (utils::beginsWith(a, '[') && utils::endsWith(a, ']')) {
                A = Meta::fromStr<T>(a);
                
            } else if(truth_value) {
                A = T(Meta::fromStr<double>(a));
            }
        }
        
    } else if constexpr(std::is_floating_point_v<std::remove_cvref_t<T>>) {
        A = T(Meta::fromStr<double>(a));
            
    } else if constexpr(std::is_integral_v<std::remove_cvref_t<T>>) {
        A = T(Meta::fromStr<int64_t>(a));
        
    } else {
        if (utils::beginsWith(a, '[') && utils::endsWith(a, ']')) {
            A = Meta::fromStr<T>(a);
        } else {
            A = T(Meta::fromStr<double>(a));
        }
    }
    
    return A;
}

template<typename T, bool allow_null_ambiguity = false, typename K = T>
K map_vectors(const VarProps& props, auto&& apply) {
    REQUIRE_EXACTLY(2, props);
    
    T A{}, B{};
    
    try {
        std::string_view a = utils::trim(std::string_view(props.parameters.front()));
        std::string_view b = utils::trim(std::string_view(props.parameters.back()));
        
        A = convert_number<T, allow_null_ambiguity>(a);
        B = convert_number<T, allow_null_ambiguity>(b);

    } catch(const std::exception& ex) {
        throw InvalidSyntaxException("Cannot parse ", props,": ", ex.what());
        return K{};
    }
    
    return apply(A, B);
}

template<typename T>
concept numeric = std::is_arithmetic_v<T> && not are_the_same<T, bool>;

template<typename T, typename Apply>
    requires requires (T A, Apply apply) {
        { apply(A) } -> std::convertible_to<T>;
    }
T map_vector(const VarProps& props, Apply&& apply) {
    REQUIRE_EXACTLY(1, props);
    
    T A{};
    
    try {
        std::string_view a = utils::trim(std::string_view(props.parameters.front()));
        
        if constexpr(std::is_floating_point_v<std::remove_cvref_t<T>>) {
            A = T(Meta::fromStr<double>(a));
            
        } else {
            if (utils::beginsWith(a, '[') && utils::endsWith(a, ']'))
                A = Meta::fromStr<T>(a);
            else
                A = T(Meta::fromStr<double>(a));
        }

    } catch(const std::exception& ex) {
        throw InvalidSyntaxException("Cannot parse ", props,": ", ex.what());
    }
    
    return apply(A);
}

template<typename T, typename Apply>
    requires requires (T A, T B, Apply apply) {
        { apply(A, B) } -> std::convertible_to<T>;
    }
T map_vector(const VarProps& props, Apply&& apply) {
    REQUIRE_EXACTLY(2, props);
    
    T A{}, B{};
    
    try {
        std::string_view a(props.parameters.front());
        std::string_view b(props.parameters.back());
        
        if constexpr(std::is_floating_point_v<std::remove_cvref_t<T>>) {
            A = T(Meta::fromStr<double>(a));
            B = T(Meta::fromStr<double>(b));
            
        } else {
            if (utils::beginsWith(a, '[') && utils::endsWith(a, ']'))
                A = Meta::fromStr<T>(a);
            else
                A = T(Meta::fromStr<double>(a));
            
            if (utils::beginsWith(b, '[') && utils::endsWith(b, ']'))
                B = Meta::fromStr<T>(b);
            else
                B = T(Meta::fromStr<double>(b));
        }

    } catch(const std::exception& ex) {
        throw InvalidSyntaxException("Cannot parse ", props,": ", ex.what());
    }
    
    return apply(A, B);
}


namespace {

constexpr size_t max_system_function_output = 1'000'000;

int64_t checked_integer(double value, const VarProps& props) {
    if(not std::isfinite(value)
       || value < static_cast<double>(std::numeric_limits<int64_t>::min())
       || value >= -static_cast<double>(std::numeric_limits<int64_t>::min()))
    {
        throw InvalidArgumentException("Integer out of range in ", props);
    }
    return static_cast<int64_t>(value);
}

}

void Context::init() const {
    if(not _system_variables.has_value() || _system_variables_owner != this) {
        if(not dyn::Modules::exists("draggable")) {
            dyn::Modules::add(dyn::Modules::Module{
                ._name = "draggable",
                ._apply = [](size_t hash, const glz::generic& obj, const dyn::Context&, dyn::State& state, const Layout::Ptr& o) {
                    if(obj.contains("initial_pos")) {
                        auto initial_pos = dyn::get(state, obj.get_object(), Vec2(), "initial_pos", hash, "draggable_");
                        if(initial_pos == Vec2()) {
                            o->add_custom_data("initial_pos_set", nullptr);
                        } else {
                            o->set(Loc{initial_pos});
                            o->remove_custom_data("initial_pos_set");
                        }
                    } else if(o->custom_data("initial_pos_set")) {
                        o->remove_custom_data("initial_pos_set");
                    }
                    o->set_draggable();
                },
                ._update = [](dyn::HashedObject& obj, const dyn::Context& context, dyn::State& state, const Layout::Ptr& o) {
                    if(o->custom_data("initial_pos_set") == nullptr) {
                        auto it = obj.patterns.find("draggable_initial_pos");
                        if(it != obj.patterns.end()) {
                            auto str = it->second.realize(context, state);
                            auto initial_pos = Meta::fromStr<Vec2>(str);
                            if(initial_pos != Vec2()) {
                                o->set(Loc{initial_pos});
                                o->add_custom_data("initial_pos_set", (void*)0x1);
                            }
                        }
                    }
                }
            });
        }

        _system_variables = {
            VarFunc("repeat", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(2, props);
                auto count = Meta::fromStr<uint8_t>(props.first());
                if(count > 0 && props.last().size() > max_system_function_output / count)
                    throw InvalidArgumentException("Output too large in ", props);
                return utils::repeat(props.last(), count);
            }),
            VarFunc("mouse", [this](const VarProps&) -> Vec2 {
                return _last_mouse;
            }),
            VarFunc("time", [](const VarProps&) -> double {
                auto ms = std::chrono::duration_cast<std::chrono::milliseconds>( std::chrono::system_clock::now().time_since_epoch() );
                return static_cast<double>(ms.count()) / 1000.0;
            }),
            VarFunc("min", [](const VarProps& props) {
                return map_vectors<double>(props, [](auto&A, auto&B){return min(A, B);});
            }),
            VarFunc("max", [](const VarProps& props) {
                return map_vectors<double>(props, [](auto&A, auto&B){return max(A, B);});
            }),
            VarFunc("max_element", [](const VarProps& props) -> Float2_t {
                REQUIRE_EXACTLY(1, props);
                auto parts = util::parse_array_parts(util::truncate(std::string_view(props.first())));
                std::optional<Float2_t> largest;
                std::string tmp;
                for(auto part : parts) {
                    tmp.clear();
                    utils::fast_fromstr(tmp, part);
                    
                    auto number = Meta::fromStr<Float2_t>(tmp);
                    if(not largest || number > *largest)
                        largest = number;
                }
                /// throws if not available
                return largest.value();
            }),
            VarFunc("maxVector", [](const VarProps& props) -> Vec2 {
                REQUIRE_EXACTLY(2, props);
                auto front = std::string_view(props.parameters.front());
                auto back = std::string_view(props.parameters.back());
                
                auto A = Meta::fromStr<Vec2>(front);
                auto B = Meta::fromStr<Vec2>(back);
                
                return max(A, B);
            }),
            
            VarFunc("saturate", [](const VarProps& props) {
                REQUIRE_EXACTLY(3, props);
                auto v = Meta::fromStr<double>(props.parameters.at(0));
                auto mi = Meta::fromStr<double>(props.parameters.at(1));
                auto ma = Meta::fromStr<double>(props.parameters.at(2));
                if(mi > ma)
                    throw InvalidArgumentException("Saturate received min=",mi, " > max=", ma);
                return saturate(v, mi, ma);
            }),
            VarFunc("bool", [](const VarProps& props) -> bool {
                REQUIRE_EXACTLY(1, props);
                return convert_to_bool(props.parameters.front());
            }),
            VarFunc("abs", [](const VarProps& props) {
                REQUIRE_EXACTLY(1, props);
                auto v = Meta::fromStr<double>(props.parameters.front());
                if(std::isnan(v))
                    return v;
                return fabs(v);
            }),
            VarFunc("int", [](const VarProps& props) -> int64_t {
                REQUIRE_EXACTLY(1, props);
                
                auto v = Meta::fromStr<double>(props.parameters.front());
                return checked_integer(v, props);
            }),
            VarFunc("dec", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(2, props);
                float decimals = Meta::fromStr<uint8_t>(props.parameters.front());
                
                auto str = props.parameters.back();
                auto it = std::find(str.begin(), str.end(), '.');
                if(it != str.end()) {
                    size_t offset = 0;
                    while(++it != str.end() && offset++ < decimals) {}
                    str.erase(it, str.end());
                }
                
                return str;
            }),
            VarFunc("not", [](const VarProps& props) -> bool {
                REQUIRE_EXACTLY(1, props);
                
                std::string_view p(props.parameters.front());
                try {
                    return not convert_to_bool(p);
                    //return not Meta::fromStr<bool>(p);
                    
                } catch(const std::exception& ex) {
                    throw InvalidArgumentException("Cannot parse boolean ", p, ": ", ex.what());
                }
            }),
            VarFunc("equal", [](const VarProps& props) -> bool {
                REQUIRE_EXACTLY(2, props);
                
                std::string_view p0(props.parameters.front());
                std::string_view p1(props.parameters.back());
                try {
                    return p0 == p1;
                    
                } catch(const std::exception& ex) {
                    throw InvalidArgumentException("Cannot parse boolean ", p0, " == ",p1,": ", ex.what());
                }
            }),
            VarFunc("in", [](const VarProps& props) -> bool {
                REQUIRE_EXACTLY(2, props);
                
                std::string_view p0(props.parameters.front());
                const auto& collection = props.parameters.back();
                if(utils::trim(collection) == "null")
                    return false;

                auto array = Meta::fromStr<std::vector<std::string>>(collection);
                
                return std::find(array.begin(), array.end(), p0) != array.end();
            }),
            VarFunc("nequal", [](const VarProps& props) -> bool {
                REQUIRE_EXACTLY(2, props);
                
                std::string_view p0(props.parameters.front());
                std::string_view p1(props.parameters.back());
                try {
                    return not (p0 == p1);
                    
                } catch(const std::exception& ex) {
                    throw InvalidArgumentException("Cannot parse boolean ", p0, " == ",p1,": ", ex.what());
                }
            }),
            VarFunc("absolute_path", [](const VarProps& props) -> file::Path {
                REQUIRE_EXACTLY(1, props);
                auto A = Meta::fromStr<file::Path>(props.first());
                return A.absolute();
            }),
            VarFunc("app_path", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(1, props);
                return file::DataLocation::parse("app", Meta::fromStr<file::Path>(props.first())).str();
            }),
            VarFunc("sqr", [](const VarProps& props) -> double {
                REQUIRE_EXACTLY(1, props);
                auto A = Meta::fromStr<double>(props.first());
                return SQR(A);
            }),
            VarFunc("&&", [](const VarProps& props) -> bool {
                for (auto &c : props.parameters) {
                    if(not convert_to_bool(c))
                        return false;
                }
                return true;
            }),
            VarFunc("||", [](const VarProps& props) -> bool {
                for (auto &c : props.parameters) {
                    if(convert_to_bool(c))
                        return true;
                }
                return false;
            }),
            VarFunc(">", [](const VarProps& props) {
                return map_vectors<double, true>(props, [](auto&A, auto&B){return A > B;});
            }),
            VarFunc(">=", [](const VarProps& props) {
                return map_vectors<double, true>(props, [](auto&A, auto&B){return A >= B;});
            }),
            VarFunc("<", [](const VarProps& props) {
                return map_vectors<double, true>(props, [](auto&A, auto&B){return A < B;});
            }),
            VarFunc("<=", [](const VarProps& props) {
                return map_vectors<double, true>(props, [](auto&A, auto&B){return A <= B;});
            }),
            VarFunc("+", [](const VarProps& props) {
                return map_vectors<double>(props, [](auto&A, auto&B){return A+B;});
            }),
            VarFunc("-", [](const VarProps& props) {
                return map_vectors<double>(props, [](auto&A, auto&B){return A-B;});
            }),
            VarFunc("*", [](const VarProps& props) {
                return map_vectors<double>(props, [](auto&A, auto&B){return A * B;});
            }),
            VarFunc("/", [](const VarProps& props) {
                return map_vectors<double>(props, [](auto&A, auto&B){return A / B;});
            }),
            VarFunc("lower", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(1, props);
                return utils::lowercase(props.first());
            }),
            VarFunc("upper", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(1, props);
                return utils::uppercase(props.first());
            }),
            VarFunc("cmap", [](const VarProps& props) -> Color {
                REQUIRE_EXACTLY(2, props);
                using namespace cmn::cmap;

                auto cmap = CMaps::Class::fromStr(utils::lowercase(props.first()));
                auto value = Meta::fromStr<double>(props.last());
                if(not std::isfinite(value)
                   || (cmap == CMaps::wheel && (value < 0 || value > std::numeric_limits<uint32_t>::max())))
                {
                    throw InvalidArgumentException("Color map value out of range in ", props);
                }
                return cmap::ColorMap::value(cmap, value);
            }),
            VarFunc("wheel", [](const VarProps& props) -> Color {
                REQUIRE_EXACTLY(1, props);
                return ColorWheel(Meta::fromStr<uint32_t>(props.first())).next();
            }),
            VarFunc("meanVector", [](const VarProps& props) -> Vec2 {
                REQUIRE_EXACTLY(1, props);
                auto vector = Meta::fromStr<std::vector<Vec2>>(props.first());
                Vec2 mean;
                for(auto &v : vector)
                    mean += v;
                mean /= vector.size();
                return mean;
            }),
            VarFunc("distance", [](const VarProps& props) -> Float2_t {
                REQUIRE_EXACTLY(2, props);
                auto A = Meta::fromStr<Vec2>(props.first());
                auto B = Meta::fromStr<Vec2>(props.last());
                return euclidean_distance(A, B);
            }),
            VarFunc("join", [](const VarProps& props) -> std::string {
                REQUIRE_AT_LEAST(1, props);
                
                auto array = std::string_view(props.parameters.back());
                auto parts = util::parse_array_parts(util::truncate(utils::trim(array)));
                
                if(props.parameters.size() == 2) {
                    
                }
                
                std::stringstream ss;
                for(auto &p : parts) {
                    ss << p;
                }
                return ss.str();
            }),
            VarFunc("insert", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(3, props);
                
                auto sv = std::string_view(props.last());
                
                if(sv.length() < 2
                   || not is_in(sv.front(), '{'))
                {
                    throw InvalidArgumentException("Invalid argument for inserting with ", props);
                } else {
                    auto index = Meta::fromStr<std::string>(props.first());
                    auto value = Meta::toStr(Meta::fromStr<std::string>(props.parameters.at(1)));
                    auto map = Meta::fromStr<std::map<std::string, std::string_view>>(sv);
                    map[index] = std::move(value);
                    return Meta::toStr(map);
                }
            }),
            VarFunc("erase", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(2, props);
                
                if(props.last().empty() || not is_in(props.last().front(), '{', '[')) {
                    throw InvalidArgumentException("Invalid argument for erasing with ", props);
                }
                
                if(props.last().front() == '{') {
                    /// its a map
                    auto index = Meta::fromStr<std::string>(props.first());
                    auto map = Meta::fromStr<std::map<std::string, std::string_view>>(props.last());
                    
                    for(auto& [key, value] : map) {
                        if(key == index) {
                            map.erase(key);
                            return Meta::toStr(map);
                        }
                    }
                    throw InvalidArgumentException("Key ", index, " not found in ", props);
                    
                } else {
                    /// some vector, expect integer
                    auto index = Meta::fromStr<size_t>(props.first());
                    auto vector = Meta::fromStr<std::vector<std::string_view>>(props.last());
                    if(index >= vector.size()) {
                        throw InvalidArgumentException("Index out of bounds ", props);
                    }
                    vector.erase(vector.begin() + index);
                    return Meta::toStr(vector);
                }
            }),
            VarFunc("concat", [](const VarProps& props) -> std::vector<std::string> {
                REQUIRE_AT_LEAST(2, props);
                
                std::vector<std::string> combination;
                for(auto &p : props.parameters) {
                    auto parts = Meta::fromStr<std::vector<std::string>>(p);
                    combination.insert(combination.end(),
                                       std::make_move_iterator(parts.begin()),
                                       std::make_move_iterator(parts.end()));
                }
                
                return combination;
            }),
            VarFunc("merge", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(1, props);
                
                auto parts = util::parse_array_parts(util::truncate(std::string_view(props.parameters.front())));
                std::string combination = "[";
                for(size_t i = 0; i < parts.size(); ++i) {
                    if(i > 0)
                        combination += ",";
                    combination += util::truncate(parts[i]);
                }
                combination += "]";
                return combination;
            }),
            VarFunc("range", [](const VarProps& props) -> std::vector<int>
            {
                REQUIRE_AT_LEAST(2, props);

                std::vector<int> result;
                int start = Meta::fromStr<int>(props.parameters.at(0));
                int end = Meta::fromStr<int>(props.parameters.at(1));
                int step = 1;
                if(props.parameters.size() > 2) {
                    step = max(1, Meta::fromStr<int>(props.parameters.at(2)));
                }

                if(start < end && size_t((int64_t(end) - start + step - 1) / step) > max_system_function_output)
                    throw InvalidArgumentException("Output too large in ", props);

                for(int64_t i = start; i < end; i+=step) {
                    result.push_back(static_cast<int>(i));
                }

                return result;
            }),
            VarFunc("for", [this](const VarProps& props) -> std::string {
                REQUIRE_AT_LEAST(2, props);
                
                std::stringstream ss;
                ss << "[";
                
                auto trunc = props.parameters.at(0);
                auto fn = props.parameters.at(1);
                std::string variable = "i";

                if(props.parameters.size() >= 3) {
                    variable = props.parameters.at(0);
                    trunc = props.parameters.at(1);
                    fn = props.parameters.at(2);

                }
                
                State state;
                auto handler = state._current_object_handler.lock();
                if(not handler) {
                    handler = std::make_shared<CurrentObjectHandler>();
                    state._current_object_handler = std::weak_ptr(handler);
                }
                
                auto trimmed = utils::trim(trunc);
                if(not trimmed.empty() && is_in(trimmed.front(), '[', '{')) {
                    auto parsed = parse_text(trunc, *this, state);
                    auto parts = util::parse_array_parts(util::truncate(parsed));
                    
                    size_t index{0};
                    std::string idx;
                    for(auto &p : parts) {
                        auto scope = handler->scope();
                        idx = Meta::toStr(index);
                        scope.set(variable, p);
                        scope.set("index", idx);
                        if(index > 0)
                            ss << ",";
                        ss << parse_text(fn, *this, state);
                        
                        ++index;
                    }
                    
                } else if(not trunc.empty() && is_in(trunc.front(), '\'', '"')) {
                    auto text = Meta::fromStr<std::string>(trunc);
                    size_t index{0};
                    std::string idx;
                    for(auto p : text) {
                        auto scope = handler->scope();
                        idx = Meta::toStr(index);
                        scope.set(variable, std::string_view(&p, 1));
                        scope.set("index", idx);
                        if(index > 0)
                            ss << ",";
                        ss << parse_text(fn, *this, state);
                        
                        ++index;
                    }
                }
                
                ss << "]";
                //Print("=> ", no_quotes(ss.str()));
                return ss.str();
            }),
            VarFunc("addVector", [](const VarProps& props) -> Vec2 {
                if(props.parameters.size() == 2) {
                    return map_vectors<Vec2>(props, [](auto& A, auto& B){ return A + B; });
                } else {
                    Vec2 result;
                    for(auto &p : props.parameters) {
                        result += Meta::fromStr<Vec2>(p);
                    }
                    return result;
                }
            }),
            VarFunc("subVector", [](const VarProps& props) -> Vec2 {
                return map_vectors<Vec2>(props, [](auto& A, auto& B){ return A - B; });
            }),
            VarFunc("distance", [](const VarProps& props) -> Float2_t {
                return map_vectors<Vec2, false, Float2_t>(props, [](auto& A, auto& B) { return euclidean_distance(A, B); });
            }),
            VarFunc("mulVector", [](const VarProps& props) -> Vec2 {
                return map_vectors<Vec2>(props, [](auto& A, auto& B){ return A.mul(B); });
            }),
            VarFunc("divVector", [](const VarProps& props) -> Vec2 {
                return map_vectors<Vec2>(props, [](auto& A, auto& B){ return A.div(B); });
            }),
            VarFunc("mulSize", [](const VarProps& props) -> Size2 {
                return map_vectors<Size2>(props, [](auto& A, auto& B){ return A.mul(B); });
            }),
            VarFunc("divSize", [](const VarProps& props) -> Size2 {
                return map_vectors<Size2>(props, [](auto& A, auto& B){ return A.div(B); });
            }),
            VarFunc("minVector", [](const VarProps& props) -> Vec2 {
                return map_vectors<Vec2>(props, [](auto& A, auto& B){ return cmn::min(A, B); });
            }),
            VarFunc("addSize", [](const VarProps& props) -> Size2 {
                return map_vectors<Size2>(props, [](auto& A, auto& B){ return A + B; });
            }),
            VarFunc("round", [](const VarProps& props) {
                if(props.parameters.size() > 1) {
                    auto p = props;
                    auto decimalPlaces = Meta::fromStr<uint8_t>(props.parameters.back());
                    double scale = std::pow(10.0, decimalPlaces);
                    assert(p.parameters.size() > 1);
                    p.parameters.pop_back();
                    return map_vector<double>(p, [scale](auto& A){ return std::round(A * scale) / scale; });
                }
                return map_vector<double>(props, [](auto& A){ return std::round(A); });
            }),
            VarFunc("mod", [](const VarProps& props) -> int64_t {
                return map_vectors<double, false, int64_t>(props, [&](auto& A, auto& B){
                    auto a = checked_integer(A, props);
                    auto b = checked_integer(B, props);
                    if(b == 0 || (a == std::numeric_limits<int64_t>::min() && b == -1))
                        throw InvalidArgumentException("Invalid divisor in ", props);
                    return a % b;
                });
            }),
            VarFunc("empty", [](const VarProps& props) -> bool {
                REQUIRE_EXACTLY(1, props);
                auto trunc = utils::trim(props.parameters.front());
                if(trunc == "null")
                    return true;

                if(not trunc.empty() && is_in(trunc.front(), '[', '{')) {
                    return util::parse_array_parts(util::truncate(trunc)).empty();
                }
                
                throw InvalidArgumentException("Argument in ", props, " not indexable.");
            }),
            VarFunc("contains", [](const VarProps& props) -> bool {
                REQUIRE_EXACTLY(2, props);

                auto trunc = std::string_view(props.parameters.at(1));
                auto trimmed = utils::trim(trunc);
                if(trimmed == "null")
                    return false;

                if(not trimmed.empty() && is_in(trimmed.front(), '{')) {
                    auto key = Meta::fromStr<std::string>(props.parameters.front());
                    auto parts = util::parse_array_parts(util::truncate(utils::trim(trunc)));

                    for(std::string_view part : parts) {
                        auto key_value = util::parse_array_parts<':'>(utils::trim(part));
                        if(key_value.size() != 2) {
                            throw InvalidArgumentException("Map component ", part, " does not consist of key:value pair. Instead we have ", key_value,".");
                        }

                        if(key == Meta::fromStr<std::string>(key_value.front())) {
                            return true;
                        }
                    }

                    return false;
                }

                throw InvalidArgumentException("Needs to be an indexable type.");
            }),
            VarFunc("keys", [](const VarProps& props) -> std::vector<std::string> {
                REQUIRE_EXACTLY(1, props);

                auto trunc = utils::trim(props.parameters.front());
                if(trunc == "null")
                    return {};

                if(not trunc.empty() && is_in(trunc.front(), '{')) {
                    std::vector<std::string> result;
                    auto parts = util::parse_array_parts(util::truncate(trunc));
                    result.reserve(parts.size());

                    for(auto &part : parts) {
                        auto key_value = util::parse_array_parts<':'>(utils::trim(part));
                        if(key_value.size() != 2) {
                            throw InvalidArgumentException("Map component ", part, " does not consist of key:value pair. Instead we have ", key_value,".");
                        }

                        result.push_back(Meta::fromStr<std::string>(key_value.front()));
                    }

                    return result;
                }

                throw InvalidArgumentException("Needs to be a map, got ", props, " instead.");
            }),
            VarFunc("at", [](const VarProps& props) -> std::string {
                REQUIRE_EXACTLY(2, props);
                
                auto trunc = std::string_view(props.parameters.at(1));
                auto trimmed = utils::trim(trunc);
                if(trimmed == "null")
                    throw InvalidArgumentException("Cannot index null in ", props);
                
                if(trimmed.empty())
                {
                    if(not trunc.empty()) {
                        auto index = Meta::fromStr<size_t>(props.parameters.front());
                        return std::string(1, trunc.at(index));
                    } else
                        throw InvalidArgumentException("Got an empty array in ", props);
                }
                
                if(trimmed.length() > 1
                    && is_in(trimmed.front(), '{')
                    && is_in(trimmed.back(),  '}'))
                {
                    auto key = Meta::fromStr<std::string>(props.parameters.front());
                    auto parts = util::parse_array_parts(util::truncate(trimmed));
                    
                    for(auto &part : parts) {
                        auto key_value = util::parse_array_parts<':'>(utils::trim(part));
                        if(key_value.size() != 2) {
                            throw InvalidArgumentException("Map component ", part, " does not consist of key:value pair. Instead we have ", key_value,".");
                        }
                        
                        if(key == Meta::fromStr<std::string>(key_value.front())) {
                            return std::string(key_value.back());
                        }
                    }
                    
                    throw InvalidArgumentException("Cannot find key ", no_quotes(key)," in ", trunc);
                }
                
                auto index = Meta::fromStr<size_t>(props.parameters.front());
                
                if(trimmed.length() > 1
                   && is_in(trimmed.front(), '[', '{')
                   && is_in(trimmed.back(),  '}', ']'))
                {
                    return std::string(util::access_array_part(util::truncate(trimmed), index));
                    
                } else if(trimmed.length() > 1
                          && is_in(trimmed.front(), '\'', '"')
                          && is_in(trimmed.back(), '\'', '"'))
                {
                    std::string result;
                    utils::fast_fromstr_N(result, trunc, index + 1);
                    return std::string(1, result.at(index));
                    
                } else {
                    return std::string(1, trunc.at(index));
                }
            }),
            VarFunc("flatten", [](const VarProps& props) -> std::vector<std::string> {
                REQUIRE_EXACTLY(1, props);
                
                std::vector<std::string> result;
                std::deque<std::string_view> q;
                auto parts = util::parse_array_parts(util::truncate(utils::trim(std::string_view(props.parameters.front()))));
                for(auto &&part : parts) {
                    if(part.empty())
                        continue;
                    q.push_back(std::move(part));
                }
                
                while(not q.empty()) {
                    auto item = std::move(q.front());
                    q.pop_front();
                    if(item.empty())
                        continue;
                    
                    if(item[0] == '[') {
                        auto p = util::parse_array_parts(util::truncate(item));
                        q.insert(q.begin(), p.begin(), p.end());
                    } else {
                        result.emplace_back(std::move(item));
                    }
                }
                
                return result;
            }),
            VarFunc("array_length", [](const VarProps& props) -> size_t {
                REQUIRE_EXACTLY(1, props);
                
                auto trunc = std::string_view(props.parameters.at(0));
                auto trimmed = utils::trim(trunc);
                if(trimmed == "null")
                    return 0;

                if(trimmed.empty())
                {
                    return trunc.length();
                    
                } else if(trimmed.length() > 1
                          && is_in(trimmed.front(), '[', '{')
                          && is_in(trimmed.back(), ']', '}'))
                {
                    return util::parse_array_parts(util::truncate(trimmed)).size();
                    
                } else if(trimmed.length() > 1
                          && is_in(trimmed.front(), '\'', '"')
                          && is_in(trimmed.back(), '\'', '"'))
                {
                    return Meta::fromStr<std::string>(trimmed).length();
                    
                } else {
                    return trunc.length();
                }
                
                throw InvalidArgumentException("Needs to be an indexable type.");
            }),
            VarFunc("substr", [](const VarProps& props) -> std::string {
                if(props.parameters.size() < 2) {
                    throw InvalidArgumentException("Invalid number of variables for at: ", props);
                }
                
                uint32_t from = 0;
                uint32_t to = 0;
                from = Meta::fromStr<uint32_t>(props.parameters.at(0));
                if(props.parameters.size() == 3) {
                    to = Meta::fromStr<uint32_t>(props.parameters.at(1));
                    if(to > from) {
                        to -= from;
                    } else
                        to = 0;
                }
                
                auto trunc = props.parameters.back();
                if(not trunc.empty() && is_in(trunc.front(), '\'', '"')) {
                    trunc = Meta::fromStr<std::string>(trunc);
                }
                if(trunc.length() <= from)
                    return "";
                return trunc.substr(from, to);
            }),
            VarFunc("PYTHON_SUPPORTED", [](const VarProps&) -> bool {
#if !COMMONS_NO_PYTHON
                return true;
#else
                return false;
#endif
            }),
            VarFunc("MEMORY_USAGE", [](const VarProps&) -> std::optional<std::string> {
#ifdef __EMSCRIPTEN__
                return FileSize{emscripten_get_heap_size()}.toStr()
                     + " / "
                     + FileSize{emscripten_get_heap_max()}.toStr();
#else
                return std::nullopt;
#endif
            }),
            VarFunc("CURRENT_DOWNLOADS", [](const VarProps&) -> std::vector<AsyncDownloads::Download> {
                return AsyncDownloads::downloads();
            }),
            VarFunc("pad_string", [](const VarProps& props) -> std::string {
                if(props.parameters.size() < 2) {
                    throw InvalidArgumentException("Invalid number of variables for at: ", props);
                }
                
                uint32_t L = Meta::fromStr<uint32_t>(props.parameters.at(0));
                auto trunc = props.parameters.back();
                if(L > max_system_function_output || trunc.length() > max_system_function_output)
                    throw InvalidArgumentException("Output too large in ", props);
                
                if(not trunc.empty() && is_in(trunc.front(), '\'', '"')) {
                    trunc = Meta::fromStr<std::string>(trunc);
                }
                
                if(L == 0)
                    return trunc;
                
                if(trunc.length() < L) {
                    if(props.parameters.size() == 3) {
                        auto c = props.parameters.at(1);
                        if(c.size() > (max_system_function_output - trunc.length()) / (L - trunc.length()))
                            throw InvalidArgumentException("Output too large in ", props);
                        return trunc + utils::repeat(c, L - trunc.length());
                    }
                    return trunc + utils::repeat(" ", L - trunc.length());
                } else
                    return trunc;
            }),
            VarFunc("padl_string", [](const VarProps& props) -> std::string {
                if(props.parameters.size() < 2) {
                    throw InvalidArgumentException("Invalid number of variables for at: ", props);
                }
                
                uint32_t L = Meta::fromStr<uint32_t>(props.parameters.at(0));
                auto trunc = props.parameters.back();
                if(L > max_system_function_output || trunc.length() > max_system_function_output)
                    throw InvalidArgumentException("Output too large in ", props);
                
                if(not trunc.empty() && is_in(trunc.front(), '\'', '"')) {
                    trunc = Meta::fromStr<std::string>(trunc);
                }
                
                if(L == 0)
                    return trunc;
                
                if(trunc.length() < L) {
                    if(props.parameters.size() == 3) {
                        auto c = props.parameters.at(1);
                        if(c.size() > (max_system_function_output - trunc.length()) / (L - trunc.length()))
                            throw InvalidArgumentException("Output too large in ", props);
                        return utils::repeat(c, L - trunc.length()) + trunc;
                    }
                    return utils::repeat(" ", L - trunc.length()) + trunc;
                } else
                    return trunc;
            }),
            VarFunc("global", [](const VarProps& props) -> std::string {
                if(props.subs.empty())
                    return "null";
                auto v = GlobalSettings::read_value<NoType>(props.subs.front());
                return sprite::display_property(v);
            }),
            VarFunc("local", [this](const VarProps&) -> const sprite::Map& {
                /*if(props.subs.empty())
                    return "null";
                const auto& key = props.subs.front();
                if(!local_settings.has(key))
                    throw InvalidArgumentException("DynamicGUI local setting 'local.", key, "' has not been declared.");
                return sprite::display_property(local_settings[key]);*/
                return local_settings;
            }),
            VarFunc("clrAlpha", [](const VarProps& props) -> Color {
                REQUIRE_EXACTLY(2, props);
                
                try {
                    auto color = Meta::fromStr<Color>(props.parameters.front());
                    auto alpha = Meta::fromStr<float>(props.parameters.back());
                    if(not std::isfinite(alpha) || alpha < 0 || alpha > 255)
                        throw InvalidArgumentException("Alpha out of range in ", props);
                    
                    return color.alpha(alpha);
                    
                } catch(const std::exception& ex) {
                    throw InvalidArgumentException("Cannot parse color ", props.parameters.front(), " and alpha ", props.parameters.back(), ": ", ex.what());
                }
            }),
            
            VarFunc("shorten", [](const VarProps& props) -> std::string {
                if(props.parameters.size() < 1 || props.parameters.size() > 3) {
                    throw InvalidArgumentException("Need one to three arguments for ", props,".");
                }
                
                size_t N = 50;
                std::string_view placeholder = "…";
                if(props.parameters.size() > 1)
                    N = Meta::fromStr<size_t>(props.parameters.at(1));
                if(props.parameters.size() > 2)
                    placeholder = props.last();
                
                return utils::ShortenText(props.first(), N, 0.5, placeholder);
            }),
            VarFunc("filename", [](const VarProps& props) -> file::Path {
                REQUIRE_EXACTLY(1, props);
                return file::Path(Meta::fromStr<file::Path>(props.first()).filename());
            }),
            VarFunc("folder", [](const VarProps& props) -> file::Path {
                REQUIRE_EXACTLY(1, props);
                return file::Path(Meta::fromStr<file::Path>(props.first()).remove_filename());
            }),
            VarFunc("basename", [](const VarProps& props) -> file::Path {
                REQUIRE_EXACTLY(1, props);
                return file::Path(Meta::fromStr<file::Path>(props.first()).filename()).remove_extension();
            })
        };
        _system_variables_owner = this;
    }
    
}

std::shared_ptr<VarBase_t> Context::variable(std::string_view name, const State& state) const {
    return variable(name, state._current_object_handler.lock());
}

std::shared_ptr<VarBase_t> Context::variable(std::string_view name, const std::shared_ptr<CurrentObjectHandler>& handler) const {
    if(handler) {
        if(auto variable = handler->get_dynamic_variable(name);
           variable != nullptr)
        {
            return variable;
        }
        
        if(handler->get_variable_value(name).has_value()) {
            throw InvalidArgumentException("Cannot find key ", name, " in variables.");
        }
    }
    
    auto it = variables.find(name);
    if(it != variables.end())
        return it->second;
    
    init();
    
    auto sit = system_variables().find(name);
    if(sit != system_variables().end())
        return sit->second;
    
    throw InvalidArgumentException("Cannot find key ", name, " in variables.");
}

VarBase_t* Context::find_variable(std::string_view name, const std::shared_ptr<CurrentObjectHandler>& handler) const {
    if(handler) {
        if(auto variable = handler->get_dynamic_variable(name);
           variable != nullptr)
        {
            return variable.get();
        }
        
        if(handler->get_variable_value(name).has_value()) {
            return nullptr;
        }
    }
    
    auto it = variables.find(name);
    if(it != variables.end())
        return it->second.get();
    
    init();
    
    auto sit = system_variables().find(name);
    if(sit != system_variables().end())
        return sit->second.get();
    
    return nullptr;
}

}
