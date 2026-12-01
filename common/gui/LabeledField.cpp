#include "LabeledField.h"
#include <file/PathArray.h>
#include <misc/DisplayValue.h>
#include <misc/GlobalSettings.h>
#include <gui/ParseLayoutTypes.h>
#include <gui/types/ErrorElement.h>
#include <misc/default_settings.h>
#include <gui/ParseLayoutTypes.h>
#include <gui/IMGUIBase.h>

namespace cmn::gui {
class PathArrayView : public VerticalLayout {
    using VerticalLayout::VerticalLayout;
public:
    StaticText* text{nullptr};
    Drawable* control{nullptr};
    void _update_layout() override {
        //set(LineClr{Red});
        //Print("Updating layout.");
        if(text && control) {
            //text->set(SizeLimit{control->width(), control->height()});
        }
        VerticalLayout::_update_layout();
    }
};
}

namespace cmn::gui::dyn {

namespace settings_scene {
//docs_map_t& temp_docs = GlobalSettings::docs();
//sprite::Map& temp_settings = GlobalSettings::map();
constexpr double video_chooser_column_width = 300;
}

/*sprite::Map& settings_map() {
    return settings_scene::temp_settings;
}*/



sprite::Reference LabeledField::ref() const {
    if(_local_settings)
        return (*_local_settings)[_ref];
    return GlobalSettings::write_value<NoType>(_ref);
}

TooltipData LabeledField::tooltip() const {
    if(ref().valid())
        return TooltipData((std::string)ref().name());
    
    return TooltipData{
        TooltipData::Both{
            ref().valid()
                ? (std::string)ref().name()
                : (std::string)"<null>",
            (std::string)""
        }
    };
}

std::shared_ptr<Drawable> LabeledField::tooltip_object() const
{
    return representative().get_smart();
}

LabeledField::LabeledField(GUITaskQueue_t* gui, const std::string& name, sprite::Map* local_settings)
    : LabeledField(gui, name, local_settings, [this](auto) { LabeledField::trigger_ref_update(); })
{}

LabeledField::LabeledField(GUITaskQueue_t* gui, const std::string& name, sprite::Map* local_settings, std::function<void(std::string_view)> callback)
    : _gui(gui), _ref(name), _local_settings(local_settings), _text(new gui::Text(Str{name}))
{
    //if(name.empty())
    //    throw std::invalid_argument("Name cannot be empty.");
    _text->set_font(Font(0.6f));
    _text->set_color(White);
    
    if(not _ref.empty()
       && ((_local_settings && _local_settings->has(_ref))
           || (!_local_settings && GlobalSettings::has_value(_ref))))
    {
        if(_local_settings)
            _callback_id = _local_settings->register_callbacks({name}, callback);
        else
            _callback_id = GlobalSettings::register_callbacks({name}, callback);
    }
//#ifndef NDEBUG
    else if(not name.empty()) {
        throw U_EXCEPTION("Ref invalid: ", _local_settings ? "local." : "", name);
    }
//#endif
}

void LabeledField::trigger_ref_update() {
    if(not _gui)
        throw InvalidArgumentException("Cannot update ref if the gui queue is nullptr.");
    _gui->enqueue([this, ptr = std::weak_ptr(_ref_mutex)](auto, auto&)
    {
        auto m = ptr.lock();
        if(not m)
            return;
        
        std::unique_lock g{*m};
        update_ref_in_main_thread();
    });
}

void LabeledField::replace_ref(ParmName name) {
    {
        std::unique_lock guard(*_ref_mutex);
        if(name == _ref)
            return;
        Print("Changing ref ", _ref, " to ", name);
        _ref = name;//settings_map()[name];
    }
    trigger_ref_update();
}

void LabeledField::replace_docs(TooltipData name) {
    if(name.is_name()) {
        auto docs = GlobalSettings::read_doc(name.title());
        if(docs) {
            _docs = name;//(std::string)*docs;
        } else
            FormatWarning("Cannot read documentation for ", name,".");
    } else {
        _docs = name;
    }
    
}

LabeledField::~LabeledField() {
    {
        auto m = std::move(_ref_mutex);
        std::unique_lock g{*m};
    }
    
    if(_callback_id) {
        if(_local_settings)
            _local_settings->unregister_callbacks(std::move(_callback_id));
        else
            GlobalSettings::unregister_callbacks(std::move(_callback_id));
    }
    _delete_callbacks.callAll();
}

std::string LabeledField::toStr() const {
    return "Field<"+_ref+">";
}

LabeledCombobox::LabeledCombobox(GUITaskQueue_t* gui, const std::string& name, State& state, const glz::generic&)
    : LabeledField(gui, name)
{
    if(state._last_settings_box != nullptr
       && not state._last_settings_box->is_staged())
    {
        _combo = state._last_settings_box;
        _combo->set(Combobox::OnSelect_t{[this](ParmName name) {
            replace_ref(name);
        }});
    } else {
        _combo = new Combobox(gui, Combobox::OnSelect_t{[this](ParmName name) {
            replace_ref(name);
        }});
        state._last_settings_box = _combo;
    }
}

TooltipData LabeledCombobox::tooltip() const {
    if(auto hname = highlighted_parameter();
       hname.has_value())
    {
        //Print("This is a labeled combobox: ", graph.hovered_object(), " with ", hname.value(), " highlighted.");
        return TooltipData{hname.value()};
        
    } else if(_combo) {
        auto data = _combo->tooltip_data();
        if(data) {
            return *data;
        } else {
            if(not ref().valid()) {
                return TooltipData{
                    TooltipData::Both{
                        (std::string)"",
                        (std::string)"Select a parameter here to check or change its value."
                    }
                };
            }
        }
    }
    
    return LabeledField::tooltip();
}

std::shared_ptr<Drawable> LabeledCombobox::tooltip_object() const
{
    if(auto hname = highlighted_parameter();
       hname.has_value())
    {
        //Print("This is a labeled combobox: ", graph.hovered_object(), " with ", hname.value(), " highlighted.");
        return representative().get_smart();
    } else if(_combo) {
        return _combo.get_smart();
    }
    
    return LabeledField::tooltip_object();
}

std::optional<std::string> LabeledCombobox::selected_parameter() const {
    if(_combo && _combo->hovered()) {
        auto item = _combo->parameter();
        if(not item.empty()) {
            return item;
        }
    }
    
    return std::nullopt;
}

std::optional<std::string> LabeledCombobox::highlighted_parameter() const {
    if(_combo && _combo->hovered() && _combo->dropdown()->hovered()) {
        
        auto item = _combo->last_hovered_item();
        if(item.has_value()) {
            return item.value().name();
        }
    }
    
    return std::nullopt;
}

void LabeledField::set_description(std::string desc) {
    _text->set_txt(desc);
}

std::unique_ptr<LabeledField> LabeledField::Make(Dereference_t d, GUITaskQueue_t* gui, std::string parm, bool invert) {
    State state;
    LayoutContext c(gui, {}, state, {}, {});
    assert(not parm.empty());
    return Make(d, gui, parm, state, c, invert);
}

std::unique_ptr<LabeledField> LabeledField::Make(Dereference_t d, GUITaskQueue_t* gui, std::string parm, sprite::Map* local_settings, bool invert) {
    State state;
    LayoutContext c(gui, {}, state, {}, {});
    assert(not parm.empty());
    return Make(d, gui, parm, local_settings, state, c, invert);
}

struct TypeInfo_ref {
    const sprite::Reference& _prop;
    
    TypeInfo_ref(const TypeInfo_ref&) = delete;
    TypeInfo_ref(TypeInfo_ref&&) = delete;
    
    TypeInfo_ref(const sprite::Reference& prop)
        : _prop(prop)
    { }
    
    TypeInfo_ref& operator=(const TypeInfo_ref&) = delete;
    TypeInfo_ref& operator=(TypeInfo_ref&&) = delete;
    
    template<typename T>
    bool is_type() const {
        return _prop.is_type<T>();
    }
    
    template<typename T>
    T value() const {
        return _prop.value<T>();
    }
    
    bool is_optional() const { return _prop.get().is_optional(); }
    bool is_enum() const { return _prop.get().is_enum(); }
    bool optional_has_value() const { return _prop.get().optional_has_value(); }
    std::vector<std::string> enum_values() const {
        return _prop.get().enum_values()();
    }
    
    std::string valueString() const {
        return sprite::display_property(_prop);
    }
};

struct TypeInfo_optional {
    std::unique_ptr<sprite::PropertyType> _deref;
    
    TypeInfo_optional(const sprite::Reference& prop)
        : _deref(prop.get().optional_has_value()
                 ? prop.get().dereference_optional()
                 : prop.get().get_optional_default_value())
    { }
    
    template<typename T>
    bool is_type() const {
        return _deref->is_type<T>();
    }
    
    template<typename T>
    T value() const {
        return _deref->value<T>();
    }
    
    bool is_optional() const { return _deref->is_optional(); }
    bool is_enum() const { return _deref->is_enum(); }
    bool optional_has_value() const { return _deref->optional_has_value(); }
    std::vector<std::string> enum_values() const {
        return _deref->enum_values()();
    }
    
    std::string valueString() const {
        return sprite::display_property(*_deref);
    }
};

std::unique_ptr<LabeledField> LabeledField::Make(Dereference_t d, GUITaskQueue_t* gui, std::string parm, State& state, const LayoutContext& context, bool invert) {
    return Make(d, gui, std::move(parm), nullptr, state, context, invert);
}

std::unique_ptr<LabeledField> LabeledField::Make(Dereference_t d, GUITaskQueue_t* gui, std::string parm, sprite::Map* local_settings, State& state, const LayoutContext& context, bool invert) {
    if(parm.empty()) {
        //! this will instantiate the combobox for choosing settings
        //! so we cant specify a reference - this is for _all_ parameters.
        auto ptr = std::make_unique<LabeledCombobox>(gui, "", state, context.obj);
        return ptr;
    }
    
    auto ref = local_settings
        ? (*local_settings)[parm]
        : GlobalSettings::write_value<NoType>(parm);
    if(not ref.valid())
        throw U_EXCEPTION(local_settings ? "DynamicGUI locals have no parameter named " : "GlobalSettings has no parameter named ", parm,".");
    
    /*if(ref.is_type<bool>()) {
        ptr = std::make_unique<LabeledCheckbox>(parm, parm, obj,invert);
        
    } else*/
    
    auto create_element = [&parm, gui, &context, invert, local_settings](const auto& type_info)
        -> std::unique_ptr<LabeledField>
    {
        std::unique_ptr<LabeledField> ptr;
        
        if(type_info.is_optional()) {
            ptr = std::make_unique<LabeledOptional>(gui, parm, context.obj, local_settings);
            
        } else if(type_info.template is_type<std::string>()) {
            ptr = std::make_unique<LabeledTextField>(gui, parm, context.obj, local_settings);
            ptr->representative().to<Textfield>()->set_text(type_info.template value<std::string>());
            
        } else if(type_info.template is_type<int>()
                  || type_info.template is_type<float>()
                  || type_info.template is_type<double>()
                  || type_info.template is_type<uint8_t>()
                  || type_info.template is_type<uint16_t>()
                  || type_info.template is_type<uint32_t>()
                  || type_info.template is_type<uint64_t>()
                  || type_info.template is_type<timestamp_t>())
        {
            ptr = std::make_unique<LabeledTextField>(gui, parm, context.obj, local_settings);
            ptr->representative().to<Textfield>()->set_text(type_info.valueString());
            
        } else if(type_info.template is_type<file::Path>()) {
            ptr = std::make_unique<LabeledPath>(gui, parm, parm, type_info.template value<file::Path>(), local_settings);
            
        } else if(type_info.template is_type<file::PathArray>()) {
            ptr = std::make_unique<LabeledPathArray>(gui, parm, &context, local_settings);
            
        } else if(type_info.template is_type<bool>() || type_info.is_enum()) {
            ptr = std::make_unique<LabeledList>(gui, parm, context.obj, invert, local_settings);
            
        } else {
            ptr = std::make_unique<LabeledTextField>(gui, parm, context.obj, local_settings);
            ptr->representative().to<Textfield>()->set_text(type_info.valueString());
            //throw U_EXCEPTION("Cannot find the appropriate control for type ", ref.get().type_name());
        }
        
        return ptr;
    };
    
    
    if(ref.get().is_optional()) {
        if(d.value) {
            /// dereference, so we need to do some extra steps here...
            return create_element(TypeInfo_optional{(const sprite::Reference&)ref});
        }
    }
    
    return create_element(TypeInfo_ref{(const sprite::Reference&)ref});
}

LabeledOptional::LabeledOptional(GUITaskQueue_t* gui, const std::string& name, const glz::generic&, sprite::Map* local_settings)
    : LabeledField(gui, name, local_settings),
      _create_button(new Button(Str{"+"}, Size{30,30})),
      _null_value(new Entangled(Clickable{true}))
{
    _value = LabeledField::Make({true}, gui, (std::string)ref().name(), local_settings);
    _reset_button = new Button(Str{"<sym>✕</sym>"}, Size{25,28}, attr::Font_t{0.5}, CornerFlags_t::Square());
    
    _reset_button->on_click([this](auto){
        if(not ref().get().optional_has_value())
            return;
        
        auto name = ref().name();
        if(name.empty())
            return;
        
        ref().get().reset_optional();
        trigger_ref_update();
    });
    
    _create_button->on_click([this](Event){
        ref().get().default_initialize_optional();
        trigger_ref_update();
    });
    replace_docs(TooltipData{name});
    update_ref_in_main_thread();
}

TooltipData LabeledOptional::tooltip() const {
    if(_reset_button->hovered())
        return TooltipData{
            TooltipData::Both {
                .name = "",
                .docs = "Set to <c>null</c>"
            }
        };
    if(_create_button
        && _create_button->hovered())
        return TooltipData{
            TooltipData::Both {
                .name = "",
                .docs = "Initialize value (it is currently set to <c>null</c>)"
            }
        };
    return _value->tooltip();
}

std::shared_ptr<Drawable> LabeledOptional::tooltip_object() const
{
    if(_reset_button->hovered())
        return _reset_button.get_smart();
    if(_create_button && _create_button->hovered())
        return _create_button.get_smart();
    return representative().get_smart();
}

bool LabeledOptional::is_property_allowed(const Layout::Ptr& ptr, std::string_view name) const {
    if(ptr.get() == _create_button.get())
    {
        if(is_in(name, ALIAS<LineClr>, ALIAS<FillClr>, ALIAS<TextClr>, ALIAS<Font_t>, ALIAS<Size>)) {
            return true;
        } else
            return false;
    }
    return true;
}

void LabeledOptional::after_set_property(const Layout::Ptr& , std::string_view name, std::function<std::string()> value_string) const {
    //if(ptr.get() == _create_button.get())
    {
        if(name == ALIAS<Font_t>) {
            auto font = Meta::fromStr<Font_t>(value_string());
            
            {
                Font_t center{font};
                center.align = Align::Center;
                _reset_button->set(center);
            }
            
            font.align = Align::Center;
            _create_button->set(font);
            
        } else if(name == ALIAS<Size>) {
            auto size = Meta::fromStr<Size2>(value_string());
            size.width = max(5_F, size.width - 25);
            
            _value->representative()->set(Size{size});
            
            _reset_button->set(Size{_reset_button->width(), _value->representative()->height()});
            size.width = saturate((size.width * 0.5), 5_F, 30_F);
            size.height = saturate(size.height - 10, 5_F, 30_F);
            _create_button->set(Size{size});
            
        } else if(name == ALIAS<LineClr>) {
            Color clr = Meta::fromStr<Color>(value_string());
            _reset_button->set(LineClr{clr});
            clr.a = 255;
            _create_button->set(LineClr{clr});
            
        } else if(name == ALIAS<FillClr>) {
            _reset_button->set(FillClr{Orange.alpha(50)});
            
        } else if(name == ALIAS<TextClr>) {
            auto clr = Meta::fromStr<Color>(value_string());
            _reset_button->set(TextClr{clr});
            
        } else if(is_in(name, ALIAS<LabelCornerFlags>, ALIAS<CornerFlags_t>)) {
            auto flags = Meta::fromStr<CornerFlags>(value_string());
            _null_value->set(CornerFlags_t{flags});
            auto right_box = CornerFlags(false, flags.top_right(), flags.bottom_right(), false, flags.radius);
            auto left_box = CornerFlags(flags.top_left(), false, false, flags.bottom_left(), flags.radius);

            if(_reset_button) {
                if(not _value->set(LabelCornerFlags{left_box})) {
                    _value->set(CornerFlags_t{left_box});
                }
                _reset_button->set(CornerFlags_t{right_box});
                
            } else if(not _value->set(LabelCornerFlags{flags})) {
                _value->set(CornerFlags_t{flags});
            }
        }
    }
}

std::vector<Layout::Ptr> LabeledOptional::apply_set() const {
    return {
        _value->representative(),
        _null_value,
        _create_button
    };
}

void LabeledOptional::set_description(std::string desc) {
    if(_value)
        _value->set_description(desc);
    LabeledField::set_description(desc);
}

void LabeledOptional::update_ref_in_main_thread() {
    //_checkbox->set_checked(_invert ? not ref().value<bool>() : ref().value<bool>());
    //Print("Checkbox for ", ref().get().name(), " is ", _checkbox->checked());
    
    /*if(not _value) {
        _value = LabeledField::Make({true}, gui(), (std::string)ref().name());
    }*/
    
    //_reset_button->set(Size{_reset_button->width(), _value->representative()->height()});
    
    if(ref().get().optional_has_value()) {
        if(_value)
            _value->set_description(_text->txt());
        
    } else {
        //_value = nullptr;
        _null_value->update([this](Entangled& base) {
            //auto text = base.add<Text>(Str{"Initialize value for "+(std::string)ref().name()}, Loc{5,5 + _create_button->height() * 0.5_F}, Font{0.5}, TextClr{Green.saturation(0.05)}, Origin{0, 0.5});
            auto text = base.add<Text>(Str{"no value"}, Loc{5,5 + _create_button->height() * 0.5_F}, Font_t{0.5, Style::Monospace}, TextClr{DarkCyan.saturation(0.05)}, Origin{0, 0.5});
            _create_button->set(Loc(text->pos().x + text->width() + 5_F, 5_F));
            base.advance_wrap(*_create_button);
        });
    }
}

LabeledCheckbox::LabeledCheckbox(GUITaskQueue_t* gui, const std::string& name, const std::string& desc, const glz::generic&, bool invert, sprite::Map* local_settings)
: LabeledField(gui, name, local_settings),
_checkbox(new gui::Checkbox(attr::Str(desc))),
_invert(invert)
{
    replace_docs(TooltipData{name});
    _checkbox->set_checked(_invert
                               ? not ref().value<bool>()
                               : ref().value<bool>());
    _checkbox->set_font(Font(0.7f));
    
    _checkbox->on_change([this](){
        try {
            auto r = ref();
            Print("Setting ", r.toStr(), " before = ", r.get().valueString());
            if(_invert)
                r.get() = not _checkbox->checked();
            else
                r.get() = _checkbox->checked();
            
            Print("Setting setting ",r.toStr(), " = ",r.get().valueString(), " with ",_checkbox->checked()," and invert = ", _invert);
            
        } catch(...) {}
    });
}

void LabeledCheckbox::update_ref_in_main_thread() {
    _checkbox->set_checked(_invert ? not ref().value<bool>() : ref().value<bool>());
    Print("Checkbox for ", ref().get().name(), " is ", _checkbox->checked());
}

void LabeledCheckbox::set_description(std::string desc) {
    _checkbox.to<Checkbox>()->set_text(desc);
}

LabeledCheckbox::~LabeledCheckbox() {
}

LabeledTextField::LabeledTextField(GUITaskQueue_t* gui, const std::string& name, const glz::generic&, sprite::Map* local_settings)
    : LabeledField(gui, name, local_settings),
    _text_field(new gui::Textfield(Box(0, 0, settings_scene::video_chooser_column_width, 28)))
{
    _text_field->set_placeholder(name);
    _text_field->set_font(Font(0.7f));
    
    replace_docs(TooltipData{name});
    update_ref_in_main_thread();
    
    _text_field->on_text_changed([this](){
        try {
            //_ref.get().set_value_from_string(_text_field->text());
            
        } catch(...) {
            FormatExcept("Cannot convert ", _text_field->text(), " to ", ref().get().type_name());
        }
    });
    _text_field->add_event_handler(EventType::SELECT, [this](Event e){
        if(not e.select.selected)
        {
            try {
                if(not _text_field)
                    throw RuntimeError("No text_field set.");

                ref().get().set_value_from_string(_text_field->text());
                
            } catch(...) {
                FormatExcept("Cannot convert ", _text_field ? _text_field->text() : "null", " to ", ref().valid() ? std::string(ref().get().type_name()) : "<unknown ref:"+(std::string)ref().name()+">");
            }
        }
    });
    _text_field->on_enter([this](){
        try {
            if(not _text_field)
                throw RuntimeError("No text_field set.");
        
            ref().get().set_value_from_string(_text_field->text());
            
        } catch(...) {
            FormatExcept("Cannot convert ", _text_field ? _text_field->text() : "null", " to ", ref().get().type_name());
        }
    });
}

LabeledTextField::~LabeledTextField() {
    if(_text_field) {
        //Print("Clearing event handlers on ", hex(this), " and deleting ", hex(_text_field.get()));
        //_text_field->clear_event_handlers();
    }
}

void LabeledTextField::update_ref_in_main_thread() {
    if(_text_field->selected()) {
        // dont update because of self-changes
        return;
    }
    auto r = ref();
    std::string str = sprite::display_property(r);
    if(str != _text_field.to<Textfield>()->text()) {
        _text_field->set_text(str);
    }
}

LabeledList::LabeledList(GUITaskQueue_t* gui, const std::string& name, const glz::generic&, bool invert, sprite::Map* local_settings)
: LabeledField(gui, name, local_settings),
_list(new gui::List(
    Box(0, 0, settings_scene::video_chooser_column_width, 28),
  Str{}, std::vector<std::shared_ptr<gui::Item>>{}, [this, ptr = std::weak_ptr(_ref_mutex)](List* list, const gui::Item& item){
      auto index = item.ID();
      if(index < 0)
          return;
      
      try {
          auto lock = ptr.lock();
          if(not lock) {
              throw InvalidArgumentException("This has been deallocated already!");
          }
          
          auto r = ref();
          auto set_value = [&r, index, this](const auto& type_info) {
              if(type_info.template is_type<bool>()) {
                  if(_invert) {
                      r = index == 0 ? true : false;
                  } else
                      r = index == 1 ? true : false;
                  
              } else {
                  assert(not _invert); // incompatible with enums
                  assert(type_info.is_enum());
                  auto name = type_info.enum_values().at((size_t)index);
                  r.get().set_value_from_string(name);
              }
          };
          
          if(r.get().is_optional()) {
              /// dereference, so we need to do some extra steps here...
              set_value(TypeInfo_optional{(const sprite::Reference&)r});
          } else {
              set_value(TypeInfo_ref{(const sprite::Reference&)r});
          }
          
      } catch(const std::exception& ex) {
          FormatWarning("Trouble setting value from LabeledList: ", ex.what());
      }
      
      list->set_folded(true);
      if(list->stage()) {
          if(list->hovered()) {
              list->stage()->do_hover(nullptr);
          }
      }
  })),
    _invert(invert)
{
    replace_docs(TooltipData{name});
    
    //_list->textfield()->set_font(Font(0.7f));
    //_list->set(Font(0.7f));
    update_ref_in_main_thread();
    
    /*_list->on_select([this](auto index, auto) {
        if(index < 0)
            return;
        
        try {
            auto name = _ref.get().enum_values()().at((size_t)index);
            auto current = _ref.get().valueString();
            if(name != current)
                _ref.get().set_value_from_string(name);
        } catch(...) {}
        
        //_dropdown->set_opened(false);
    });*/
    
    _list->set_foldable(true);
    _list->set_folded(true);
    //list->set_items(vs);
    //list->select_item(index);
    _list->add_event_handler(EventType::SELECT, [list = _list.get()](Event e) {
        if(not e.select.selected) {
            if(list->stage()->selected_object()
               && list->stage()->selected_object()->is_child_of(list))
            {
                return;
            }
            list->set_folded(true);
        }
    });
}

void LabeledList::update_ref_in_main_thread() {
    {
        std::vector<std::shared_ptr<gui::Item>> items;
        long index{0};
        auto r = ref();
        if(not r.valid()) {
            _list->set_items({});
            return;
        }
        
        std::optional<bool> bool_value;
        
        auto apply_enum = [&](const std::vector<std::string>& enum_items, long enum_index) {
            size_t i = 0;
            for(auto &name : enum_items) {
                items.push_back(std::make_shared<TextItem>(name, i++));
            }
            index = narrow_cast<long>(enum_index);
        };
        
        if(r.get().is_optional()) {
            if(r.get().optional_has_value()) {
                auto obj = r.get().dereference_optional();
                if(obj->is_type<bool>()) {
                    bool_value = obj->value<bool>();
                    
                } else {
                    assert(obj->is_enum());
                    apply_enum(obj->enum_values()(), obj->enum_index()());
                }
            } else {
#ifndef NDEBUG
                FormatWarning("The optional for which we are creating an interface element, does not have a value (", r, ").");
#endif
            }
            
        } else if(r.is_type<bool>()) {
            bool_value = r.value<bool>();
            
        } else {
            assert(r.get().is_enum());
            apply_enum(r.get().enum_values()(), r.get().enum_index()());
        }
        
        if(bool_value) {
            apply_enum({"false", "true"},
                       not _invert
                        ? (*bool_value ? 1 : 0)
                        : (*bool_value ? 0 : 1)
            );
        }
        
        _list->set_items(std::move(items));
        _list->select_item(index);
    }
    
    /*if(r.is_type<bool>()) {
        _list->select_item(not _invert ?
                                (r.value<bool>() ? 1 : 0)
                               :(r.value<bool>() ? 0 : 1));
    } else {
        _list->select_item(narrow_cast<long>(r.get().enum_index()()));
    }*/
    
}

LabeledDropDown::LabeledDropDown(GUITaskQueue_t* gui, const std::string& name, const glz::generic&, sprite::Map* local_settings)
: LabeledField(gui, name, local_settings),
_dropdown(new gui::Dropdown(Box(0, 0, settings_scene::video_chooser_column_width, 28)))
{
    replace_docs(TooltipData{name});
    
    _dropdown->textfield()->set_font(Font(0.7f));
    assert(ref().get().is_enum());
    std::vector<Dropdown::TextItem> items;
    int index = 0;
    for(auto &name : ref().get().enum_values()()) {
        items.push_back(Dropdown::TextItem((std::string)file::Path(name).filename(), index++, name));
    }
    _dropdown->set_items(items);
    _dropdown->select_item(Dropdown::RawIndex{narrow_cast<long>(ref().get().enum_index()())});
    _dropdown->textfield()->set_text(ref().get().valueString());
    
    _dropdown->on_select([this](auto index, auto) {
        if(not index.valid())
            return;
        
        try {
            auto r = ref();
            r.get().set_value_from_string(r.get().enum_values()().at((size_t)index.value));
        } catch(...) {}
        
        _dropdown->set_opened(false);
    });
}

void LabeledDropDown::update_ref_in_main_thread() {
    _dropdown->select_item(Dropdown::RawIndex{narrow_cast<long>(ref().get().enum_index()())});
}

LabeledPath::FileItem::FileItem(const file::Path& path) : _path(path)
{
    
}

LabeledPath::FileItem::operator std::string() const {
    return std::string(_path.filename());
}

Color LabeledPath::FileItem::base_color() const {
    return _path.is_folder() ? Color(80, 80, 80, 200) : Color(100, 100, 100, 200);
}

Color LabeledPath::FileItem::color() const {
    return _path.is_folder() ? Color(180, 255, 255, 255) : White;
}

LabeledPath::LabeledPath(GUITaskQueue_t* gui, std::string name, const std::string&, file::Path path, sprite::Map* local_settings)
    : LabeledField(gui, name, local_settings), _path(path)
{
    set_description("");
    _dropdown = new CustomDropdown(Box(0, 0, 500, 28));
    _dropdown.to<CustomDropdown>()->textfield()->set_placeholder("Please enter a path...");
    
    _select_handler = _dropdown->add_event_handler(EventType::SELECT, [&](Event e) {
        auto r = ref();
        if(not e.select.selected && r.valid()) {
            if(r.get().is_optional()) {
                auto value = r.value<std::optional<file::Path>>();
                if(value)
                    _dropdown->textfield()->set_text(value->str());
                else
                    _dropdown->textfield()->set_text("");
            } else
                _dropdown->textfield()->set_text(r.value<file::Path>().str());
        }
    });
    _dropdown->on_select([this](auto, const Dropdown::TextItem &item) {
        file::Path path = item.name();
        if(path.empty())
            path = _dropdown->textfield()->text();
        
        if(!_validity || _validity(path))
        {
            Print("Selected ", path, " item.name()=",item.name(), " display_name=", item.display_name());
            
            ref().get() = path;
            
            if(path.is_folder()) {
                if(_path != path) {
                    change_folder(path);
                    _path = path;
                }
                
                _dropdown->select_textfield();
                _dropdown->set_opened(true);
            } else {
                _dropdown->set_opened(false);
            }
            //if(_dropdown->stage())
            //    _dropdown->stage()->select(nullptr);
            
        } else
            FormatError("Path ",path," cannot be opened.");
    });
    
    _dropdown->on_text_changed([this](std::string str) {
        auto path = file::Path(str);
        auto file = (std::string)path.filename();
        
        auto folder = utils::endsWith(str, file::Path::os_sep()) ? path : path.remove_filename();
        if(not folder.empty() && folder.is_folder()) {
            change_folder(folder);
        } else {
            ++*_folder_request;
            _folder.reset();
            _should_reload.reset();
            _dropdown->set_items({});
        }
        
        _path = path;
        if(auto r = ref();
           r.get().is_optional())
        {
            if(r.get().value<std::optional<file::Path>>() != path)
                r.get() = std::optional<file::Path>(path);
            
        } else if(r.get().value<file::Path>() != path) {
            r.get() = path;
        }
    });
    
    _dropdown->set(Textfield::OnEnter_t{
        [list = &_dropdown->list()](){
            if(!list->items().empty()) {
                list->select_highlighted_item();
            }
        }
    });
    
    _dropdown->set_update_callback([this]() {
        /// see only if there is anything stuck in the queue still
        /// (we updated the written paths while it was already inside a fetch)
        if(_current_function.valid()) {
            if(cmn::is_future_ready(_current_function))
            {
                _current_function = {};
                
                if(_should_reload) {
                    auto val = _should_reload.value();
                    Print("should reload ", _dropdown->text());
                    _should_reload.reset();
                    asyncRetrieve(val);
                }
            }
        }
    });
    _dropdown->set(Placeholder_t("Loading..."));
    
    _path = path;
    _dropdown->textfield()->set_text(_path.str());
    _dropdown->auto_size({0,0});
    
    asyncRetrieve([path]() -> std::optional<file::Path>{
        if(path.is_folder())
            return path;
        else if(path.remove_filename().is_folder())
            return path.remove_filename();
        
        return std::nullopt;
    });
}

LabeledPath::~LabeledPath() {
    _dropdown->remove_event_handler(EventType::SELECT, _select_handler);
    _dropdown->on_select({});
    _dropdown->on_text_changed({});
    _dropdown->set_update_callback(nullptr);
}

void LabeledPath::asyncUpdateItems(std::weak_ptr<Dropdown> dropdown, std::vector<Dropdown::TextItem>&& items)
{
    auto _dropdown = dropdown.lock();
    if(_dropdown)
        _dropdown->set_items(std::move(items));
#ifndef NDEBUG
    else
        FormatWarning("Dropdown has been deleted");
#endif
}

void LabeledPath::asyncRetrieve(std::function<std::optional<file::Path>()> fn) {
    const auto request = ++*_folder_request;
    _dropdown->set_items({});
    _should_reload.reset();
    
    if(_current_function.valid()) {
        if(not cmn::is_future_ready(_current_function))
        {
            _should_reload = fn;
            return;
        }
        
        _current_function = {};
    }
    
    _current_function = std::async(std::launch::async, [
        gui = _gui,
        weakdown = std::weak_ptr{_dropdown.get_smart()},
        request,
        current = std::weak_ptr(_folder_request)
    ](std::function<std::optional<file::Path>()> fn) -> void {
        try {
            //std::this_thread::sleep_for(std::chrono::seconds(10));
            auto maybe_p = fn();
            if(not maybe_p
               || not maybe_p->is_folder())
            {
                return;
            }
            
            auto p = maybe_p.value();
            try {
                try {
                    if(not p.empty())
                        p = p.absolute();
                } catch (...) { }
                
                auto files = p.find_files("");
                auto items = updated_names(files);
                
                /// this is the only danger here i believe. we remedy this
                /// by adding the future of this to the gui queue itself.
                if(gui) {
                    gui->enqueue([weakdown, items = std::move(items), current, request](auto, auto&) mutable {
                        if(auto uptodate = current.lock();
                           uptodate && *uptodate == request)
                        {
                            asyncUpdateItems(weakdown, std::move(items));
                        }
                        
                        auto dropdown = weakdown.lock();
                        if(not dropdown)
                            return;
                        dropdown->set_content_changed(true);
                        dropdown->set_dirty();
                    });
                }
                
                return;
                
            } catch(const UtilsException& ex) {
                //_files = copy;
                // do nothing...
                FormatWarning("Cannot retrieve files for ", p, ": ", ex.what());
                return;
            }
            
        } catch(...) { }
        
    }, fn).share();

    if(_gui)
        _gui->push_owned_completion(_current_function);
    else
        throw RuntimeError("GUI queue is not available, cannot run async retrieval");
}

void LabeledPath::change_folder(file::Path p) {
    if(_folder.has_value() && _folder.value() == p)
        return;
    
    _folder = p;
    asyncRetrieve([p]() { return p; });
}

std::vector<Dropdown::TextItem> LabeledPath::updated_names(const std::set<file::Path>& path) {
    std::vector<Dropdown::TextItem> search_items;
    //_names.clear();
    //_search_items.clear();
    for(auto &f : path) {
        if(f.str() == ".." || !utils::beginsWith((std::string)f.filename(), '.')) {
            //_names.push_back(FileItem(f));
            if(f.is_folder()) {
                search_items.push_back(Dropdown::TextItem(f.str()+std::string(1, file::Path::os_sep())));
                search_items.back().set_display(std::string(file::Path(f.str()).filename())+std::string(1, file::Path::os_sep()));
            } else {
                search_items.push_back(Dropdown::TextItem(f.str()));
                search_items.back().set_display(std::string(file::Path(f.str()).filename()));
            }
            //Print("* adding ", _search_items.back().name(), " | ", _search_items.back().display_name());
        }
    }
    //_list->set_items(_names);
    //_dropdown->set_items(_search_items);
    return search_items;
}

void LabeledPath::update_ref_in_main_thread() {
    if(_dropdown->textfield()->selected())
        return;
    
    auto r = ref();
    auto target = file::Path(_dropdown->textfield()->text());
    if(r.get().is_optional())
    {
        auto value = r.value<std::optional<file::Path>>();
        if(not value.has_value()
           || *value != target)
        {
            _dropdown->textfield()->set_text(value ? value->str() : "");
        }
        
    } else if(r.value<file::Path>() != target) {
        //Print("Value of ", _ref.get().name(), " changed -> ", _ref.value<file::Path>(), " vs. ", _dropdown->textfield()->text());
        _dropdown->textfield()->set_text(r.value<file::Path>().str());
    }
}

static LabeledPathArray::LiteralValueFilter literal_value_filter = nullptr;

static bool is_literal_value(std::string_view parameter, std::string_view value) {
    return literal_value_filter && literal_value_filter(parameter, value);
}

static std::string path_array_text(const std::optional<file::PathArray>& paths) {
    if(not paths || paths->empty_or_invalid())
        return {};
    if(const auto expression = paths->expression())
        return std::string(*expression);
    return paths->has_single_match() ? (*paths)[0].str() : paths->toStr();
}

void LabeledPathArray::set_literal_value_filter(LiteralValueFilter filter) {
    literal_value_filter = filter;
}

LabeledPathArray::LabeledPathArray(GUITaskQueue_t* gui, const std::string& name, const LayoutContext* context, sprite::Map* local_settings)
    : LabeledPathArray(gui, name, context, local_settings, std::make_shared<std::atomic<uint64_t>>(0))
{}

LabeledPathArray::LabeledPathArray(GUITaskQueue_t* gui, const std::string& name, const LayoutContext* context, sprite::Map* local_settings, std::shared_ptr<std::atomic<uint64_t>> revision)
    : LabeledField(gui, name, local_settings, [this, revision](auto) {
          ++*revision;
          LabeledField::trigger_ref_update();
      }),
      _ref_revision(std::move(revision))
{
    // Initialize Dropdown, attach handlers for events
    _dropdown = new CustomDropdown(attr::Size(300,40));
    _dropdown.to<CustomDropdown>()->textfield()->set_placeholder("Please enter a path or matching pattern...");
    _dropdown->on_text_changed([this](std::string){
        // handle text changed
        updateDropdownItems();
    });
    _dropdown->set(ClosesAfterSelect(false));
    _select_handler = _dropdown->add_event_handler(EventType::SELECT, [this](Event e) {
        if(not e.select.selected)
            commit_text();
    });
    _dropdown->set([this](auto, const Dropdown::TextItem& item) {
        // on select
        ref().container().set_print_by_default(true);
        Print("Selecting ", item.name());
        const auto& path = _dropdown->text();
        if(not path.empty() && not is_literal_value(parameter_name(), path) && file::from_launch_dir(path).is_folder()) {
            _dropdown->textfield()->set_text(_dropdown->text()+file::Path::os_sep());
            _dropdown->select_textfield();
        } else {
            commit_text(item.ID() != Dropdown::Item::INVALID_ID);
            _dropdown->stage()->select(nullptr);
        }
        updateDropdownItems();

    });
    _dropdown->set(Textfield::OnEnter_t{
        [this, dropdown = _dropdown.to<Dropdown>()](){
            auto list = &dropdown->list();
            if(_matched_patterns.value_or(not dropdown->has_selection())) {
                if(dropdown->stage())
                    dropdown->stage()->select(NULL);
                
            } else if(not list->items().empty()) {
                dropdown->select_highlighted_item();
            } else if(dropdown->on_select())
                dropdown->on_select()(Dropdown::RawIndex{}, Dropdown::TextItem::invalid_item());

            updateDropdownItems();
            list->set_last_hovered_item(std::nullopt);
        }
    });
    
    _dropdown->textfield()->set(Textfield::OnTab_t{
        [this](){
            if(not _dropdown->items().empty()) {
                auto dropdown = _dropdown.to<Dropdown>();
                //auto index = dropdown->hovered_item().index();
                //Print("_selected_item ", dropdown->selected_item().index()," / hovered_item = ", index);
                //if(index != Dropdown::Item::INVALID_ID) {
                //    dropdown->select_item(index);
                //} else
                Dropdown::FilteredIndex index{0};
                if(index){
                    dropdown->select_item(dropdown->filtered_item_index(index));
                }
                
                auto path = dropdown->selected_item().name();
                Print("selected ", dropdown->selected_item(), " at ", index, " => path=", path);
                if(not path.empty() && not is_literal_value(parameter_name(), path)
                   && file::from_launch_dir(path).is_folder() && not utils::endsWith(path, file::Path::os_sep()))
                {
                    _dropdown->textfield()->set_text(path+file::Path::os_sep());
                } else {
                    _dropdown->textfield()->set_text(path);
                }
                
                updateDropdownItems();
            }
        }
    });
    
    _layout = derived_ptr<PathArrayView>(new gui::PathArrayView(std::vector<Layout::Ptr>{_dropdown}, attr::Margins{0, 0, 0, 0}));
    auto view = static_cast<PathArrayView*>(_layout.get());
    view->control = _dropdown.get();
    _layout->set_policy(VerticalLayout::Policy::LEFT);
    
    if(auto preview = context->obj.find("preview");
       preview != context->obj.end() && preview->second.is_object()
       && preview->second.get_object().contains("show")
       && preview->second.get_object().at("show").is_boolean()
       && preview->second.get_object().at("show").get_boolean())
    {
        _dropdown->set_preview(Layout::Ptr(new gui::StaticText(StaticText::FadeOut_t{1.f})));
        _layout->add_child(_dropdown->preview());
        view->text = _dropdown->preview().get();
        auto &text = preview->second.get_object();
        if(text.contains("font")) {
            Font font = parse_font(text);
            _dropdown->preview()->set(Font_t{font});
        }
        if(text.contains("fade_out")) {
            StaticText::FadeOut_t fade{dyn::get(context->state, text, float(0), "fade_out", context->hash, "preview_")};
            _dropdown->preview()->set(fade);
        }
        if(text.contains("color")) {
            try {
                auto color = parse_color(text.at("color"));
                _dropdown->preview()->set(TextClr{color});
            } catch(const std::exception& ex) {
                FormatExcept("Invalid format for color: ", ex.what());
            }
        }
        if(text.contains("max_size")) {
            try {
                auto max_size = dyn::get(context->state, text, Size2(-1,-1), "max_size", context->hash, "preview_");
                _dropdown->set(SizeLimit{max_size});
            } catch(const std::exception& ex) {
                FormatExcept("Invalid format for max_size: ", ex.what());
            }
        }
    }
    
    updateDropdownItems(true);
}

LabeledPathArray::~LabeledPathArray() {
    _dropdown->remove_event_handler(EventType::SELECT, _select_handler);
    _dropdown->on_text_changed({});
    _dropdown->on_select({});
    _dropdown->set(Textfield::OnEnter_t{nullptr});
    _dropdown->textfield()->set(Textfield::OnTab_t{nullptr});
    _dropdown->set_update_callback(nullptr);
    _dropdown = nullptr;
}

void CustomDropdown::update() {
    if(_update_callback)
        _update_callback();
    Dropdown::update();
}

void LabeledPathArray::add_to(std::vector<Layout::Ptr>& v) {
    assert(_dropdown != nullptr);
    //assert(_staticText != nullptr);
    assert(_layout != nullptr);
    v.push_back(_layout);
    //v.push_back(_dropdown);
    //v.push_back(_staticText);
}

void LabeledPathArray::asyncUpdateItems(CustomDropdown& dropdown, const Retrieval& result) {
    const auto& files = result.matches;
    try {
        std::vector<Dropdown::TextItem> items;
        items.reserve(files.size());
        for (const auto& f : files) {
            if (f.str() != ".." && !utils::beginsWith(f.filename(), '.')) {
                auto& item = items.emplace_back(f.str());
                item.set_display(f.filename());
                item.set_color(result.folders.contains(f) ? Color(255, 0, 0, 255) : Transparent);
            }
        }
        dropdown.set_items(items);
    } catch (const UtilsException&) { }
    if(dropdown.preview())
        dropdown.preview()->set_txt(files.empty() ? "No matches found"
            : settings::htmlify(utils::find_replace(Meta::toStr(files), "\"", "")));
}

std::optional<file::PathArray> LabeledPathArray::bound_source() const {
    auto r = ref();
    auto empty = []() -> std::optional<file::PathArray> { return std::nullopt; };
    if(r.get().is_optional()) {
        return r.toProperty<std::optional<file::PathArray>>().if_value(
            [](const std::optional<file::PathArray>& value) { return value; }, empty);
    }
    return r.toProperty<file::PathArray>().if_value(
        [](const file::PathArray& value) -> std::optional<file::PathArray> { return value; }, empty);
}

void LabeledPathArray::commit_text(bool selected_item) {
    auto commit = [&] {
        auto source = bound_source();
        if(not selected_item && (_ref_revision->load() != _display_revision || source != _bound_source)) {
            updateDropdownItems(true);
            return;
        }
        const auto& text = _dropdown->text();
        if(not selected_item && text == path_array_text(source))
            return;

        // Defer typed patterns, quoted paths and serialized lists to the lookup worker.
        // A selected dropdown item already names a literal file.
        if(not selected_item && (text.find_first_of("%*") != std::string::npos
           || (not text.empty() && is_in(text.front(), '[', '"', '\''))))
        {
            updateDropdownItems();
            return;
        }

        file::PathArray paths;
        try {
            paths = selected_item ? file::PathArray::from_file(text) : file::PathArray::from_input(text);
        } catch(const std::exception& ex) {
            FormatWarning("Cannot use path: ", ex.what());
            return;
        }
        ref() = paths;
        _bound_source = std::move(paths);
        _display_revision = _ref_revision->load();
        _matched_patterns.reset();
    };
    if(local_settings())
        commit();
    else
        GlobalSettings::write([&](Configuration&) { commit(); });
}

void LabeledPathArray::updateDropdownItems() {
    updateDropdownItems(false);
}

void LabeledPathArray::update_ref_in_main_thread() {
    updateDropdownItems(true);
}

void LabeledPathArray::updateDropdownItems(bool from_setting) {
    const auto revision = _ref_revision->load();
    auto source = bound_source();
    const auto source_text = path_array_text(source);
    if(from_setting) {
        // An edit's own notification must preserve a typed directory separator.
        if(_display_revision == revision && _bound_source == source)
            return;
        _dropdown->textfield()->set_text(source_text);
    }
    const auto& text = _dropdown->text();
    const bool displayed = _matched_patterns.has_value()
        && source == _bound_source && text == source_text;
    _display_revision = revision;
    _bound_source = std::move(source);
    if(displayed)
        return;

    _matched_patterns.reset();
    if(not _pending.expired())
        return;

    auto request = std::make_shared<Retrieval>(text, std::string(parameter_name()), _bound_source);
    _pending = request;
    auto complete = [this, lifetime = std::weak_ptr(_ref_mutex)](const Retrieval& result) {
        if(auto alive = lifetime.lock())
            apply_retrieval(result);
    };

    auto future = std::async(std::launch::async, &LabeledPathArray::retrieve,
                             _gui, std::move(request), text == source_text, std::move(complete))
                    .share();
    if(_gui)
        _gui->push_owned_completion(std::move(future));
    else
        throw RuntimeError("GUI queue is not available, cannot run async retrieval");
}

void LabeledPathArray::retrieve(GUITaskQueue_t* gui, std::shared_ptr<Retrieval> request, bool use_bound,
                                std::function<void(const Retrieval&)> complete) {
    try {
        auto paths = use_bound && request->bound
            ? *request->bound : file::PathArray::from_input(request->text);
        auto& matches = request->matches;
        const auto base = file::from_launch_dir();
        const auto absolute = [&](const file::Path& path) {
            return path.is_absolute() ? path : base / path;
        };
        auto list_folder = [&](const file::Path& folder, const file::Path& directory) {
            for(const auto& file : directory.find_files())
                matches.push_back(folder / file.filename());
        };

        const auto expression = paths.expression();
        if(not expression) {
            matches = paths.get_paths();
        } else if(not expression->empty() && not is_literal_value(request->parameter, *expression)) {
            const file::Path path(*expression);
            const auto lookup = absolute(path);
            if(paths.contains_patterns()) {
                matches = paths.resolved_at(base).get_paths();
            } else if(utils::endsWith(request->text, file::Path::os_sep())) {
                if(lookup.is_folder())
                    list_folder(path, lookup);
                else
                    matches.push_back(path);
            } else if(lookup.is_regular()) {
                matches.push_back(path);
            } else {
                const bool is_folder = lookup.is_folder();
                const auto folder = is_folder ? path : path.remove_filename();
                try {
                    if(not folder.empty())
                        list_folder(folder, is_folder ? lookup : lookup.remove_filename());
                } catch(const std::exception& e) {
                    FormatWarning("Cannot list files inside ", folder, ": ", e.what());
                }
            }
        }
        for(const auto& match : matches) {
            if(not match.empty() && absolute(match).is_folder())
                request->folders.insert(match);
        }
        request->paths = std::move(paths);
    } catch(const std::exception& e) {
        FormatExcept("Cannot look up ", request->text, ": ", e.what());
    } catch(...) {
        FormatExcept("Cannot look up ", request->text);
    }
    if(gui == nullptr)
        throw RuntimeError("GUI queue is not available, cannot run async retrieval");
    gui->enqueue([request = std::move(request), complete = std::move(complete)](auto, auto&) {
        complete(*request);
    });
}

void LabeledPathArray::apply_retrieval(const Retrieval& request) {
    _pending.reset();
    auto apply = [&] {
        auto source = bound_source();
        const auto source_text = path_array_text(source);
        if(_ref_revision->load() != _display_revision || source != _bound_source)
            _dropdown->textfield()->set_text(source_text);

        // A literal file and a typed pattern can have the same display text.
        if(request.text != _dropdown->text() || request.bound != source) {
            updateDropdownItems();
            return false;
        }
        _bound_source = std::move(source);
        if(not request.paths) {
            asyncUpdateItems(*_dropdown, {});
            return false;
        }
        if(request.text != source_text) {
            ref() = *request.paths;
            _bound_source = request.paths;
        }
        _display_revision = _ref_revision->load();
        _matched_patterns = request.paths->contains_patterns();
        return true;
    };
    // Check and commit under the same lock used by the file chooser.
    if(local_settings() ? apply() : GlobalSettings::write([&](Configuration&) { return apply(); }))
        asyncUpdateItems(*_dropdown, request);
}

void LabeledPathArray::trigger_ref_update() {
    ++*_ref_revision;
    LabeledField::trigger_ref_update();
}

Drawable* CustomDropdown::tooltip_object()
{
    return Dropdown::tooltip_object();
}

}
