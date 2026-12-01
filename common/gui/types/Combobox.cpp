#include "Combobox.h"
#include <gui/LabeledField.h>
#include <gui/ParseLayoutTypes.h>

namespace cmn::gui {
using namespace dyn;

auto default_value_of(std::string_view name) {
    return GlobalSettings::read_default_from_all(name);
}

void Combobox::init() {
    _dropdown = new Dropdown(Box(0, 0, 800, 28));
    if(_settings.label_font) _dropdown->set(*_settings.label_font);
    if(_settings.item_font) _dropdown->set(*_settings.item_font);
    auto keys = GlobalSettings::keys();
    
    std::vector<Dropdown::TextItem> items(keys.begin(), keys.end());
    for(auto &item :items) {
        //TextItem(const std::string& name = "", long ID = Item::INVALID_ID, const std::string& search = "", void *custom = NULL)
        auto docs = GlobalSettings::read_doc(item.name());
        if(docs) {
            item.set_docs(std::string{docs.value()});
        }
    }
    _dropdown->set_items(std::move(items));
    
    _dropdown->set(Textfield::OnClearText_t([this]{
        set_content_changed(true);
        _value = nullptr;
        set(ParmName{});
        if(_settings.on_select)
            _settings.on_select(ParmName{});
        update_value();
    }));
    _dropdown->on_select([this](auto, const Dropdown::TextItem & item){
        auto name = item.name();
        if(GlobalSettings::has_value(name)) {
            set(ParmName{name});
            if(_settings.on_select)
                _settings.on_select(ParmName{name});
        } else {
            set(ParmName{});
            if(_settings.on_select)
                _settings.on_select(ParmName{});
        }
        _dropdown->set_opened(false);
        if(_value) {
            _after_update.push_back([ptr = std::weak_ptr(_value->representative().get_smart())](){
                auto lock = ptr.lock();
                if(lock && lock->parent() && lock->parent()->stage())
                    lock->parent()->stage()->select(lock.get());
            });
        }
    });
    
    _reset_button = new Button(Str{"<sym>⮌</sym>"}, Size{25,28});
    _reset_button->on_click([this](auto){
        if(not _does_not_equal_default)
            return;
        
        auto name = parameter();
        if(name.empty())
            return;
        
        if(stage())
            stage()->do_hover(nullptr);
        
        auto v = GlobalSettings::read_default_from_all(name);
        if(v.valid()) {
            GlobalSettings::write([&](Configuration& config){
                v.get().copy_to(config.values);
            });
        } else {
            FormatWarning("Do not have a default value for ", name);
            return;
        }
    });
    
    _layout.set(Margins{0, 0, 0, 0});
    _layout.set_policy(HorizontalLayout::Policy::TOP);
    _layout.auto_size();
    //set_background(_settings.fill_clr, _settings.line_clr);
    set_bounds(_settings.bounds);
    _layout.set_clickable(true);
}

std::optional<Dropdown::TextItem> Combobox::last_hovered_item() const {
    if(not _dropdown)
        return std::nullopt;
    return _dropdown->currently_hovered_item();
}

void Combobox::update_defaults() {
    auto b = _does_not_equal_default;
    _does_not_equal_default = false;
    
    if(auto name = parameter();
       _value && not name.empty())
    {
        auto v = GlobalSettings::read_value<NoType>(name);
        if(v.valid()) {
            if(auto def = default_value_of(name);
               def.valid() && v.get() != def.get())
            {
                _does_not_equal_default = true;
            }
        }
    }
    
    if(b != _does_not_equal_default) {
        auto s = _settings.bounds.size();
        _settings.bounds << Size2();
        set_size(s);
        
        set(_settings.corners);
    }
}

void Combobox::update() {
    if(not content_changed())
        return;
    
    std::vector<Layout::Ptr> objects{
        _dropdown
    };
    
    if(_value)
        _value->add_to(objects);
    
    update_defaults();
    if(_does_not_equal_default) {
        //Print("Value ", _value->text()->txt(), " != ", def.value());
        objects.push_back(_reset_button);
    }
    
    _layout.set_children(objects);
    
    OpenContext([this](){
        advance_wrap(_layout);
    });
    
    _layout.update_layout();
    _layout.auto_size();
    //Entangled::set_size({_layout.width(), height()});
    
    while(not _after_update.empty()) {
        auto front = std::move(_after_update.front());
        _after_update.pop_front();
        
        front();
    }
}

void Combobox::set(ListDims_t dims) {
    if(_dropdown)
        _dropdown->set(dims);
}

void Combobox::set(Combobox::OnSelect_t on_select) {
    _settings.on_select = on_select;
}

void Combobox::set(LabelDims_t dims) {
    if(_dropdown)
        _dropdown->set(dims);
}

void Combobox::set(ParmName name) {
    if(name != _settings.param) {
        _settings.param = name;
        
        if(stage() && stage()->hovered_object() == this) {
            stage()->do_hover(nullptr);
        }
        
        if(not name.empty()) {
            _value = LabeledField::Make({}, _gui, name);
        } else {
            _value = nullptr;
        }
        if(_value
           && not dynamic_cast<const LabeledCheckbox*>(_value.get()))
        {
            _value->set_description("");
        }
        
        update_value();
        /*_value->set(attr::Size{
            _settings.bounds.width * 0.65f,
            _settings.bounds.height
        });*/
        //_value->set(_settings.content);
        
        set_content_changed(true);
    }
}

void Combobox::set(attr::Font_t font)   {
    if(_settings.font != font) {
        _settings.font = font;
        if(_value)
            _value->set(font);
        _dropdown->set(font);
        {
            Font_t center{font};
            center.align = Align::Center;
            _reset_button->set(center);
        }
        set_content_changed(true);
    }
}
void Combobox::set(LabelFont_t font) {
    _settings.label_font = font;
    if(_dropdown) _dropdown->set(font);
    if(_value) _value->set(font);
}
void Combobox::set(ItemFont_t font) {
    _settings.item_font = font;
    if(_dropdown) _dropdown->set(font);
    if(_value) _value->set(font);
}
void Combobox::set(attr::FillClr clr) {
    if(_settings.fill_clr != clr) {
        _settings.fill_clr = clr;
        if(_value)
            _value->set(clr);
        _dropdown->set(clr);
        _reset_button->set(FillClr{Color::blend(clr, Yellow.alpha(50))});
        set_content_changed(true);
    }
}
void Combobox::set(attr::LineClr clr) {
    if(_settings.line_clr != clr) {
        _settings.line_clr = clr;
        if(_value)
            _value->set(clr);
        _dropdown->set(clr);
        _reset_button->set(clr);
        set_content_changed(true);
    }
}
void Combobox::set(attr::TextClr clr) {
    if(_settings.text_clr != clr) {
        _settings.text_clr = clr;
        if(_value)
            _value->set(clr);
        _dropdown->set(clr);
        _reset_button->set(clr);
        set_content_changed(true);
    }
}

void Combobox::set(CornerFlags_t flags) {
    _settings.corners = flags;
    
    if(_value) {
        auto left_box = CornerFlags(flags.top_left(), false, false, flags.bottom_left());
        _dropdown->set(LabelCornerFlags{left_box});
        
        auto right_box = CornerFlags(false, flags.top_right(), flags.bottom_right(), false);
        if(_reset_button && _does_not_equal_default) {
            if(not _value->set(LabelCornerFlags(false, false, false, false))) {
                _value->set(CornerFlags_t(false, false, false, false));
            }
            _reset_button->set(CornerFlags_t{right_box});
        } else if(not _value->set(LabelCornerFlags{right_box})) {
            _value->set(CornerFlags_t{right_box});
        }
    } else {
        _dropdown->set(LabelCornerFlags{(CornerFlags)flags});
    }
    
    Entangled::set(flags);
}

void Combobox::set(LabelCornerFlags flags) {
    _settings.label_corners = flags;
    set(CornerFlags_t{(CornerFlags)flags});
}

void Combobox::set(ListLineClr_t clr) {
    _settings.list_line_clr = clr;
    if(_dropdown)
        _dropdown->set(clr);
    if(_value)
        _value->set(clr);
}
void Combobox::set(ListFillClr_t clr) {
    _settings.list_fill_clr = clr;
    if(_dropdown)
        _dropdown->set(clr);
    if(_value)
        _value->set(clr);
}
void Combobox::set(LabelLineColor_t clr) {
    if(_dropdown)
        _dropdown->set(clr);
    if(_value)
        _value->set(clr);
}
void Combobox::set(LabelFillClr_t clr) {
    if(_dropdown)
        _dropdown->set(clr);
    if(_value)
        _value->set(clr);
}
void Combobox::set(LabelColor_t clr) {
    if(_dropdown)
        _dropdown->set(clr);
    if(_value)
        _value->set(clr);
}
void Combobox::set(attr::Str content) {
    if(_settings.content != content) {
        _settings.content = content;
        if(_value)
            _value->set(content);
        set_content_changed(true);
    }
}
void Combobox::set(Placeholder_t p) {
    if(_dropdown && _dropdown->textfield())
        _dropdown->textfield()->set(p);
}
void Combobox::set(ClearText_t c) {
    if(_dropdown)
        _dropdown->set(c);
}
void Combobox::set(attr::Prefix prefix) {
    if(_settings.prefix != prefix) {
        _settings.prefix = prefix;
        if(_value)
            _value->set(prefix);
        set_content_changed(true);
    }
}
void Combobox::set(attr::Postfix postfix) {
    if(_settings.postfix != postfix) {
        _settings.postfix = postfix;
        if(_value)
            _value->set(postfix);
        set_content_changed(true);
    }
}
void Combobox::set(attr::SizeLimit limit) {
    if(_settings.sizeLimit != limit) {
        _settings.sizeLimit = limit;
        set_content_changed(true);
    }
    if(_value) {
        if(dynamic_cast<const LabeledPathArray*>(_value.get())) {
            // The matches preview shares the editor's column with the reset button beside it.
            const auto width = _value->representative()->width();
            if(limit.width <= 0 || limit.width > width)
                limit.width = width;
        }
        _value->set(limit);
    }
}
void Combobox::set(attr::HighlightClr clr) {
    if(_settings.highlight != clr) {
        _settings.highlight = clr;
        if(_value)
            _value->set(clr);
        set_content_changed(true);
    }
}

ParmName Combobox::parameter() const {
    return ParmName(_settings.param);
}

void Combobox::set_bounds(const Bounds& bds) {
    if(not _settings.bounds.Equals(bds)) {
        _settings.bounds = bds;
        set_size(bds.size());
        /*_dropdown->set(attr::Size(bds.width * 0.35f, bds.height));
        if(_value)
            _value->set(attr::Size(bds.width * 0.65f, bds.height));*/
        set_content_changed(true);
    }
    Entangled::set_bounds(bds);
}

void Combobox::set_pos(const Vec2& p) {
    if(not _settings.bounds.pos().Equals(p)) {
        _settings.bounds << p;
        set_content_changed(true);
    }
    Entangled::set_pos(p);
}

void Combobox::set_size(const Size2& p) {
    if(not _settings.bounds.size().Equals(p)) {
        _settings.bounds << p;
        update_value();
        _reset_button->set(attr::Size(25, p.height));
        _dropdown->set(attr::Size{p.width * 0.35f - (_does_not_equal_default ? _reset_button->width() - 5_F * 2_F : 0_F), p.height});
        set_content_changed(true);
    }
    Entangled::set_size(p);
}

void Combobox::update_value() {
    update_defaults();
    
    set(_settings.corners);
    if(not _value)
        return;
    
    _value->set(attr::Size(_settings.bounds.width * 0.65f, _settings.bounds.height));
    
    _value->set(ListDims_t{_settings.bounds.width * 0.65f, 300});
    _value->set(LabelDims_t{_settings.bounds.width * 0.65f, _settings.bounds.height});
    
    _value->set(_settings.fill_clr);
    _value->set(_settings.line_clr);
    _value->set(_settings.text_clr);
    _value->set(Font_t{_settings.font});
    if(_settings.label_font) _value->set(*_settings.label_font);
    if(_settings.item_font) _value->set(*_settings.item_font);
    _value->set(_settings.highlight);
    set(_settings.sizeLimit);
    _value->set(_settings.list_line_clr);
    _value->set(_settings.list_fill_clr);
    _value->set(LabelFillClr_t{(Color)_settings.fill_clr});
    _value->set(LabelLineColor_t{(Color)_settings.line_clr});
    _value->set(_settings.postfix);
    _value->set(_settings.prefix);
}

Drawable* Combobox::tooltip_object()
{
    if(_reset_button
       && _reset_button->hovered())
    {
        return _reset_button.get();
    }
    if(_value) {
        Drawable* rep = _value->tooltip_object().get(); //_value->representative().get();
        /*if(rep
           && rep->type() == Type::ENTANGLED
           && static_cast< Entangled*>(rep)->tooltip_object())
        {
            rep = static_cast< Entangled*>(rep)->tooltip_object();
        }*/
        if(rep
           && rep->hovered())
        {
            return rep;
        }
    }
    return _dropdown ? _dropdown->tooltip_object(): nullptr;
}

std::optional<TooltipData> Combobox::tooltip_data() {
    if(_reset_button
       && _reset_button->hovered())
    {
        if(_value) {
            auto data = _value->tooltip();
            if(data.is_name()) {
                auto value = GlobalSettings::read_default_from_all(data.title());
                if(value.valid()) {
                    return TooltipData{
                        TooltipData::Both {
                            .name = std::string(),
                            .docs = std::string("Reset to default (<c>"+value.get().valueString()+"</c>)")
                        }
                    };
                }
            }
        }
        return TooltipData{
            TooltipData::Both {
                .name = std::string(),
                .docs = std::string("Reset to default value")
            }
        };
    }
    if(_value) {
        const Drawable* rep = _value->tooltip_object().get();
        if(rep && rep->hovered())
            return _value->tooltip();
    }
    
    auto ptr = tooltip_object();
    if(ptr) {
        if(ptr->type() == Type::ENTANGLED)
            return static_cast< Entangled*>(ptr)->tooltip_data();
    }
    return std::nullopt;
}

}
