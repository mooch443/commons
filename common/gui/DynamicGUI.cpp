#include "DynamicGUI.h"
#include <gui/types/Button.h>
#include <misc/SpriteMap.h>
#include <file/DataLocation.h>
#include <gui/types/Textfield.h>
#include <gui/types/Checkbox.h>
#include <gui/types/Dropdown.h>
#include <misc/GlobalSettings.h>
#include <common/misc/default_settings.h>
#include <gui/ParseLayoutTypes.h>
#include <gui/types/ErrorElement.h>
#include <gui/DrawBase.h>
#include <gui/LabeledField.h>
#include <gui/dyn/ParseText.h>
#include <gui/dyn/ResolveVariable.h>
#include <gui/dyn/Action.h>

namespace cmn::gui {
namespace dyn {

/*std::string Pattern::toStr() const {
    return "Pattern<" + std::string(original) + ">";
}*/

namespace {

std::string variable_expression_from_json(const glz::generic& value) {
    return Meta::fromStr<std::string>(glz::write_json(value).value());
}

void collect_variable_references(std::string_view pattern, std::vector<std::string>& references);

void collect_expression_references(std::string_view expression, std::vector<std::string>& references) {
    try {
        auto props = extractControls(expression);
        if(!props.name.empty()) {
            references.emplace_back(props.name);
        }
        for(const auto& sub : props.subs) {
            collect_variable_references(sub, references);
        }
        for(const auto& parameter : props.parameters) {
            collect_variable_references(parameter, references);
        }
    } catch(...) {
        // Preserve the existing behavior of reporting malformed expressions at
        // evaluation time; this pass only rejects recursive variable references.
    }
}

void collect_variable_references(std::string_view pattern, std::vector<std::string>& references) {
    std::stack<std::size_t> nesting_start_positions;
    bool escaped = false;

    for(std::size_t i = 0; i < pattern.size(); ++i) {
        const char ch = pattern[i];

        if(escaped) {
            escaped = false;
            continue;
        }

        if(ch == '\\') {
            escaped = true;
            continue;
        }

        if(ch == '{') {
            nesting_start_positions.push(i + 1);
            continue;
        }

        if(ch == '}' && !nesting_start_positions.empty()) {
            const auto start_pos = nesting_start_positions.top();
            nesting_start_positions.pop();

            if(nesting_start_positions.empty()) {
                collect_expression_references(pattern.substr(start_pos, i - start_pos), references);
            }
        }
    }
}

std::string variable_cycle_message(const std::vector<std::string>& stack, const std::string& repeated_name) {
    std::string cycle;
    auto it = std::find(stack.begin(), stack.end(), repeated_name);
    if(it == stack.end()) {
        cycle = repeated_name;
    } else {
        for(; it != stack.end(); ++it) {
            if(!cycle.empty()) {
                cycle += " -> ";
            }
            cycle += *it;
        }
    }

    if(!cycle.empty()) {
        cycle += " -> ";
    }
    cycle += repeated_name;

    return cycle;
}

void validate_variable_cycles(const robin_hood::unordered_map<std::string, std::string, MultiStringHash, MultiStringEqual>& expressions) {
    enum class VisitState : uint8_t {
        visiting,
        visited
    };

    robin_hood::unordered_map<std::string, std::vector<std::string>, MultiStringHash, MultiStringEqual> dependencies;
    for(const auto& [name, expression] : expressions) {
        auto& refs = dependencies[name];
        collect_variable_references(expression, refs);
        refs.erase(std::remove_if(refs.begin(), refs.end(), [&](const std::string& ref) {
            return !expressions.contains(ref);
        }), refs.end());
    }

    robin_hood::unordered_map<std::string, VisitState, MultiStringHash, MultiStringEqual> states;
    std::vector<std::string> stack;

    std::function<void(const std::string&)> visit = [&](const std::string& name) {
        states[name] = VisitState::visiting;
        stack.push_back(name);

        for(const auto& dependency : dependencies[name]) {
            auto state_it = states.find(dependency);
            if(state_it == states.end()) {
                visit(dependency);
                continue;
            }

            if(state_it->second == VisitState::visiting) {
                throw InvalidSyntaxException(
                    "DynamicGUI variable '", dependency,
                    "' is recursively defined: ",
                    variable_cycle_message(stack, dependency),
                    "."
                );
            }
        }

        stack.pop_back();
        states[name] = VisitState::visited;
    };

    for(const auto& entry : expressions) {
        const auto& name = entry.first;
        if(!states.contains(name)) {
            visit(name);
        }
    }
}

}

namespace Modules {
std::unordered_map<std::string, Module, MultiStringHash, MultiStringEqual> mods;

void add(Module&& m) {
    auto name = m._name;
    mods.emplace(name, std::move(m));
}

void remove(std::string_view name) {
    if(auto it = mods.find(name);
       it != mods.end())
    {
        mods.erase(it);
    }
}

Module* exists(std::string_view name) {
    auto it = mods.find(name);
    if(it != mods.end()) {
        return &it->second;
    }
    return nullptr;
}

}

Layout::Ptr parse_object(GUITaskQueue_t* gui,
                         const glz::generic::object_t& obj,
                         const Context& context,
                         State& state,
                         const DefaultSettings& defaults,
                         uint64_t hash)
{
    LayoutContext layout(gui, obj, state, context, defaults, hash);
    hash = layout.hash;
    Layout::Ptr ptr;
    std::optional<std::string> update_error;

    try {
        switch (layout.type) {
            case LayoutType::each:
                ptr = layout.create_object<LayoutType::each>();
                break;
            case LayoutType::list:
                ptr = layout.create_object<LayoutType::list>();
                break;
            case LayoutType::condition:
                ptr = layout.create_object<LayoutType::condition>();
                break;
            case LayoutType::vlayout:
                ptr = layout.create_object<LayoutType::vlayout>();
                break;
            case LayoutType::hlayout:
                ptr = layout.create_object<LayoutType::hlayout>();
                break;
            case LayoutType::floatinglayout:
                ptr = layout.create_object<LayoutType::floatinglayout>();
                break;
            case LayoutType::gridlayout:
                ptr = layout.create_object<LayoutType::gridlayout>();
                break;
            case LayoutType::collection:
                ptr = layout.create_object<LayoutType::collection>();
                break;
            case LayoutType::button:
                ptr = layout.create_object<LayoutType::button>();
                break;
            case LayoutType::circle:
                ptr = layout.create_object<LayoutType::circle>();
                break;
            case LayoutType::text:
                ptr = layout.create_object<LayoutType::text>();
                break;
            case LayoutType::stext:
                ptr = layout.create_object<LayoutType::stext>();
                break;
            case LayoutType::rect:
                ptr = layout.create_object<LayoutType::rect>();
                break;
            case LayoutType::textfield:
                ptr = layout.create_object<LayoutType::textfield>();
                break;
            case LayoutType::checkbox:
                ptr = layout.create_object<LayoutType::checkbox>();
                break;
            case LayoutType::settings:
                ptr = layout.create_object<LayoutType::settings>();
                break;
            case LayoutType::combobox:
                ptr = layout.create_object<LayoutType::combobox>();
                break;
            case LayoutType::line:
                ptr = layout.create_object<LayoutType::line>();
                break;
            case LayoutType::image:
                ptr = layout.create_object<LayoutType::image>();
                break;
            case LayoutType::taglist:
                ptr = layout.create_object<LayoutType::taglist>();
                break;
            default:
                if (auto it = context.custom_elements.find(obj.at("type").get_string());
                    it != context.custom_elements.end())
                {
                    if(auto sit = state._collectors->objects.find(hash);
                       sit != state._collectors->objects.end()
                       && std::holds_alternative<CustomBody>(sit->second->object))
                    {
                        /// we are a custom object already!
                        auto &obj = *sit->second;
                        auto &body = std::get<CustomBody>(obj.object);
                        ptr = body._customs_cache;
                        try {
                            context.custom_elements.at(body.name)->update(ptr, context, state, obj.patterns);
                        } catch(const std::exception& e) {
                            if(not ptr)
                                throw;
                            update_error = e.what();
                        }
                        obj.timer.reset();
                        
                    } else {
                        ptr = it->second->create(layout);
                        auto obj = state.register_variant(hash, ptr, CustomBody{
                            .name = it->first,
                            ._customs_cache = ptr
                        });
                        auto &body = std::get<CustomBody>(obj->object);
                        body._customs_cache = ptr;
                        try {
                            it->second->update(ptr, context, state, obj->patterns);
                        } catch(const std::exception& e) {
                            if(not ptr)
                                throw;
                            update_error = e.what();
                        }
                        obj->timer.reset();
                    }
                } else
                    throw InvalidArgumentException("Unknown layout type: ", layout.type);
                break;
        }
        
        if(ptr)
            layout.finalize(ptr);
        
    } catch(const std::exception& e) {
        update_error = "<b><red>Failed to make object with '"+std::string(e.what())+"' for</red></b>: <c>"+ glz::write_json(obj).value_or("null")+"</c>";
        //FormatExcept("Failed to make object here ",e.what(), " for ",glz::write_json(obj).value_or("null"));
        //ptr = Layout::Make<ErrorElement>{attr::Str{text}, Loc{layout.pos}, SizeLimit{max(layout.size, Size2(150,0))}};
    }
    
    /*if(not ptr) {
        if(update_error) {
            FormatExcept(update_error->c_str());
        } else
            FormatExcept("Cannot create object ",obj.at("type").get_string());
        return nullptr;
    }*/
    
    if(update_error) {
        Layout::Ptr error = Layout::Make<ErrorElement>{attr::Str{*update_error}, Loc{ptr ? ptr->pos() : Vec2()}, SizeLimit{max(ptr ? ptr->size() : Size2(0), Size2(250,0))}};
        error.to<ErrorElement>()->set_failed_object(ptr);
        return error;
    }
    return ptr;
}

std::expected<std::tuple<DefaultSettings, glz::generic>, std::string> load(const std::string& text){
    DefaultSettings defaults;
    try {
        glz::generic obj{};
        auto error = glz::read_jsonc(obj, text);
        if(error != glz::error_code::none)
            return std::unexpected(glz::format_error(error, text));
        
        try {
            if(obj.contains("defaults") && obj.at("defaults").is_object()) {
                auto& d = obj.at("defaults").get_object();
                defaults.font = parse_font(d, defaults.font);
                if(d.contains("color")) defaults.textClr = parse_color(d["color"]);
                if(d.contains("fill")) defaults.fill = parse_color(d["fill"]);
                if(d.contains("line")) defaults.line = parse_color(d["line"]);
                if(d.contains("highlight_clr")) defaults.highlightClr = parse_color(d["highlight_clr"]);
                if(d.contains("window_color")) defaults.window_color = parse_color(d["window_color"]);
                if(d.contains("pointer-events")) {
                    defaults.pointer_events = Meta::fromStr<pointer::Events>(glz::write_json(d["pointer-events"]).value());
                }
                if(d.contains("pad"))
                    defaults.pad = Meta::fromStr<Bounds>(glz::write_json(d["pad"]).value());
                if(d.contains("outer_pad"))
                    defaults.outer_pad = Meta::fromStr<Bounds>(glz::write_json(d["outer_pad"]).value());
                
                if(d.contains("vars") && d["vars"].is_object()) {
                    robin_hood::unordered_map<std::string, std::string, MultiStringHash, MultiStringEqual> variable_expressions;
                    for(auto &[name, value] : d["vars"].get_object()) {
                        variable_expressions[name] = variable_expression_from_json(value);
                    }

                    validate_variable_cycles(variable_expressions);

                    for(auto& [name, value] : variable_expressions) {
                        defaults.variables[name] = std::unique_ptr<VarBase<const Context&, State&>>(new Variable([value](const Context& context, State& state) -> std::string {
                            return parse_text(value, context, state);
                        }));
                    }
                }
            }
            if(obj.contains("locals")) {
                if(!obj.at("locals").is_object())
                    throw InvalidSyntaxException("DynamicGUI top-level 'locals' must be an object.");

                for(auto& [name, value] : obj.at("locals").get_object()) {
                    DefaultSettings::LocalSetting local;
                    if(value.is_string()) {
                        local.type = value.get<std::string>();

                    } else if(value.is_object()) {
                        const auto& local_object = value.get_object();
                        auto type_it = local_object.find("type");
                        if(type_it == local_object.end() || !type_it->second.is_string())
                            throw InvalidSyntaxException("DynamicGUI local setting ", name, " must specify a string 'type'.");
                        local.type = type_it->second.get<std::string>();

                        if(auto value_it = local_object.find("value");
                           value_it != local_object.end())
                        {
                            local.value = value_it->second;
                            local.has_value = true;
                        }

                    } else {
                        throw InvalidSyntaxException("DynamicGUI local setting ", name, " must be an object or type alias string.");
                    }

                    if(!LocalSettingTypes::has(local.type)) {
                        throw InvalidSyntaxException(
                            "Unknown DynamicGUI local setting type ", local.type, " for local ", name,
                            ". Available types: ", LocalSettingTypes::available_names(), "."
                        );
                    }
                    defaults.locals[name] = std::move(local);
                }
            }
        } catch(const std::exception& ex) {
            //FormatExcept("Cannot parse layout due to: ", ex.what());
            //return std::unexpected(ex.what());
            throw InvalidSyntaxException(ex.what());
        }
        return std::make_tuple(defaults, obj["objects"]);
        
    } catch(const std::exception& error) {
        throw InvalidSyntaxException(error.what());
        //return std::unexpected(error.what());
    }
}

bool DynamicGUI::update_objects(GUITaskQueue_t* gui, DrawStructure& g, Layout::Ptr& object, const Context& context, State& state) {
    const Layout::Ptr displayed = object;
    auto* error = dynamic_cast<ErrorElement*>(displayed.get());
    if(error && not error->failed_object())
        return false;

    Layout::Ptr o = error ? error->failed_object() : displayed;
    auto hash = (std::size_t)o->custom_data("object_index");
    if(not hash) {
        //! if this is a Layout type, need to iterate all children as well:
        if(o.is<Layout>()) {
            auto layout = o.to<Layout>();
            auto& objects = layout->objects();
            bool changed = false;
            for(size_t i=0, N = objects.size(); i<N; ++i) {
                auto& child = objects[i];
                auto r = update_objects(gui, g, child, context, state);
                if(r) {
                    // objects changed
                    changed = true;
                    changed = layout->replace_child(i, child) || changed;
                }
            }
            if(changed) {
                //Print("Changed layout: ", *layout);
                layout->set_layout_dirty();
            }
        } else {
            //Print("Object ", *o, " has no hash and is thus not updated.");
        }
        return false;
    }
    
    assert(not o || o.get_smart());
    if(auto lock = state._current_object_handler.lock();
       lock && o)
    {
        lock->select(o.get_smart());
    } else if(lock) {
        lock->reset();
    } else {
#ifndef NDEBUG
        throw std::runtime_error("Have no current_object_handler!");
#endif
    }
    
    /// try to find the current object
    auto it = state._collectors->objects.find(hash);
    if(it == state._collectors->objects.end())
        return false;
    
    if(not it->second) {
        state._collectors->objects.erase(it);
        return false;
    }
    
    /// get the hashed object and ensure
    /// it stays alive during execution
    auto ptr = it->second;
    try {
        auto changed = ptr->update(gui, hash, g, o, context, state);
        object = o;
        if(error)
            return true;
        return changed;
    } catch(const std::exception& e) {
        if(not o)
            throw;

        if(not error) {
            Layout::Ptr replacement = Layout::Make<ErrorElement>{attr::Str{e.what()}, Loc{o->pos()}, Size{o->size()}};
            replacement.to<ErrorElement>()->set_failed_object(o);
            object = std::move(replacement);
            return true;
        } else {
            error->set_failed_object(o);
            error->set(attr::Str{e.what()});
        }

        return false;
    }
}

void DynamicGUI::reload(DrawStructure& graph) {
    if(not first_load
       && last_load.elapsed() < 0.25)
    {
        return;
    }
    
    if(not read_file_future.valid()) {
#ifdef __EMSCRIPTEN__
        // The first layout is consumed in this frame, before the browser can service a worker.
        const auto policy = first_load ? std::launch::deferred : std::launch::async;
#else
        constexpr auto policy = std::launch::async;
#endif
        read_file_future = std::async(policy,
             [this]() -> std::expected<std::tuple<DefaultSettings, glz::generic>, std::string>
             {
                try {
                    auto p = file::DataLocation::parse("app", path).absolute();
                    auto text = p.read_file();
                    if(previous != text) {
                        previous = text;
                        return load(text);
                    }
                    
                } catch(const std::invalid_argument&) {
                } catch(const std::exception& e) {
                    FormatExcept("Error loading gui layout from file: ", e.what());
                } catch(...) {
                    FormatExcept("Error loading gui layout from file");
                }
                
                return std::unexpected("No news.");
            });
        
    }
    
    if(read_file_future.valid()
       && (cmn::is_future_ready(read_file_future)
           || first_load))
    {
        read_file_future.get().transform([&, graph = &graph](const auto& result) {
            auto&& [defaults, layout] = result;
            //state._text_fields.clear();
            State tmp;
            tmp._current_object_handler = std::weak_ptr(current_object_handler);
            
            auto last_selected = graph->selected_object();
            if(state._last_settings_box) {
                tmp._last_settings_box = std::move(state._last_settings_box);
                tmp._settings_was_selected = graph->selected_object() ? (graph->selected_object()->is_child_of(tmp._last_settings_box.get()) || graph->selected_object() == tmp._last_settings_box.get()) : false;
            }

            state = {};
            context.apply_local_settings(defaults);
            context.defaults = std::move(defaults);

            context.actions.emplace(ActionFunc("set-local", [this](const Action& action) {
                REQUIRE_EXACTLY(2, action);

                auto name = action.first();
                if(not Context::is_local_setting_name(name))
                    name = "local." + name;

                auto handler = state._current_object_handler.lock();
                if(not handler)
                    throw InvalidArgumentException("Cannot get current handler to set ", action);
                context.update_local_setting(handler.get(), name, [action](sprite::Reference& ref) {
                    ref.get().set_value_from_string(action.last());
                });
            }));
            
            context.system_variables().emplace(VarFunc("hovered", [object_handler = tmp._current_object_handler](const VarProps& props) -> bool {
                if(props.parameters.empty()) {
                    auto lock = object_handler.lock();
                    if(lock) {
                        if(auto ptr = lock->get();
                           ptr != nullptr)
                        {
                            return ptr->hovered();
                        }
                    }
                    
                } else if(props.parameters.size() == 1) {
                    if(auto lock = object_handler.lock();
                       lock != nullptr)
                    {
                        if(auto ptr = lock->retrieve_named(props.first());
                           ptr != nullptr)
                        {
                            return ptr->hovered();
                        }
                    }
                }
                return false;
            }));

            context.system_variables().emplace(VarFunc("mouse_relative", [this, object_handler = tmp._current_object_handler](const VarProps& props) -> Vec2 {
                auto lock = object_handler.lock();
                if(not lock)
                    return {};

                std::shared_ptr<Drawable> ptr;
                if(props.parameters.empty())
                    ptr = lock->get();
                else if(props.parameters.size() == 1)
                    ptr = lock->retrieve_named(props.first());

                if(not ptr)
                    return {};

                auto mouse = context._last_mouse;
                if(ptr->parent() && ptr->parent()->stage())
                    mouse = ptr->parent()->stage()->mouse_position();

                return ptr->global_transform().getInverse().transformPoint(mouse);
            }));
            
            context.system_variables().emplace(VarFunc("pos", [object_handler = tmp._current_object_handler](const VarProps& props) -> Size2 {
                if(props.parameters.empty()) {
                    auto lock = object_handler.lock();
                    if(lock) {
                        if(auto ptr = lock->get();
                           ptr != nullptr)
                        {
                            return ptr->global_bounds().pos();
                        }
                    }
                    
                } else if(props.parameters.size() == 1) {
                    if(auto lock = object_handler.lock();
                       lock != nullptr)
                    {
                        if(auto ptr = lock->retrieve_named(props.first());
                           ptr != nullptr)
                        {
                            return ptr->global_bounds().pos();
                        }
                    }
                }
                return false;
            }));
            
            context.system_variables().emplace(VarFunc("dimensions", [object_handler = tmp._current_object_handler](const VarProps& props) -> Size2 {
                if(props.parameters.empty()) {
                    auto lock = object_handler.lock();
                    if(lock) {
                        if(auto ptr = lock->get();
                           ptr != nullptr)
                        {
                            return ptr->size();
                        }
                    }
                    
                } else if(props.parameters.size() == 1) {
                    if(auto lock = object_handler.lock();
                       lock != nullptr)
                    {
                        if(auto ptr = lock->retrieve_named(props.first());
                           ptr != nullptr)
                        {
                            return ptr->size();
                        }
                    }
                }
                return false;
            }));
            
            context.system_variables().emplace(VarFunc("width_of", [object_handler = tmp._current_object_handler](const VarProps& props) -> Float2_t {
                if(props.parameters.empty()) {
                    auto lock = object_handler.lock();
                    if(lock) {
                        if(auto ptr = lock->get();
                           ptr != nullptr)
                        {
                            return ptr->size().width;
                        }
                    }
                    
                } else if(props.parameters.size() == 1) {
                    if(auto lock = object_handler.lock();
                       lock != nullptr)
                    {
                        if(auto ptr = lock->retrieve_named(props.first());
                           ptr != nullptr)
                        {
                            return ptr->size().width;
                        }
                    }
                }
                return false;
            }));
            
            context.system_variables().emplace(VarFunc("height_of", [object_handler = tmp._current_object_handler](const VarProps& props) -> Float2_t {
                if(props.parameters.empty()) {
                    auto lock = object_handler.lock();
                    if(lock) {
                        if(auto ptr = lock->get();
                           ptr != nullptr)
                        {
                            return ptr->size().height;
                        }
                    }
                    
                } else if(props.parameters.size() == 1) {
                    if(auto lock = object_handler.lock();
                       lock != nullptr)
                    {
                        if(auto ptr = lock->retrieve_named(props.first());
                           ptr != nullptr)
                        {
                            return ptr->size().height;
                        }
                    }
                }
                return false;
            }));
            
            context.actions.emplace(ActionFunc("print", [object_handler = tmp._current_object_handler](const Action& props) {
                Print(props);
            }));
            
            context.system_variables().emplace(VarFunc("selected", [object_handler = tmp._current_object_handler](const VarProps& props) -> bool {
                if(props.parameters.empty()) {
                    auto lock = object_handler.lock();
                    if(lock) {
                        if(auto ptr = lock->get();
                           ptr != nullptr)
                        {
                            return ptr->selected();
                        }
                    }
                    
                } else if(props.parameters.size() == 1) {
                    if(auto lock = object_handler.lock();
                       lock != nullptr)
                    {
                        if(auto ptr = lock->retrieve_named(props.first());
                           ptr != nullptr)
                        {
                            return ptr->selected();
                        }
                    }
                }
                return false;
            }));
#ifndef NDEBUG
            Print(" * initialized system variables with ", extract_keys(context.system_variables()));
#endif
            
            std::vector<Layout::Ptr> objs;
            objects.clear();
            for(auto &obj : layout.get_array()) {
                auto ptr = parse_object(gui, obj.get_object(), context, tmp, context.defaults);
                if(ptr) {
                    objs.push_back(ptr);
                }
            }
            
            if(tmp._settings_was_selected)
            {
                if(current_object_handler->_tooltip_object
                   && current_object_handler->_tooltip_object->is_staged())
                {
                    tmp._mark_for_selection = last_selected;
                }
            }
            
            state = std::move(tmp);
            objects = std::move(objs);
        });
        
        last_load.reset();
    }
    
    if(first_load)
        first_load = false;
}

bool DynamicGUI::update(DrawStructure& graph, Layout* parent, const std::function<void(std::vector<Layout::Ptr>&)>& before_add)
{
    reload(graph);
    
    context._last_mouse = graph.mouse_position();
    
    /*if(state.ifs.size() > 3000) {
        for(auto it = state.ifs.begin(); it != state.ifs.end() && state.ifs.size() > 2000;) {
            if(it->second._if
               && not it->second._if->is_displayed()
               && (not it->second._else || not it->second._else->is_displayed()))
            {
                it = state.ifs.erase(it);
            } else
                ++it;
        }
        
        while(state.ifs.size() > 2000) {
            state.ifs.erase(state.ifs.begin());
        }
    }
    
    if(state._customs_cache.size() > 5000) {
        std::vector<std::tuple<double, size_t>> sorted_objects;
        sorted_objects.resize(state._timers.size());
        for(auto &[h, o] : state._timers) {
            sorted_objects.push_back({o.elapsed(), h});
        }
        std::sort(sorted_objects.begin(), sorted_objects.end());
        
        for(auto it = --sorted_objects.end(); it != sorted_objects.begin(); --it ) {
            if(state._customs_cache.size() <= 3000)
                break;
            
            auto& [e, h] = *it;
            
            Print("Deleting object ",h ," that has not been visible for ", e, " seconds.");

            state._timers.erase(h);
            state._customs.erase(h);
            state._customs_cache.erase(h);
        }
    }*/
    
    bool do_update_objects{false};
    if(not first_update
       && last_update.elapsed() < 0.01)
    {
        //
    } else {
        do_update_objects = true;
    }
    
    if(first_update)
        first_update = false;
    
    /*if(do_update_objects && state._collectors->_timers.size() > 100000) {
        Print("* Clearing object cache by reloading... ", state._collectors->_timers.size());
        first_load = true;
        if(read_file_future.valid())
            read_file_future.wait();
        previous.clear();
        reload();
    }*/
    
    if(context.defaults.window_color != Transparent) {
        if(base)
            base->set_background_color(context.defaults.window_color);
        else {
            static std::once_flag flag;
            std::call_once(flag, [&](){
                FormatWarning("Cannot set background color to ", context.defaults.window_color);
            });
        }
    }
    
    
    //! clear variable state
    if(current_object_handler)
        current_object_handler->clear_variable_values();
    
#if !defined(NDEBUG) && false
    if(_debug_timer.elapsed() > 10) {
        size_t overall_count{0};
        
        std::queue<HashedObject*> queue;
        overall_count += state._collectors->objects.size();
        
        for(auto &[_, ptr] : state._collectors->objects)
            queue.push(ptr.get());
        
        while(not queue.empty()) {
            auto front = queue.front();
            queue.pop();
            
            front->run_if_one_of<IfBody, LoopBody, ListContents>([&](auto&& object) {
                if(not object._state) {
                    return;
                }
                
                overall_count += object._state->_collectors->objects.size();
                
                //object._state->_variable_values.clear();
                for(auto &[_, ptr] : object._state->_collectors->objects)
                    queue.push(ptr.get());
            });
        }
        
        Print("[dyn::update] #objects estimate: ", overall_count);
        _debug_timer.reset();
    }
#endif
    
    static Timing timing("dyn::update", 10);
    
    if(TakeTiming take(timing);
       parent)
    {
        auto copy = objects;
        for(auto &obj : copy) {
            if(do_update_objects)
                update_objects(gui, graph, obj, context, state);
        }

        //! check if we need anything more to be done to the objects before adding
        if(before_add) {
            before_add(copy);
        }
        parent->set_children(copy);
        objects = std::move(copy);
        
    } else {
        //! check if we need anything more to be done to the objects before adding
        if(before_add) {
            auto copy = objects;
            before_add(copy);
            for(auto &obj : copy) {
                if(do_update_objects)
                    update_objects(gui, graph, obj, context, state);
                graph.wrap_object(*obj);
            }
            objects = std::move(copy);
            
        } else if(do_update_objects) {
            auto copy = objects;
            for(auto &obj : copy) {
                update_objects(gui, graph, obj, context, state);
                graph.wrap_object(*obj);
            }
            objects = std::move(copy);
            
        } else {
            for(auto &obj : objects)
                graph.wrap_object(*obj);
        }
    }
    
    dyn::update_tooltips(graph, state);
    
    if(state._mark_for_selection) {
        if(state._mark_for_selection->is_child_of(&graph.root())) {
#ifndef NDEBUG
            Print("Had to reselect object ", state._mark_for_selection, " after reloading the GUI.");
#endif
            graph.select(state._mark_for_selection);
            state._mark_for_selection = nullptr;
        } else {
#ifndef NDEBUG
            FormatWarning("Marked for selection, but unvailable: ", state._mark_for_selection);
#endif
        }
    }

    //if(state._collectors->_timers.size() > 10000) {
        /*std::vector<std::tuple<double, size_t>> sorted_objects;
        sorted_objects.resize(state._timers.size());
        for(auto &[h, o] : state._timers) {
            sorted_objects.push_back({o.elapsed(), h});
        }
        std::sort(sorted_objects.begin(), sorted_objects.end());
        
        for(auto it = --sorted_objects.end(); it != sorted_objects.begin(); --it) {
            if(state._timers.size() <= 5000)
                break;
            
            auto [e, h] = *it;
            
            Print("Deleting object ",h ," that has not been visible for ", e, " seconds.");
            
            if(auto kit = state._customs.find(h);
               kit != state._customs.end())
            {
                state._customs.erase(kit);
                assert(state._customs_cache.contains(h));
                state._customs_cache.erase(h);
                
            } else if(auto fit = state.ifs.find(h);
                      fit != state.ifs.end())
            {
                state.ifs.erase(fit);
                
            } else {
                FormatWarning("Unknown type of object in timers object ", h);
            }
            
            state._timers.erase(h);
        }*/
        
    //}
    
    if (do_update_objects)
        last_update.reset();
    return do_update_objects;
}

DynamicGUI::operator bool() const {
    return not path.empty();
}

void DynamicGUI::clear() {
    /// protect previous + path fields here by waiting until
    /// the thread is done.
    if(read_file_future.valid()) {
        read_file_future.wait();
        read_file_future = {};
    }
    apply_to_objects(objects, [](Drawable* c) {
        if(c->type() == Type::ENTANGLED
           || c->type() == Type::SECTION)
        {
            auto ptr = static_cast<SectionInterface*>(c);
            ptr->set_stage(nullptr);
        }
    });
    path = {};
    objects.clear();
    previous.clear();
    state = {};
    first_load = true;
    context = {};
}

void update_tooltips(DrawStructure& graph, State& state) {
    auto handler = state._current_object_handler.lock();
    if(not handler)
        return;
    
    handler->update_tooltips(graph);
}

}
}
