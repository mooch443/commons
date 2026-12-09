#include "ParseLayoutTypes.h"
#include <gui/LabeledField.h>
#include <gui/dyn/ParseText.h>
#include <gui/dyn/Action.h>
#include <gui/dyn/binders.h>
#include <gui/types/TagList.h>
#include <misc/Path.h>
#include <gui/types/ErrorElement.h>

namespace cmn::gui::dyn {

/// this will be used as a shorthand for something empty
static inline glz::generic::object_t empty;

Font parse_font(const glz::generic::object_t& obj, Font font, std::string_view name) {
    if(auto it = obj.find(name);
       it != obj.end())
    {
        auto &f = it->second.get_object();
        if(f.count("size")) font.size = narrow_cast<Float2_t>(f.at("size").get<double>());
        if(f.count("style")) {
            auto style = f.at("style").get<std::string>();
            if(style == "bold")
                font.style = Style::Bold;
            if(style == "italic")
                font.style = Style::Italic;
            if(style == "regular")
                font.style = Style::Regular;
            if(style == "mono")
                font.style = Style::Monospace;
        }
        if(f.count("align")) {
            auto align = f.at("align").get<std::string>();
            if(align == "left")
                font.align = Align::Left;
            else if(align == "right")
                font.align = Align::Right;
            else if(align == "center")
                font.align = Align::Center;
            else if(align == "vcenter")
                font.align = Align::VerticalCenter;
        }
    }
    return font;
}

Image::Ptr load_image(const file::Path& path) {
    try {
        auto m = cv::imread(path.str(), cv::IMREAD_UNCHANGED);
        //auto ptr = ;
        //size_t hash = std::hash<std::string_view>{}(std::string_view(reinterpret_cast<const char*>(m.data), uint64_t(m.cols) * uint64_t(m.rows) * uint64_t(m.channels())));
        if(m.channels() != 1 && m.channels() != 4) {
            if(m.channels() == 3) {
                cv::cvtColor(m, m, cv::COLOR_RGB2RGBA);
            }
        }
        return Image::Make(m); //std::make_tuple(hash, std::move(ptr));
    } catch(...) {
        return nullptr;
    }
}

// Initialize from a JSON object
LayoutContext::LayoutContext(GUITaskQueue_t* gui, const glz::generic::object_t& obj, State& state, const Context& context, DefaultSettings defaults, uint64_t hash)
 : gui(gui), obj(obj), state(state), context(context), _defaults(defaults)
{
    if(not obj.contains("type")) {
        //throw std::invalid_argument("Structure does not contain type information");
        type = LayoutType::unknown;
    } else {
        auto type_name = utils::lowercase(obj.at("type").get<std::string>());
        if (not LayoutType::has(type_name))
            type = LayoutType::unknown;
        else
            type = LayoutType::get(type_name);
    }
    
    if(hash == 0) {
        hash = state._current_index.hash();
        state._current_index.inc();
    }
    this->hash = hash;
    
    if(is_in(type, LayoutType::vlayout, LayoutType::hlayout, LayoutType::floatinglayout, LayoutType::collection, LayoutType::gridlayout))
    {
        if(obj.contains("size")) {
            size = get(_defaults.size, "size");
        } else {
            //Print("Adding auto at ", hash, " for ", name, ": ", obj.dump(2));
            state.pattern().set(hash, "size", pattern::UnresolvedStringPattern::prepare("auto")); //Pattern{"auto", {}});
        }
        
    } else {
        size = get(_defaults.size, "size");
    }
    
    scale = get(_defaults.scale, "scale");
    pos = get(_defaults.pos, "pos");
    origin = get(_defaults.origin, "origin");
    pad = get(_defaults.pad, "pad");
    outer_pad = get(_defaults.outer_pad, "outer_pad");
    name = get(std::string(), "name");
    fill = get(_defaults.fill, "fill");
    corners = get(_defaults.corners, "corners");
    line = get(_defaults.line, "line");
    clickable = get(_defaults.clickable, "clickable");
    pointer_events = get(attr::PointerEvents{_defaults.pointer_events}, "pointer-events");
    max_size = get(_defaults.max_size, "max_size");
    zindex = get(ZIndex(0), "z-index");
    
    textClr = get(_defaults.textClr, "color");
    highlight_clr = get(_defaults.highlightClr, "highlight_clr");
    vertical_clr = get(_defaults.verticalClr, "vertical_clr");
    horizontal_clr = get(_defaults.horizontalClr, "horizontal_clr");
    cellFillClr = get(_defaults.cellFillClr, "cellfillclr");
    cellLineClr = get(_defaults.cellLineClr, "celllineclr");
    cellFillInterval = get(_defaults.cellFillInterval, "cellfillinterval");
    minCellSize = get(_defaults.minCellSize, "mincellsize");

    font = _defaults.font; // Initialize with default values
    if(type == LayoutType::button) {
        font.align = Align::Center;
    }
    font = parse_font(obj, font);
    
    /*if(auto it = state._timers.find(hash); it == state._timers.end()) {
        state._timers[hash].reset();
    }*/
}

void LayoutContext::finalize(const Layout::Ptr& ptr) {
    //Print("Calculating hash for index ", hash, " ", (uint64_t)ptr.get());
    auto check_field = [&]<typename SourceType>(std::string_view field, auto&& apply) -> bool {
        if(auto pattern = state.pattern().get(hash, std::string(field));
           pattern.has_value())
        {
            try {
                auto text = pattern.value()->realize(context, state);
                auto trimmed = utils::trim(std::string_view(text));
                if constexpr(std::same_as<SourceType, Vec2> || std::same_as<SourceType, Size2>) {
                    // Keep the last valid value instead of snapping to zero on transient unresolved patterns.
                    if(trimmed.empty() || trimmed == "null" || utils::contains(trimmed, "null")) {
                        return true;
                    }
                }
                apply(Meta::fromStr<SourceType>(text));
            } catch(const std::exception& e) {
                FormatError("Error parsing initial ", field, " pattern; ", e.what());
            }
            return true;
        }
        return false;
    };
    auto apply_field = [&](std::string_view field, const auto& default_value, auto&& apply) {
        using SourceType = std::decay_t<decltype(default_value)>;
        if(not check_field.template operator()<SourceType>(field, apply))
            apply(default_value);
    };
    auto apply_field_if = [&](std::string_view field, const auto& default_value, const auto& skip_value, auto&& apply) {
        using SourceType = std::decay_t<decltype(default_value)>;
        if(not check_field.template operator()<SourceType>(field, apply)
           && default_value != skip_value)
        {
            apply(default_value);
        }
    };
    if(type != LayoutType::settings)
    {
        apply_field_if("line", line, Transparent, [&](const auto& value) {
            LabeledField::delegate_to_proper_type(attr::LineClr{value}, ptr);
        });
        apply_field_if("fill", fill, Transparent, [&](const auto& value) {
            LabeledField::delegate_to_proper_type(attr::FillClr{value}, ptr);
        });
    }

    const bool has_taglist_item_corners =
        type == LayoutType::taglist
        && obj.contains("item")
        && obj.at("item").is_object()
        && obj.at("item").get_object().contains("corners");

    if(not has_taglist_item_corners) {
        apply_field("corners", corners, [&](const auto& value) {
            LabeledField::delegate_to_proper_type(value, ptr);
        });
    }

    apply_field("pad", pad, [&](const auto& value) {
        LabeledField::delegate_to_proper_type(attr::Margins{value}, ptr);
    });
    apply_field("outer_pad", outer_pad, [&](const auto& value) {
        LabeledField::delegate_to_proper_type(OuterPadding{value}, ptr);
    });

    LabeledField::delegate_to_proper_type(font, ptr);

    apply_field("color", (Color)textClr, [&](const auto& value) {
        LabeledField::delegate_to_proper_type(attr::TextClr{value}, ptr);
    });

    if(not check_field.operator()<int>("z-index", [&](const auto& value) {
        ptr->set(ZIndex{value});
    })) {
        ptr->set(zindex);
    }

    apply_field_if("clickable", clickable, false, [&](const auto& value) {
        ptr->set_clickable(value);
    });

    apply_field("pointer-events", pointer_events, [&](const auto& value){
        ptr->set(attr::PointerEvents{value});
    });
    
    if(auto pattern = state.pattern().get(hash, "name");
       pattern.has_value())
    {
        name = pattern.value()->realize(context, state);
    }
    
    if(not name.empty()) {
        ptr->set_name(name);
        assert(ptr.get_smart());
        
        auto lock = state._current_object_handler.lock();
        if(lock) {
#ifndef NDEBUG
            /*if(auto n = state.named_entity(name);
               n != nullptr && n != ptr)
            {
                FormatWarning("Duplicate entry for ", name, ": ", n.get(), " vs. ", ptr.get());
            }*/
#endif
            lock->register_named(name, ptr.get_smart());
        }
    }
    
    if(obj.count("modules")) {
        if(obj.at("modules").is_array()) {
            for(auto mod : obj.at("modules").get_array()) {
                //Print("module ", mod.get<std::string>());
                auto name = mod.get<std::string>();
                auto m = Modules::exists(name);
                if(m) {
                    m->_apply(hash, obj, context, state, ptr);
                    auto mono = state.get_monostate(hash, ptr);
                    mono->active_modules.insert(name);
                }
            }
        }
    }
    
    apply_field_if("scale", scale, Vec2(1), [&](const auto& value) {
        ptr->set_scale(value);
    });

    apply_field_if("pos", pos, Vec2(0), [&](const auto& value) {
        ptr->set_pos(value);
    });

    if(auto pattern = state.pattern().get(hash, "size");
       pattern.has_value())
    {
        try {
            auto str = pattern.value()->realize(context, state);
            auto trimmed = utils::trim(std::string_view(str));
            if(trimmed.empty() || trimmed == "null" || utils::contains(trimmed, "null")) {
                // Keep previous/default size when expression is temporarily unresolved.
            } else if(str == "auto") {
                if(ptr.is<Layout>())
                    ptr.to<Layout>()->auto_size();
                else
                    FormatExcept("pattern for initial size should only be auto for layouts, not: ", *ptr);
            } else {
                ptr->set_size(Meta::fromStr<Size2>(str));
            }
        } catch(const std::exception& e) {
            FormatError("Error parsing initial size pattern; ", e.what());
        }
    } else if(size != Vec2(0)) {
        ptr->set_size(size);
    }

    if(ptr.is<Entangled>()) {
        auto entangled = ptr.to<Entangled>();
        if(has("scrollable")) {
            auto scrollable = get(entangled->scroll_enabled(), "scrollable");
            apply_field("scrollable", scrollable, [&](bool value) {
                entangled->set(Scrollable_t{value});
            });
        }
        if(has("scroll_offset")) {
            auto scroll_offset = get(entangled->scroll_offset(), "scroll_offset");
            apply_field("scroll_offset", scroll_offset, [&](const Vec2& value) {
                entangled->set(ScrollOffset{value});
            });
        }
    }

    apply_field_if("origin", origin, Vec2(0), [&](const auto& value) {
        ptr->set_origin(value);
    });
    
    if(obj.count("hover") || obj.count("unhover")) {
        auto hover_action = obj.count("hover") ? PreAction::fromStr(obj.at("hover").get<std::string>()) : PreAction{};
        auto unhover_action = obj.count("unhover") ? PreAction::fromStr(obj.at("unhover").get<std::string>()) : PreAction{};
        
        static constexpr auto hover_name = "_hover_handle";
        auto hover_handle = (Drawable::callback_handle_t::element_type*)ptr->custom_data(hover_name);
        auto handle = bind_event_with_state(ptr, EventType::HOVER, state._current_object_handler, context, [hover_action, unhover_action](Event e, const Context& context, State& state)
        {
            if(e.hover.hovered
               && not hover_action.name.empty())
            {
                try {
                    auto parsed = hover_action.parse(context, state);
                    if(auto it = context.actions.find(parsed.name);
                       it != context.actions.end())
                    {
                        it->second(std::move(parsed));
                        
                    } else if(auto ptr = state.named_entity(parsed.name);
                              ptr != nullptr)
                    {
                        apply_modifier_to_object(parsed.name, Layout::Ptr(ptr), parsed);
                        
                    } else {
                        Print("Unknown Action: ", hover_action);
                    }
                    
                } catch(const std::exception& ex) {
                    FormatExcept("error using action ", hover_action, ": ", ex.what());
                }
            } else if(not e.hover.hovered
                      && not unhover_action.name.empty())
            {
                try {
                    auto parsed = unhover_action.parse(context, state);
                    if(auto it = context.actions.find(parsed.name);
                       it != context.actions.end())
                    {
                        it->second(std::move(parsed));
                        
                    } else if(auto ptr = state.named_entity(parsed.name);
                              ptr != nullptr)
                    {
                        apply_modifier_to_object(parsed.name, Layout::Ptr(ptr), parsed);
                        
                    } else {
                        Print("Unknown Action: ", unhover_action);
                    }
                    
                } catch(const std::exception& ex) {
                    FormatExcept("error using action ", unhover_action, ": ", ex.what());
                }
            }
            
        }, hover_handle);
        
        ptr->add_custom_data(hover_name, (void*)handle.get());
    }

    if(obj.count("tooltip")
       && ptr
       && ptr.is<Entangled>())
    {
        //auto tooltip = obj.at("tooltip").get<std::string>();
        auto tooltip = get(std::string(), "tooltip");
        
        if(auto pattern = state.pattern().get(hash, "tooltip");
           pattern.has_value()
           || not tooltip.empty())
        {
            if(pattern.has_value())
                tooltip = pattern.value()->realize(context, state);
            else
                tooltip = parse_text(tooltip, context, state);
            
            auto entangled = ptr.get_smart();
            //auto entangled = derived_ptr<Entangled>(ptr).get_smart();
            entangled->add_custom_data("tooltip", (void*)new std::string(tooltip), [](void*p) {
                delete (std::string*)p;
            });
            
            if(auto handler = state._current_object_handler.lock();
                handler)
            {
                handler->register_tooltipable(entangled);
                ptr->on_delete([_handler = state._current_object_handler, ptr = std::weak_ptr(entangled)]()
                {
                   auto handler = _handler.lock();
                   if(not handler)
                       return;

                   auto lock = ptr.lock();
                   if(not lock)
                       return;

                   handler->unregister_tooltipable(lock);
                });
            }
        }
    }
    
    if(obj.count("drag") || obj.count("click") || obj.count("deselect")) {
        auto run_action = [](const PreAction& action, const Context& context, State& state) {
            auto parsed = action.parse(context, state);
            if(auto it = context.actions.find(parsed.name);
               it != context.actions.end())
            {
                it->second(std::move(parsed));
            } else
                Print("Unknown Action [", parsed.name, "]: ", action);
        };
        
        if(obj.count("drag")) {
            auto action = PreAction::fromStr(obj.at("drag").get<std::string>());

            // A drag action owns the button lifecycle even when the object itself
            // does not move. Keep MBUTTON from bubbling into an interactive parent.
            static constexpr auto capture_handle_name = "_dynamic_drag_capture_handle";
            auto capture_handle = (Drawable::callback_handle_t::element_type*)ptr->custom_data(capture_handle_name);
            auto capture = ptr->add_event_handler_replace(
                EventType::MBUTTON,
                [](Event) {},
                capture_handle);
            ptr->add_custom_data(capture_handle_name, (void*)capture.get());

            static constexpr auto handle_name = "_dynamic_drag_handle";
            auto handle = (Drawable::callback_handle_t::element_type*)ptr->custom_data(handle_name);
            auto h = bind_event_with_state(ptr, EventType::DRAG, state._current_object_handler, context, [action, run_action](Event, const Context& context, State& state) {
                try {
                    run_action(action, context, state);
                } catch(const std::exception& ex) {
                    FormatExcept("error using action ", action, ": ", ex.what());
                }
            }, handle);

            ptr->add_custom_data(handle_name, (void*)h.get());
        }
        
        if(obj.count("click")) {
            auto action = PreAction::fromStr(obj.at("click").get<std::string>());
            static constexpr auto handle_name = "_click_handle";
            auto handle = (Drawable::callback_handle_t::element_type*)ptr->custom_data(handle_name);
            auto h = bind_event_with_state(ptr, EventType::MBUTTON, state._current_object_handler, context, [action, run_action](Event event, const Context& context, State& state)
            {
                if(not event.mbutton.pressed && event.mbutton.started_here) {
                    try {
                        run_action(action, context, state);
                    } catch(const std::exception& ex) {
                        FormatExcept("error using action ", action, ": ", ex.what());
                    }
                }
            }, handle);
            ptr->add_custom_data(handle_name, (void*)h.get());
        }
        
        if(obj.count("deselect")) {
            auto action = PreAction::fromStr(obj.at("deselect").get<std::string>());
            static constexpr auto handle_name = "_deselect_handle";
            auto handle = (Drawable::callback_handle_t::element_type*)ptr->custom_data(handle_name);
            auto h = bind_event_with_state(ptr, EventType::SELECT, state._current_object_handler, context, [action, run_action](Event event, const Context& context, State& state)
            {
                //Print("Caught deselect event ", event.select.selected);
                if(not event.select.selected) {
                    try {
                        run_action(action, context, state);
                    } catch(const std::exception& ex) {
                        FormatExcept("error using action ", action, ": ", ex.what());
                    }
                }
            }, handle);
            ptr->add_custom_data(handle_name, (void*)h.get());
        }
    }
    
    ptr->add_custom_data("object_index", (void*)hash);
    //Print("adding object_index to ",ptr->type()," with index ", hash, " for ", (uint64_t)ptr.get());
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::combobox>() {
    throw std::invalid_argument("Combobox not implemented.");
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::line>()
{
    Layout::Ptr ptr;
    auto line_color = has("color")
        ? get(Color{White}, "color")
        : get(Color{White}, "line");
    auto thickness = get(Float2_t{1}, "thickness");
    auto closed = get(false, "closed");

    if(obj.count("from") && obj.count("to")) {
        auto from = get(Vec2{}, "from");
        auto to = get(Vec2{}, "to");

        ptr = Layout::Make<Line>{Line::Point_t{from}, Line::Point_t{to}, LineClr{line_color}, Line::Thickness_t{thickness}};

    } else if(obj.count("points")) {
        auto points = get(std::vector<Vec2>{}, "points");
        ptr = Layout::Make<Line>{Line::Points_t{points}, LineClr{line_color}, Line::Thickness_t{thickness}, LineClosed{closed}};
    } else
        throw InvalidArgumentException("Need to specify points somehow.");

    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::image>()
{
    Image::Ptr img;
    
    if(obj.count("path") && obj.at("path").is_string()) {
        std::string raw = obj.at("path").get<std::string>();
        if(utils::contains(raw, "{")) {
            state.pattern().set(hash, "path", pattern::UnresolvedStringPattern::prepare(raw)); //Pattern{raw, {}});
            
        } else {
            auto path = file::Path(raw);
            if(path.exists() && not path.is_folder()) {
                auto modified = path.last_modified();
                
                if(state._image_cache.contains(path.str())) {
                    auto &entry = state._image_cache.at(path.str());
                    if(std::get<0>(entry) != modified) {
                        // have to reload since the file changed
                        img = load_image(path);
                        if(not img)
                            throw U_EXCEPTION("Cannot load image at ", path,".");
                        
                        // successfully loaded, refresh entry
                        std::get<0>(entry) = modified;
                        std::get<1>(entry) = Image::Make(*img);
                        
                    } else {
                        // no need to reload... already up to date
                        img = Image::Make(*std::get<1>(entry));
                    }
                    
                } else {
                    img = load_image(path);
                    if(not img)
                        throw U_EXCEPTION("Cannot load image at ", path,".");
                    
                    state._image_cache[path.str()] = {modified, Image::Make(*img)};
                }
                
            } else
                throw U_EXCEPTION("Image at ",path," does not exist.");
        }
    }
    
    if(img) {
        return Layout::Make<ExternalImage>{std::move(img)};
    } else {
        return Layout::Make<ExternalImage>{};
    }
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::vlayout>()
{
    std::vector<Layout::Ptr> children;
    if(obj.count("children")) {
        IndexScopeHandler handler{state._current_index};
        for(auto &child : obj.at("children").get_array()) {
            auto ptr = parse_object(gui, child.get_object(), context, state, context.defaults);
            if(ptr) {
                children.push_back(ptr);
            }
        }
    }
    
    auto ptr = Layout::Make<VerticalLayout>{std::move(children), MinSize{get(Size2(), "min_size")}}();
    if(obj.count("align")) {
        if(obj.at("align").is_string()) {
            std::string align = obj.at("align").get<std::string>();
            if(align == "left") {
                ptr.to<VerticalLayout>()->set_policy(VerticalLayout::Policy::LEFT);
            } else if(align == "center") {
                ptr.to<VerticalLayout>()->set_policy(VerticalLayout::Policy::CENTER);
            } else if(align == "right") {
                ptr.to<VerticalLayout>()->set_policy(VerticalLayout::Policy::RIGHT);
            } else FormatWarning("Unknown alignment: ", align);
        }
    }
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::hlayout>()
{
    std::vector<Layout::Ptr> children;
    
    if(obj.count("children")) {
        IndexScopeHandler handler{state._current_index};
        for(auto &child : obj.at("children").get_array()) {
            auto ptr = parse_object(gui, child.get_object(), context, state, context.defaults);
            if(ptr) {
                children.push_back(ptr);
            }
        }
    }
    
    auto ptr = Layout::Make<HorizontalLayout>{std::move(children), MinSize{get(Size2(), "min_size")}}();
    if(obj.count("align")) {
        if(obj.at("align").is_string()) {
            std::string align = obj.at("align").get<std::string>();
            if(align == "top") {
                ptr.to<HorizontalLayout>()->set_policy(HorizontalLayout::Policy::TOP);
            } else if(align == "center") {
                ptr.to<HorizontalLayout>()->set_policy(HorizontalLayout::Policy::CENTER);
            } else if(align == "bottom") {
                ptr.to<HorizontalLayout>()->set_policy(HorizontalLayout::Policy::BOTTOM);
            } else FormatWarning("Unknown alignment: ", align);
        }
    }
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::floatinglayout>()
{
    std::vector<Layout::Ptr> children;
    if(obj.count("children")) {
        IndexScopeHandler handler{state._current_index};
        for(auto& child : obj.at("children").get_array()) {
            auto ptr = parse_object(gui, child.get_object(), context, state, context.defaults);
            if(ptr)
                children.push_back(ptr);
        }
    }

    auto policy = FloatingLayout::Policy::HorizontalFirst;
    const auto policy_name = utils::lowercase(get(std::string("horizontal-first"), "policy"));
    if(policy_name == "vertical-first")
        policy = FloatingLayout::Policy::VerticalFirst;
    else if(policy_name != "horizontal-first")
        throw InvalidArgumentException("Unknown floatinglayout policy: ", policy_name);

    return Layout::Make<FloatingLayout>{std::move(children), policy, attr::SizeLimit{max_size}, MinSize{get(Size2(), "min_size")}};
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::gridlayout>()
{
    std::vector<Layout::Ptr> rows;
    GridLayout::HPolicy halign{GridLayout::HPolicy::LEFT};
    GridLayout::VPolicy valign{GridLayout::VPolicy::TOP};
    {
        auto _valign = utils::lowercase(get(std::string("top"), "valign"));
        auto _halign = utils::lowercase(get(std::string("left"), "halign"));
        if(_valign == "bottom")
            valign = GridLayout::VPolicy::BOTTOM;
        if(_valign == "center")
            valign = GridLayout::VPolicy::CENTER;
        if(_halign == "right")
            halign = GridLayout::HPolicy::RIGHT;
        if(_halign == "center")
            halign = GridLayout::HPolicy::CENTER;
    }
    
                
    if(obj.count("children")) {
        for(auto &row : obj.at("children").get_array()) {
            if(row.is_array()) {
                std::vector<Layout::Ptr> cols;
                for(auto &cell : row.get_array()) {
                    if(cell.is_array() || cell.is_object()) {
                        std::vector<Layout::Ptr> objects;
                        IndexScopeHandler handler{state._current_index};
                        if(cell.is_object()) {
                            // only a single object
                            auto ptr = parse_object(gui, cell.get_object(), context, state, context.defaults);
                            if(ptr)
                                objects.push_back(ptr);
                            
                        } else {
                            for(auto& obj : cell.get_array()) {
                                auto ptr = parse_object(gui, obj.get_object(), context, state, context.defaults);
                                if(ptr) {
                                    objects.push_back(ptr);
                                }
                            }
                        }
                        
                        cols.emplace_back(Layout::Make<Layout>{std::move(objects), attr::Margins{0,0,0,0}});
                        cols.back()->set_name("Col");
                        cols.back().to<Layout>()->update();
                        cols.back().to<Layout>()->update_layout();
                        cols.back().to<Layout>()->auto_size();
                    }
                }
                rows.emplace_back(Layout::Make<Layout>{std::move(cols), attr::Margins{0, 0, 0, 0}});
                rows.back()->set_name("Row");
                rows.back().to<Layout>()->update();
                rows.back().to<Layout>()->update_layout();
                rows.back().to<Layout>()->auto_size();
            }
        }
    }
    
    return Layout::Make<GridLayout>{valign, halign, std::move(rows), VerticalClr{vertical_clr}, HorizontalClr{horizontal_clr}, CellFillClr{cellFillClr}, CellLineClr{cellLineClr}, CellFillInterval{cellFillInterval}, MinCellSize{minCellSize}};
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::collection>()
{
    std::vector<Layout::Ptr> children;
    
    if(obj.count("children")) {
        //IndexScopeHandler handler{state._current_index};
        for(auto &child : obj.at("children").get_array()) {
            //Print("collection: ", child.dump());
            auto ptr = parse_object(gui, child.get_object(), context, state, context.defaults);
            if(ptr) {
                children.push_back(ptr);
            }
        }
    }
    
    auto ptr = Layout::Make<Layout>{std::move(children)}();
    ptr->set_name("collection");
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::settings>()
{
    Layout::Ptr ptr;
    std::string var;
    if(obj.contains("var")) {
        auto input = obj.at("var").get<std::string>();
        var = parse_text(input, context, state);
        if(var != input) {
            state.pattern().set(hash, "var", pattern::UnresolvedStringPattern::prepare(input)); //Pattern{input, {}});
        }
    } else
        throw U_EXCEPTION("settings field should contain a 'var'.");
    
    bool invert{false};
    if(obj.contains("invert") && obj.at("invert").is_boolean()) {
        invert = obj.at("invert").get<bool>();
    }
    
    {
        ptr = Layout::Make<HorizontalLayout>{Loc(), Box{0, 0, 0, 0}, Margins{0,0,0,0}};
        
        auto hashed = state.get_monostate(hash, ptr);
        //Print("* creating hash ", hash, " for ", hex(ptr.get()));
        const bool is_local_setting = Context::is_local_setting_name(var);
        std::string field_var = var;
        sprite::Map* local_settings = nullptr;
        std::string local_alias;
        if(is_local_setting) {
            auto handler = state._current_object_handler.lock();
            if(not handler)
                throw InvalidArgumentException("Cannot get current handler to create ", obj);
            context.update_local_setting(handler.get(), var, [var](sprite::Reference& ref) {
                if(not ref.valid())
                    throw U_EXCEPTION("DynamicGUI locals have no parameter named ", var,".");
            });

            field_var = std::string(Context::local_setting_key(var));
            local_settings = &context.local_settings;
            local_alias = context.local_setting_alias(var).value_or(std::string{});
        }
        
        if(var.empty()
           || not hashed->_value_box
           || (hashed->_var_cache
               && (var != hashed->_var_cache->_var
                   || local_alias != hashed->_var_cache->_local_alias
                   || invert != hashed->_var_cache->_invert)))
        {
            hashed->_value_box = LabeledField::Make({}, gui, field_var, local_settings, state, *this, invert);
            if(not hashed->_value_box) {
                std::string type_name = "(null)";
                if(is_local_setting) {
                    auto handler = state._current_object_handler.lock();
                    if(handler) {
                        context.update_local_setting(handler.get(), var, [&](sprite::Reference& ref) {
                            if(ref.valid())
                                type_name = ref.get().type_name();
                        });
                    }
                } else {
                    auto v = GlobalSettings::write_value<NoType>(var);
                    if(v.valid())
                        type_name = v.get().type_name();
                }
                FormatWarning("Cannot create representative of field ", var, " when creating controls for type ", type_name,".");
                return nullptr;
            }
            
            hashed->_var_cache = VarCache{
                ._var = var,
                ._local_alias = local_alias,
                ._invert = invert,
                ._obj = obj
            };
            
        } else {
            if(is_local_setting) {
                auto handler = state._current_object_handler.lock();
                if(not handler)
                    throw InvalidArgumentException("Cannot get current handler to create ", obj);
                context.update_local_setting(handler.get(), var, [var](sprite::Reference& ref) {
                    if(not ref.valid())
                        throw U_EXCEPTION("DynamicGUI locals have no parameter named ", var,".");
                });
            } else {
                auto ref = GlobalSettings::write_value<NoType>(var);
                if(not ref.valid())
                    throw U_EXCEPTION("GlobalSettings has no parameter named ", var,".");
            }
            hashed->_value_box->update_ref_in_main_thread();
            hashed->_var_cache->_obj = obj;
            hashed->_var_cache->_var = var;
            hashed->_var_cache->_local_alias = local_alias;
            hashed->_var_cache->_invert = invert;
            hashed->_var_cache->_cached_ptr = std::weak_ptr(hashed->_value_box->representative().get_smart());
        }
        
        auto& ref = hashed->_value_box;
        
        if(var.empty()) {
            // combobox?
            auto combo = static_cast<LabeledCombobox*>(ref.get());
            if(combo) {
                auto parm = combo->_combo->parameter();
                ref->replace_ref(parm);
                
                if(obj.contains("cleartext")
                   && obj.at("cleartext").is_string())
                {
                    
                    combo->set(ClearText_t{ get(std::string(""), "cleartext") });
                }
            }
        }
        
        auto r = ref->ref();
        hashed->_var_cache->_value = r.valid()
                                     ? r.get().valueString()
                                     : "null";
        if(obj.contains("desc")) {
            ref->set_description(obj.at("desc").get<std::string>());
        }

        ref->set(font);
        ref->set(attr::FillClr{fill});
        ref->set(attr::LineClr{line});
        
        Placeholder_t placeholder{ get(std::string("Please select..."), "placeholder") };
        Postfix postfix { get(std::string(), "postfix") };
        ref->set(postfix);
        if(scale != Vec2(1)) ref->set(attr::Scale{scale});
        if(pos != Vec2(0))
            ptr->set(attr::Loc{pos});
        if(size != Vec2(0))
            ref->set(attr::Size{size});
        
        LabelAutoSize_t auto_limit_size{ get(LabelAutoSize_t{true}, "auto_limit_size") };
        ref->set(auto_limit_size);

        AlwaysOpen_t always_open{ get(AlwaysOpen_t{false}, "always_open") };
        ref->set(always_open);
        
        ref->set(placeholder);
        
        if(origin != Vec2(0)) ref->set(attr::Origin{origin});
        if(max_size != Vec2(0)) ref->set(attr::SizeLimit{max_size});
        ref->set(attr::TextClr{textClr});
        ref->set(attr::HighlightClr{highlight_clr});
        ref->set(corners);
        
        {
            auto &p = obj.contains("label") && obj.at("label").is_object()
                        ? obj.at("label").get_object()
                        : empty;
            
            LabelLineColor_t line_clr{ dyn::get(state, p, Color(200,200,200,200), "line", hash, "label_")};
            ref->set(line_clr);
            const bool path_editor = ref->representative().is<CustomDropdown>();
            // Both attributes paint the path text field. Bind only the explicit label fill when present.
            if(path_editor && p.contains("fill"))
                hashed->patterns.erase("fill");
            LabelFillClr_t fill_clr{ dyn::get(state, p, path_editor ? fill : Color(50,50,50,200), "fill", hash, "label_")};
            ref->set(fill_clr);
            LabelColor_t color{ dyn::get(state, p, Color(225,225,225,200), "color", hash, "label_")};
            ref->set(color);
            
            LabelFont_t label_font{parse_font(p, Font(0.6), "font")};
            ref->set(label_font);
            
            if(p.contains("corners")) {
                CornerFlags corners{ dyn::get(state, p, CornerFlags{}, "corners", hash, "label_") };
                ref->set(LabelCornerFlags{corners});
            }
            
            LabelDims_t label_dims{ dyn::get(state, p, Size2(), "size", hash, "label_")};
            if(not label_dims.empty())
                ref->set(label_dims);
        }
        
        {
            auto &p = obj.contains("list") && obj.at("list").is_object()
                        ? obj.at("list").get_object()
                        : empty;
            
            ListLineClr_t line_clr{ dyn::get(state, p, Color(200,200,200,200), "line", hash, "list_")};
            ref->set(line_clr);
            ListFillClr_t fill_clr{ dyn::get(state, p, Color(50,50,50,200), "fill", hash, "list_")};
            ref->set(fill_clr);
            ListDims_t list_dims{ dyn::get(state, p, Size2(100,200), "size", hash, "list_") };
            ref->set(list_dims);
            ItemFont_t item_font{parse_font(p, Font(0.6), "font")};
            ref->set(item_font);
        }
        
        std::vector<Layout::Ptr> objs;
        ref->add_to(objs);
        ptr.to<HorizontalLayout>()->set(std::move(objs));
        
        if(auto handler = state._current_object_handler.lock();
           handler)
        {
            handler->register_tooltipable(ref, ptr.get_smart());
            ref->register_delete_callback([_handler = state._current_object_handler, ptr = std::weak_ptr(ref)]()
            {
                auto handler = _handler.lock();
                if(not handler)
                    return;

                auto lock = ptr.lock();
                if(not lock)
                    return;

                handler->unregister_tooltipable(lock);
            });
        }
    }
    
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::button>()
{
    std::string text = get(std::string(), "text");
    Disabled_t disabled = get(Disabled_t{false}, "disabled");
    auto ptr = Layout::Make<Button>{attr::Str(text), attr::Scale(scale), attr::Origin(origin), font, disabled}();
    
    if(obj.count("action"))
    {
        auto action = PreAction::fromStr(obj.at("action").get<std::string>());
        
        ptr->on_click(
          bind_with_state<Event>(state._current_object_handler, context, [action](Event, const Context& context, State& state) {
              try {
                  auto parsed = action.parse(context, state);
                  if(auto it = context.actions.find(parsed.name);
                     it != context.actions.end())
                  {
                      it->second(std::move(parsed));
                  } else
                      Print("Unknown Action ",parsed.name," from ", action,".");
                  
              } catch(const std::exception& ex) {
                  FormatWarning(ex.what()); /// we cannot abort here since this is the main thread with no protections applied
              }
          })
        );
    }
    
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::checkbox>()
{
    std::string text = get(std::string(), "text");
    bool checked = get(false, "checked");
    
    auto ptr = Layout::Make<Checkbox>{attr::Str(text), attr::Checked(checked), font}();
    
    if(obj.count("action")) {
        auto action = PreAction::fromStr(obj.at("action").get<std::string>());
        auto snapshot = state._current_object_handler.lock()->capture_scoped_variable_values();
        ptr.to<Checkbox>()->on_change(
            bind_with_state(state._current_object_handler, context,
                [action](const Context& context, State& state)
                {
                    try {
                        auto parsed = action.parse(context, state);
                        if(auto it = context.actions.find(parsed.name);
                           it != context.actions.end())
                        {
                            it->second(std::move(parsed));
                        } else
                            Print("Unknown Action: ", action);
                    } catch(const std::exception& ex) {
                        FormatWarning(ex.what()); /// we cannot abort here since this is the main thread with no protections applied
                    }
                }
            )
        );
    }
    
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::textfield>()
{
    std::string text = get(std::string(), "text");
    auto placeholder = get(std::string(), "placeholder");

    auto ptr = Layout::Make<Textfield>{attr::Str(text), attr::Scale(scale), attr::Origin(origin), attr::Placeholder_t(placeholder), font}();
    auto textfield = ptr.to<Textfield>();
    auto bind_text_action = [&](const char* field, auto&& apply) {
        if(!obj.count(field))
            return;

        const auto action = PreAction::fromStr(obj.at(field).get<std::string>());
        apply(
            bind_with_state(state._current_object_handler, context,
                [action, textfield](const Context& context, State& state) {
                    try {
                        if(auto handler = state._current_object_handler.lock()) {
                            auto scope = handler->scope();
                            scope.set("text", textfield->text());
                            auto parsed = action.parse(context, state);
                            if(auto it = context.actions.find(parsed.name);
                               it != context.actions.end())
                            {
                                it->second(std::move(parsed));
                            } else
                                Print("Unknown Action: ", parsed);
                        } else {
                            auto parsed = action.parse(context, state);
                            if(auto it = context.actions.find(parsed.name);
                               it != context.actions.end())
                            {
                                it->second(std::move(parsed));
                            } else
                                Print("Unknown Action: ", parsed);
                        }
                    } catch(const std::exception& ex) {
                        FormatWarning(ex.what()); /// we cannot abort here since this is the main thread with no protections applied
                    }
                }
            )
        );
    };

    bind_text_action("action", [textfield](auto&& fn) {
        textfield->on_enter(std::forward<decltype(fn)>(fn));
    });
    bind_text_action("on_text_changed", [textfield](auto&& fn) {
        textfield->on_text_changed(std::forward<decltype(fn)>(fn));
    });
    
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::stext>()
{
    std::string text = get(std::string(), "text");
    StaticText::FadeOut_t fade_out{get(0.f, "fade_out")};
    StaticText::Shadow_t shadow{get(0.f, "shadow")};
    Alpha alpha{get(1.f, "alpha")};
    
    return Layout::Make<StaticText>{
         Str{text},
         attr::Scale(scale),
         attr::Loc(pos),
         attr::Origin(origin),
         font,
         fade_out,
         shadow,
         attr::Margins(pad),
         attr::Name{text},
         attr::SizeLimit{max_size},
         alpha
    };
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::rect>() {
    auto ptr = Layout::Make<Rect>{attr::Scale(scale), attr::Loc(pos), attr::Size(size), attr::Origin(origin), FillClr{fill}, LineClr{line}}();
    
    
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::text>()
{
    Text::Shadow_t shadow{get(0.f, "shadow")};
    auto text = get(std::string(), "text");
    return Layout::Make<Text>{Str{text}, attr::Scale(scale), attr::Loc(pos), attr::Origin(origin), font, shadow, Name{text}};
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::circle>()
{
    Layout::Ptr ptr;
    Radius radius {get(5.f, "radius")};
    ptr = Layout::Make<Circle>{attr::Scale(scale), attr::Loc(pos), radius, attr::Origin(origin), attr::FillClr{fill}, attr::LineClr{line}};

    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::each>()
{
    Layout::Ptr ptr;
    if(obj.count("do")) {
        auto &child = obj.at("do");
        if(obj.count("var") && obj.at("var").is_string() && child.is_object()) {
            //Print("collection: ", child.dump());
            // all successfull, add collection:
            
            ptr = Layout::Make<PlaceinLayout>{std::vector<Layout::Ptr>{}};
            ptr->set_name("foreach<"+obj.at("var").get<std::string>()+" "+Meta::toStr(hash)+">");
            
            state.register_variant(hash, ptr, LoopBody{
                .variable = obj.at("var").get<std::string>(),
                .item_name = obj.count("as") && obj.at("as").is_string()
                    ? obj.at("as").get<std::string>()
                    : "i",
                .child = child.get_object()
            });
        }
    }
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::list>()
{
    Layout::Ptr ptr;
    if(obj.count("var") && obj.at("var").is_string() && obj.count("template")) {
        auto &child = obj.at("template");
        if(child.is_object()) {
            //Print("collection: ", child.dump());
            // all successfull, add collection:
#ifndef NDEBUG
            auto copy = std::make_unique<State>();
            copy->_current_object_handler = state._current_object_handler;
#endif
            
            ptr = Layout::Make<ScrollableList<DetailTooltipItem>>{Box{pos, size}};
            auto exp = glz::read_json<ListContents::ItemTemplate>(child);
            
            auto body = state.register_variant(hash, ptr, ListContents{
                .variable = obj.at("var").get<std::string>(),
                .item = std::move(exp.value())
#ifndef NDEBUG
                ,._state = std::move(copy)
#endif
            });
            
            ptr.to<ScrollableList<DetailTooltipItem>>()->on_select([&, body = std::weak_ptr(body)](size_t index, const auto &)
            {
                auto lock = body.lock();
                if(not lock)
                    return;
                
                lock->apply_if<ListContents>([index](ListContents& contents){
                    if(contents.on_select_actions.contains(index)) {
                        std::get<1>(contents.on_select_actions.at(index))();
                    }
                });
            });
            ptr->set_name("list<"+obj.at("var").get<std::string>()+" "+Meta::toStr(hash)+">");
            
        }
        
    } else if(obj.count("items") && obj.at("items").is_array()) {
        auto& child = obj.at("items").get_array();
        
        ptr = Layout::Make<ScrollableList<DetailTooltipItem>>{Box{pos, size}};
        std::vector<PreAction> actions;
        
        ManualListContents contents;
        
        for(auto &item : child) {
            if(item.is_object()) {
                try {
                    auto text    = item.contains("text")
                                   && item["text"].is_string()
                                        ? item["text"].get<std::string>()
                                        : "";
                    auto detail  = item.contains("detail")
                                   && item["detail"].is_string()
                                        ? item["detail"].get<std::string>()
                                        : "";
                    auto tooltip = item.contains("tooltip")
                                   && item["tooltip"].is_string()
                                        ? item["tooltip"].get<std::string>()
                                        : "";
                    auto action  = item.contains("action")
                                   && item["action"].is_string()
                                        ? item["action"].get<std::string>()
                                        : "";
                    std::variant<bool, pattern::UnresolvedStringPattern> disabled;
                    std::variant<bool, std::string> disabled_raw;
                    
                    if(item.contains("disabled")
                       && item["disabled"].is_boolean())
                    {
                        disabled = item["disabled"].get<bool>();
                        disabled_raw = item["disabled"].get<bool>();
                        
                    } else if(item.contains("disabled")
                              && item["disabled"].is_string())
                    {
                        disabled_raw = item["disabled"].get<std::string>();
                        disabled = pattern::UnresolvedStringPattern::prepare( item["disabled"].get<std::string>());
                    }
                    
                    actions.push_back(PreAction::fromStr(action));
                    //Print("list item: ", text, " ", action);
                    contents.items.emplace_back(
                        pattern::UnresolvedStringPattern::prepare(detail),
                        pattern::UnresolvedStringPattern::prepare(tooltip),
                        pattern::UnresolvedStringPattern::prepare(text),
                        std::move(disabled)
                    );
                    contents.rendered.emplace_back(text,
                                                   detail,
                                                   tooltip,
                                                   disabled_raw);
                    
                } catch(const std::exception& ex) {
                    actions.push_back(PreAction());
                    contents.items.emplace_back(
                       pattern::UnresolvedStringPattern::prepare(ex.what()),
                       pattern::UnresolvedStringPattern::prepare(""),
                       pattern::UnresolvedStringPattern::prepare("Error"),
                       true
                    );
                    contents.rendered.emplace_back("Error",
                                                   ex.what(),
                                                   "",
                                                   true);
                }
            }
        }
        
        ptr.to<ScrollableList<DetailTooltipItem>>()->set_items(contents.rendered);
        ptr.to<ScrollableList<DetailTooltipItem>>()->on_select(
          bind_with_state<size_t, const DetailTooltipItem&>(state._current_object_handler, context,
              [actions](size_t index, const DetailTooltipItem&, const Context& context, State& state)
              {
                  if(index >= actions.size()) {
                      FormatWarning("Cannot select invalid index: ", index, " from ", actions);
                      return;
                  }
                  
                  auto& action = actions.at(index);
                  auto parsed = action.parse(context, state);
                  if(auto it = context.actions.find(parsed.name);
                     it != context.actions.end())
                  {
                      it->second(std::move(parsed));
                  } else {
                      Print("Unknown action ", action);
                  }
              }
          )
        );
        
        state.register_variant(hash, ptr, std::move(contents));
    }
    else {
        throw InvalidArgumentException("Need to provide 'var' and 'template' or 'items' in order to set up a list.");
    }
    
    if(ptr) {
        auto list = ptr.to<ScrollableList<DetailTooltipItem>>();
        
        Placeholder_t placeholder{get(std::string(), "placeholder")};
        list->set(placeholder);
        
        Alternating_t alternate{get(false, "alternate")};
        list->set(alternate);
        list->set(LineClr{Red});
        
        {
            auto &p = obj.contains("label") && obj.at("label").is_object()
                        ? obj.at("label").get_object()
                        : empty;
            
            LabelLineColor_t line_clr{ dyn::get(state, p, Color(200,200,200,200), "line", hash, "label_")};
            list->set(line_clr);
            LabelFillClr_t fill_clr{ dyn::get(state, p, Color(50,50,50,200), "fill", hash, "label_")};
            list->set(fill_clr);
            LabelColor_t color{ dyn::get(state, p, Color(50,50,50,200), "color", hash, "label_")};
            list->set(color);
            
            LabelFont_t label_font{parse_font(p, Font(0.75), "font")};
            list->set(label_font);
            
            Str folded_label{dyn::get(state, p, std::string(), "text", hash, "label_")};
            if(not folded_label.empty())
                list->set(folded_label);
            
            LabelCornerFlags corners{dyn::get(state, p, LabelCornerFlags(), "corners", hash, "label_")};
            list->set(corners);
        }

        {
            auto &p = obj.contains("list") && obj.at("list").is_object()
                        ? obj.at("list").get_object()
                        : empty;
            
            ListLineClr_t line_clr{ dyn::get(state, p, Color(200,200,200,200), "line", hash, "list_")};
            list->set(line_clr);
            ListFillClr_t fill_clr{ dyn::get(state, p, Color(50,50,50,200), "fill", hash, "list_")};
            list->set(fill_clr);
            ListDims_t list_dims{ dyn::get(state, p, Size2(100,200), "size", hash, "list_") };
            list->set(list_dims);
        }
        
        {
            auto &p = obj.contains("item") && obj.at("item").is_object()
                        ? obj.at("item").get_object()
                        : empty;
            
            list->set(ItemPadding_t{ dyn::get(state, p, Vec2(15), "pad", hash, "item_") });
            list->set(ItemFont_t{parse_font(p, Font(0.75), "font")});
            list->set(ItemFillClr_t{ dyn::get(state, p, Transparent, "fill", hash, "item_") });
            list->set(ItemLineColor_t{ dyn::get(state, p, Transparent, "line", hash, "item_") });
            list->set(ItemTextClr_t{ dyn::get(state, p, Color(50,50,50,220), "color", hash, "item_") });
            list->set(ItemCornerFlags{ dyn::get(state, p, CornerFlags::Rounded(CornerFlags::DefaultRadius), "corners", hash, "item_") });
        }
        
        {
            auto &p = obj.contains("detail") && obj.at("detail").is_object()
                        ? obj.at("detail").get_object()
                        : empty;
            
            list->set(DetailColor_t{ dyn::get(state, p, Gray, "color", hash, "detail_") });
            list->set(DetailFont_t{parse_font(p, Font(0.55, Align::Center), "font")});
        }
        
        Foldable_t foldable{get(false, "foldable")};
        Folded_t folded{get(false, "folded")};
        
        if(foldable) {
            list->set(foldable);
            list->set(folded);
        }
    }
    
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::taglist>()
{
    if(not obj.contains("var"))
        throw InvalidArgumentException("taglist requires a 'var' string-list source.");

    const bool has_add_action = obj.contains("add_action") && obj.at("add_action").is_string();
    const bool has_remove_action = obj.contains("remove_action") && obj.at("remove_action").is_string();
    if(has_add_action && not obj.contains("catalog"))
        throw InvalidArgumentException("taglist with add_action requires a 'catalog' string-list source.");

    auto ptr = Layout::Make<TagList>{}();
    auto tag_list = ptr.to<TagList>();
    tag_list->set(attr::SizeLimit{max_size});
    tag_list->set(TagList::AllowNew_t{get(true, "allow_new")});
    tag_list->set(TagList::MatchThreshold_t{get(1.f, "match_threshold")});

    if(obj.contains("item") && obj.at("item").is_object()) {
        const auto& item = obj.at("item").get_object();
        tag_list->set(ItemFont_t{parse_font(item, Font(0.65f))});
        tag_list->set(ItemPadding_t{dyn::get(state, item, Vec2{8, 4}, "pad", hash, "item_")});
        tag_list->set(ItemLineColor_t{dyn::get(state, item, Transparent, "line", hash, "item_")});
        tag_list->set(ItemTextClr_t{dyn::get(state, item, White, "color", hash, "item_")});
        //tag_list->set(dyn::get(state, item, CornerFlags_t{CornerFlags::Rounded(8)}, "corners", hash, "item_"));
        tag_list->set(ItemCornerFlags{ dyn::get(state, item, CornerFlags::Rounded(CornerFlags::DefaultRadius), "corners", hash, "item_") });
        if(item.contains("fill")) {
            const auto fill = dyn::get(state, item, Transparent, "fill", hash, "item_");
            if(not state.pattern().get(hash, "item_fill").has_value())
                tag_list->set(ItemFillClr_t{fill});
        }
    }

    if(obj.contains("input") && obj.at("input").is_object()) {
        const auto& input = obj.at("input").get_object();
        tag_list->set(LabelDims_t{dyn::get(state, input, Size2{150, 28}, "size", hash, "input_")});
        tag_list->set(ListDims_t{dyn::get(state, input, Size2{220, 180}, "list_size", hash, "input_")});
        tag_list->set(Placeholder_t{dyn::get(state, input, std::string("Add tag..."), "placeholder", hash, "input_")});
        tag_list->set(LabelFont_t{parse_font(input, Font(0.65f))});
        tag_list->set(LabelFillClr_t{dyn::get(state, input, White.alpha(210), "fill", hash, "input_")});
        tag_list->set(LabelLineColor_t{dyn::get(state, input, White.alpha(50), "line", hash, "input_")});
        tag_list->set(LabelColor_t{dyn::get(state, input, Black, "color", hash, "input_")});
    }

    if(has_add_action) {
        const auto action = PreAction::fromStr(obj.at("add_action").get<std::string>());
        auto bound = bind_with_state<std::string>(state._current_object_handler, context,
            [action](const std::string& tag, const Context& context, State& state) {
                try {
                    if(auto handler = state._current_object_handler.lock()) {
                        auto scope = handler->scope();
                        scope.set("tag", tag);
                        auto parsed = action.parse(context, state);
                        if(parsed.parameters.empty())
                            parsed.parameters = {tag};
                        if(auto it = context.actions.find(parsed.name); it != context.actions.end())
                            it->second(std::move(parsed));
                        else
                            FormatWarning("Unknown tag-list add action: ", parsed.name);
                    }
                } catch(const std::exception& e) {
                    FormatWarning("Cannot execute tag-list add action: ", e.what());
                }
            });
        tag_list->on_add([bound = std::move(bound)](const FrameTag& tag) mutable {
            bound(tag.toStr());
        });
    }

    if(has_remove_action) {
        const auto action = PreAction::fromStr(obj.at("remove_action").get<std::string>());
        auto bound = bind_with_state<size_t, std::string>(state._current_object_handler, context,
            [action](size_t index, std::string tag, const Context& context, State& state) {
                try {
                    if(auto handler = state._current_object_handler.lock()) {
                        auto scope = handler->scope();
                        scope.set("tag", tag);
                        scope.set("index", Meta::toStr(index));
                        auto parsed = action.parse(context, state);
                        if(parsed.parameters.empty())
                            parsed.parameters = {tag, Meta::toStr(index)};
                        if(auto it = context.actions.find(parsed.name); it != context.actions.end())
                            it->second(std::move(parsed));
                        else
                            FormatWarning("Unknown tag-list remove action: ", parsed.name);
                    }
                } catch(const std::exception& e) {
                    FormatWarning("Cannot execute tag-list remove action: ", e.what());
                }
            });
        tag_list->on_remove([bound = std::move(bound)](size_t index, const FrameTag& tag) mutable {
            bound(index, tag.toStr());
        });
    }

    glz::generic catalog_source = glz::generic::array_t{};
    if(obj.contains("catalog"))
        catalog_source = obj.at("catalog");
    state.register_variant(hash, ptr, TagListContents{
        .values = obj.at("var"),
        .catalog = std::move(catalog_source)
    });
    return ptr;
}

template <>
Layout::Ptr LayoutContext::create_object<LayoutType::condition>()
{
    Layout::Ptr ptr;
    if(obj.count("then")) {
        auto &_child = obj.at("then");
        if(obj.count("var") && obj.at("var").is_string() && _child.is_object()) {
            auto &child = _child.get_object();
            auto copy = std::make_unique<State>();
            copy->_current_object_handler = state._current_object_handler;
            
            // inc another two times to reserve our object
            //state._current_index.inc();
            //state._current_index.inc();
            
            ptr = Layout::Make<Fallthrough>{};
            //ptr->clear_delete_handlers();
            auto weak = std::weak_ptr(state.register_variant(hash, ptr, IfBody{
                .variable = pattern::UnresolvedStringPattern::prepare(obj.at("var").get<std::string>()),
                .__if = child,
                .__else = obj.contains("else") ? obj.at("else") : nullptr,
                ._assigned_hash = static_cast<size_t>(hash)//,
                //._state = std::move(copy)
            }));
        }
    }
    return ptr;
}

}
